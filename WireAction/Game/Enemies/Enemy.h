#pragma once

#include <DirectXMath.h>
#include <array>

#include "../../Engine/Physics/PhysicsWorld.h"
#include "../../Engine/Scene/GameObject.h"
#include "../../Engine/Graphics/Model.h"
#include "EnemyHealth.h"
#include "../Player/CombatController.h"

/**
 * @brief 敵の基本クラスです。
 *
 * 現在は位置、当たり判定、ターゲット判定を管理します。
 * 人型モデルをアニメーション描画します。見た目と戦闘用の当たり判定は独立しています。
 */
class CombatPresentation;
class Enemy final : public GameObject
{
public:
    void DrawLockOutline(CombatPresentation& presentation, const Camera& camera) const;
    static constexpr unsigned PartCount = 5;
    void AdvanceAnimation(float seconds);
    void SetAnimationEnabled(bool enabled);
    bool IsAnimationEnabled() const { return m_animationEnabled; }
    void SetAnimationPlaying(bool playing) { m_animationPlaying=playing; }
    bool IsAnimationPlaying() const { return m_animationPlaying; }
    void SetAnimationSpeed(float speed);
    float GetAnimationSpeed() const { return m_animationSpeed; }
    double GetAnimationTime() const { return m_animationTime; }
    double GetAnimationDuration() const { return m_visual.GetAnimationDuration(0); }
    void RestartAnimation();
    CombatTargetPart GetTargetPart(unsigned part) const;
    static const char* GetPartName(unsigned part);
    float ApplyDamage(float damage);
    void Respawn();
    float GetHealth() const { return m_health.GetCurrent(); }
    float GetMaximumHealth() const { return EnemyHealth::Maximum; }
    bool IsDefeated() const { return m_health.IsDefeated(); }
    void SetEnabled(bool enabled);
    Enemy(
        PhysicsWorld& physicsWorld,
        const DirectX::XMFLOAT3& initialPosition,
        const DirectX::XMFLOAT3& halfExtents);

    bool Initialize() override;

    void Update(
        float deltaSeconds) override;

    void Draw(
        const Camera& camera) override;

    void Shutdown() override;

    /**
     * @brief 敵の位置を変更します。
     */
    void SetPosition(
        float x,
        float y,
        float z);

    /**
     * @brief 敵の現在位置を取得します。
     */
    const DirectX::XMFLOAT3&
        GetPosition() const;

    /**
     * @brief 敵のワールドAABBを取得します。
     */
    AxisAlignedBoundingBox
        GetWorldBounds() const;

    /**
     * @brief 敵のCollider IDを取得します。
     */
    ColliderId GetColliderId() const;

private:
    void UpdatePartPoses();
    bool ApplyAnimationPose();
    std::array<std::shared_ptr<CombatPartPose>,PartCount> m_partPoses;
    bool m_animationEnabled=true, m_animationPlaying=true;
    float m_animationSpeed=1.f;
    double m_animationTime=0;
    EnemyHealth m_health;
    Model m_visual;
    DirectX::XMFLOAT4X4 m_modelLocal{};
    /**
     * @brief Transformの位置をColliderへ反映します。
     */
    bool SynchronizeCollider();

    PhysicsWorld* m_physicsWorld =
        nullptr;

    DirectX::XMFLOAT3 m_initialPosition
    {
        0.0f,
        0.0f,
        0.0f
    };

    DirectX::XMFLOAT3 m_halfExtents
    {
        0.5f,
        1.0f,
        0.5f
    };

    ColliderId m_colliderId =
        InvalidColliderId;
};
