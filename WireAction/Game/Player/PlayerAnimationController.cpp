#include "PlayerAnimationController.h"
#include "PlayerIdlePose.h"
#include "../../Engine/Graphics/Model.h"

#include <algorithm>
#include <cmath>

bool PlayerAnimationController::AssignClip(Motion motion, Clip clip, const Model& model)
{
    if (motion >= Motion::Count || clip.index >= model.GetAnimationCount() || !std::isfinite(clip.speed) || clip.speed <= 0)
        return false;
    m_clips[static_cast<unsigned>(motion)] = clip;
    if (motion == m_motion) m_restart = true;
    return true;
}

void PlayerAnimationController::Bind(std::span<const PlayerJointPose> joints, float modelHeight,
    std::span<const TwoBoneContact> feet, const PlayerVisualProfile::StagingRig* rig)
{
    m_joints = joints;
    m_pose.resize(joints.size());
    m_wireRelease.Bind(joints.size());
    m_footPlant.Bind(feet);
    // Resolve the profile once. The joint vector can be reordered by the next skin.
    m_hasBodyRig = rig && feet.size() == 2;
    if (rig) {
        for (size_t i = 0; i < rig->bones.size(); ++i) {
            const auto& name = rig->bones[i];
            const auto it = std::find_if(joints.begin(), joints.end(),
                [&](const PlayerJointPose& joint) { return !name.empty() && joint.bone == name; });
            m_rigJoints[i] = it - joints.begin();
            if (it == joints.end() && i < PlayerVisualProfile::StagingRig::WristL) m_hasBodyRig = false;
        }
    }
    m_modelHeight = modelHeight;
    m_clips = {};
    Restart();
}

void PlayerAnimationController::Restart()
{
    m_restart = true;
    m_launchTime = 0;
    m_landingTime = 0;
    m_stridePhase = 0;
    m_cycleTravel = 0.f;
    m_jumping = false;
    m_alternateJump = false;
    m_alternateLaunch = false;
    m_plantLead = 0;
    m_plantDuringGaitChange = false;
    m_footPlant.Reset();
    m_idleWeight = {};
    m_idleTime = m_idleSample = 0.f;
    m_weights = {};
    m_perched = false;
    m_perchWeight = {};
    m_air = {};
    m_wireRelease.Reset();
    m_jumpWeight = m_landWeight = m_walkWeight = m_runWeight = m_braceWeight = {};
}

void PlayerAnimationController::OnWireRelease(float speed, bool rising, float jumpStrength)
{
    if (!m_restart && !m_showingClip && !m_pose.empty()) {
        const bool leavingLowPass = m_motion == Motion::WirePull &&
            (std::max)(m_air.Skim(), m_air.GroundCatch()) > .05f;
        const bool lowExit = rising && (leavingLowPass || m_wireRelease.CarryingLowExitKnee());
        m_wireRelease.Begin(m_pose, speed, lowExit, jumpStrength);
        m_air.OnWireRelease();
    }
}

void PlayerAnimationController::OnGroundLaunch()
{
    m_alternateLaunch = m_motion == Motion::Anticipation ? m_plantLead < 0 :
        m_walkWeight.value + m_runWeight.value > .5f && m_stridePhase > .5f;
    m_launchTime = .20f;
    m_landingTime = 0;
    m_jumping = false;
}

void PlayerAnimationController::OnJump()
{
    // Continue the leading leg of a moving takeoff. A standing jump leads left.
    m_alternateJump = m_walkWeight.value + m_runWeight.value > .3f && m_stridePhase > .5f;
    m_jumping = true; m_launchTime = m_landingTime = 0;
}

void PlayerAnimationController::OnLanding(float downwardSpeed)
{
    m_jumping = false;
    if (downwardSpeed < 1.2f) return;
    m_landStrength = std::clamp(downwardSpeed / 9.f, .45f, 1.f);
    m_landingTime = .12f + .08f * m_landStrength;
}

