#include "Rigidbody.h"

#include "../Scene/Transform.h"

bool Rigidbody::SetMass(
    float mass)
{
    constexpr float minimumMass =
        0.000001f;

    if (mass <= minimumMass)
    {
        return false;
    }

    m_mass = mass;

    return true;
}

float Rigidbody::GetMass() const
{
    return m_mass;
}

void Rigidbody::SetVelocity(
    float x,
    float y,
    float z)
{
    m_velocity =
    {
        x,
        y,
        z
    };
}

void Rigidbody::SetVelocity(
    const DirectX::XMFLOAT3& velocity)
{
    m_velocity = velocity;
}

const DirectX::XMFLOAT3&
Rigidbody::GetVelocity() const
{
    return m_velocity;
}

void Rigidbody::AddForce(
    float x,
    float y,
    float z)
{
    m_accumulatedForce.x += x;
    m_accumulatedForce.y += y;
    m_accumulatedForce.z += z;
}

void Rigidbody::AddForce(
    const DirectX::XMFLOAT3& force)
{
    AddForce(
        force.x,
        force.y,
        force.z);
}

void Rigidbody::AddImpulse(
    float x,
    float y,
    float z)
{
    m_velocity.x +=
        x / m_mass;

    m_velocity.y +=
        y / m_mass;

    m_velocity.z +=
        z / m_mass;
}

void Rigidbody::AddImpulse(
    const DirectX::XMFLOAT3& impulse)
{
    AddImpulse(
        impulse.x,
        impulse.y,
        impulse.z);
}

void Rigidbody::SetUseGravity(
    bool useGravity)
{
    m_useGravity = useGravity;
}

bool Rigidbody::IsUsingGravity() const
{
    return m_useGravity;
}

void Rigidbody::SetGravity(
    float x,
    float y,
    float z)
{
    m_gravity =
    {
        x,
        y,
        z
    };
}

const DirectX::XMFLOAT3&
Rigidbody::GetGravity() const
{
    return m_gravity;
}

void Rigidbody::SetKinematic(
    bool kinematic)
{
    m_kinematic = kinematic;

    if (m_kinematic)
    {
        m_velocity =
        {
            0.0f,
            0.0f,
            0.0f
        };

        ClearForces();
    }
}

bool Rigidbody::IsKinematic() const
{
    return m_kinematic;
}

void Rigidbody::SetGrounded(
    bool grounded)
{
    m_grounded = grounded;

    // 接地したときは下向き速度を止める
    if (m_grounded &&
        m_velocity.y < 0.0f)
    {
        m_velocity.y = 0.0f;
    }
}

bool Rigidbody::IsGrounded() const
{
    return m_grounded;
}

void Rigidbody::Integrate(
    Transform& transform,
    float deltaSeconds)
{
    if (deltaSeconds <= 0.0f)
    {
        ClearForces();
        return;
    }

    if (m_kinematic)
    {
        ClearForces();
        return;
    }

    const float inverseMass =
        1.0f /
        m_mass;

    DirectX::XMFLOAT3 acceleration
    {
        m_accumulatedForce.x *
            inverseMass,

        m_accumulatedForce.y *
            inverseMass,

        m_accumulatedForce.z *
            inverseMass
    };

    if (m_useGravity)
    {
        acceleration.x +=
            m_gravity.x;

        acceleration.y +=
            m_gravity.y;

        acceleration.z +=
            m_gravity.z;
    }

    // Semi-Implicit Euler
    // 先に速度を更新
    m_velocity.x +=
        acceleration.x *
        deltaSeconds;

    m_velocity.y +=
        acceleration.y *
        deltaSeconds;

    m_velocity.z +=
        acceleration.z *
        deltaSeconds;

    // 更新後の速度で位置を変更
    transform.Translate(
        m_velocity.x *
        deltaSeconds,

        m_velocity.y *
        deltaSeconds,

        m_velocity.z *
        deltaSeconds);

    ClearForces();
}

void Rigidbody::ClearForces()
{
    m_accumulatedForce =
    {
        0.0f,
        0.0f,
        0.0f
    };
}