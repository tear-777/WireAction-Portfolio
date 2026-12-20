#pragma once

#include <DirectXMath.h>
#include <algorithm>

#include "WireActionController.h"
#include "WireLoadFrame.h"
#include "WireSwingJump.h"
#include "NormalWireTargets.h"

class Camera;
class Input;
class Rigidbody;
class Transform;
struct WireTurnClearance;

/**
 * @brief 左右2本のワイヤーをまとめて管理
 *
 * ワイヤーの表示と接続情報は左右別々に保持しプレイヤーの移動計算には仮想アンカーを使用
 */
class DualWireActionController
{
public:
    WireLoadFrame SampleLoadFrame();
    std::optional<WireRelease> TrySwingJump(const Input& input, const Rigidbody& body,
        const DirectX::XMFLOAT3& position);
    bool HasBufferedBridgeJump() const { return m_bridgePass.jumpRemaining > 0.f; }
    void CancelBridgeJump() { m_bridgePass.jumpRemaining = 0.f; }
    bool HasNormalTraversalArc() const {
        return m_normalArcAge>=0.f && IsAnyAttached() && !UsesSwingArc() && !m_combatVisualMode;
    }
    float HighDiveReleaseCredit() const { return m_highDiveEnabled ? m_highDiveCredit : 0.f; }
    bool InputOrbitEnabled() const { return m_inputOrbitEnabled; }
    bool IsInputOrbitActive() const { return IsSwingPrototype() && IsAnyAttached() && m_turnActive; }
    std::optional<float> AttachedTurnHeadingLimit(const DirectX::XMFLOAT3& position, float stickX) const;
    bool IsPillarOrbit() const { return IsInputOrbitActive() || (UsesSwingArc() && m_pillarShot); }
    bool TryGetInputOrbitSupport(DirectX::XMFLOAT3& anchor) const {
        const auto& wire=m_swingSide==2?m_rightWire:m_leftWire;
        if(!IsInputOrbitActive() || !wire.IsAttached()) return false;
        anchor=wire.GetAnchorPoint();return true;
    }
    bool SetInputOrbitEnabled(bool enabled) {
        if (IsAnyAttached()) return false;
        m_inputOrbitEnabled = enabled;
        m_turnActive = false; m_turnHold = m_turnWeight = 0.f;
        m_turnPreview = false; m_previewSupport = InvalidColliderId;
        return true;
    }
    const WireActionController& OrbitPreviewWire() const { return m_turnInput>0 ? m_rightWire : m_leftWire; }
    DirectX::XMFLOAT3 OrbitPreviewPoint() const {
        const auto& wire = OrbitPreviewWire();
        if (wire.IsAttached() && wire.GetAnchorColliderId() == m_previewSupport)
            return wire.GetAnchorPoint();
        return wire.GetTargetCandidatePoint();
    }
    bool HasInputOrbitPreview() const { return m_turnPreview; }
    bool ContinuousTraversalEnabled() const { return m_continuousTraversal; }
    void SetContinuousTraversal(bool enabled) {
        if(enabled==m_continuousTraversal)return;
        Detach();m_continuousTraversal=enabled;m_continuousShot=false;
        m_normalArcAge=m_normalArcPending=-1.f;m_normalArcAttached=false;
    }
    float GetSwingLaunchUpwardSpeed() const { return m_swingLaunchUpwardSpeed; }
    float GetSwingLaunchForwardSpeed() const { return m_swingLaunchForwardSpeed; }
    void SetSwingSlackTakeup(float speed) { m_swingSlackTakeup = speed > 0.f ? speed : 0.f; }
    void SetBridgeCourseActive(bool active) { m_bridgeCourseActive = active; }
    float GetSwingSlackTakeup() const { return m_bridgeCourseActive ? 0.f : m_swingSlackTakeup; }
    int GetSwingSide() const { return IsSwingPrototype() && IsAnyAttached() ? m_swingSide : 0; }
    bool UsesSwingArc() const { return IsSwingPrototype() && IsAnyAttached() && (m_sharedShot || m_turnActive); }
    bool IsNormalAirShot() const {
        return IsAnyAttached() && !m_swingGroundLaunch && !UsesSwingArc() && !m_combatVisualMode;
    }
    bool IsBridgeSwing() const { return UsesSwingArc() && !m_pillarShot && m_bridgePass.exit>0.f; }
    float PillarTurnRate() const { return UsesSwingArc() && m_pillarShot ? m_pillarTurnRate : 0.f; }
    float OrbitPoseDirection() const {
        if (IsInputOrbitActive()) return m_turnSide;
        return std::clamp(PillarTurnRate() / .6f, -1.f, 1.f);
    }
    bool IsPullingPlayer() const {
        if (!IsAnyAttached() || m_combatVisualMode || IsSwingLaunchWaiting()) return false;
        return UsesSwingArc() ? HasLoadedSwing() : m_pullElapsedTime > 0.f;
    }
    bool HasLoadedSwing() const { return UsesSwingArc() && m_swingSide != 0 && m_swingLoaded; }
    DirectX::XMFLOAT3 SwingEntryHeading() const { return m_swingEntryHeading; }
    bool CanFrameSwingAscent() const {
        return IsSwingPrototype() && IsAnyAttached() &&
            ((HasLoadedSwing() && m_swingDescended) || (m_diveShot && m_diveCaught));
    }
    void SetNeutralFlightHeading(float offset, bool released, const DirectX::XMFLOAT3& position,
        const DirectX::XMFLOAT3& forward);
    void SetStickTurnsHeading(bool enabled) { m_stickTurnsHeading=enabled; }
    void SetNextShotYawOffset(float radians) { m_nextShotYawOffset = radians; }
    bool HasPillarPreview() const { return m_sharedPreview && m_pillarPreview; }
    void SetBridgeBodyBounds(const AxisAlignedBoundingBox& bounds,const DirectX::XMFLOAT3& position) {
        m_bridgeBodyLow={bounds.minimum.x-position.x,bounds.minimum.y-position.y,bounds.minimum.z-position.z};
        m_bridgeBodyHigh={bounds.maximum.x-position.x,bounds.maximum.y-position.y,bounds.maximum.z-position.z};
    }
    bool HasSharedPreview() const { return m_sharedPreview; }
    bool IsSwingLaunchWaiting() const { return IsSwingPrototype() && m_swingGroundLaunch && (m_launchPending || m_launchReady); }
    GroundLaunchPreparation GetGroundLaunchPreparation() const;
    bool IsSwingPrototype() const { return m_swingEnabled && !m_combatVisualMode; }
    void SetSwingPrototype(bool enabled) {
        if (!enabled) SetBridgeCourseActive(false);
        if (m_swingEnabled != enabled) {
            Detach();
            m_swingEnabled = enabled;
            m_swingSide = 0;
        }
    }
    void SetCombatVisualMode(bool enabled);
    void UpdateCombatVisuals(const PhysicsWorld& world, const DirectX::XMFLOAT3& player,
        const DirectX::XMFLOAT3& heading, bool held, float dt, ColliderId ignored);
    float GetUpwardPullAcceleration() const { return m_upwardPullAcceleration; }
    void SetEnemyTargetingEnabled(bool enabled)
    {
        m_leftWire.SetEnemyTargetingEnabled(enabled);
        m_rightWire.SetEnemyTargetingEnabled(enabled);
    }
    /**
     * 左右ワイヤーの入を更新
     */
    WireInputResult UpdateInput(
        const Input& input,
        const Camera& camera,
        const DirectX::XMFLOAT3& playerPosition,
        const PhysicsWorld& physicsWorld,
        ColliderId ignoredColliderId,
        bool launchAssistAllowed,
        bool wallLaunchAssistAllowed,
        const DirectX::XMFLOAT3& traversalVelocity = {}, bool grounded = false,
        float deltaSeconds = 1.f / 60.f);

