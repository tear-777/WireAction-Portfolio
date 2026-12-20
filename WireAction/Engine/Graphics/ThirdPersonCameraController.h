#pragma once

#include <DirectXMath.h>
#include <optional>

#include "../Physics/PhysicsWorld.h"
#include "FlightCameraMotion.h"

class Camera;
class Input;

// 障害物回避はモードに依存しない安全処理として常に適用する。
enum class CameraMode
{
    Normal,
    Wire
};

enum class DiveWireState { None, Slack, Pulling };

// モードごとの目標値。実際のカメラ状態は既存の補間処理で追従する。
struct CameraModeSettings
{
    float distance = 7.5f;
    float highSpeedDistance = 7.5f;
    float targetHeight = 1.35f;
    float highSpeedTargetHeight = 1.35f;
    float followSpeed = 11.0f;
    float verticalFollowSpeed = 5.5f;
    float lookAheadDistance = 0.8f;
    float autoAlignmentSpeed = 0.7f;
    float highSpeedAutoAlignmentSpeed = 0.7f;
    float maximumRoll = 0.0f;
    float rollSpeed = 4.0f;
    float fieldOfView = 60.0f;
    float highSpeedFieldOfView = 60.0f;
    float boostFieldOfView = 0.0f;
};

/**
 * @brief プレイヤーを追従する三人称カメラです。
 */
class ThirdPersonCameraController
{
public:
    // 呼び出し元はワイヤー接続状態からNormal/Wireを指定する。
    void SetMode(CameraMode mode);
    void SetTraversalSteeringActive(bool active);
    void SetGamepadFlightLook(bool active) { m_gamepadFlightLook = active; }
    bool UsesNormalFlightFollow() const { return m_normalFlightFollow; }
    float FlightSteeringDegreesPerSecond() const { return m_flightSteeringDegreesPerSecond; }
    void SetNormalFlightFollow(bool eligible) { m_normalFlightFollow = eligible && m_enableNormalFlightFollow; }
    DirectX::XMFLOAT3 GetSteeringDirection() const;
    float GetSwingAimOffset() const { return m_swingAimOffset; }
    Camera CommitSwingAim(const Camera& view);
    float SynchronizeSwingSteering();
    void ClearSwingAim() { m_swingAimOffset = 0.f; m_swingFollowRate = 0.f; }
    Camera BuildControlCamera(const Camera& view) const;
    Camera BuildControlCamera(const Camera& view, const DirectX::XMFLOAT3& origin) const;
    void SetCombatFocus(bool active, const DirectX::XMFLOAT3& target);
    void SetCombatExitTracking(bool active) { m_combatExitTracking = active; }
    void SetSwingFraming(bool loaded, bool ascent, const DirectX::XMFLOAT3& entryHeading, float turnRate = 0.f) {
        m_pillarTurnRate = turnRate;
        m_swingLoaded = loaded;
        m_frameAscent = ascent;
        m_swingHeading = entryHeading;
    }
    void SetOrbitComposition(bool active) { m_orbitCompositionActive = active; }
    void SetBridgeArcView(bool active) { m_bridgeArcView=active; }
    void SetNormalArcView(bool active) { m_normalArcView=active; }
    void SetFlightComposition(bool ordinaryFlight, float diveCredit, std::optional<float> waterLevel = std::nullopt) {
        m_ordinaryFlight = ordinaryFlight;
        m_flightDiveCredit = diveCredit;
        m_waterLevel = waterLevel;
    }
    void SetFreeFallView(bool freeFall, const DirectX::XMFLOAT3& feet, DiveWireState wire = DiveWireState::None) {
        m_freeFallAirborne=freeFall; m_fallFeet=feet; m_diveWireState=wire;
    }
    void SetRollSupport(bool active, const DirectX::XMFLOAT3& support) {
        m_hasRollSupport=active; m_rollSupport=support;
    }
    void SetInputOrbitView(bool active) { m_inputOrbitView = active; }
    void SetWallKickActive(bool active) { m_wallKickActive = active; }
    void SetWirePreparation(WireCameraPreparation phase) { m_wirePreparation = phase; }
    void OnGroundTakeoff() { m_wireMotion.OnGroundTakeoff(); }
    void TriggerUpdraft() { if (m_updraftAge < 0.f) m_updraftAge = 0.f; }
    void OnWireRelease(const DirectX::XMFLOAT3& velocity, float jumpStrength = 0.f);
    float wallKickLookAheadUp = 0.9f;
    float wallKickCameraBlendSpeed = 6.0f;
    CameraMode GetMode() const;
    // Call once after Update and gameplay-camera construction. This is the only
    // display-composition entry point: subject size, safety, framing, manual return.
    void FinalizeView(Camera& camera, const AxisAlignedBoundingBox& bounds,
        const PhysicsWorld& world, ColliderId ignoredColliderId, float dt, float playerScale = 1.f,
        float speedCueDegrees = 0.f);
    static CameraModeSettings GetModeSettings(CameraMode mode);