void PlayerAnimationController::Update(Model& model, float dt, const PoseInput& input)
{
    if (!std::isfinite(dt) || dt < 0) return;
    const auto& wire = input.wire;
    const bool anticipating = wire.groundLaunch.IsActive();
    if (input.grounded && !anticipating) m_launchTime = 0;
    const bool fallingInOpenAir = input.verticalSpeed < -PlayerAirPose::descentThreshold && input.surfaceClearance > PlayerAirPose::jumpClearance;
    if (input.grounded || wire.pulling || fallingInOpenAir || input.verticalSpeed < -9.f) m_jumping = false;
    if (!input.grounded || anticipating) m_landingTime = 0;
    const float groundSpeedRatio = std::clamp(input.groundSpeedRatio, 0.f, 1.f);
    const auto next = SelectMotion(input.grounded, anticipating, wire.pulling, groundSpeedRatio);
    const bool normalAirShot = wire.normalAirPhase != WirePullPhase::Inactive;
    const bool inFlight = next == Motion::Airborne || next == Motion::WirePull;
    const bool normalRecast = inFlight && normalAirShot;
    const float interruptedRelease = input.grounded || wire.attached || wire.pulling || normalAirShot ? m_wireRelease.Interrupt(normalRecast) : 0.f;
    const bool airChanged = m_air.Update(inFlight, wire.pulling, input.planarSpeed, input.verticalSpeed, input.surfaceClearance,
        dt, input.bodyYaw, wire.orbitDirection, wire.normalAirPhase, interruptedRelease, wire.attached, input.grounded);
    m_launchTime = (std::max)(0.f, m_launchTime - dt);
    m_landingTime = (std::max)(0.f, m_landingTime - dt);
    const bool entering = m_restart || next != m_motion;
    if (entering && next != Motion::Anticipation) {
        m_plantDuringGaitChange = (m_motion == Motion::Walk && next == Motion::Run)
            || (m_motion == Motion::Run && next == Motion::Walk);
    }
    if (entering && next == Motion::Anticipation) {
        // Latch a direct walk/run transition only while its stride is still blending.
        m_plantDuringGaitChange &= !m_showingClip && m_runWeight.elapsed < PoseWeight::duration;
        m_plantLead = 0;
        if (groundSpeedRatio >= .055f || m_runWeight.value + m_walkWeight.value > .5f) {
            // Predict which foot will be forward when this decelerating step ends.
            const float endPhase = m_stridePhase + wire.groundLaunch.lastStepRemaining * (.45f + .775f * groundSpeedRatio);
            m_plantLead = std::cos((endPhase - frontFootPhase) * DirectX::XM_2PI) >= 0 ? 1 : -1;
        }
    }
    const bool starting = m_restart;
    m_motion = next;
    m_restart = false;
    const auto& clip = m_clips[static_cast<unsigned>(next)];
    if (!clip) {
        if (m_hasBodyRig && input.bodyHeight > 0.f && (next == Motion::Walk || next == Motion::Run)) {
            const float travel = input.planarSpeed / (input.bodyHeight * PlayerStridePose::Cadence(groundSpeedRatio));
            m_cycleTravel = std::lerp(m_cycleTravel, (std::min)(travel, 2.2f), 1.f - std::exp(-25.f * dt));
        } else if (m_walkWeight.value + m_runWeight.value <= 0.f) {
            m_cycleTravel = 0.f;
        }
        const bool resting = next == Motion::Grounded && !wire.attached && !wire.pulling && !normalAirShot;
        const bool idleChanged = AdvanceIdle(resting, starting, dt);
        const bool releaseChanged = m_wireRelease.Advance(dt, m_air.Dive(), normalRecast, wire.pulling);
        UpdatePose(model, next, dt, groundSpeedRatio, input.verticalSpeed, wire.groundLaunch.lastStepRemaining,
            entering || m_showingClip || airChanged || releaseChanged || idleChanged, input.footPlantGround);
        m_showingClip = false;
        return;
    }
    m_idleWeight = {};
    m_idleTime = m_idleSample = 0.f;
    m_wireRelease.Reset();
    m_footPlant.Reset();
    const double duration = model.GetAnimationDuration(clip->index);
    if (entering) m_time = 0;
    else {
        if (!clip->loop && m_time >= duration) return;
        m_time += dt * clip->speed;
        if (duration > 0 && m_time >= duration)
            m_time = clip->loop ? std::fmod(m_time, duration) : duration;
    }
    m_showingClip = model.SetAnimationPose(m_time, clip->index, clip->loop);
}

