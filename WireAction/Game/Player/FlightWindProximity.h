#pragma once

#include "../../Engine/Physics/PhysicsWorld.h"
#include <algorithm>
#include <cmath>
#include <optional>
#include <span>

struct FlightWindProximitySettings
{
    bool enabled = true;
    float sideDistance = 12.f, groundDistance = 9.f, overheadDistance = 36.f;
    float sideGain = .65f, groundGain = .70f, overheadGain = .85f;
    float openHeight = 45.f, openReduction = .30f;
    float bridgeSoundGain = .85f;
    float fadeSeconds = .16f;
};

// Presentation only. Measure from the player, in the final camera's left/right frame.
class FlightWindProximity
{
public:
    struct Surroundings
    {
        const PhysicsWorld& world;
        ColliderId player;
        std::span<const ColliderId> bridgeDecks;
        std::optional<float> waterLevel;
    };

    // Signed changes to the base wind, ordered left, right, bottom, top.
    DirectX::XMFLOAT4 Edges() const { return m_edges; }
    float BridgeGust() const { return m_bridgeGust; }

    void Update(const FlightWindProximitySettings& settings, const Surroundings& scene,
        const DirectX::XMFLOAT3& feet, DirectX::XMFLOAT3 right, float airspeed, float dt)
    {
        if (!settings.enabled || airspeed <= .001f) {
            *this = {};
            return;
        }
        if (dt <= 0.f) return;
        DirectX::XMFLOAT4 target{};
        bool underBridge = false;
        float overhead = 0.f;
        if (airspeed > 10.f) {
            const float width = std::hypot(right.x, right.z);
            right = width > .001f ? DirectX::XMFLOAT3{right.x / width, 0, right.z / width}
                                  : DirectX::XMFLOAT3{1, 0, 0};
            constexpr float waist = .65f;
            const DirectX::XMFLOAT3 origin{feet.x, feet.y + waist, feet.z};
            auto probe = [&](DirectX::XMFLOAT3 direction, float range) {
                PhysicsRaycastHit hit{};
                if (!scene.world.Raycast({origin, direction}, range, hit, scene.player,
                    ToCollisionMask(CollisionLayer::World)))
                    hit.collision.distance = range;
                return hit;
            };
            const auto side = [&](float sign) {
                const auto wall = probe({sign * right.x, 0, sign * right.z}, settings.sideDistance);
                return Near(wall.collision.distance, settings.sideDistance);
            };
            const float heightRange = (std::max)(settings.openHeight, settings.groundDistance);
            float height = probe({0,-1,0}, heightRange + waist).collision.distance - waist;
            if (scene.waterLevel) height = (std::min)(height, feet.y - *scene.waterLevel);
            const auto ceiling = probe({0,1,0}, settings.overheadDistance);
            overhead = Near(ceiling.collision.distance, settings.overheadDistance);
            underBridge = ceiling.colliderId != InvalidColliderId &&
                std::find(scene.bridgeDecks.begin(), scene.bridgeDecks.end(), ceiling.colliderId) != scene.bridgeDecks.end();

            const float ground = Near(height, settings.groundDistance);
            const float open = settings.openReduction *
                Smooth((height - .5f * settings.openHeight) / (.5f * settings.openHeight));
            // Passing a tower at altitude must leave the sky on the opposite edge quiet.
            const auto edge = [open](float proximity, float gain) {
                return proximity * gain - (1.f - proximity) * open;
            };
            target = {edge(side(-1.f), settings.sideGain), edge(side(1.f), settings.sideGain),
                      edge(ground, settings.groundGain), edge(overhead, settings.overheadGain)};
        }
        const float attack = -std::expm1(-dt / .045f);
        const float release = -std::expm1(-dt / settings.fadeSeconds);
        auto approach = [&](float& value, float goal) {
            value += (goal - value) * (goal > value ? attack : release);
        };
        approach(m_edges.x, target.x);
        approach(m_edges.y, target.y);
        approach(m_edges.z, target.z);
        approach(m_edges.w, target.w);

        // Swell the existing fast wind loop once per crossing. Brief gaps at the
        // edge of a deck must not restart the sound or sustain it while hovering.
        if (underBridge && !m_underBridge && m_gustAge >= .45f) {
            m_gustAge = 0.f;
            m_entryStrength = overhead;
        }
        m_underBridge = underBridge;
        m_gustAge = (std::min)(m_gustAge + dt, .45f);
        m_bridgeGust = settings.bridgeSoundGain * m_entryStrength *
            Smooth(m_gustAge / .075f) * (1.f - Smooth((m_gustAge - .075f) / .32f));
    }

private:
    static float Smooth(float x)
    {
        x = std::clamp(x, 0.f, 1.f);
        return x * x * (3.f - 2.f * x);
    }
    static float Near(float distance, float range) { return Smooth(1.f - distance / range); }
    DirectX::XMFLOAT4 m_edges{};
    float m_bridgeGust = 0.f, m_entryStrength = 0.f, m_gustAge = .45f;
    bool m_underBridge = false;
};