    void Update(
        Camera& camera,
        const Input& input,
        const DirectX::XMFLOAT3& targetPosition,
        const DirectX::XMFLOAT3& targetVelocity,
        bool boosting,
        const PhysicsWorld& physicsWorld,
        ColliderId ignoredColliderId,
        float deltaSeconds,
        std::optional<float> steeringYawLimit = std::nullopt);

    void SetMouseSensitivity(
        float degreesPerPixel);

    void SetPitchLimits(
        float minimumDegrees,
        float maximumDegrees);

    void SetCollisionPadding(
        float padding);

    void SetMinimumDistance(
        float minimumDistance);

    /**
     * @brief 壁から離れたときに戻る速さを設定します。
     */
    void SetReturnSpeed(
        float returnSpeed);

    /**
     * @brief 最大先読み距離になる速度です。
     */
    void SetLookAheadMaximumSpeed(
        float speed);

    /**
     * @brief 自動回転を開始する最低速度を設定します。
     */
    void SetAutoAlignmentMinimumSpeed(
        float speed);

    /**
     * @brief カメラ衝突判定の半径を設定します。
     */
    void SetCollisionRadius(
        float radius);

    /**
     * @brief 最大カメラ距離になる速度を設定します。
     */
    void SetDistanceMaximumSpeed(
        float speed);

    /**
     * @brief 速度連動距離の変化速度を設定します。
     */
    void SetDistanceChangeSpeed(
        float speed);

    /**
     * @brief 注視点の高さが変化する速度を設定します。
     */
    void SetTargetHeightChangeSpeed(
        float speed);

    /**
     * @brief ワイヤー接続中の仮想アンカーを設定します。
     */
    void SetWireFocusTarget(
        const DirectX::XMFLOAT3& target);

    /**
     * @brief 仮想アンカーへの注視補正を解除します。
     */
    void ClearWireFocusTarget();

    /**
     * @brief 仮想アンカー注視の調整値を設定します。
     */
    void SetWireFocusSettings(
        float maximumOffset,
        float strength,
        float blendSpeed);

    /**
     * @brief 注視点が上下方向に遅れてよい最大距離を設定します。
     */
    void SetMaximumVerticalLag(
        float distance);

    /**
     * @brief 自動旋回が最大速度になる移動速度を設定します。
     */
    void SetAutoAlignmentMaximumSpeed(
        float speed);

    /**
     * @brief 自動旋回を行わない角度範囲を設定します。
     */
    void SetAutoAlignmentDeadZoneDegrees(
        float degrees);

    /**
     * @brief 着地時のカメラ演出を開始します。
     *
     * @param downwardSpeed
     * 着地直前の下向き速度です。
     */
    void PlayLandingEffect(
        float downwardSpeed);

    /**
     * @brief Set the outward motion delay after the camera moves inward.
     */
    void SetCollisionReleaseDelay(
        float delay);

    /**
     * @brief 着地時カメラ演出の設定です。
     */
    void SetLandingEffect(
        float minimumSpeed,
        float maximumSpeed,
        float maximumVerticalOffset,
        float maximumPitchDegrees,
        float returnSpeed);

