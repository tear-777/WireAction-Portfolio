#include "WireAirControlController.h"
#include "WireLoadFrame.h"
#include "WireTurnClearance.h"
#include <algorithm>
#include <cmath>
#include "../../Engine/Input/Input.h"
#include "../../Engine/Physics/Rigidbody.h"

void WireAirControlController::AssistClearance(Rigidbody& body, const AxisAlignedBoundingBox& bounds,
    const PhysicsWorld& world, ColliderId ignored, float dt, bool eligible, bool allowRoof,
    float upwardPullAcceleration, float roofWeight)
{
    m_hasClearanceHit = false;
    if (m_assistedRoof != InvalidColliderId) {
        AxisAlignedBoundingBox previousRoof{};
        // Rearm after leaving this building horizontally, not merely after
        // rising above its edge or briefly losing the prediction ray.
        const float separation = m_roofRearmDistance;
        if (body.IsGrounded() || !world.GetAxisAlignedBox(m_assistedRoof,previousRoof) ||
            bounds.maximum.x < previousRoof.minimum.x-separation ||
            bounds.minimum.x > previousRoof.maximum.x+separation ||
            bounds.maximum.z < previousRoof.minimum.z-separation ||
            bounds.minimum.z > previousRoof.maximum.z+separation) {
            m_assistedRoof = InvalidColliderId;
            m_roofAssistRemaining = 0.f;
        }
    }
    if (!eligible || !CanControl() || body.IsGrounded() || dt <= 0.f) {
        m_roofAssistRemaining = 0.f;
        m_cornerYawOffset = m_cornerHoldRemaining = 0.f;
        return;
    }
    m_roofAssistRemaining = (std::max)(0.f, m_roofAssistRemaining - dt);
    const auto v = body.GetVelocity();
    const float speed = std::hypot(v.x,v.z);
    if (speed < 8.f) return;
    const float horizon = (std::max)(dt, m_clearanceLookAhead);
    const float descent = DescentAcceleration(body,v.y,upwardPullAcceleration,roofWeight);
    const float gravity = (body.IsUsingGravity() ? body.GetGravity().y : 0.f) - descent;
    const DirectX::XMFLOAT3 travel{v.x*horizon,v.y*horizon+.5f*gravity*horizon*horizon,v.z*horizon};
    PhysicsSweepHit hit{};
    if (!world.SweepAabb(bounds,travel,hit,ignored,ToCollisionMask(CollisionLayer::World)) ||
        hit.collision.distance <= .05f || std::abs(hit.collision.normal.y) > .5f) return;
    m_hasClearanceHit = true;
    m_clearanceStart = {(bounds.minimum.x+bounds.maximum.x)*.5f,
        (bounds.minimum.y+bounds.maximum.y)*.5f,(bounds.minimum.z+bounds.maximum.z)*.5f};
    m_clearanceHit = hit.collision.point;
    m_clearanceGoal = m_clearanceHit;
    const float rightX = v.z/speed, rightZ = -v.x/speed;
    const auto clear = [&](DirectX::XMFLOAT3 delta) {
        PhysicsSweepHit obstacle{};
        return !world.SweepAabb(bounds,delta,obstacle,ignored,ToCollisionMask(CollisionLayer::World));
    };
    // A centre ray must already clear the edge. Only the body's shoulder may hit.
    PhysicsRaycastHit centreHit{};
    const float distance = std::sqrt(travel.x*travel.x+travel.y*travel.y+travel.z*travel.z);
    if (m_cornerAssistEnabled && !m_turnClearanceActive && !world.Raycast({m_clearanceStart,travel},distance,centreHit,
        ignored,ToCollisionMask(CollisionLayer::World))) {
        const float preferred = m_horizontalInput < 0.f ? -1.f : 1.f;
        const float width = (bounds.maximum.x-bounds.minimum.x)*std::abs(rightX) +
            (bounds.maximum.z-bounds.minimum.z)*std::abs(rightZ);
        const float offset = (std::min)(m_cornerOffset,width);
        for (float side : {preferred,-preferred}) {
            if (std::abs(m_horizontalInput) > .1f && side != preferred) continue;
            const float angle = std::atan2(offset,speed*horizon) * side;
            const float vx = v.x*std::cos(angle)+rightX*speed*std::sin(angle);
            const float vz = v.z*std::cos(angle)+rightZ*speed*std::sin(angle);
            const DirectX::XMFLOAT3 candidate{vx*horizon,travel.y,vz*horizon};
            if (!clear(candidate)) continue;
            const float turn = (std::min)(std::abs(angle),
                DirectX::XMConvertToRadians(m_cornerTurnRate)*dt) * side;
            body.SetVelocity(v.x*std::cos(turn)+rightX*speed*std::sin(turn),v.y,
                v.z*std::cos(turn)+rightZ*speed*std::sin(turn));
            // Share the clear heading with the next steering step, otherwise
            // camera steering immediately undoes this turn before the corner.
            const float offsetYaw = std::atan2(vx,vz) -
                (std::atan2(m_cameraDirection.x,m_cameraDirection.z)+m_yawOffset);
            m_cornerYawOffset = std::atan2(std::sin(offsetYaw),std::cos(offsetYaw));
            m_cornerHoldRemaining = horizon;
            m_clearanceGoal = {m_clearanceStart.x+candidate.x,m_clearanceStart.y+candidate.y,m_clearanceStart.z+candidate.z};
            return;
        }
    }
    if (!m_roofAssistEnabled || !allowRoof || m_verticalIntent < 0.f || v.y < -3.f) return;
    AxisAlignedBoundingBox roof{};
    if (!world.GetAxisAlignedBox(hit.colliderId,roof)) return;
    const float rise = roof.maximum.y + .15f - bounds.minimum.y;
    if (rise <= 0.f || rise > m_roofRiseLimit) return;
    if (m_assistedRoof == hit.colliderId && m_roofAssistRemaining <= 0.f) return;
    const float contactTime = (std::max)(dt, horizon * hit.collision.distance / distance);
    const float acceleration = 2.f*(rise+.1f-v.y*contactTime)/(contactTime*contactTime)-gravity;
    // The configured lift budget also cancels the descent assistance used
    // in the prediction, so those two controllers cannot fight each other.
    if (acceleration <= 0.f || acceleration-descent > m_roofAcceleration) return;
    const float up = v.y+acceleration*dt;
    if (up > 8.f) return;
    AxisAlignedBoundingBox probe = bounds;
    DirectX::XMFLOAT3 previous{};
    DirectX::XMFLOAT3 candidate{};
    for (int segment=1; segment<=6; ++segment) {
        const float time = horizon*segment/6.f;
        candidate = {v.x*time,v.y*time+.5f*(gravity+acceleration)*time*time,v.z*time};
        const DirectX::XMFLOAT3 step{candidate.x-previous.x,candidate.y-previous.y,candidate.z-previous.z};
        PhysicsSweepHit obstacle{};
        if (world.SweepAabb(probe,step,obstacle,ignored,ToCollisionMask(CollisionLayer::World))) return;
        probe.minimum = {bounds.minimum.x+candidate.x,bounds.minimum.y+candidate.y,bounds.minimum.z+candidate.z};
        probe.maximum = {bounds.maximum.x+candidate.x,bounds.maximum.y+candidate.y,bounds.maximum.z+candidate.z};
        previous = candidate;
    }
    if (m_assistedRoof != hit.colliderId) {
        m_assistedRoof = hit.colliderId;
        m_roofAssistRemaining = .4f;
        m_roofRearmDistance = speed*horizon+3.f;
    }
    body.SetVelocity(v.x,up,v.z);
    m_clearanceGoal = {m_clearanceStart.x+candidate.x,m_clearanceStart.y+candidate.y,m_clearanceStart.z+candidate.z};
}