    /**
     * @brief 接続待機と仮想ワイヤーの巻き取りを更新します。
     */
    void FixedUpdate(
        Rigidbody& rigidbody,
        Transform& transform,
        float fixedDeltaSeconds,
        bool preserveAttachment = false, bool applyMovement = true, const WireTurnClearance* clearance = nullptr);
    void ApplyLowSpeedAssist(Rigidbody& body, const DirectX::XMFLOAT3& position,
        const AxisAlignedBoundingBox& bounds, const PhysicsWorld& world,
        ColliderId ignored, float dt, bool blocked);

    /**
     * @brief 仮想アンカーを使ってプレイヤーを補正します。
     *
     * 左右それぞれの制約ではなく、
     * 1つにまとめたゲーム向けの制約を使用します。
     */
    void SolveVirtualConstraint(
        Rigidbody& rigidbody,
        Transform& transform,
        float fixedDeltaSeconds = 1.0f / 60.0f) const;

    void SetAutomaticAnchorSwitch(
        float switchDistance,
        float behindDotThreshold,
        float minimumSpeed);

    /**
     * @brief 左右両方のワイヤーを解除します。
     */
    void Detach();

    /**
     * @brief 片方以上のワイヤーが接続中か返します。
     */
    bool IsAnyAttached() const;