    void Reset(
        float yawDegrees = 0.0f,
        float pitchDegrees = -12.0f);

private:
    bool SelectBridgeArcPitch(const DirectX::XMFLOAT3& velocity, float& goal, float& response);
    bool m_bridgeArcView=false, m_bridgeArcCameraEnabled=true;
    bool m_normalArcView=false, m_normalArcCameraEnabled=true;
    bool HasDedicatedView() const;
    bool HasClearFlightView() const;
    bool IsOrdinaryFlightView() const;
    bool IsOrdinaryTraversalView() const { return m_traversalSteeringActive && IsOrdinaryFlightView(); }
    float FlightFovRatio(float speed) const;
    float ClimbFramingWeight() const;
    bool m_climbViewActive = false;
    float m_climbLookDegrees = 12.f;
    float m_fastFlightRange = 18.f;
    float m_fastTurnBank = .55f;
    FlightCameraSettings m_flightCameraSettings;
    FlightCameraMotion m_flightMotion;
    FlightAcceleration m_flightAcceleration;
    FlightFovMotion m_flightFov;
    WireCameraPreparation m_wirePreparation = WireCameraPreparation::None;
    WireCameraMotion m_wireMotion;
    void UpdateFlightCues(float speed, float dt);
    bool CanFrameWireCues() const;
    bool CanApplyFlightMotion() const;
    float ApplyFlightFov(Camera& camera, float dt);
    void UpdateStreetExit(const AxisAlignedBoundingBox& bounds, const PhysicsWorld& world,
                          ColliderId ignored, float speed, bool ordinary, float dt);
    float m_appliedPullback = 0.f;
    std::optional<float> m_waterLevel;
    float UpdateUpdraft(float dt);
    void ApplyFlightMotion(Camera& camera, const AxisAlignedBoundingBox& bounds,
        const PhysicsWorld& world, ColliderId ignored, float dt, float updraft);
    void UpdateFlightComposition(const DirectX::XMFLOAT3& velocity, float dt);
    bool m_ordinaryFlight=false, m_flightSideEnabled=true, m_flightRiseEnabled=true;
    bool m_hasFlightHeading=false, m_riseConsumed=false;
    float m_flightSideAmount=.1f, m_flightSideReturn=.45f;
    float m_flightRiseAmount=.06f, m_flightRiseReturn=.75f;
    float m_flightHeading=0.f, m_flightSideWeight=0.f, m_flightRiseWeight=0.f, m_flightDiveCredit=0.f;
    float m_normalArcFrameAmount=.14f;
    bool m_unifiedTraversalDistance=true;
    void UpdateFallView(const Input& input, const DirectX::XMFLOAT3& velocity,
        const PhysicsWorld& world, ColliderId ignored, float dt, float& goal, float& response);
    bool m_fallCameraEnabled=true, m_freeFallAirborne=false, m_fallPitchOwned=false;
    DirectX::XMFLOAT3 m_fallFeet{};
    float m_fallAge=0.f, m_fallCameraHeight=14.f, m_fallCameraHeightRange=20.f;
    float m_fallCameraSpeed=12.f, m_fallCameraMaxSpeed=45.f, m_fallCameraDelay=.35f;
    float m_fallCameraPitch=20.f, m_fallInputPitch=8.f;
    float m_fallCameraRiseTime=.4f, m_fallCameraReturnTime=.65f;
    DiveWireState m_diveWireState = DiveWireState::None;
    float m_diveFramingWeight = 0.f;
    static constexpr float MaxDiveDistanceReduction = 3.f;
    float m_diveFovReduction = 7.f, m_diveDistanceReduction = 2.1f;
    float m_catchFovTime80 = .18f, m_catchDistanceDelay = .08f, m_catchDistanceTime80 = .35f;
    float m_catchFovRemaining = 0.f, m_catchDistanceRemaining = 0.f, m_catchDelayRemaining = 0.f;
    bool m_bridgeArcOwned=false, m_bridgeDescentSeen=false;
    float m_bridgeFrameTarget=0.f;
    float m_bridgeDownPitch=3.f, m_bridgeUpPitch=8.f;
    float m_bridgePitchResponse=4.5f, m_bridgeReturnTime=.65f, m_bridgeFrameAmount=.25f;
    float UpdateAccelerationDistance(float speed, float existingLag, bool allowed, float dt);
    FlightCameraDetail::SpeedChange m_distanceAcceleration;
    bool m_distanceFromSwing = false;
    bool m_accelerationCameraEnabled = true;
    float m_accelerationDistance = 0.f;
    float m_accelerationDistanceMax=2.f, m_accelerationStart=12.f, m_accelerationRange=23.f;
    float m_accelerationRiseTime=.12f, m_accelerationReturnTime=.65f;
    void UpdateInputOrbitView(const DirectX::XMFLOAT3& velocity, float dt);
    bool m_inputOrbitView=false, m_inputOrbitCameraEnabled=true, m_hasTurnHeading=false;
    // Automatic pillar framing can turn faster than the reference used to aim a keyboard re-shot.
    struct PillarView { float yaw, rate; };
    std::optional<PillarView> m_pillarView;
    float DisplayYaw() const { return m_pillarView ? m_pillarView->yaw : m_yaw; }
    float m_lastTurnHeading=0.f, m_measuredTurnRate=0.f, m_turnViewWeight=0.f;
    float m_turnViewStart=15.f, m_turnViewRange=55.f;
    float m_turnViewHorizontal=.32f, m_turnViewVertical=.3f, m_turnViewLag=.45f;
    struct PillarExitFraming {
        bool enabled = true;
        float seconds = .15f;
        float maxDistance = 7.f;
        float strength = .8f;
        float maxDegrees = 5.f;
        float responseSeconds = .12f;
    } m_pillarExit;
    float FramePillarExit(const Camera& camera, DirectX::FXMVECTOR center,
                          float yaw, float blend, float dt) const;
    void ResolveCameraDistance(float idealDistance, float safeDistance,
        bool obstructed, float dt);
    void ApplyPlayerFraming(Camera& camera, const AxisAlignedBoundingBox& bounds,
        const PhysicsWorld& world, ColliderId ignoredColliderId, float dt, float playerScale);
    float m_playerFramingScale = 1.f;
    std::optional<float> m_fovBeforeSpeedCue;
    void ApplySceneComposition(Camera& camera, const AxisAlignedBoundingBox& bounds, float dt);
    void ApplyManualReturn(Camera& camera, const AxisAlignedBoundingBox& bounds,
        const PhysicsWorld& world, ColliderId ignoredColliderId, float dt);
    bool m_returnFromManual = false;
    bool m_recoveringWallFraming = false;
    float m_returnAge = 0.f;
    DirectX::XMFLOAT3 m_returnOffset{}, m_returnCenter{}, m_lastReturnEye{};
    DirectX::XMFLOAT4 m_returnRotation{};
    void ResolveCharacterFraming(Camera& camera, const AxisAlignedBoundingBox& bounds,
        const PhysicsWorld& world, ColliderId ignoredColliderId, float dt);
    void CaptureManualOrbit(const Camera& camera, const DirectX::XMFLOAT3& pivot);
    bool TryManualOrbit(Camera& camera, const AxisAlignedBoundingBox& bounds,
        const DirectX::XMFLOAT3& previousCenter, const PhysicsWorld& world, ColliderId ignoredColliderId, float dt);
    float m_pillarTurnRate = 0.f;
    float m_rearSwingHeightPercent = 60.f;
    bool PreferRearSwingView() const {
        return !m_hasCombatFocus && m_mode == CameraMode::Wire &&
            (m_bridgeArcView || m_pillarTurnRate != 0.f || m_inputOrbitView);
    }
    float m_swingAimOffset = 0.f;
    float m_swingFollowRate = 0.f;
    bool m_swingLoaded = false, m_frameAscent = false;
    float m_swingTurnStart = 5.0f;
    float m_swingTurnFade = 15.0f;
    float m_swingYawRate = 115.0f;
    float m_swingYawResponse = 4.0f;
    float m_swingRiseStart = 1.0f;
    float m_swingRiseFade = 15.0f;
    float m_swingPitchMax = 8.0f;
    float m_swingPitchResponse = 4.5f;
    DirectX::XMFLOAT3 m_swingHeading{};
    bool m_orbitCompositionActive = false;
    bool m_enableOrbitComposition = true;
    bool m_showCompositionGrid = false;
    float m_compositionYaw = 0.0f;
    float m_compositionPitch = 0.0f;
    bool m_hasCombatFocus = false;
    bool m_combatExitTracking = false;
    bool m_enableAutomaticFlightAngles = false;
    bool m_enableNormalFlightFollow = true;
    float m_flightSteeringDegreesPerSecond = 75.f;
    bool m_normalFlightFollow = false;
    DirectX::XMFLOAT3 m_combatFocus{};
    float m_combatLookBlend = 0;
    // 操作方向には加えず、上昇・下降・戦闘旋回の見せ方だけを調整する。
    float m_traversalPitchOffset = 0.0f;
    float m_upwardTraversalPitch = DirectX::XMConvertToRadians(5.0f);
    float m_downwardTraversalPitch = DirectX::XMConvertToRadians(3.0f);
    float m_combatTraversalPitch = DirectX::XMConvertToRadians(3.0f);
    float m_combatHeightPitch = DirectX::XMConvertToRadians(4.0f);
    float m_traversalPitchBlendSpeed = 4.5f;
    friend class GameDebugUI;
    friend class GameTuning;
    void UpdateModeSettings(float deltaSeconds);
    DirectX::XMFLOAT3 SlideCamera(const DirectX::XMFLOAT3& start,
        const DirectX::XMFLOAT3& destination, const PhysicsWorld& world,
        ColliderId ignoredColliderId) const;

