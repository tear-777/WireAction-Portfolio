#pragma once

#include "WireLoadFrame.h"
#include <algorithm>
#include <cmath>

// 通常飛行と橋の跳躍。支点を張り直しても、同じ上昇中に次の跳躍は許可しない。
class WireSwingJump
{
public:
    struct Boost {
        float forward, upward, window;
    };

    bool Available() const { return m_phase == Phase::Ready; }
    bool ProtectsTakeoff() const { return m_climbDelay > 0.f; }

    void Update(float dt, float height, float verticalSpeed, bool grounded, bool loaded)
    {
        if (grounded) {
            *this = {};
            return;
        }
        m_climbDelay = (std::max)(0.f, m_climbDelay - dt);
        // 頂点で再び水平を向いた時に、弧の底と取り違えない。
        if (!loaded) m_riseTime = 0.f;
        else if (verticalSpeed < -2.f) m_riseTime = (std::max)(0.f, m_riseTime - 2.f * dt);
        else if (verticalSpeed > 0.f) m_riseTime = (std::min)(LateRise, m_riseTime + dt);

        if (m_phase == Phase::AwaitingRise) {
            m_turnHeight = (std::min)(m_turnHeight, height);
            if (verticalSpeed > 0.f && height >= m_turnHeight + 1.f)
                m_phase = Phase::Rising;
        }
        if (m_phase == Phase::Rising) {
            m_turnHeight = (std::max)(m_turnHeight, height);
            if (verticalSpeed < -2.f && height < m_turnHeight - 2.f)
                m_phase = Phase::Ready;
        }
    }

    // 橋の下で先行入力した場合も、押した時点の弧の位置で強さを決める。
    Boost SampleBoost(const DirectX::XMFLOAT3& velocity) const
    {
        const float horizontal = std::hypot(velocity.x, velocity.z);
        const float pitch = DirectX::XMConvertToDegrees(std::atan2(velocity.y, horizontal));
        // 落下速度だけで加速量を稼げないよう、水平速度で勢いを評価する。
        const float speed = Smooth(6.f, 32.f, horizontal);
        const float rising = Smooth(0.f, 16.f, pitch);
        const float window = Smooth(-25.f, -4.f, pitch) * (1.f - Smooth(25.f, 48.f, pitch))
            * (1.f - Smooth(.30f, LateRise, m_riseTime));
        const float strength = .35f + .65f * window;
        const float forwardGain = strength * (1.f + speed * (4.f - 2.75f * rising));
        const float upwardGain = strength * (4.5f + speed * (2.5f + 3.5f * rising));
        return {forwardGain, upwardGain, window};
    }

    WireRelease Begin(DirectX::XMFLOAT3 velocity, float height, float diveCredit,
                      std::optional<Boost> bridgeBoost = std::nullopt)
    {
        const auto boost = bridgeBoost ? *bridgeBoost : SampleBoost(velocity);
        // 橋では弧の底で既に42 m/s近くに達する。出口にも加速の余地を残す。
        const float forwardLimit = bridgeBoost ? 46.f : 38.f;
        const float upwardLimit = bridgeBoost ? 24.f : 18.f;
        const float horizontal = std::hypot(velocity.x, velocity.z);
        // 既に得ている上昇や加速は残し、足す分だけを制限する。
        const float addedForward = horizontal > .1f ? std::clamp(forwardLimit - horizontal, 0.f, boost.forward) : 0.f;
        if (horizontal > .1f) {
            const float scale = 1.f + addedForward / horizontal;
            velocity.x *= scale;
            velocity.z *= scale;
        }
        const float addedUp = std::clamp(upwardLimit - velocity.y, 0.f, boost.upward);
        velocity.y += addedUp;

        m_phase = Phase::AwaitingRise;
        m_turnHeight = height;
        m_climbDelay = .25f;
        const float extraRise = 4.f * boost.window * std::clamp(addedUp / 9.f, 0.f, 1.f);
        const auto arc = bridgeBoost ? WireRelease::Arc::Bridge : WireRelease::Arc::None;
        // 速度上限で加算できなかった時にも、入力が成立したことは小さく伝える。
        const float strength = std::lerp(.25f, 1.f, Smooth(0.f, 10.5f, std::hypot(addedForward, addedUp)));
        return {velocity, height, arc, diveCredit, extraRise, strength};
    }

private:
    static float Smooth(float start, float end, float value)
    {
        const float t = std::clamp((value - start) / (end - start), 0.f, 1.f);
        return t * t * (3.f - 2.f * t);
    }

    static constexpr float LateRise = .65f;
    enum class Phase { Ready, AwaitingRise, Rising };
    Phase m_phase = Phase::Ready;
    float m_turnHeight = 0.f;
    float m_riseTime = 0.f;
    float m_climbDelay = 0.f;
};