float PlayerAnimationController::HipLead() const
{
    return m_showingClip || m_joints.empty() ? 0.f : m_air.HipLead();
}

float PlayerAnimationController::RecastLead() const
{
    return m_showingClip || m_joints.empty() ? 0.f : m_air.RecastLead();
}

float PlayerAnimationController::FallCatchLead() const
{
    return m_showingClip || m_joints.empty() ? 0.f : m_air.FallCatchLead();
}

const char* PlayerAnimationController::MotionName() const
{
    if (m_hasBodyRig && m_motion == Motion::Airborne && m_wireRelease.JumpReach() > .05f) return "スイングジャンプ";
    if ((m_motion == Motion::WirePull && m_air.Skim() > .30f) || (!m_showingClip && m_air.GroundCatch() > .30f))
        return "地面すれすれ";
    if (m_motion == Motion::Airborne && m_air.Dive() > .45f) return "急降下";
    switch (m_motion) {
    case Motion::Walk: return "歩き";
    case Motion::Run: return "走り";
    case Motion::Jump: return "通常ジャンプ";
    case Motion::Land: return "着地";
    case Motion::Perch: return "屋上で待機";
    case Motion::Grounded: return "接地中";
    case Motion::Anticipation: return "射出・踏み込み";
    case Motion::Launch: return "ワイヤー離陸";
    case Motion::WirePull: return "引かれ中";
    default: return "空中";
    }
}

PlayerAnimationController::Motion PlayerAnimationController::GroundGait(float speedRatio) const
{
    // Keep the previous gait near a threshold, including during the upper-body shot.
    if (speedRatio >= (m_runWeight.target > 0 || m_motion == Motion::Run ? .60f : .68f)) return Motion::Run;
    if (speedRatio >= (m_walkWeight.target > 0 || m_motion == Motion::Walk ? .035f : .055f)) return Motion::Walk;
    return Motion::Grounded;
}

PlayerAnimationController::Motion PlayerAnimationController::SelectMotion(bool grounded, bool anticipating, bool pulled, float groundSpeedRatio) const
{
    if (grounded) {
        if (anticipating) return Motion::Anticipation;
        if (m_landingTime > 0) return Motion::Land;
        if (m_perched) return Motion::Perch;
        return GroundGait(groundSpeedRatio);
    }
    if (m_launchTime > 0) return Motion::Launch;
    if (m_jumping) return Motion::Jump;
    return pulled ? Motion::WirePull : Motion::Airborne;
}

bool PlayerAnimationController::PoseWeight::Advance(float next, float dt)
{
    if (next != target) {
        target = next;
        elapsed = 0;
        const float distance = target - value;
        const float v = velocity * duration;
        const float a = acceleration * duration * duration;
        coefficients = {value, v, .5f*a, 10*distance - 6*v - 1.5f*a,
            -15*distance + 8*v + 1.5f*a, 6*distance - 3*v - .5f*a};
    }
    if (elapsed >= duration) return false;
    elapsed += dt;
    if (elapsed >= duration) {
        value = target;
        velocity = acceleration = 0;
        return true;
    }
    const float t = elapsed / duration;
    const auto& [c0, c1, c2, c3, c4, c5] = coefficients;
    value = ((((c5*t + c4)*t + c3)*t + c2)*t + c1)*t + c0;
    velocity = ((((5*c5*t + 4*c4)*t + 3*c3)*t + 2*c2)*t + c1) / duration;
    acceleration = (((20*c5*t + 12*c4)*t + 6*c3)*t + 2*c2) / (duration*duration);
    return true;
}

