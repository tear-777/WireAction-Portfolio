#include "GasBoostController.h"

#include <algorithm>
#include <cmath>
#include <DirectXMath.h>
#include <Windows.h>

#include "../../Engine/Graphics/Camera.h"
#include "../../Engine/Input/Input.h"
#include "../../Engine/Physics/Rigidbody.h"

void GasBoostController::UpdateInput(
    const Input& input,
    const Camera& camera,
    bool canBoost,
    bool combatMovement,
    bool orbitMovement)
{
    m_combatMovement = combatMovement;
    m_orbitMovement = orbitMovement;
    // 入力更新前のブースト状態を保存
    const bool wasBoosting =
        IsBoosting();

    // カメラが向いている方向を保存
    m_cameraDirection =
        camera.GetForwardDirection();

    m_canBoost =
        canBoost;

    // ワイヤー接続中かつガスが残っている場合だけShift入力を受け付ける
    m_boostInput =
        m_canBoost &&
        m_currentGas > 0.0f &&
        input.IsKeyDown(
            VK_SHIFT);

    const bool isBoosting =
        IsBoosting();

    // 押し始めた瞬間だけtrueにする
    m_boostStarted =
        !wasBoosting &&
        isBoosting;
}

void GasBoostController::FixedUpdate(
    Rigidbody& rigidbody,
    float fixedDeltaSeconds)
{
    if (fixedDeltaSeconds <= 0.0f)
    {
        return;
    }

    // -----------------------------------------
    // ガスブースト
    // -----------------------------------------

    if (m_boostInput &&
        m_currentGas > 0.0f)
    {
        using namespace DirectX;
        // Read after air steering, on every physics step (not once per render frame).
        const auto velocity = rigidbody.GetVelocity();
        const auto vector = XMLoadFloat3(&velocity);
        const float speed = XMVectorGetX(XMVector3Length(vector));
        const auto cameraDirection = XMLoadFloat3(&m_cameraDirection);
        const auto velocityDirection = speed > 0.000001f ? XMVectorScale(vector, 1.0f / speed) : cameraDirection;
        // Below speed 1 use the camera; blend into the configured ratio by speed 2.
        const float weight = (m_combatMovement ? 0.75f : m_velocityWeight) *
            std::clamp(speed - 1.0f, 0.0f, 1.0f);
        auto direction = XMVectorLerp(cameraDirection, velocityDirection, weight);
        // Orbit steering already supplies the travel direction before this step.
        // Manual camera dragging must not steer combat orbit acceleration.
        if (m_orbitMovement)
            direction = speed > 0.000001f ? velocityDirection : XMVectorSet(0, 0, 1, 0);
        if (XMVectorGetX(XMVector3LengthSq(direction)) < 0.000001f)
            direction = cameraDirection; // Resolve a 50/50 cancellation toward the player's aim.
        XMStoreFloat3(&m_boostDirection, XMVector3Normalize(direction));
        const float horizontal = std::hypot(m_boostDirection.x, m_boostDirection.z);
        const float yaw = horizontal > 0.000001f ? std::atan2(m_boostDirection.x, m_boostDirection.z) :
            std::atan2(m_cameraDirection.x, m_cameraDirection.z);
        const float pitch = (std::min)(XM_PIDIV2, std::atan2(m_boostDirection.y, horizontal) +
            XMConvertToRadians(m_upwardBiasDegrees));
        m_boostDirection = {std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)};

        // Limit only this boost's contribution. Never clamp existing velocity.
        const float room = (std::max)(0.0f, m_maximumSpeed - speed);
        const float fadeRange = (std::max)(0.001f, m_maximumSpeed * 0.2f);
        const float fade = std::clamp(room / fadeRange, 0.0f, 1.0f);
        const float force = (std::min)(m_boostForce * fade,
            room * rigidbody.GetMass() / fixedDeltaSeconds);
        XMFLOAT3 boostForce{};
        XMStoreFloat3(&boostForce, XMVectorScale(XMLoadFloat3(&m_boostDirection), force));
        rigidbody.AddForce(boostForce);

        m_currentGas -=
            m_gasConsumptionRate *
            fixedDeltaSeconds;

        m_currentGas =
            (std::max)(
                m_currentGas,
                0.0f);
    }
    else if (rigidbody.IsGrounded())
    {
        // 地上かつブーストしていない場合に回復
        m_currentGas +=
            m_gasRecoveryRate *
            fixedDeltaSeconds;

        m_currentGas =
            (std::min)(
                m_currentGas,
                m_maximumGas);
    }

    // ガスがなくなったらブースト状態を解除
    if (m_currentGas <= 0.0f)
    {
        m_boostInput = false;
    }
}

void GasBoostController::Reset()
{
    m_combatMovement = false;
    m_orbitMovement = false;
    m_currentGas = m_maximumGas;

    m_boostInput = false;

    m_canBoost = false;

    m_boostStarted = false;
}

bool GasBoostController::IsBoosting() const
{
    return
        m_boostInput &&
        m_currentGas > 0.0f;
}

bool GasBoostController::ConsumeBoostStarted()
{
    const bool boostStarted =
        m_boostStarted;

    // 一度取得したら通知を消す
    m_boostStarted =
        false;

    return boostStarted;
}

float GasBoostController::GetCurrentGas() const
{
    return m_currentGas;
}

float GasBoostController::GetMaximumGas() const
{
    return m_maximumGas;
}

float GasBoostController::GetGasRatio() const
{
    if (m_maximumGas <= 0.0f)
    {
        return 0.0f;
    }

    return std::clamp(
        m_currentGas /
        m_maximumGas,
        0.0f,
        1.0f);
}

void GasBoostController::SetBoostForce(
    float boostForce)
{
    if (boostForce >= 0.0f)
    {
        m_boostForce =
            boostForce;
    }
}

void GasBoostController::SetMaximumSpeed(
    float maximumSpeed)
{
    if (maximumSpeed > 0.0f)
    {
        m_maximumSpeed =
            maximumSpeed;
    }
}

void GasBoostController::SetMaximumGas(
    float maximumGas)
{
    if (maximumGas <= 0.0f)
    {
        return;
    }

    m_maximumGas =
        maximumGas;

    m_currentGas =
        (std::min)(
            m_currentGas,
            m_maximumGas);
}

void GasBoostController::SetGasConsumptionRate(
    float consumptionPerSecond)
{
    if (consumptionPerSecond >= 0.0f)
    {
        m_gasConsumptionRate =
            consumptionPerSecond;
    }
}

void GasBoostController::SetGasRecoveryRate(
    float recoveryPerSecond)
{
    if (recoveryPerSecond >= 0.0f)
    {
        m_gasRecoveryRate =
            recoveryPerSecond;
    }
}
