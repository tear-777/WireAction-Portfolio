#pragma once

#include "PortCityLayout.h"
#include "../../Engine/Physics/PhysicsWorld.h"
#include <cstdint>
#include <span>

// The scene updates traffic before it picks wire targets. Render poses and
// collision boxes share one clock, and collider IDs last for the entire run.
class PortTraffic final
{
public:
    explicit PortTraffic(PhysicsWorld& world) : m_world(world) {}
    ~PortTraffic();
    PortTraffic(const PortTraffic&) = delete;
    PortTraffic& operator=(const PortTraffic&) = delete;

    static constexpr float PlumeRadius = 14.f;
    static constexpr float PlumeHeight = 50.f; // Upper wisps fade above the lift zone.
    static constexpr float LiftHeight = .78f * PlumeHeight;
    // Sample the same analytic course for physics and for the trail behind the ship.
    static PortPlacement SampleShip(size_t index, double elapsedSeconds);
    static DirectX::XMFLOAT3 FanPosition(const PortPlacement& ship);
    float ElapsedSeconds() const { return static_cast<float>(m_elapsed); }
    // One presentation cue per crossing. Only vertical speed is affected.
    bool ApplyUpdraft(DirectX::XMFLOAT3 feet, float& upwardSpeed);
    // A wire released during the climb must not cap height gained from the fan.
    bool RisingOnWind() const { return m_windRise && m_elapsed-m_entryTime < 2.0; }
    void ResetUpdraft();
    float GustStrength() const;
    bool Initialize();
    void Update(float seconds);
    std::span<const PortPlacement> MovingShips() const { return m_moving; }

private:
    static constexpr float PulseSeconds = .66f;
    struct MovingPart
    {
        ColliderId id;
        size_t ship;
        OrientedBoundingBox local;
    };
    PhysicsWorld& m_world;
    std::vector<ColliderId> m_ids;
    std::vector<MovingPart> m_parts;
    std::vector<PortPlacement> m_moving;
    double m_elapsed = 0;
    size_t m_activeFan = SIZE_MAX;
    double m_entryTime = 0;
    float m_entrySpeed = 0;
    bool m_windRise = false;
};
