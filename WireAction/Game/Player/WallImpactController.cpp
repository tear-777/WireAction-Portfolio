#include "WallImpactController.h"
#include <algorithm>

void WallImpactController::Reset()
{
    m_state = WallImpactState::None;
    m_normal = {};
    m_buffer = m_remaining = m_recovery = 0.0f;
}

void WallImpactController::BufferJump()
{
    if (m_state != WallImpactState::KickHold && m_recovery <= 0.0f)
        m_buffer = inputBuffer;
}

void WallImpactController::BeginImpact(const DirectX::XMFLOAT3& normal)
{
    if (BlocksWireInput()) return;
    m_normal = normal;
    m_state = WallImpactState::Pending;
    m_remaining = afterImpactWindow;
}

WallImpactAction WallImpactController::Advance(float dt, bool grounded, bool attached)
{
    if (dt <= 0.0f) return WallImpactAction::None;
    m_recovery = (std::max)(0.0f, m_recovery - dt);
    WallImpactAction action = WallImpactAction::None;
    if (IsHoldingWire() && (grounded || !attached))
    {
        // 着地やリスポーンに壁キックを持ち越さない。
        action = WallImpactAction::Detach;
    }
    else if (m_state == WallImpactState::Pending)
    {
        if (m_buffer > 0.0f)
        {
            m_buffer = 0.0f;
            m_state = WallImpactState::KickHold;
            m_remaining = wireHoldTime;
            return WallImpactAction::Kick;
        }
        m_remaining -= dt;
        if (m_remaining <= 0.000001f) action = WallImpactAction::Failure;
    }
    else if (m_state == WallImpactState::KickHold)
    {
        m_remaining -= dt;
        if (m_remaining <= 0.000001f) action = WallImpactAction::Detach;
    }
    if (action != WallImpactAction::None)
    {
        m_state = WallImpactState::None;
        m_buffer = 0.0f;
        m_recovery = recoveryTime;
    }
    m_buffer = (std::max)(0.0f, m_buffer - dt);
    return action;
}

void WallImpactController::ApplyVelocity(
    DirectX::XMFLOAT3& velocity, WallImpactAction action) const
{
    if (action != WallImpactAction::Kick && action != WallImpactAction::Failure) return;
    const auto normal = DirectX::XMVector3Normalize(DirectX::XMLoadFloat3(&m_normal));
    auto v = DirectX::XMLoadFloat3(&velocity);
    const float inward = DirectX::XMVectorGetX(DirectX::XMVector3Dot(v, normal));
    v = DirectX::XMVectorSubtract(v, DirectX::XMVectorScale(normal, (std::min)(inward, 0.0f)));
    if (action == WallImpactAction::Failure)
        v = DirectX::XMVectorScale(v, std::clamp(failureSpeedRetention, 0.0f, 1.0f));
    else
        v = DirectX::XMVectorSetY(v, (std::max)(DirectX::XMVectorGetY(v), kickUpSpeed));
    const float away = action == WallImpactAction::Kick ? kickAwaySpeed : separationSpeed;
    const float currentAway = DirectX::XMVectorGetX(DirectX::XMVector3Dot(v, normal));
    v = DirectX::XMVectorAdd(v, DirectX::XMVectorScale(normal, (std::max)(0.0f, away - currentAway)));
    DirectX::XMStoreFloat3(&velocity, v);
}