namespace
{
    constexpr float ReleaseGrace = .10f;
    constexpr float ReleaseWindow = ReleaseGrace + .5f;
    constexpr float NaturalReleaseRise = 8.f; // metres above the release point
    float Blend(float current, float target, float seconds, float dt)
    {
        // 指定時間で差の約95%を解消する。
        return current + (target - current) * (1.0f - std::exp(-3.0f * dt / (std::max)(seconds, 0.001f)));
    }
    float AngleDifference(float target, float current)
    {
        return std::atan2(std::sin(target - current), std::cos(target - current));
    }
    DirectX::XMVECTOR Direction(float yaw, float pitch)
    {
        return DirectX::XMVectorSet(std::sin(yaw) * std::cos(pitch), std::sin(pitch),
            std::cos(yaw) * std::cos(pitch), 0.0f);
    }
}

void WireAirControlController::UpdateState(bool grounded, bool attached, bool blocked)
{
    if (grounded || attached || blocked) m_releaseTimeRemaining = 0.f;
    if (grounded || attached || blocked) m_bridgeReleaseAge=-1.f;
    if (attached || blocked) CancelHighDive();
    if (grounded) Reset();
    else if (attached)
    {
        if (!m_isTraversalActive) m_launchSteeringRemaining = m_launchSteeringDuration;
        m_isTraversalActive = true;
    }
    if (!attached || blocked) m_launchSteeringRemaining = 0.0f;
    m_wireAttached = attached;
    m_controlBlocked = blocked;
    if (blocked)
    {
        m_cornerYawOffset = m_cornerHoldRemaining = 0.f;
        m_yawOffset = m_verticalControlInput = 0.0f;
    }
}

