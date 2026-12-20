#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include "../Player/PlayerAnimationController.h"

#include "../../Engine/Graphics/Model.h"
#include "../../Engine/Physics/Rigidbody.h"
#include "../../Engine/Scene/GameObject.h"

/**
 * @brief ModelとRigidbodyを持つGameObjectです。
 */
class PhysicsObject final : public GameObject
{
public:
    void CaptureRenderHistory() { m_previousRenderPosition = GetPosition(); m_hasRenderHistory = true; }
    void ResetRenderHistory() { m_hasRenderHistory = false; m_renderPosition = GetPosition(); }
    void UpdatePlayerPose(float dt, float groundMoveSpeed, float clearance, const PlayerAnimationController::WireInput& wire) {
        const bool anticipating = wire.groundLaunch.IsActive();
        const auto& velocity = m_rigidbody.GetVelocity();
        const float planar = std::hypot(velocity.x, velocity.z);
        const float speedRatio = groundMoveSpeed > 0 ? planar / groundMoveSpeed : 0.f;
        PlayerFootPlant::Ground ground;
        const float height = m_bodyBounds.maximum.y - m_bodyBounds.minimum.y;
        if (anticipating) {
            // The wire controller brakes linearly to rest over the final step.
            ground = {GetRenderModelWorld(), m_renderPosition.y, .5f * planar * wire.groundLaunch.lastStepRemaining, height};
        }
        m_animation.Update(m_model, dt, {
            .grounded = m_rigidbody.IsGrounded(),
            .groundSpeedRatio = speedRatio,
            .verticalSpeed = velocity.y,
            .planarSpeed = planar,
            .surfaceClearance = clearance,
            .bodyYaw = GetTransform().GetRotation().y,
            .wire = wire,
            .footPlantGround = anticipating ? &ground : nullptr,
            .bodyHeight = height
        });
    }
    void PlayGroundLaunchPose() { m_animation.OnGroundLaunch(); }
    void PlayJumpPose() { m_animation.OnJump(); }
    void SetPerched(bool perched) { m_animation.SetPerched(perched); }
    void PlayWireReleasePose(const DirectX::XMFLOAT3& velocity) {
        if (m_rigidbody.IsGrounded()) return;
        m_animation.OnWireRelease(std::hypot(velocity.x, velocity.y, velocity.z), velocity.y > 0.f);
    }
    void PlaySwingJumpPose(const DirectX::XMFLOAT3& velocity, float strength) {
        if (m_rigidbody.IsGrounded()) return;
        m_animation.OnWireRelease(std::hypot(velocity.x, velocity.y, velocity.z), velocity.y > 0.f,
            std::clamp(strength, 0.f, 1.f));
    }
    void PlayLandingPose(float downwardSpeed) { m_animation.OnLanding(downwardSpeed); }
    const char* PlayerMotionName() const { return m_animation.MotionName(); }
    bool IsInWirePullPose() const { return m_animation.IsInWirePullPose(); }
    bool AssignPlayerClip(PlayerAnimationController::Motion motion, PlayerAnimationController::Clip clip) {
        return m_animation.AssignClip(motion, clip, m_model);
    }
    void RestartPlayerPose() { m_animation.Restart(); }
    void PrepareRender(float alpha);
    const DirectX::XMFLOAT3& GetRenderPosition() const { return m_renderPosition; }
    AxisAlignedBoundingBox GetRenderBounds() const;
    explicit PhysicsObject(const DirectX::XMFLOAT3& playerSpawn, PlayerVisualProfile profile = WireRunnerPlayer);
    DirectX::XMFLOAT3 GetRenderWaist() const;
    bool TryGetRenderWireNozzles(std::array<DirectX::XMFLOAT3, 2>& nozzles) const;
    const Model& GetRenderModel() const { return m_model; }
    Model& GetRenderModel() { return m_model; }
    const PlayerVisualProfile& GetVisualProfile() const { return m_profile; }
    DirectX::XMMATRIX GetRenderModelWorld() const;
    void SetLightDirection(DirectX::XMFLOAT3 ray) { m_lightDirection = ray; }
    void SetLightColors(DirectX::XMFLOAT4 key, DirectX::XMFLOAT4 fill)
    {
        m_lightColor = key;
        m_ambientColor = fill;
    }
    const DirectX::XMFLOAT3& GetLightDirection() const { return m_lightDirection; }
    PhysicsObject(
        std::wstring modelPath,
        std::wstring texturePath,
        const DirectX::XMFLOAT3& initialPosition);

    bool Initialize() override;

    void Update(
        float deltaSeconds) override;

    void FixedUpdate(
        float fixedDeltaSeconds) override;

    void Draw(
        const Camera& camera) override;

    void Shutdown() override;

    /**
     * @brief 現在の位置を取得します。
     */
    const DirectX::XMFLOAT3&
        GetPosition() const;

    /**
     * @brief 位置を設定します。
     */
    void SetPosition(
        float x,
        float y,
        float z);

    /**
     * @brief Rigidbodyを取得します。
     */
    Rigidbody& GetRigidbody();
    const Rigidbody& GetRigidbody() const;

    /**
     * @brief ワールド座標のAABBを取得します。
     */
    AxisAlignedBoundingBox
        GetWorldBounds() const;

    /**
     * @brief ワールド座標のOBBを取得します。
     */
    OrientedBoundingBox
        GetOrientedBounds() const;

private:
    DirectX::XMMATRIX GetRenderBodyWorld() const;
    DirectX::XMFLOAT3 m_previousRenderPosition{};
    DirectX::XMFLOAT3 m_renderPosition{};
    bool m_hasRenderHistory = false;
    bool m_renderPrepared = false;
    std::wstring m_modelPath;
    std::wstring m_texturePath;

    DirectX::XMFLOAT3 m_initialPosition;

    bool m_usePlayerModel = false;
    PlayerVisualProfile m_profile{};
    AxisAlignedBoundingBox m_bodyBounds{};
    DirectX::XMFLOAT4X4 m_modelLocal{};
    PlayerAnimationController m_animation;
    Model m_model;
    DirectX::XMFLOAT3 m_lightDirection{.5f,-1.f,.5f};
    DirectX::XMFLOAT4 m_lightColor{1,1,1,1}, m_ambientColor{.2f,.2f,.25f,1};
    Rigidbody m_rigidbody;
};