    /**
     * @brief 左右両方のワイヤーが接続中か返します。
     */
    bool IsBothAttached() const;

    /**
     * @brief 今回の更新で新しく接続されたか返します。
     *
     * 呼び出すと左右の接続通知を消費します。
     */
    bool ConsumeAttachmentStarted();

    /**
     * @brief この物理ステップで準備が完了した離陸の種類を一度だけ返します。
     */
    WireLaunchEvent ConsumeLaunchEvent(bool grounded);

    /**
     * @brief 着地したときに離陸アシストの使用状態を解除します。
     */
    void ResetLaunchAssist();

    /**
     * @brief 移動計算に使う仮想アンカーを取得します。
     *
     * @return 接続中のワイヤーがあればtrueを返します。
     */
    bool TryGetVirtualAnchor(DirectX::XMFLOAT3& virtualAnchor) const;
    void UpdateAltitudeSupport(const PhysicsWorld& world, const DirectX::XMFLOAT3& position, float dt);
    float GetRoofDescentWeight() const { return m_roofDescentWeight; }
    void UpdateGroundRelaunch(Rigidbody& body, const DirectX::XMFLOAT3& position, float dt, bool blocked,
        const PhysicsWorld* world = nullptr, float feetOffset = 0.0f, ColliderId ignoredCollider = InvalidColliderId);
    void ResetGroundRelaunch() { m_groundContactTime = m_relaunchClearTime = m_groundConnectionGap = m_lowRecoveryRemaining = 0; m_relaunchLatched = m_highAnchorPending = false; }
    bool HasGroundRelaunchProgress() const { return m_groundContactTime > 0 && m_groundConnectionGap <= .4f; }

    /**
     * @brief 仮想ワイヤーの長さを取得します。
     */
    float GetVirtualWireLength() const;
    bool TryGetDriveTarget(DirectX::XMFLOAT3& target) const
    {
        target = m_driveTarget;
        return m_hasDriveTarget && IsAnyAttached();
    }

    /**
     * @brief 左ワイヤーを取得します。
     *
     * デバッグ描画や個別状態の確認に使用します。
     */
    WireActionController&GetLeftWire();

    const WireActionController&GetLeftWire() const;

    /**
     * @brief 右ワイヤーを取得します。
     */
    WireActionController&GetRightWire();

    const WireActionController&GetRightWire() const;

    // -----------------------------------------
    // 入力設定
    // -----------------------------------------

    void SetLeftFireKey(
        int keyCode);

    void SetRightFireKey(
        int keyCode);

    /**
     * @brief 左右の自動照準の広がりを設定します。
     */
    void SetAutoAimSpread(
        float spread);

    /**
     * @brief 左右の自動照準を中央から離す量を設定します。
     */
    void SetAimSeparation(
        float separation);

    /** 同時接続する左右支点の最低距離を設定します。 */
    void SetMinimumPhysicalAnchorSeparation(float separation);

    // -----------------------------------------
    // ワイヤー共通設定
    // -----------------------------------------

