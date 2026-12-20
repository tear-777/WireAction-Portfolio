#pragma once

#include <DirectXMath.h>

class Camera;
class Input;
class Rigidbody;

/**
 * @brief ガスを消費する空中ブーストを管理します。
 */
class GasBoostController
{
public:
    /**
     * @brief ブースト入力と方向を取得します。
     *
     * @param canBoost
     * ワイヤー接続中など、ブースト可能な状態かどうか。
     */
    void UpdateInput(
        const Input& input,
        const Camera& camera,
        bool canBoost,
        bool combatMovement = false,
        bool orbitMovement = false);

    /**
     * @brief ブースト力、ガス消費、回復を更新します。
     */
    void FixedUpdate(
        Rigidbody& rigidbody,
        float fixedDeltaSeconds);

    /**
     * @brief ガスを最大量へ戻します。
     */
    void Reset();

    bool IsBoosting() const;

    bool ConsumeBoostStarted();

    float GetCurrentGas() const;
    float GetMaximumGas() const;

    /**
     * @brief 0～1のガス残量を返します。
     */
    float GetGasRatio() const;

    void SetBoostForce(
        float boostForce);

    void SetMaximumSpeed(
        float maximumSpeed);

    void SetMaximumGas(
        float maximumGas);

    void SetGasConsumptionRate(
        float consumptionPerSecond);

    void SetGasRecoveryRate(
        float recoveryPerSecond);

private:
    friend class GameDebugUI;
    friend class GameTuning;
    DirectX::XMFLOAT3 m_boostDirection
    {
        0.0f,
        0.0f,
        1.0f
    };
    DirectX::XMFLOAT3 m_cameraDirection{0.0f, 0.0f, 1.0f};
    float m_velocityWeight = 0.25f;
    bool m_combatMovement = false;
    bool m_orbitMovement = false;

    float m_boostForce = 30.0f;
    float m_upwardBiasDegrees = 3.0f;
    float m_maximumSpeed = 25.0f;

    float m_maximumGas = 100.0f;
    float m_currentGas = 100.0f;

    // 1秒間ブーストしたときに消費する量
    float m_gasConsumptionRate = 20.0f;

    // 地上で1秒間に回復する量
    float m_gasRecoveryRate = 15.0f;

    // このフレームでブーストが開始されたか
    bool m_boostStarted = false;

    bool m_boostInput = false;
    bool m_canBoost = false;
};
