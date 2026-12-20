#pragma once
#include <memory>
#include "../../Engine/Physics/PhysicsWorld.h"

class Rigidbody;
// ロックだけの待機、任意の周回、攻撃用の自動接近、攻撃後の離脱を分離する。
enum class CombatAction { LockOn, Orbit, AttackApproach, Exit };
enum class CombatAttackResult { None, Hit, Miss, Interrupted };
enum class AttackDebugEnd { None, Approaching, Hit, Passed, Timeout, Ground, Wall, Blocked, TargetLost, Cancelled, NoLock, Unreachable };
struct AttackDebugInfo
{
    AttackDebugEnd end=AttackDebugEnd::None;
    unsigned part=0;
    bool hasSample=false, exposed=false, visible=false, inRange=false;
    float speed=0, angle=-1, distance=0, radius=0, partMultiplier=0, estimatedDamage=0;
};
struct CombatHit
{
    ColliderId enemy = InvalidColliderId;
    unsigned part = 0;
    float relativeSpeed = 0;
    float damage = 0;
};

struct CombatPartPose
{
    DirectX::XMFLOAT3 localOffset{}, surfaceNormal{};
    bool valid = true;
};
struct CombatTargetPart
{
    ColliderId enemy = InvalidColliderId;
    unsigned part = 0;
    DirectX::XMFLOAT3 localOffset{};
    float hitRadius = 6.f; // Legacy targets retain their prototype reach.
    DirectX::XMFLOAT3 surfaceNormal{}; // Zero means a legacy top target.
    float damageScale = 1.f;
    // Shared live pose preserves part identity through animation and avoids dangling Enemy pointers.
    std::shared_ptr<const CombatPartPose> pose;
    bool ResolveNormal(const PhysicsWorld& world, DirectX::XMFLOAT3& normal) const;
    bool Resolve(const PhysicsWorld& world, DirectX::XMFLOAT3& position) const;
};

// Lock, attachment and locomotion remain independent. No camera writes.
class CombatController
{
public:
    bool Lock(const CombatTargetPart& target, const PhysicsWorld& world);
    void Reset();
    void SetAttackReturnRequested(bool held) { m_attackReturnRequested = held; }
    void Detach();
    bool Attach(const PhysicsWorld& world, const DirectX::XMFLOAT3& player, bool environment = false);
    bool IsPositioning() const { return m_environmentPositioning; }
    bool UsesEnemyOrbitWire() const { return m_enemyOrbitWire; }
    void SetPositioningRequested(bool supported) { m_positioningRequested = supported; if (!supported) m_hasPreviousAnchor = false; }
    void SetDistanceInput(float value);
    bool GetPositioningDirection(const PhysicsWorld& world, const DirectX::XMFLOAT3& player,
        const DirectX::XMFLOAT3& velocity, DirectX::XMFLOAT3& direction) const;
    void Validate(const PhysicsWorld& world, const DirectX::XMFLOAT3& player);
    void SetInput(float horizontal, float vertical);
    bool StartAttackApproach(const PhysicsWorld& world, const DirectX::XMFLOAT3& player,
        Rigidbody& body, bool blocked);
    CombatHit PostPhysics(const PhysicsWorld& world, const DirectX::XMFLOAT3& previousPlayer,
        const DirectX::XMFLOAT3& player, bool grounded, bool hitWall);
    const CombatHit& GetLastHit() const { return m_lastHit; }
    const AttackDebugInfo& GetAttackDebugInfo() const { return m_attackDebug; }
    static float CalculateDamage(float relativeSpeed);
    CombatAction GetAction() const { return m_action; }
    CombatAttackResult GetLastResult() const { return m_lastResult; }
    bool IsActionActive() const
    { return m_action == CombatAction::AttackApproach || m_action == CombatAction::Exit; }
    unsigned GetHitCount() const { return m_hitCount; }
    bool IsHitFlashing() const { return m_hitFlash > 0; }
    bool GetRushPoint(const PhysicsWorld& world, DirectX::XMFLOAT3& point) const;
    void FixedUpdate(const PhysicsWorld& world, const DirectX::XMFLOAT3& player,
        Rigidbody& body, float dt, bool blocked);
    unsigned GetSelectedPart() const { return m_selected.part; }
    bool IsLocked() const { return m_selected.enemy != InvalidColliderId; }
    bool IsAttached() const { return m_attached.enemy != InvalidColliderId; }
    bool OwnsMovement(bool grounded, bool blocked) const { return (IsAttached() || IsActionActive() ||
        (IsPositioning() && m_positioningRequested)) && !grounded && !blocked; }
    bool GetSelectedPosition(const PhysicsWorld& world, DirectX::XMFLOAT3& p) const { return m_selected.Resolve(world, p); }
    bool GetAnchor(const PhysicsWorld& world, DirectX::XMFLOAT3& p) const {
        return IsPositioning() && m_enemyOrbitWire ? m_orbitSocket.Resolve(world,p) : m_attached.Resolve(world,p);
    }
    float GetLength() const { return m_length; }
    static constexpr float MaximumRange = 65.0f;
private:
    friend class GameDebugUI;
    friend class GameTuning;
    AttackDebugInfo m_attackDebug;
    float m_hitRadiusScale=1.f, m_damageBase=10.f, m_damageSpeedFactor=1.4f, m_damageSpeedCap=50.f;
    float m_exitDuration = .4f;
    float m_orbitTurnDegrees = 42.971835f;
    float m_manualOrbitTurnDegrees = 200.53523f;
    void ClearWire();
    void BeginExit(CombatAttackResult result);
    void UpdateAttackApproach(const PhysicsWorld& world, const DirectX::XMFLOAT3& player, Rigidbody& body, float dt);
    CombatAction m_action = CombatAction::LockOn;
    CombatAttackResult m_lastResult = CombatAttackResult::None;
    CombatTargetPart m_attackPart{};
    DirectX::XMFLOAT3 m_passOffset{}, m_passForward{}, m_attackPreviousTarget{};
    float m_actionTime = 0, m_hitFlash = 0;
    unsigned m_hitCount = 0;
    bool m_attackReturnRequested = false;
    float m_returnOrbitRadius = 0, m_returnDistanceOffset = 0;
    bool m_attackStep = false;
    bool m_attackClosing = false;
    float m_attackStepSeconds = 0;
    CombatHit m_lastHit{};
    CombatTargetPart m_selected{}, m_attached{};
    CombatTargetPart m_orbitSocket{};
    bool m_enemyOrbitWire=true;
    DirectX::XMFLOAT3 m_previousAnchor{};
    bool m_hasPreviousAnchor = false;
    bool m_beginOrbit = false;
    float m_orbitSign = 1, m_orbitHeightOffset = 0;
    float m_length = 0, m_horizontal = 0, m_vertical = 0;
    float m_minimumOrbitDistance = 12.0f;
    bool m_environmentPositioning = false, m_positioningRequested = false;
    float m_distanceInput = 0.0f, m_distanceOffset = 0.0f;
    float m_positioningMaximumDistance = 60.0f;
    float m_positioningDistanceSpeed = 12.0f;
};