    struct NarrowPassage
    {
        DirectX::XMFLOAT3 normal{};
        float midPlane = 0.f;
    };
    bool FindNarrowPassage(const DirectX::XMFLOAT3& point, const PhysicsWorld& world,
        ColliderId ignoredColliderId, NarrowPassage& passage) const;
    void UpdatePassageClearance(const Camera& camera, const DirectX::XMFLOAT3& focus,
        const DirectX::XMFLOAT3& previousCenter, const PhysicsWorld& world, ColliderId ignoredColliderId);
    bool TryPassageView(Camera& camera, const AxisAlignedBoundingBox& bounds, const DirectX::XMFLOAT3& focus,
        const DirectX::XMFLOAT3& previousCenter, const PhysicsWorld& world, ColliderId ignoredColliderId, float dt);
    float ActiveCollisionRadius() const { return m_passageRadius > 0.f ? m_passageRadius : m_collisionRadius; }
    float m_passageRadius = 0.f;
    NarrowPassage m_passage{};
    DirectX::XMFLOAT3 m_lastDisplayedEye{};
    DirectX::XMFLOAT3 m_lastFramingForward{};
    DirectX::XMFLOAT3 m_lastDisplayedForward{};
    DirectX::XMFLOAT2 m_manualLookDelta{};
    bool m_hasDisplayedEye = false;
    bool m_skimmingCorner = false;
    bool TryCornerView(Camera& camera, const AxisAlignedBoundingBox& bounds,
        const DirectX::XMFLOAT3& focus, const DirectX::XMFLOAT3& previousCenter,
        const PhysicsWorld& world, ColliderId ignored, float predictionDistance, float dt);

