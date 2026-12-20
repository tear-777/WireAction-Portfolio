#pragma once

#include <DirectXMath.h>

class Transform;

/**
 * @brief 物体の速度・力・重力を管理します。
 */
class Rigidbody
{
public:
    Rigidbody() = default;
    ~Rigidbody() = default;

    /**
     * @brief 質量を設定します。
     *
     * 0以下は設定できません。
     */
    bool SetMass(
        float mass);

    float GetMass() const;

    /**
     * @brief 現在の速度を設定します。
     */
    void SetVelocity(
        float x,
        float y,
        float z);

    void SetVelocity(
        const DirectX::XMFLOAT3& velocity);

    const DirectX::XMFLOAT3&
        GetVelocity() const;

    /**
     * @brief 継続的な力を追加します。
     *
     * 次のIntegrate()で使用された後に消去されます。
     */
    void AddForce(
        float x,
        float y,
        float z);

    void AddForce(
        const DirectX::XMFLOAT3& force);

    /**
     * @brief 瞬間的な力を速度へ加えます。
     */
    void AddImpulse(
        float x,
        float y,
        float z);

    void AddImpulse(
        const DirectX::XMFLOAT3& impulse);

    /**
     * @brief 重力の有効・無効を設定します。
     */
    void SetUseGravity(
        bool useGravity);

    bool IsUsingGravity() const;

    /**
     * @brief 重力加速度を設定します。
     */
    void SetGravity(
        float x,
        float y,
        float z);

    const DirectX::XMFLOAT3&
        GetGravity() const;

    /**
     * @brief Kinematic状態を設定します。
     *
     * Kinematicの場合は物理移動しません。
     */
    void SetKinematic(
        bool kinematic);

    bool IsKinematic() const;

    /**
     * @brief 接地状態を設定します。
     */
    void SetGrounded(
        bool grounded);

    bool IsGrounded() const;

    /**
     * @brief 速度と力をTransformへ反映します。
     */
    void Integrate(
        Transform& transform,
        float deltaSeconds);

    /**
     * @brief 現在蓄積されている力を消去します。
     */
    void ClearForces();

private:
    DirectX::XMFLOAT3 m_velocity
    {
        0.0f,
        0.0f,
        0.0f
    };

    DirectX::XMFLOAT3 m_accumulatedForce
    {
        0.0f,
        0.0f,
        0.0f
    };

    DirectX::XMFLOAT3 m_gravity
    {
        0.0f,
        -9.81f,
        0.0f
    };

    float m_mass = 1.0f;

    bool m_useGravity = true;
    bool m_kinematic = false;
    bool m_grounded = false;
};