    void SetMaximumDistance(
        float maximumDistance);

    void SetMinimumWireLength(
        float minimumWireLength);

    void SetReelSpeed(
        float reelSpeed);

    void SetExtendSpeed(
        float extendSpeed);

    void SetSpringStrength(
        float springStrength);

    void SetDamping(
        float damping);

    void SetAutomaticReelSpeed(
        float speed);

    void SetAutomaticReelDuration(
        float duration);

    void SetAutomaticReelDelay(
        float delay);

    void SetMinimumAttachmentDistance(
        float minimumDistance);

    void SetAutomaticReattachDelay(
        float delay);

    // -----------------------------------------
    // 仮想アンカーへの加速設定
    // -----------------------------------------

    /**
     * @brief アンカー接続から離陸するまでの時間を設定します。
     */
    void SetLaunchDelay(
        float delay);

    /**
     * @brief 仮想アンカー方向へ加速する強さを設定します。
     */
    void SetPullAcceleration(
        float acceleration);

    float GetCurrentPullMultiplier() const;
    float GetCurrentEffectivePullAcceleration() const;
    float GetWireConnectedTime() const { return m_wireConnectedTime; }
    float GetPullElapsedTime() const { return m_pullElapsedTime; }

    /**
     * @brief 接続後に加速を開始するまでの時間を設定します。
     */
    void SetPullDelay(
        float delay);

    /**
     * @brief 仮想アンカー方向の最大速度を設定します。
     *
     * 接線方向の速度は制限せず、
     * アンカーへ近づく方向だけを制限します。
     */
    void SetMaximumPullSpeed(
        float maximumSpeed);

    // -----------------------------------------
    // 仮想制約設定
    // -----------------------------------------

    /**
     * @brief 仮想ワイヤー制約の位置補正率を設定します。
     *
     * 0なら補正なし、1なら超過距離を完全に補正します。
     */
    void SetConstraintPositionCorrection(
        float correction);

    /**
     * @brief アンカーから離れる速度を残す割合を設定します。
     *
     * 0なら完全に削除、1ならすべて残します。
     */
    void SetOutwardVelocityRetention(
        float retention);