void WireAirControlController::RebaseSteering(float yawDelta)
{
    // A change of reference frame must not rotate existing momentum. A/D still
    // converges to its requested angle relative to the new control heading.
    m_neutralYawOffset=std::remainder(m_neutralYawOffset-yawDelta,DirectX::XM_2PI);
    m_yawOffset=std::remainder(m_yawOffset-yawDelta,DirectX::XM_2PI);
}

bool WireAirControlController::CaptureReleasedHeading(const Input& input,
    const DirectX::XMFLOAT3& forward, const DirectX::XMFLOAT3& velocity)
{
    if (!CanControl() || input.GetMoveX()!=0.f) {
        ClearNeutralHeading();
        return false;
    }
    if (m_horizontalInput==0.f || std::hypot(velocity.x,velocity.z)<m_minimumControlSpeed)
        return false;
    m_neutralYawOffset = AngleDifference(std::atan2(velocity.x,velocity.z),std::atan2(forward.x,forward.z));
    m_yawOffset = m_neutralYawOffset;
    return true;
}

void WireAirControlController::CaptureSwingExitHeading(const Input& input,
    const DirectX::XMFLOAT3& forward, const DirectX::XMFLOAT3& velocity)
{
    if (!CanControl() || input.GetMoveX()!=0.f || std::hypot(velocity.x,velocity.z)<.001f)
        return;
    // The arc bypasses FixedUpdate: replace any pre-swing steering offset immediately.
    // Use the control camera, so visual swing/wall corrections cannot steer the exit.
    m_neutralYawOffset = AngleDifference(std::atan2(velocity.x,velocity.z),std::atan2(forward.x,forward.z));
    m_yawOffset = m_neutralYawOffset;
    m_cornerYawOffset = m_cornerHoldRemaining = 0.f;
}

void WireAirControlController::UpdateInput(const Input& input, const DirectX::XMFLOAT3& steeringDirection, bool stickTurnsHeading)
{
    const float cameraTurn = AngleDifference(std::atan2(steeringDirection.x,steeringDirection.z),
        std::atan2(m_cameraDirection.x,m_cameraDirection.z));
    if (std::abs(input.GetMoveX()-m_horizontalInput) > .05f ||
        std::abs(cameraTurn) > DirectX::XMConvertToRadians(5.f))
        m_cornerYawOffset = m_cornerHoldRemaining = 0.f;
    m_cameraDirection = steeringDirection;
    m_stickTurnsHeading=stickTurnsHeading;
    m_horizontalInput = input.GetMoveX();
    m_verticalInput = input.GetMoveY();
    m_verticalIntent = input.GetFlightVerticalIntent();
}