bool PlayerAnimationController::AdvanceIdle(bool resting, bool starting, float dt)
{
    if (!m_hasBodyRig) return false;
    if (starting && resting) m_idleWeight.value = m_idleWeight.target = 1.f;
    const bool blending = m_idleWeight.Advance(resting ? 1.f : 0.f, dt);
    if (!resting) {
        // Retain the last displayed gesture until it has faded into the input pose.
        if (m_idleWeight.elapsed >= PoseWeight::duration) m_idleTime = m_idleSample = 0.f;
        return blending;
    }
    m_idleTime += dt;
    // Limit CPU skinning only while settled. Walk, shot and landing still update immediately.
    if (!blending && !starting && m_idleTime-m_idleSample < 1.f/30.f-.00001f) return false;
    m_idleSample = m_idleTime;
    return true;
}

void PlayerAnimationController::ApplyIdle(float weight)
{
    using namespace DirectX;
    const auto pose = PlayerIdlePose::Sample(m_idleSample, PlayerIdlePose::View::Gameplay);
    for (size_t i = 0; i < m_rigJoints.size(); ++i) {
        const auto index = m_rigJoints[i];
        if (index == m_pose.size()) continue;
        auto& offset = m_pose[index];
        const auto delta = XMLoadFloat3(&pose.angle[i]) - XMLoadFloat3(&m_joints[index].standing);
        XMStoreFloat3(&offset.degrees, XMLoadFloat3(&offset.degrees) + delta*weight);
        if (i == PlayerIdlePose::Rig::Belt) {
            offset.heightOffset += pose.beltHeight * m_modelHeight * weight;
            offset.sideOffset += pose.beltSide * m_modelHeight * weight;
        } else if (i == PlayerIdlePose::Rig::Chest) {
            offset.heightOffset += pose.chestLift * m_modelHeight * weight;
        }
    }
}

void PlayerAnimationController::ApplyStride(const PlayerStridePose& stride)
{
    using Rig = PlayerVisualProfile::StagingRig;
    const auto joint = [&](Rig::Joint j) -> BonePoseOffset& { return m_pose[m_rigJoints[j]]; };
    const float weight = stride.weight;
    const float run = stride.run;
    const float swing = stride.swing;
    const float step = stride.step;
    // Hips lead the forward leg, shoulders counter-rotate, gaze stays ahead.
    auto& belt = joint(Rig::Belt);
    const float twist = swing * weight;
    belt.degrees.y += (3.f + run) * twist;
    belt.sideOffset -= m_modelHeight * (.014f - .005f*run) * step * weight;
    // Sink onto the supporting leg, then rise between running steps.
    const float drop = std::lerp(.014f + .026f*swing*swing, .055f - .033f*swing*swing, run);
    belt.heightOffset = std::lerp(belt.heightOffset, -m_modelHeight*drop, weight);
    auto& chest = joint(Rig::Chest).degrees;
    chest.y -= (7.f + 5.f*run) * twist;
    chest.z += step * (1.8f + run) * weight;
    chest.x -= 3.f * weight;
    auto& neck = joint(Rig::Neck).degrees;
    neck.y += (3.f + 6.f*run) * twist;
    neck.z -= step * (1.2f + run) * weight;
    neck.x += (1.f + 6.f*run) * weight;

    for (bool left : {true,false}) {
        const float side = left ? 1.f : -1.f;
        auto& arm = joint(left ? Rig::ArmL : Rig::ArmR).degrees;
        // Keep the passing glove outside the waist-mounted reel.
        arm.z -= side * (4.f - 3.f*run) * weight;
        arm.x += weight * (3.f - side * (2.f*swing - 3.f*step));
        auto& elbow = joint(left ? Rig::ElbowL : Rig::ElbowR).degrees;
        elbow.y += weight * (side * (13.f + 6.f*run) - (5.f + 9.f*run)*swing);
        const auto wrist = m_rigJoints[left ? Rig::WristL : Rig::WristR];
        if (wrist < m_pose.size()) m_pose[wrist].degrees.z -= side * (4.f + 5.f*run) * weight;

        // Keep a bend in the knee for the two-bone solve. Counter-rotate
        // the ankle so that the shoe rolls from heel to toe independently.
        auto& thigh = joint(left ? Rig::ThighL : Rig::ThighR).degrees;
        auto& knee = joint(left ? Rig::KneeL : Rig::KneeR).degrees;
        auto& ankle = joint(left ? Rig::AnkleL : Rig::AnkleR).degrees;
        thigh.x += 5.f * weight;
        knee.x -= 10.f * weight;
        const auto& foot = left ? stride.left : stride.right;
        ankle.x = std::lerp(ankle.x, foot.pitch - thigh.x - knee.x, weight);
    }
}