    void SetSameAnchorCooldown(
        float duration);

private:
    bool m_padOrbitControls=false, m_stickTurnsHeading=false;
    // A deep stick gesture can only claim the line already attached on that side.
    int m_previousDeepStickSide = 0;
    float m_attachedTurnStick = 0.f, m_attachedTurnElapsed = 0.f;
    float m_attachedTurnHoldSeconds = .5f;
    bool m_inputOrbitEnabled = false, m_turnPreview = false, m_turnActive = false;
    float m_turnInput = 0.f, m_turnHold = 0.f, m_turnWeight = 0.f;
    float m_turnSide = 0.f, m_turnRadius = 0.f, m_turnLength = 0.f;
    DirectX::XMFLOAT3 m_turnPivotStart{};
    bool FindInputOrbitTargets(const PhysicsWorld& world, ColliderId ignored,
        const DirectX::XMFLOAT3& position, const DirectX::XMFLOAT3& heading,
        const DirectX::XMFLOAT3& velocity, PhysicsRaycastHit (&hits)[2]);
    float m_padOrbitIntent = 1.f;
    bool UpdateInputOrbit(Rigidbody& body, const Transform& transform, float dt, const WireTurnClearance* clearance = nullptr);
    bool UsesContinuousTraversal() const { return m_continuousTraversal && m_continuousShot && !UsesSwingArc() && !m_combatVisualMode; }
    bool m_continuousTraversal=false, m_continuousShot=false;
    float m_flowDescent=0.f, m_flowDuration=.4f;
    float m_flowLevelPitch=12.f, m_flowRiseLimit=24.f;
    float m_flowClimbAssist = 1.f;
    float m_climbShot = 0.f;
    bool m_climbShotPending = false;
    float m_flowDiveGain=1.f; // Extra descent-to-rise conversion; zero restores previous tuning.
    float HighDiveWeight(float descent) const;
    bool m_highDiveEnabled=true;
    float m_highDiveStart=25.f,m_highDiveRange=35.f;
    float m_highDiveExtraRise=12.f,m_highDiveExtraPitch=12.f;
    float m_highDiveCredit=0.f,m_bridgeCatchDescent=0.f;
    void UpdateSkillTurn(Rigidbody&, const DirectX::XMFLOAT3&, float, bool);
    void BeginSkillTurn() {
        if(m_skillPending>0.f) {m_skillPending=0.f;m_skillRemaining=.5f;}
    }
    float m_skillPending=0.f;
    bool m_skillEnabled=true, m_ascentRequested=false, m_skillUsed=false, m_skillHasRisen=false;
    float m_skillLow=0.f;
    float m_skillStrength=.5f, m_skillWindow=.6f;
    float m_skillDescent=0.f, m_skillDrop=0.f, m_skillGrace=0.f;
    float m_skillRemaining=0.f, m_skillWeight=0.f, m_skillPeak=0.f, m_skillCooldown=0.f;
    // Normal traversal pulse: preserve speed and steering, shape pitch only.
    bool UpdateNormalArc(Rigidbody&, const DirectX::XMFLOAT3&, float,
        bool, const PhysicsWorld*, float, ColliderId);
    bool m_normalArcEnabled=true, m_normalArcUsed=false, m_normalArcAttached=false;
    float m_normalArcStrength=1.f, m_normalArcDuration=.45f, m_normalArcPitch=23.f;
    float m_normalArcLowHeight=4.f;
    std::optional<DirectX::XMFLOAT3> m_pendingSwingJump;
    WireSwingJump m_swingJump;
    float m_normalArcAge=-1.f, m_normalArcPending=-1.f, m_normalArcPeak=0.f;
    float m_normalArcCooldown=0.f;
    unsigned long long m_normalArcLeft=0, m_normalArcRight=0;
    bool m_swingEnabled = true;
    bool m_sharedShot=true;
    void UpdateBottomCarry(Rigidbody& body, float dt, bool eligible);
    bool m_carryDescending = false;
    float m_carryTime = 0.f;
    float m_previousPlanarSpeed = 0.f;
    bool m_diveShot=false;
    bool m_diveCaught=false;
    float m_diveTurnRemaining=0.f;
    bool UpdateDiveRecovery(Rigidbody& body, const DirectX::XMFLOAT3& position, float dt,
        const PhysicsWorld& world, float feetOffset, ColliderId ignored);
    float m_neutralFlightYaw=0.f;
    float m_nextShotYawOffset=0.f;
    struct BridgePass {
        DirectX::XMFLOAT3 start{}, heading{};
        float entry=0, exit=0, ceiling=0;
        bool active=false;
        bool catchFinished=false;
        AxisAlignedBoundingBox deck{};
        float jumpRemaining = 0.f;
        WireSwingJump::Boost jumpBoost{};
        float Travel(const DirectX::XMFLOAT3& p) const {
            return (p.x-start.x)*heading.x + (p.z-start.z)*heading.z;
        }
    };
    BridgePass m_bridgePreview{}, m_bridgePass{};
    DirectX::XMFLOAT3 m_bridgeBodyLow{-.5f,-1,-.5f},m_bridgeBodyHigh{.5f,1,.5f};
    bool PlanBridgePass(const PhysicsWorld&,ColliderId,const AxisAlignedBoundingBox&,
        const DirectX::XMFLOAT3&,const DirectX::XMFLOAT3&,BridgePass&) const;
    void GuideBridgeEntry(Rigidbody&,const DirectX::XMFLOAT3&,float dt);
    bool TryBridgeExit(const DirectX::XMFLOAT3& position, const DirectX::XMFLOAT3& velocity, bool pressed);
    bool CatchBridgeSwing(DirectX::XMFLOAT3& velocity, const DirectX::XMFLOAT3& position,
                          const DirectX::XMFLOAT3& anchor, float distance, float dt);
    bool m_sharedPreview=false;
    bool m_pillarPreview=false, m_pillarShot=false;
    DirectX::XMFLOAT3 m_pillarCenter{}, m_previewCenter{};
    float m_pillarClearance=0, m_previewClearance=0, m_pillarRadius=0;
    float m_pillarSide=1, m_pillarSpeed=0, m_orbitHeight=0, m_pillarTurnRate=0;
    float m_pillarRisePerTurn=8.f, m_pillarRiseMaxSpeed=3.f;
    float m_pillarVerticalInput=0.f;
    void UpdatePillarOrbit(Rigidbody& body, const Transform& transform, float dt, const WireTurnClearance* clearance);
    ColliderId m_previewSupport = InvalidColliderId;
    NormalWireTargets m_normalTargets;
    void FindTrialTargets(const PhysicsWorld& world, ColliderId ignored,
        const DirectX::XMFLOAT3& position, const DirectX::XMFLOAT3& forward, float viewPitch,
        float climb, PhysicsRaycastHit (&hits)[2]);
    float m_airShotBufferRemaining = 0.f;
    DirectX::XMFLOAT3 m_bufferedShotHeading{};
    int m_swingSide=0;
    std::uint64_t m_swingRevision=0;
    float m_swingDistance=0, m_swingTension=0;
    DirectX::XMFLOAT3 m_swingAnchor{};
    float m_swingLength=0, m_swingAge=0;
    float m_swingGravityScale=1.f, m_swingSteering=60.f, m_swingBlend=.25f;
    float m_swingAcceleration=0.f, m_swingAssistSpeed=24.f;
    float m_swingArcAcceleration=18.f, m_swingArcSpeed=42.f;
    float m_swingSteeringInput=0.f;
    bool m_swingAutoExit=false;
    float m_swingCatchRetention=.7f, m_swingLowestHeight=0.f;
    bool m_swingHasRisen=false;
    bool m_swingLoaded=false, m_swingDescended=false;
    DirectX::XMFLOAT3 m_swingEntryHeading{0,0,1};
    float m_swingReleaseConfirm=0;
    bool m_swingGroundLaunch=false;
    float m_swingLaunchDelay=.6f, m_swingSlackTakeup=40.f;
    float m_groundPlantHoldTime = 0.f;
    bool m_bridgeCourseActive=false;
    float m_swingLaunchForwardSpeed=24.f, m_swingLaunchUpwardSpeed=22.f;
    float m_swingScores[2]={-1000,-1000};
    const char* m_swingDecision="未接続";
    const char* m_swingReleaseReason="未接続";
    static float ScoreSwingAnchor(const DirectX::XMFLOAT3& anchor, const DirectX::XMFLOAT3& position,
        const DirectX::XMFLOAT3& velocity, const DirectX::XMFLOAT3& heading);
    static DirectX::XMFLOAT3 SteerSwing(const DirectX::XMFLOAT3& velocity,
        const DirectX::XMFLOAT3& normal, const DirectX::XMFLOAT3& heading, float radians);