void WireAirControlController::ApplyLaunch(Rigidbody& rigidbody, const DirectX::XMFLOAT3& direction, float forwardFloor, float upwardFloor)
{
    auto velocity = rigidbody.GetVelocity();
    const float horizontalDirection = std::hypot(direction.x, direction.z);
    if (horizontalDirection > 0.001f)
    {
        const float x = direction.x / horizontalDirection;
        const float z = direction.z / horizontalDirection;
        const float forwardSpeed = velocity.x * x + velocity.z * z;
        // Give standing starts forward travel immediately. Preserve fast and
        // lateral momentum; the floor is not a cap on the existing velocity.
        const float impulse = std::clamp(m_launchForwardSpeed - forwardSpeed, 6.0f, m_launchForwardSpeed);
        velocity.x += x * impulse;
        velocity.z += z * impulse;
    }

    // A fixed vertical floor looks increasingly horizontal as forward speed grows.
    // Guarantee a modest upward launch angle, then let gravity form the arc.
    constexpr float minimumLaunchPitch = DirectX::XMConvertToRadians(25.0f);
    constexpr float maximumLaunchPitch = DirectX::XMConvertToRadians(35.0f);
    constexpr float minimumUpwardSpeed = 16.0f;
    constexpr float maximumUpwardSpeed = 18.0f;
    const float horizontalSpeed = std::sqrt(velocity.x * velocity.x + velocity.z * velocity.z);
    const float aimedPitch = std::asin(std::clamp(direction.y, 0.0f, 1.0f));
    const float launchPitch = std::clamp(aimedPitch, minimumLaunchPitch, maximumLaunchPitch);
    const float targetUpwardSpeed = std::clamp(
        horizontalSpeed * std::tan(launchPitch), minimumUpwardSpeed, maximumUpwardSpeed) * m_launchStrength;
    velocity.y = (std::max)(velocity.y, (std::max)(targetUpwardSpeed, upwardFloor));
    // Prototype takeoff adds forward travel without increasing the vertical launch.
    if (forwardFloor > 0.f && horizontalDirection > .001f) {
        const float x=direction.x/horizontalDirection, z=direction.z/horizontalDirection;
        const float extra=(std::max)(0.f,forwardFloor-(velocity.x*x+velocity.z*z));
        velocity.x+=x*extra;velocity.z+=z*extra;
    }
    rigidbody.SetVelocity(velocity);
}