    bool FindSafeCameraDistance(
        const DirectX::XMFLOAT3& origin,
        const DirectX::XMFLOAT3& direction,
        float maximumDistance,
        const PhysicsWorld& physicsWorld,
        ColliderId ignoredColliderId,
        float& safeDistance, float probeRadius) const;
    bool FindSafeCameraDistance(const DirectX::XMFLOAT3& origin, const DirectX::XMFLOAT3& direction,
        float distance, const PhysicsWorld& world, ColliderId ignored, float& safe) const
    { return FindSafeCameraDistance(origin, direction, distance, world, ignored, safe, ActiveCollisionRadius()); }

    CameraMode m_mode = CameraMode::Normal;
    bool m_wallKickActive = false;
    float m_wallKickLookOffset = 0.0f;
    CameraModeSettings m_settings{};
    // 補間中の状態とは別に、編集可能な実際のモード目標値を保持する。
    CameraModeSettings m_normalSettings = GetModeSettings(CameraMode::Normal);
    CameraModeSettings m_wireSettings = GetModeSettings(CameraMode::Wire);

    float m_modeBlendSpeed = 5.0f;
    float m_velocitySmoothingSpeed = 5.0f;
    DirectX::XMFLOAT3 m_smoothedVelocity{};
    bool m_hasSmoothedVelocity = false;

