#pragma once

#include "../../Engine/Assets/SkeletalAnimation.h"
#include "PlayerStridePose.h"
#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

class PlayerFootPlant
{
public:
    struct Ground {
        DirectX::XMMATRIX modelWorld;
        float surfaceY;
        float remainingTravel = 0.f; // Deceleration distance in world units.
        float bodyHeight = 0.f;
    };
    void Bind(std::span<const TwoBoneContact> rig)
    {
        m_rig = rig;
        m_feet.resize(rig.size());
        Reset();
    }
    void Reset() { m_holding = false; m_support.reset(); m_releaseTime = releaseDuration; m_settleTime = 0.f; }
    bool NeedsUpdate(bool hold) const
    {
        return !m_rig.empty() && (m_support.has_value() || hold != m_holding ||
            (hold && m_settleTime < settleDuration) || (!hold && m_releaseTime < releaseDuration));
    }

    // Idle only adjusts the skeleton. Keep the soles at their neutral local
    // contacts without latching world-space anchors from the launch step.
    void ApplyIdle(SkeletalAnimation& skeleton, float weight) const
    {
        using namespace DirectX;
        for (const auto& foot : m_rig) {
            XMFLOAT3 toe{}, normal{}, correction{};
            if (!skeleton.GetSocket(foot.end.c_str(), foot.bindPoint, {0,1,0}, toe, normal)) continue;
            XMStoreFloat3(&correction, (XMLoadFloat3(&foot.bindPoint) - XMLoadFloat3(&toe))*weight);
            skeleton.OffsetContact(foot, correction);
        }
    }

    void ApplyStride(SkeletalAnimation& skeleton, const PlayerStridePose& stride, float height, float landing) const
    {
        if (stride.weight <= 0.f && landing <= 0.f) return;
        for (const auto& chain : m_rig) {
            const auto& step = chain.bindPoint.x > 0.f ? stride.left : stride.right;
            DirectX::XMFLOAT3 toe{}, up{};
            if (!skeleton.GetSocket(chain.end.c_str(), chain.bindPoint, {0,1,0}, toe, up)) continue;
            // Measure the actual tilted sole, including the belt and ankle rotations.
            // Leave the knee's authored recovery free above the clearance envelope.
            const float pitch = up.z;
            const float sole = (std::max)(.108f*pitch, -.028f*pitch);
            const float floor = chain.bindPoint.y + height * (step.lift * stride.weight + sole);
            const float lift = floor - toe.y;
            const float horizontal = stride.weight * step.support;
            skeleton.OffsetContact(chain, {
                (chain.bindPoint.x - toe.x) * horizontal,
                lift * std::clamp(landing + stride.weight * (lift > 0.f ? 1.f : step.contact), 0.f, 1.f),
                (chain.bindPoint.z + step.depth*height - toe.z) * horizontal
            });
        }
    }