void WireAirControlController::FixedUpdate(Rigidbody& rigidbody, float dt, float upwardPullAcceleration,
    const WireTurnClearance* clearance, float stickYawRate)
{
    m_turnClearanceActive = false;
    if (rigidbody.IsGrounded()) { Reset(); return; }
    if (dt <= 0.0f || !m_isTraversalActive) return;
    // This window expires in real simulation time, not only while W is held.
    // Releasing/repressing W or looking upward cannot renew it.
    float bridgeWScale=1.f;
    if(m_bridgeReleaseAge>=0.f) {
        const float age=m_bridgeReleaseAge+dt*.5f;
        m_bridgeReleaseAge+=dt;
        if(m_bridgeWAssistFade) {
            float fade=std::clamp((age-m_bridgeWHold)/(std::max)(.01f,m_bridgeWFade),0.f,1.f);
            fade=fade*fade*(3.f-2.f*fade);
            bridgeWScale=1.f-(1.f-m_bridgeWFinal)*fade;
        }
    }
    const float launchFraction = (std::min)(dt, m_launchSteeringRemaining) / dt;
    m_launchSteeringRemaining = (std::max)(0.0f, m_launchSteeringRemaining - dt);
    m_connectionBlend = Blend(m_connectionBlend, m_wireAttached ? 1.0f : 0.0f, m_connectionBlendTime, dt);
    m_connectionMultiplier = m_freeFlightSteeringMultiplier +
        (1.0f - m_freeFlightSteeringMultiplier) * m_connectionBlend;
    const auto velocity = rigidbody.GetVelocity();
    const auto vector = DirectX::XMLoadFloat3(&velocity);
    const float speed = DirectX::XMVectorGetX(DirectX::XMVector3Length(vector));
    m_currentSpeed = speed;
    if (speed > 0.000001f)
        DirectX::XMStoreFloat3(&m_velocityDirection, DirectX::XMVectorScale(vector, 1.0f / speed));
    else m_velocityDirection = {};
    if (m_controlBlocked) { m_currentSteeringMultiplier = 0.0f; return; }

    const float speedT = std::clamp((speed - m_lowSpeedReference) /
        (std::max)(m_highSpeedReference - m_lowSpeedReference, 0.001f), 0.0f, 1.0f);
    m_currentSteeringMultiplier = (1.0f + (m_highSpeedSteeringMultiplier - 1.0f) * speedT) * m_connectionMultiplier;
    m_yawOffset = Blend(m_yawOffset, (m_horizontalInput==0.f ? m_neutralYawOffset : (m_stickTurnsHeading ? 0.f : DirectX::XMConvertToRadians(m_horizontalCorrectionDegrees)*m_horizontalInput)), m_inputBlendTime, dt);
    // Releasing W/S stops vertical assistance immediately. Camera pitch never
    // redirects the gravity velocity, including during disconnected flight.
    m_verticalControlInput = m_verticalInput == 0.0f ? 0.0f :
        Blend(m_verticalControlInput, m_verticalInput, m_inputBlendTime, dt);

    const float cameraYaw = std::atan2(m_cameraDirection.x, m_cameraDirection.z);
    if (!m_cornerAssistEnabled) m_cornerYawOffset = m_cornerHoldRemaining = 0.f;
    const float holdStep = (std::min)(dt,m_cornerHoldRemaining);
    m_cornerHoldRemaining -= holdStep;
    const float fadeTime = dt - holdStep;
    float unwind = m_cornerYawOffset * -std::expm1(-fadeTime / .15f);
    if (m_stickTurnsHeading && stickYawRate > 0.f && m_horizontalInput * m_cornerYawOffset > 0.f)
    {
        // Give the steering heading time to catch up after clearing the corner.
        // Unwinding faster than the held stick turns would briefly steer backwards.
        const float limit = .75f * std::abs(DirectX::XMConvertToRadians(stickYawRate) * m_horizontalInput) * fadeTime;
        unwind = std::clamp(unwind, -limit, limit);
    }
    m_cornerYawOffset -= unwind;
    const float targetYaw = cameraYaw + m_yawOffset + m_cornerYawOffset;
    const float horizontalSpeed = std::hypot(velocity.x, velocity.z);
    const float pitch = std::atan2(velocity.y, horizontalSpeed);
    DirectX::XMStoreFloat3(&m_desiredDirection, Direction(targetYaw, pitch));

    auto result = vector;
    if (speed >= m_minimumControlSpeed && speed > 0.000001f)
    {
        const float yaw = horizontalSpeed > 0.000001f ? std::atan2(velocity.x, velocity.z) : cameraYaw;
        const float maximumAngle = DirectX::XMConvertToRadians(m_lowSpeedTurnRate) *
            m_cameraSteeringStrength * m_currentSteeringMultiplier * dt;
        // 接続倍率と同じ時間で、慣性飛行の上下操舵も滑らかに切り替える。
        const float connectionT = 1.0f - m_connectionBlend;
        const float verticalMultiplier = m_verticalTurnMultiplier *
            (1.0f + (m_freeFlightVerticalMultiplier - 1.0f) * connectionT);
        float yawChange = std::clamp(AngleDifference(targetYaw, yaw), -maximumAngle, maximumAngle);
        if (clearance && m_cornerAssistEnabled && horizontalSpeed >= 8.f &&
            std::abs(m_horizontalInput) > .1f && m_clearanceLookAhead > 0.f)
        {
            const float horizon = (std::min)({1.7f * m_clearanceLookAhead, .8f, 22.f / horizontalSpeed});
            const float remaining = AngleDifference(targetYaw, yaw);
            const float rate = m_stickTurnsHeading ? std::clamp(DirectX::XMConvertToRadians(stickYawRate) * m_horizontalInput,
                -maximumAngle / dt, maximumAngle / dt) : yawChange / dt;
            const float gravity = rigidbody.IsUsingGravity() ? rigidbody.GetGravity().y : 0.f;
            const float extraRate = DirectX::XMConvertToRadians(m_cornerTurnRate);
            const float scale = clearance->SelectScale([&](float factor) {
                WireTurnClearance::Path path{};
                const float step = horizon / path.size();
                DirectX::XMFLOAT3 offset{};
                for (size_t i = 0; i < path.size(); ++i)
                {
                    const float t = step * (i + .5f);
                    float turn = rate * t;
                    if (!m_stickTurnsHeading) turn = std::copysign((std::min)(std::abs(turn), std::abs(remaining)),turn);
                    const float extra = std::clamp((factor-1.f)*turn, -extraRate*t, extraRate*t);
                    offset.x += std::sin(yaw + turn + extra) * horizontalSpeed * step;
                    offset.z += std::cos(yaw + turn + extra) * horizontalSpeed * step;
                    const float end = t + .5f * step;
                    offset.y = velocity.y * end + .5f * gravity * end * end;
                    path[i] = offset;
                }
                return path;
            });
            if (scale != 1.f && rate * m_horizontalInput > 0.f)
            {
                const float limit = extraRate * dt;
                const float correction = std::clamp((scale - 1.f) * rate * dt, -limit, limit);
                // The next ordinary steering step must start from this heading too.
                yawChange += correction;
                m_cornerYawOffset += correction;
                m_cornerHoldRemaining = horizon * .5f;
                m_turnClearanceActive = true;
            }
        }
        float verticalSpeed = velocity.y;
        float steeredHorizontalSpeed = horizontalSpeed;
        const float input = m_verticalControlInput * m_verticalInput > 0.0f ? m_verticalControlInput : 0.0f;
        if (input != 0.0f && horizontalSpeed > 0.000001f)
        {
            const float pitchLimit = DirectX::XMConvertToRadians(m_maximumFlightPitchDegrees);
            const float requestedPitch = std::clamp(pitch + maximumAngle * verticalMultiplier * input,
                -pitchLimit, pitchLimit);
            // Limits restrict assistance, never snap an existing steep trajectory.
            const float requestedChange = speed * std::sin(requestedPitch) - velocity.y;
            float acceleration = (std::max)(0.0f, m_verticalAssistAcceleration);
            if (input > 0.0f && rigidbody.IsUsingGravity())
            {
                const float gravity = (std::max)(0.0f, -rigidbody.GetGravity().y);
                acceleration = (std::min)(acceleration,
                    gravity * std::clamp(m_upwardGravityFraction, 0.0f, 0.9f));
            }
            if (input > 0.0f && m_wireAttached)
                acceleration += ((std::max)(acceleration, m_launchSteeringAcceleration) - acceleration) * launchFraction;
            // Traction and W share the upward assistance budget. The short
            // launch window remains responsive without stacking both forces.
            if (input > 0.0f)
                acceleration = (std::max)(0.0f, acceleration - (std::max)(0.0f, upwardPullAcceleration));
            const float maximumChange = acceleration * std::abs(input) * m_connectionMultiplier * dt *
                (input>0.f ? bridgeWScale : 1.f);
            const float change = input > 0.0f ? std::clamp(requestedChange, 0.0f, maximumChange) :
                std::clamp(requestedChange, -maximumChange, 0.0f);
            verticalSpeed += change;
            // Redirect momentum without adding energy. Strong launch steering
            // expires; sustained upward assistance remains weaker than gravity.
            steeredHorizontalSpeed = std::sqrt((std::max)(0.0f, speed * speed - verticalSpeed * verticalSpeed));
        }
        result = DirectX::XMVectorSet(std::sin(yaw + yawChange) * steeredHorizontalSpeed,
            verticalSpeed, std::cos(yaw + yawChange) * steeredHorizontalSpeed, 0.0f);
    }

    // 比較用の既存失速補助。初期OFF、慣性飛行や壁ペナルティには適用しない。
    if (m_enableMinimumHorizontalSpeedAssist && m_wireAttached)
    {
        const auto horizontal = DirectX::XMVectorSetY(result, 0.0f);
        const float horizontalSpeed = DirectX::XMVectorGetX(DirectX::XMVector3Length(horizontal));
        if (horizontalSpeed > 0.000001f && horizontalSpeed < m_minimumAssistedSpeed)
        {
            const float assistedSpeed = (std::min)(m_minimumAssistedSpeed, horizontalSpeed + m_speedAssistAcceleration * dt);
            result = DirectX::XMVectorSetY(DirectX::XMVectorScale(horizontal, assistedSpeed / horizontalSpeed), DirectX::XMVectorGetY(result));
        }
    }
    DirectX::XMFLOAT3 corrected{};
    DirectX::XMStoreFloat3(&corrected, result);
    rigidbody.SetVelocity(corrected);
}