    float m_swingLengthScale=1.f, m_swingHoldTime=2.5f;
    void UpdateSwing(Rigidbody& body, Transform& transform, float dt);
    bool m_combatVisualMode = false;
    float m_combatRefreshSpacing = 0;
    float m_combatReconnectInterval = 1.6f;
    friend class GameDebugUI;
    friend class GameTuning;
    /**
     * @brief 接続構成が変わったときに仮想ワイヤー長を設定します。
     */
    void UpdateVirtualLength(const DirectX::XMFLOAT3& playerPosition, bool begin);
    bool TryGetPhysicalAnchorCenter(DirectX::XMFLOAT3& anchor) const;
    float CalculatePullMultiplier(float elapsedTime) const;
    void ResetPullTime();
    void DetachWires();

    WireReelState m_virtualReel;
    float m_maximumWireDistance = 100.0f;
    bool m_reeling = false;
    bool m_extending = false;
    bool m_lowSpeedAssistEnabled=true, m_lowSpeedPending=false, m_lowSpeedWasAttached=false;
    float m_lowSpeedTarget=32.f, m_lowSpeedAcceleration=18.f, m_lowSpeedDuration=1.f;
    float m_lowSpeedRemaining=0.f, m_lowSpeedCooldown=0.f;
    unsigned long long m_lowSpeedLeftRevision=0, m_lowSpeedRightRevision=0;
    DirectX::XMFLOAT3 m_driveTarget{};
    float m_straightShotStrength = 0.0f;
    float m_climbTargetHeight = 0.0f; // Captured height budget, independent of rope geometry.
    DirectX::XMFLOAT3 m_controlDirection{0, 0, 1};
    bool m_hasDriveTarget = false;
    bool m_shotDeliberateClimb = false;
    bool m_climbComplete = false;
    bool m_gentleAirConnection = false;
    float m_groundRelaunchSpeed = 16.0f;
    float m_lowRecoveryHeight = 2.0f;
    float m_lowRecoveryLookAhead = 0.18f;
    float m_lowRecoverySpeed = 10.0f;
    float m_lowRecoveryRemaining = 0.0f;
    bool m_descentRequested = false;
    bool m_neutralFlightPitch = true;
    bool m_reconnectPending = false;
    float m_reconnectBlendRemaining = 0.0f;
    float m_reconnectBlendDuration = 0.12f;
    float m_groundContactTime = 0.0f;
    float m_groundConnectionGap = 0.0f;
    float m_relaunchHeight = 0.0f;
    float m_relaunchClearTime = 0.0f;
    bool m_relaunchLatched = false;
    bool m_highAnchorPending = false;
    float m_supportLiftScale = 1.0f;
    float m_roofDescentWeight = 0.0f;
    float m_upwardPullAcceleration = 0.0f;
    float m_climbFadeDuration = 0.15f;
    float m_climbFadeRemaining = 0.0f;
    float m_controlPullWeight = 0.80f;
    float m_minimumPhysicalAnchorSeparation = 3.0f;

