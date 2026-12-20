#pragma once
#include <DirectXMath.h>

enum class WallImpactState { None, Pending, KickHold };
enum class WallImpactAction { None, Kick, Failure, Detach };

// 入力は描画更新から予約し、状態・タイマーは固定更新だけで進める。
class WallImpactController
{
public:
    void Reset();
    void BufferJump();
    void BeginImpact(const DirectX::XMFLOAT3& normal);
    WallImpactAction Advance(float dt, bool grounded, bool attached);
    void ApplyVelocity(DirectX::XMFLOAT3& velocity, WallImpactAction action) const;
    bool IsHoldingWire() const { return m_state != WallImpactState::None; }
    bool IsKickActive() const { return m_state == WallImpactState::KickHold; }
    bool BlocksWireInput() const { return IsHoldingWire() || m_recovery > 0.0f; }
    WallImpactState GetState() const { return m_state; }

    float minimumHardImpactSpeed = 12.0f;
    float inputBuffer = 0.15f;
    float afterImpactWindow = 0.15f;
    float failureSpeedRetention = 0.25f;
    float separationSpeed = 1.5f;
    float kickUpSpeed = 10.0f;
    float kickAwaySpeed = 2.5f;
    float wireHoldTime = 0.15f;
    float recoveryTime = 0.25f;

private:
    WallImpactState m_state = WallImpactState::None;
    DirectX::XMFLOAT3 m_normal{};
    float m_buffer = 0.0f;
    float m_remaining = 0.0f;
    float m_recovery = 0.0f;
};