float WireAirControlController::DescentAcceleration(const Rigidbody& rigidbody, float verticalSpeed,
    float upwardPullAcceleration, float roofWeight) const
{
    if (!m_isTraversalActive || m_controlBlocked ||
        rigidbody.IsGrounded() || !rigidbody.IsUsingGravity()) return 0.f;
    const float gravity = (std::max)(0.0f, -rigidbody.GetGravity().y);
    if (gravity <= 0.001f) return 0.f;
    // Smoothly leave the apex instead of hitting an altitude ceiling. Active
    // climbing traction retains authority; ordinary gravity still runs once.
    const float t = std::clamp((8.0f - verticalSpeed) / 12.0f, 0.0f, 1.0f);
    const float climbRelease = 1.0f - std::clamp(upwardPullAcceleration / gravity, 0.0f, 1.0f);
    const float apexWeight = 0.8f * t * t * (3.0f - 2.0f * t) * climbRelease;
    const bool climbing = m_verticalIntent > 0.f || m_cameraDirection.y > std::sin(DirectX::XMConvertToRadians(15.0f));
    const float altitudeWeight = climbing ? 0.0f : 0.35f * std::clamp(roofWeight, 0.0f, 1.0f);
    // Share one gravity budget rather than stacking two independent penalties.
    return gravity * (std::max)(apexWeight, altitudeWeight);
}