    void Apply(SkeletalAnimation& skeleton, bool hold, float dt, const Ground* ground, bool seekSupport)
    {
        using namespace DirectX;
        if (!ground || (!seekSupport && !hold)) m_support.reset();
        if (ground && seekSupport && !m_support) FindSupport(skeleton, *ground);
        if (!hold && !m_support && !m_holding && m_releaseTime >= releaseDuration) return;
        if (hold || m_support) m_releaseTime = 0;
        else m_releaseTime = (std::min)(releaseDuration, m_releaseTime + dt);
        const float t = m_releaseTime / releaseDuration;
        const float remaining = 1.f - t*t*(3.f - 2.f*t);
        m_settleTime = hold && m_holding ? (std::min)(settleDuration, m_settleTime + dt) : 0.f;
        const float settle = m_settleTime / settleDuration;
        const float floorWeight = settle * settle * (3.f - 2.f * settle);
        const auto inverse = ground ? XMMatrixInverse(nullptr, ground->modelWorld) : XMMatrixIdentity();
        XMFLOAT3 supportTarget{};
        if (m_support) {
            XMStoreFloat3(&supportTarget, XMVector3TransformCoord(XMLoadFloat3(&m_worldAnchor), inverse));
        }
        for (size_t i = 0; i < m_rig.size(); ++i) {
            const auto& chain = m_rig[i];
            auto& foot = m_feet[i];
            DirectX::XMFLOAT3 toe{}, normal{};
            if (hold || m_support == i) {
                if (!skeleton.GetSocket(chain.end.c_str(), chain.bindPoint, {0,1,0}, toe, normal)) continue;
                if (m_support == i) foot.anchor = supportTarget;
                else if (!m_holding) foot.anchor = toe;
                auto target = XMLoadFloat3(&foot.anchor);
                if (hold && ground) {
                    if (!m_holding)
                        XMStoreFloat3(&foot.plantWorld, XMVector3TransformCoord(target, ground->modelWorld));
                    // After the wide step, settle vertically without dragging either sole sideways.
                    const float y = std::lerp(foot.plantWorld.y, ground->surfaceY, floorWeight);
                    target = XMVector3TransformCoord(XMVectorSetY(XMLoadFloat3(&foot.plantWorld), y), inverse);
                }
                XMStoreFloat3(&foot.offset, target - XMLoadFloat3(&toe));
            } else if (m_support) {
                foot.offset = {};
                continue;
            }
            // On takeoff, fade only the last correction. The toe follows the new flight pose immediately.
            using Limit = SkeletalAnimation::ContactLimit;
            skeleton.OffsetContact(chain, {foot.offset.x*remaining, foot.offset.y*remaining, foot.offset.z*remaining},
                hold && m_holding ? Limit::PreserveXZ : Limit::ClosestPoint);
            if (hold && !m_holding && ground && m_support == i) {
                // A long final step can put the old support beyond the leg's reach.
                // Plant where the solver actually stopped, so bending the knee
                // cannot pull the shoe back toward an unreachable earlier step.
                DirectX::XMFLOAT3 up{};
                if (skeleton.GetSocket(chain.end.c_str(), chain.bindPoint, {0,1,0}, foot.anchor, up))
                    XMStoreFloat3(&foot.plantWorld, XMVector3TransformCoord(XMLoadFloat3(&foot.anchor), ground->modelWorld));
            }
        }
        m_holding = hold;
    }

private:
    // Lock the first grounded toe. If both are within the contact band, take the lower one.
    void FindSupport(const SkeletalAnimation& skeleton, const Ground& ground)
    {
        using namespace DirectX;
        float lowest = ground.surfaceY + .01f;
        for (size_t i = 0; i < m_rig.size(); ++i) {
            const auto& chain = m_rig[i];
            XMFLOAT3 toe{}, normal{}, world{};
            if (!skeleton.GetSocket(chain.end.c_str(), chain.bindPoint, {0,1,0}, toe, normal)) continue;
            XMStoreFloat3(&world, XMVector3TransformCoord(XMLoadFloat3(&toe), ground.modelWorld));
            // A passing foot can already be on its way behind the body. Don't
            // latch it if finishing the step would leave it out of reach.
            if (ground.bodyHeight > 0.f) {
                const float scale = XMVectorGetX(XMVector3Length(ground.modelWorld.r[2]));
                const float behind = toe.z * scale + ground.remainingTravel;
                if (behind > .20f * ground.bodyHeight) continue;
            }
            if (world.y < lowest) {
                m_support = i;
                m_worldAnchor = world;
                lowest = world.y;
            }
        }
    }
    std::optional<size_t> m_support;
    DirectX::XMFLOAT3 m_worldAnchor{};
    struct Foot { DirectX::XMFLOAT3 anchor{}, offset{}, plantWorld{}; };
    static constexpr float settleDuration = .07f;
    float m_settleTime = 0.f;
    static constexpr float releaseDuration = .10f;
    std::span<const TwoBoneContact> m_rig;
    std::vector<Foot> m_feet;
    bool m_holding = false;
    float m_releaseTime = releaseDuration;
};