void PlayerAnimationController::ApplySwingJump(float reach, float tuck)
{
    using Rig = PlayerVisualProfile::StagingRig;
    using namespace DirectX;
    const auto blend = [&](Rig::Joint slot, XMFLOAT3 target, float weight) {
        auto& rotation = m_pose[m_rigJoints[slot]].degrees;
        XMStoreFloat3(&rotation, XMVectorLerp(XMLoadFloat3(&rotation), XMLoadFloat3(&target), weight));
    };
    // Lift the left shoulder first. Preserve the belt trajectory and the low-exit left knee.
    auto& chest = m_pose[m_rigJoints[Rig::Chest]].degrees;
    chest.x += 7.f * reach;
    chest.y += 8.f * reach;
    chest.z += 5.f * reach;
    auto& neck = m_pose[m_rigJoints[Rig::Neck]].degrees;
    neck.x -= 5.f * reach;
    neck.y -= 8.f * reach;
    neck.z -= 4.f * reach;
    blend(Rig::ArmL, {-12,42,32}, reach);
    blend(Rig::ElbowL, {2,12,-8}, reach);
    blend(Rig::ArmR, {-9,32,36}, reach);
    blend(Rig::ElbowR, {12,-8,0}, reach);
    blend(Rig::ThighR, {60,0,-9}, tuck);
    blend(Rig::KneeR, {-88,0,0}, tuck);
    blend(Rig::AnkleR, {7,0,0}, tuck);
}

void PlayerAnimationController::AdvanceStride(float dt, float speedRatio, bool anticipating, float plantRemaining)
{
    // Keep the launch's original cadence and lead-foot prediction paired.
    float cadence = anticipating ? .45f + 1.55f * speedRatio : PlayerStridePose::Cadence(speedRatio);
    // During the last step, ease toward the nearest left or right toe-off.
    // Change cadence, never jump the phase or move the physics launch event.
    if (anticipating && m_plantLead && dt > 0) {
        const float horizon = plantRemaining + dt;
        const float predictedPhase = m_stridePhase + horizon * (.45f + .775f * speedRatio);
        const float plantPhase = m_plantLead > 0 ? frontFootPhase : frontFootPhase + .5f;
        const float phaseError = std::remainder(plantPhase - predictedPhase, 1.f);
        const float maxAdjustment = .45f * cadence;
        cadence += std::clamp(phaseError / horizon, -maxAdjustment, maxAdjustment);
    }
    m_stridePhase = std::fmod(m_stridePhase + dt * cadence, 1.f);
}