void WireAirControlController::ApplyDescentGravity(
    Rigidbody& rigidbody, float dt, float upwardPullAcceleration, float roofWeight)
{
    if (dt <= 0.f) return;
    auto velocity = rigidbody.GetVelocity();
    velocity.y -= DescentAcceleration(rigidbody,velocity.y,upwardPullAcceleration,roofWeight) * dt;
    rigidbody.SetVelocity(velocity);
}

void WireAirControlController::BeginWireRelease(const Rigidbody& body, const WireRelease& release)
{
    // 高所からの振り上がりとジャンプで同じ勢いを二重に評価しない。
    const float diveRise = std::clamp(release.highDiveCredit, 0.f, 1.f) * m_highDiveReleaseExtraHeight;
    m_releaseRiseBudget = NaturalReleaseRise + (std::max)(diveRise, release.jumpExtraRise);
    m_bridgeReleaseAge=release.arc == WireRelease::Arc::Bridge && !body.IsGrounded() && body.IsUsingGravity() ? 0.f : -1.f;
    CancelHighDive();
    m_releaseTimeRemaining = 0.f;
    const float gravity = -body.GetGravity().y;
    const float upward = release.velocity.y;
    if (body.IsGrounded() || !body.IsUsingGravity() || gravity <= .001f ||
        upward <= std::sqrt(2.f * gravity * m_releaseRiseBudget)) return;
    m_releaseHeight = release.height;
    m_releaseTimeRemaining = ReleaseWindow;
}

void WireAirControlController::UpdateHighDive(Rigidbody& body, const DirectX::XMFLOAT3& feet,
    const PhysicsWorld& world, ColliderId ignored, float dt)
{
    if (dt <= 0.f) return;
    // Falling from a roof does not require prior wire traversal or air steering.
    if (m_controlBlocked || m_wireAttached || body.IsGrounded() || !body.IsUsingGravity()) {
        CancelHighDive();
        return;
    }
    const auto velocity = body.GetVelocity();
    if (velocity.y >= 0.f) {
        CancelHighDive();
        return;
    }
    m_diveDescentAge = (std::max)(0.f, m_diveDescentAge) + dt;
    if (m_diveDescentAge < m_diveDelay) {
        m_diveRamp = 0.f;
        return;
    }
    // Probe below the feet and along the projected path. Reserve more room
    // at higher fall speeds so the extra acceleration eases off before a roof.
    const float fadeDistance = (std::max)(4.f, -velocity.y * .3f);
    const float reach = m_diveClearance + fadeDistance;
    float clearance = reach;
    for (float ahead : {0.f, .15f, .3f}) {
        const DirectX::XMFLOAT3 probe{feet.x + velocity.x * ahead, feet.y, feet.z + velocity.z * ahead};
        PhysicsRaycastHit hit{};
        if (world.Raycast({probe,{0,-1,0}},reach,hit,ignored,ToCollisionMask(CollisionLayer::World)))
            clearance = (std::min)(clearance, hit.collision.distance);
    }
    const float room = std::clamp((clearance - m_diveClearance) / fadeDistance, 0.f, 1.f);
    m_diveRamp = room > 0.f ? (std::min)(1.f, m_diveRamp + dt / .5f) : 0.f;
    const float margin = (std::max)(0.f, m_diveSpeedLimit + velocity.y);
    // Ease only the extra acceleration over the final 25% of its speed range.
    // Ordinary gravity continues beyond this threshold; never clamp velocity.
    const float taper = std::clamp(margin / (std::max)(1.f, m_diveSpeedLimit * .25f), 0.f, 1.f);
    const float speedWeight = taper * taper * (3.f - 2.f * taper);
    const float acceleration = m_diveAcceleration * room * m_diveRamp * speedWeight;
    body.SetVelocity(velocity.x, velocity.y - (std::min)(margin, acceleration * dt), velocity.z);
}

