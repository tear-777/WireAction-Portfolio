#pragma once
#include <DirectXMath.h>
#include "../../Engine/Physics/PhysicsWorld.h"
class Input;
class Rigidbody;
struct WireRelease;
struct WireTurnClearance;

// ワイヤー解除後も着地まで継続する通常立体機動。接続状態と操作制限は独立。
class WireAirControlController
{
public:
    void UpdateState(bool grounded, bool attached, bool blocked);
    void UpdateInput(const Input& input, const DirectX::XMFLOAT3& steeringDirection, bool stickTurnsHeading=false);
    bool CaptureReleasedHeading(const Input& input, const DirectX::XMFLOAT3& cameraForward,
        const DirectX::XMFLOAT3& velocity);
    float NeutralYawOffset() const { return m_neutralYawOffset; }
    void CaptureSwingExitHeading(const Input& input, const DirectX::XMFLOAT3& cameraForward,
        const DirectX::XMFLOAT3& velocity);
    void ClearNeutralHeading() { m_neutralYawOffset = 0.f; }
    void RebaseSteering(float yawDelta);
    void FixedUpdate(Rigidbody& rigidbody, float fixedDeltaSeconds, float upwardPullAcceleration = 0.0f,
        const WireTurnClearance* clearance = nullptr, float stickYawRate = 0.f);
    void ApplyLaunch(Rigidbody& rigidbody, const DirectX::XMFLOAT3& direction, float forwardFloor = 0.f, float upwardFloor = 0.f);
    void ApplyDescentGravity(Rigidbody& rigidbody, float dt, float upwardPullAcceleration, float roofWeight = 0.0f);
    void BeginWireRelease(const Rigidbody& body, const WireRelease& release);
    void CancelReleaseAscent() { m_releaseTimeRemaining = 0.f; }
    void UpdateHighDive(Rigidbody& body, const DirectX::XMFLOAT3& feet,
        const PhysicsWorld& world, ColliderId ignored, float dt);
    void CancelHighDive() { m_diveDescentAge = -1.f; m_diveRamp = 0.f; }
    void ShapeReleaseAscent(Rigidbody& body, float height, float dt);
    void Reset();
    void AssistClearance(Rigidbody& body, const AxisAlignedBoundingBox& bounds,
        const PhysicsWorld& world, ColliderId ignored, float dt, bool eligible, bool allowRoof,
        float upwardPullAcceleration = 0.f, float roofWeight = 0.f);
    bool HasClearanceDebug() const { return m_clearanceDebug && m_hasClearanceHit; }
    const DirectX::XMFLOAT3& ClearanceStart() const { return m_clearanceStart; }
    const DirectX::XMFLOAT3& ClearanceHit() const { return m_clearanceHit; }
    const DirectX::XMFLOAT3& ClearanceGoal() const { return m_clearanceGoal; }
    bool IsTraversalActive() const { return m_isTraversalActive; }
    bool CornerAssistEnabled() const { return m_cornerAssistEnabled; }
    bool CanControl() const { return m_isTraversalActive && !m_controlBlocked; }
    void SetMinimumControlSpeed(float speed);
    void SetMinimumAssistedSpeed(float speed);
    void SetSpeedAssistAcceleration(float acceleration);
private:
    friend class GameDebugUI;
    friend class GameTuning;
    float DescentAcceleration(const Rigidbody& body, float verticalSpeed,
        float upwardPullAcceleration, float roofWeight) const;
    bool m_isTraversalActive = false;
    bool m_wireAttached = false;
    bool m_controlBlocked = false;
    float m_releaseTimeRemaining = 0.f;
    float m_bridgeReleaseAge=-1.f;
    bool m_bridgeWAssistFade=true;
    float m_bridgeWHold=.15f, m_bridgeWFade=.45f, m_bridgeWFinal=.2f;
    float m_bridgeForwardTransfer=.5f;
    float m_releaseHeight = 0.f;
    float m_releaseRiseBudget=8.f, m_highDiveReleaseExtraHeight=18.f;
    float m_diveDescentAge = -1.f;
    float m_diveRamp = 0.f;
    float m_diveDelay = 1.2f;
    float m_diveClearance = 14.f;
    float m_diveAcceleration = 12.f;
    float m_diveSpeedLimit = 38.f;
    bool m_cornerAssistEnabled = true;
    bool m_roofAssistEnabled = true;
    bool m_clearanceDebug = false;
    float m_clearanceLookAhead = .3f;
    float m_cornerOffset = 1.f;
    float m_cornerTurnRate = 60.f;
    float m_cornerYawOffset = 0.f;
    float m_cornerHoldRemaining = 0.f;
    bool m_turnClearanceActive = false;
    float m_roofRiseLimit = 1.5f;
    float m_roofAcceleration = 35.f;
    ColliderId m_assistedRoof = InvalidColliderId;
    float m_roofAssistRemaining = 0.f;
    float m_roofRearmDistance = 3.f;
    bool m_hasClearanceHit = false;
    DirectX::XMFLOAT3 m_clearanceStart{}, m_clearanceHit{}, m_clearanceGoal{};
    bool m_enableMinimumHorizontalSpeedAssist = false;
    DirectX::XMFLOAT3 m_cameraDirection{0, 0, 1};
    DirectX::XMFLOAT3 m_desiredDirection{0, 0, 1};
    DirectX::XMFLOAT3 m_velocityDirection{};
    bool m_stickTurnsHeading=false;
    float m_horizontalInput = 0.0f;
    float m_verticalInput = 0.0f;
    float m_verticalIntent = 0.0f;
    float m_neutralYawOffset = 0.f;
    float m_yawOffset = 0.0f;
    float m_verticalControlInput = 0.0f;
    float m_currentSpeed = 0.0f;
    float m_currentSteeringMultiplier = 1.0f;
    float m_connectionMultiplier = 1.0f;
    float m_connectionBlend = 1.0f;
    float m_lowSpeedTurnRate = 210.0f; // degrees/second
    float m_highSpeedSteeringMultiplier = 1.0f; // Keep steering authority at speed.
    float m_lowSpeedReference = 8.0f;
    float m_highSpeedReference = 30.0f;
    float m_cameraSteeringStrength = 1.0f;
    float m_horizontalCorrectionDegrees = 30.0f;
    float m_verticalAssistAcceleration = 6.0f;
    float m_upwardGravityFraction = 0.50f;
    float m_launchStrength = 1.00f;
    float m_launchForwardSpeed = 14.0f;
    float m_launchSteeringDuration = 0.45f;
    float m_launchSteeringRemaining = 0.0f;
    float m_launchSteeringAcceleration = 22.0f;
    float m_maximumFlightPitchDegrees = 60.0f;
    float m_verticalTurnMultiplier = 0.80f;
    float m_freeFlightVerticalMultiplier = 0.55f;
    float m_inputBlendTime = 0.10f;
    float m_freeFlightSteeringMultiplier = 0.85f;
    float m_connectionBlendTime = 0.15f;
    float m_minimumControlSpeed = 2.0f;
    float m_minimumAssistedSpeed = 8.0f;
    float m_speedAssistAcceleration = 12.0f;
};