void PlayerAnimationController::UpdatePose(Model& model, Motion motion, float dt, float speedRatio, float verticalSpeed, float plantRemaining,
    bool dirty, const PlayerFootPlant::Ground* ground)
{
    const bool anticipating = motion == Motion::Anticipation;
    // Even a standing shot gets a short arms-open beat before the deeper plant.
    constexpr float shotLeadTime = .13f;
    const float shotAge = m_weights[0].target == 1.f ? m_weights[0].elapsed : 0.f;
    dirty |= m_weights[0].Advance(anticipating ? 1.f : 0.f, dt);
    dirty |= m_weights[1].Advance(motion == Motion::Launch ? 1.f : 0.f, dt);
    dirty |= m_weights[2].Advance(motion == Motion::Airborne || motion == Motion::WirePull ? 1.f : 0.f, dt);
    const float jumpTarget = verticalSpeed > 0 ? 1.f : .28f;
    dirty |= m_jumpWeight.Advance(motion == Motion::Jump ? jumpTarget : 0.f, dt);
    dirty |= m_landWeight.Advance(motion == Motion::Land ? m_landStrength : 0.f, dt);
    const bool feetPlanted = anticipating && speedRatio <= .035f && (m_plantLead == 0 || plantRemaining <= 0);
    const float waitForShot = (std::max)(0.f, shotLeadTime - shotAge);
    const bool bracing = feetPlanted && dt >= waitForShot;
    dirty |= m_braceWeight.Advance(bracing ? 1.f : 0.f, bracing ? dt - waitForShot : dt);
    const auto groundGait = anticipating ? GroundGait(speedRatio) : motion;
    dirty |= m_perchWeight.Advance(motion == Motion::Perch ? 1.f : 0.f, dt);
    dirty |= m_walkWeight.Advance(groundGait == Motion::Walk ? 1.f : 0.f, dt);
    dirty |= m_runWeight.Advance(groundGait == Motion::Run ? 1.f : 0.f, dt);
    const float walkStride = .48f * m_walkWeight.value;
    if (groundGait == Motion::Walk || groundGait == Motion::Run) {
        AdvanceStride(dt, speedRatio, anticipating, plantRemaining);
        dirty = true;
    }
    // A selected lead foot means this launch has a final step, at either gait.
    const bool holdToes = feetPlanted && plantRemaining <= 0.f && speedRatio <= .001f;
    const bool seekSupport = anticipating && m_plantDuringGaitChange && m_plantLead != 0 && !holdToes;
    if (!dirty && !seekSupport && !m_footPlant.NeedsUpdate(holdToes)) return;
    if (m_joints.empty()) {
        if (m_showingClip) model.SetAnimationPose(0, 0, false, true);
        return;
    }
    using namespace DirectX;
    const float swing = std::sin(m_stridePhase * XM_2PI);
    const float step = std::cos(m_stridePhase * XM_2PI);
    const float reach = (walkStride + m_runWeight.value) * swing;
    const float moving = std::clamp(m_walkWeight.value + m_runWeight.value, 0.f, 1.f);
    const float bank = m_air.LegTurn();
    const float slope = m_air.SwingSlope();
    for (size_t i = 0; i < m_joints.size(); ++i) {
        const auto& joint = m_joints[i];
        const auto standing = XMLoadFloat3(&joint.standing);
        const float aimWeight = joint.followsGroundStride ? (std::max)(0.f, m_weights[0].value - moving) : m_weights[0].value;
        const float gaitWeight = joint.followsGroundStride ? 1.f : 1.f - m_weights[0].value;
        auto rotation = standing + (XMLoadFloat3(&joint.anticipation) - standing) * aimWeight
            + (XMLoadFloat3(&joint.launch) - standing) * m_weights[1].value
            + (XMLoadFloat3(&joint.flight) - standing) * m_weights[2].value
            + (XMLoadFloat3(&joint.ground.jump) - standing) * m_jumpWeight.value
            + (XMLoadFloat3(&joint.ground.landing) - standing) * m_landWeight.value
            + XMLoadFloat3(&joint.ground.runningOffset) * (m_runWeight.value * gaitWeight)
            + XMLoadFloat3(&joint.ground.bracedRotation) * m_braceWeight.value;
        rotation += XMLoadFloat3(&joint.air.cruise) * m_air.Cruise()
            + XMLoadFloat3(&joint.air.dive) * m_air.Dive()
            + XMLoadFloat3(&joint.air.skim) * m_air.Skim()
            + XMLoadFloat3(&joint.air.bank) * bank
            + XMLoadFloat3(&joint.air.swingSlope) * slope
            + XMLoadFloat3(&joint.air.turnTrail) * m_air.TurnTrail()
            + XMLoadFloat3(&joint.air.catchTuck) * m_air.KneeTuck();
        auto& offset = m_pose[i];
        offset.sideOffset = 0.f;
        const float perch = m_perchWeight.value;
        const float kneeBend = joint.followsGroundStride && joint.ground.side > 0.f ? 1.55f : .60f;
        rotation += (XMLoadFloat3(&joint.ground.landing) - standing) * (perch * kneeBend);
        offset.name = joint.bone.c_str();
        if (m_alternateJump) rotation += XMLoadFloat3(&joint.ground.otherJumpOffset) * m_jumpWeight.value;
        XMStoreFloat3(&offset.degrees, rotation);
        offset.degrees.x += joint.air.legLagPitch * m_air.LegLag() + joint.air.windPitch * m_air.WindArch();
        offset.degrees.x += joint.air.catchBracePitch * m_air.HipLead() * (1.f - m_air.Dive());
        offset.degrees.x += joint.air.recastBracePitch * m_air.RecastLead();
        const auto& leg = joint.air.turnLeg;
        const float inside = leg.side * m_air.LegTurn();
        if (inside != 0.f) {
            const float pitch = inside > 0.f ? leg.tuckedPitch : leg.trailingPitch;
            offset.degrees.x = std::lerp(offset.degrees.x, pitch, std::abs(inside));
            offset.degrees.z -= leg.side * leg.spread * std::abs(inside);
        }
        const auto& gait = joint.ground;
        offset.degrees.z += gait.plantRoll * m_weights[0].value;
        const float recovering = (std::max)(0.f, gait.side * step);
        const float stride = walkStride + gait.runStrideScale * m_runWeight.value;
        offset.degrees.x += stride * gaitWeight * (gait.stridePitch * gait.side * swing + gait.recoveryPitch * recovering);
        offset.degrees.x += joint.plantPitchSpread * gait.side * m_plantLead * aimWeight;
        if (m_alternateLaunch) offset.degrees.x += joint.alternateLaunchPitchOffset * m_weights[1].value;
        if (!joint.release.carriesGroundTuck)
            m_wireRelease.Apply(i, joint.release, offset.degrees);
        offset.heightOffset = -m_modelHeight * (joint.anticipationDrop * aimWeight
            + gait.bracedDrop * m_braceWeight.value + gait.landingDrop * m_landWeight.value + gait.strideDrop * reach * reach);
        offset.heightOffset += m_modelHeight * joint.air.fallCatchSpineStretch * m_air.FallCatchLead() * m_air.Dive();
        offset.heightOffset -= m_modelHeight * gait.landingDrop * perch * .68f;
        if (m_air.GroundCatch() > 0.f) {
            // Unfold in the direction of the incoming dive. Keep one knee folded
            // under the belt until the wire carries the player away from the floor.
            const auto lowPass = XMLoadFloat3(&joint.flight) + XMLoadFloat3(&joint.air.dive) * .40f
                + XMLoadFloat3(&joint.air.catchTuck) * .55f;
            XMStoreFloat3(&offset.degrees, XMVectorLerp(XMLoadFloat3(&offset.degrees), lowPass, m_air.GroundCatch()));
            offset.heightOffset = std::lerp(offset.heightOffset, -m_modelHeight * gait.landingDrop, m_air.GroundCatch());
        }
        // Begin() captured the displayed knee with the ground tuck already in it.
        // Blend from that angle last so the fading low pass cannot fold it a second time.
        if (joint.release.carriesGroundTuck)
            m_wireRelease.Apply(i, joint.release, offset.degrees);
    }
    if (m_hasBodyRig && (m_wireRelease.JumpReach() > 0.f || m_wireRelease.JumpTuck() > 0.f))
        ApplySwingJump(m_wireRelease.JumpReach(), m_wireRelease.JumpTuck());
    const float idle = std::clamp(m_idleWeight.value, 0.f, 1.f);
    const float strideWeight = m_hasBodyRig ? moving * (1.f - std::clamp(m_weights[0].value,0.f,1.f)) : 0.f;
    const auto stride = PlayerStridePose::Sample(m_stridePhase, strideWeight,
        m_runWeight.value * (1.f - m_weights[0].value), m_cycleTravel);
    if (stride.weight > 0.f) ApplyStride(stride);
    if (idle > 0.f) ApplyIdle(idle);
    model.SetBonePose(m_pose, [&](SkeletalAnimation& skeleton) {
        const float land = m_hasBodyRig ? std::clamp(m_landWeight.value * 2.f,0.f,1.f) : 0.f;
        m_footPlant.ApplyStride(skeleton, stride, m_modelHeight, land);
        if (idle > 0.f) m_footPlant.ApplyIdle(skeleton, idle);
        m_footPlant.Apply(skeleton, holdToes, dt, ground, seekSupport);
    });
}