void WireAirControlController::ShapeReleaseAscent(Rigidbody& body, float height, float dt)
{
    if (m_releaseTimeRemaining <= 0.f || dt <= 0.f) return;
    const float gravity = -body.GetGravity().y;
    auto v = body.GetVelocity();
    if (m_wireAttached || m_controlBlocked || body.IsGrounded() || !body.IsUsingGravity() ||
        gravity <= .001f || v.y <= 0.f) {
        m_releaseTimeRemaining = 0.f;
        return;
    }
    const float elapsed = ReleaseWindow-m_releaseTimeRemaining;
    const float tick = (std::min)(dt,m_releaseTimeRemaining);
    m_releaseTimeRemaining -= tick;
    const float activeStart = (std::max)(elapsed,ReleaseGrace);
    const float step = elapsed+tick-activeStart;
    if (step <= 0.f) return;
    const float age = activeStart-ReleaseGrace+step*.5f;
    const float remainingRise = (std::max)(0.f,m_releaseRiseBudget-(height-m_releaseHeight));
    const float naturalUp = std::sqrt(2.f*gravity*remainingRise);
    if (v.y <= naturalUp) return;
    const bool climbing = m_verticalIntent > 0.f ||
        m_cameraDirection.y > std::sin(DirectX::XMConvertToRadians(15.f));
    const float ramp = std::clamp(age/.14f,0.f,1.f);
    const float weight = 1.f-std::exp(-8.f*ramp*ramp*(climbing?.25f:1.f)*step);
    const float up = v.y + (naturalUp-v.y)*weight;
    float dx=v.x, dz=v.z;
    const float horizontal = std::hypot(dx,dz);
    if (horizontal < .01f) { dx=m_cameraDirection.x; dz=m_cameraDirection.z; }
    const float length = std::hypot(dx,dz);
    if (length < .001f) return;
    const float transfer=m_bridgeReleaseAge>=0.f ? std::clamp(m_bridgeForwardTransfer,0.f,1.f) : 1.f;
    const float forward = std::sqrt(horizontal*horizontal + transfer*(v.y-up)*(v.y+up));
    body.SetVelocity(dx/length*forward,up,dz/length*forward);
}

void WireAirControlController::Reset()
{
    m_turnClearanceActive = false;
    m_releaseRiseBudget=NaturalReleaseRise;
    m_bridgeReleaseAge=-1.f;
    m_cornerYawOffset = m_cornerHoldRemaining = 0.f;
    m_assistedRoof = InvalidColliderId;
    m_roofAssistRemaining = 0.f;
    m_hasClearanceHit = false;
    CancelHighDive();
    m_releaseTimeRemaining = 0.f;
    ClearNeutralHeading();
    m_isTraversalActive = m_wireAttached = m_controlBlocked = false;
    m_horizontalInput = m_verticalInput = m_verticalIntent = m_yawOffset = m_verticalControlInput = 0.0f;
    m_launchSteeringRemaining = 0.0f;
    m_currentSpeed = 0.0f;
    m_currentSteeringMultiplier = m_connectionMultiplier = m_connectionBlend = 1.0f;
    m_velocityDirection = {};
    m_desiredDirection = {0, 0, 1};
}
void WireAirControlController::SetMinimumControlSpeed(float speed)
{
    if (speed >= 0.0f) m_minimumControlSpeed = speed;
}
void WireAirControlController::SetMinimumAssistedSpeed(float speed)
{
    if (speed >= 0.0f) m_minimumAssistedSpeed = speed;
}
void WireAirControlController::SetSpeedAssistAcceleration(float acceleration)
{
    if (acceleration >= 0.0f) m_speedAssistAcceleration = acceleration;
}