    // FOVはCamera自身の現在値から補間し、別の現在値を持たない。
    float m_fieldOfViewStartSpeed = 8.0f;
    bool m_speedFieldOfViewEnabled = true;
    float m_speedFieldOfViewAmount = 4.f;
    float m_speedFieldOfViewStart = 12.f;
    float m_speedFieldOfViewMaximum = 35.f;
    float m_speedFieldOfViewRiseTime = .3f;
    float m_speedFieldOfViewFallTime = .65f;
    bool m_fallFieldOfViewEnabled = true;
    float m_fallFieldOfViewAmount = 7.f;
    float m_fallFieldOfViewStart = 12.f;
    float m_fallFieldOfViewMaximum = 45.f;
    float m_fieldOfViewMaximumSpeed = 30.0f;
    float m_fieldOfViewChangeSpeed = 5.0f;
    float m_maximumFieldOfView = 70.0f;

    bool m_traversalSteeringActive = false;
    bool m_gamepadFlightLook = false;
    bool UpdateGamepadLookReturn(float horizontalSpeed, const DirectX::XMFLOAT3& previousVelocity,
                                 bool pillarFollow, float dt);
    float m_padLookReturnAge = -1.f;
    float m_flightRestPitch = DirectX::XMConvertToRadians(-12.f);
    float m_steeringYaw = 0.0f;
    float m_steeringPitch = DirectX::XMConvertToRadians(-12.0f);

    float m_yaw =
        0.0f;

    // マイナスにするとカメラがプレイヤーより上へ来る
    float m_pitch = DirectX::XMConvertToRadians(
        -12.0f);

    // この速度で高速時の距離になる
    float m_distanceMaximumSpeed =
        28.0f;

    // 速度連動距離の補間速度
    float m_distanceChangeSpeed =
        4.5f;

    // 補間後の理想カメラ距離
    float m_smoothedDesiredDistance =
        -1.0f;

    // 壁との衝突を反映した実際の距離
    float m_currentDistance =
        -1.0f;

    // Collision recovery alone owns this delay and its outward smoothing.
    bool m_recoveringCameraDistance = false;
    float m_collisionReleaseDelay =
        0.18f;

    // 現在残っている距離維持時間
    float m_collisionReleaseDelayRemaining =
        0.0f;

    // 壁際で安全距離がわずかに伸びても、すぐにはカメラを引かない。
    float m_collisionDistanceHysteresis = 0.1f;

    // 補間後の注視点の高さ
    float m_smoothedTargetHeight =
        1.35f;

    // 注視点の高さが変化する速度
    float m_targetHeightChangeSpeed =
        5.0f;

    float m_gamepadYawSpeed = 150.f;
    float m_gamepadPitchSpeed = 110.f;
    float m_mouseSensitivityDegrees =
        0.015f;

    float m_minimumPitch = DirectX::XMConvertToRadians(
        -40.0f);

    float m_maximumPitch = DirectX::XMConvertToRadians(
        55.0f);

    float m_collisionPadding =
        0.35f;

    // 通常時の最小距離。障害物回避に必要な場合はこれより近づける。
    float m_minimumDistance =
        1.5f;