    WireActionController m_leftWire;
    WireActionController m_rightWire;

    // -----------------------------------------
    // 接続直後の離陸待機
    // -----------------------------------------

    // アンカー接続から離陸するまでの時間
    float m_launchDelay =
        0.06f;

    // 現在残っている離陸待機時間
    float m_launchDelayRemainingTime =
        0.0f;

    // 離陸待機中か
    bool m_launchPending =
        false;

    // 離陸可能通知が発生しているか
    bool m_launchReady =
        false;

    bool m_launchAssistUsed =
        false;

    // -----------------------------------------
    // 仮想アンカーへの加速
    // -----------------------------------------

    // 仮想アンカー方向へ加速する強さ
    float m_pullAcceleration =
        28.0f;

    // Traction time starts after PullDelay and restarts on a fresh connection.
    float m_pullFadeStartTime = 0.20f;
    float m_pullFadeDuration = 0.50f;
    float m_sustainedPullMultiplier = 0.65f;
    WirePullTracker m_wirePull;
    float m_pullElapsedTime = 0.0f;
    float m_wireConnectedTime = 0.0f;
    float m_attachmentGraceTime = 0.35f;
    float m_behindConfirmationTime = 0.15f;
    float m_anchorBehindTime = 0.0f;

    // 接続後に加速を開始するまでの時間
    float m_pullDelay =
        0.06f;

    // 現在残っている加速開始待ち時間
    float m_pullDelayRemainingTime =
        0.0f;

    // アンカーへ近づく方向の最大速度
    // 接線方向の速度はこの値では制限しない
    float m_maximumPullSpeed =
        30.0f;

    // 仮想制約で超過距離を一度に補正する割合
    float m_constraintPositionCorrection =
        0.35f;

    // アンカーから離れる速度を残す割合
    // 速度を完全に消さず、旋回の勢いを維持する
    float m_outwardVelocityRetention =
        0.65f;

    // 仮想アンカーへ近づいたら自動でワイヤーを解除する距離
    float m_automaticSwitchDistance =
        2.5f;

    // アンカーを通り過ぎたと判断する内積
    float m_anchorBehindDotThreshold =
        -0.1f;

    // この速度以上のときだけ通過判定を行う
    float m_minimumAutomaticSwitchSpeed =
        4.0f;
};