    // 障害物を抜けた後、急に後方へ戻さない
    float m_returnSpeed =
        5.0f;
    // Maximum outward camera travel per second after an obstruction.
    float m_maximumReturnSpeed = 3.0f;
    bool m_enableCharacterFraming = true;
    bool m_enableWallSlide = true;
    bool m_wallSlideApplied = false;
    bool m_characterFullyVisible = false;
    float m_framingBlendSpeed = 5.0f;
    float m_wallPredictionSeconds = 0.25f;
    float m_wallPredictionMaxDistance = 4.0f;
    float m_wallPredictionMinimumSpeed = 8.0f;
    DirectX::XMFLOAT3 m_framingVelocity{};
    bool m_manualCameraActive = false;
    bool m_hasManualOrbit = false;
    bool m_manualOrbitUsedPassage = false;
    DirectX::XMFLOAT3 m_manualOrbitOffset{};
    float m_manualCaptureDistance = 0.0f;
    float m_manualWallLookYaw = 0.0f;
    DirectX::XMFLOAT3 m_lastFramingCenter{};
    bool m_hasLastFramingCenter = false;
    float m_orbitYawBias = 0, m_orbitPitchBias = 0;
    float m_lookYawBias = 0, m_lookPitchBias = 0;
    float m_manualRoll = 0;
    float m_framingHoldRemaining = 0.0f;
    int m_framingCandidate = 0;
    bool m_hasFramingOffset = false;
    DirectX::XMFLOAT3 m_framingOffset{};

    DirectX::XMFLOAT3 m_smoothedTarget
    {
        0.0f,
        0.0f,
        0.0f
    };

    bool m_hasSmoothedTarget =
        false;

    // 上下方向に許容する最大追従遅れ
    float m_maximumVerticalLag =
        3.0f;

    float m_lookAheadMaximumSpeed =
        28.0f;

    float m_verticalLookAheadScale =
        0.25f;

    // この速度以上で自動旋回を開始する
    float m_autoAlignmentMinimumSpeed =
        6.0f;

    // この速度で自動旋回速度が最大になる
    float m_autoAlignmentMaximumSpeed =
        28.0f;

    // この角度以内の小さな方向差は無視する
    float m_autoAlignmentDeadZone = DirectX::XMConvertToRadians(
        5.0f);

    // マウス操作後に自動回転を止める時間
    float m_manualRotationSuppressionDuration =
        1.0f;

    // 自動回転を一時停止している残り時間
    float m_manualRotationSuppressionTimer =
        0.0f;

    // この半径の球を包むAABBで、カメラ経路の空間を確認する。
    float m_collisionRadius =
        0.45f;

    // 現在のカメラ傾斜角度
    float m_currentRoll =
        0.0f;

    void UpdateTurnRoll(const DirectX::XMFLOAT3& position, const DirectX::XMFLOAT3& velocity, float dt);
    bool m_turnRollEnabled=true, m_hasRollSupport=false, m_hasRollHeading=false;
    DirectX::XMFLOAT3 m_rollSupport{};
    float m_lastRollHeading=0.f, m_rollTurnRate=0.f;
    float m_rollTurnStart=15.f, m_rollTurnRange=60.f, m_rollReturnTime=.65f;
    float m_rollLineInfluence=.65f;

    // 仮想アンカーの位置
    DirectX::XMFLOAT3 m_wireFocusTarget
    {
        0.0f,
        0.0f,
        0.0f
    };

    // 仮想アンカーが有効か
    bool m_hasWireFocusTarget =
        false;

    // 現在の注視補正の強さ
    float m_currentWireFocusBlend =
        0.0f;

    // 注視点をアンカー方向へ動かす最大距離
    float m_maximumWireFocusOffset =
        1.5f;

    // アンカー方向ddddへ寄せる割合
    float m_wireFocusStrength =
        0.2f;

    // 接続・解除時の補間速度
    float m_wireFocusBlendSpeed =
        6.0f;

    // この落下速度から着地演出を開始する
    float m_landingEffectMinimumSpeed =
        5.0f;

    // この落下速度で演出が最大になる
    float m_landingEffectMaximumSpeed =
        18.0f;

    // 最大上下移動量
    float m_maximumLandingVerticalOffset =
        0.18f;

    // 最大Pitch変化量
    float m_maximumLandingPitch =
        DirectX::XMConvertToRadians(
            1.5f);

    // 着地演出が元へ戻る速さ
    float m_landingEffectReturnSpeed =
        12.0f;

    // 現在の上下オフセット
    float m_currentLandingVerticalOffset =
        0.0f;

    // 現在のPitchオフセット
    float m_currentLandingPitchOffset =
        0.0f;

    float m_updraftAge = -1.f;
};
