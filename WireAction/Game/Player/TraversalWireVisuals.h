#pragma once
#include "../../Engine/Graphics/WireGeometry.h"
#include "../../Engine/Physics/PhysicsWorld.h"
#include <array>
#include <cstdint>
#include <optional>

class DualWireActionController;

// Render contacts only. Neither the anchor markers nor physics read these endpoints.
class TraversalWireVisuals
{
public:
    struct View
    {
        std::array<DirectX::XMFLOAT3,2> nozzles;
        DirectX::XMFLOAT3 eye, forward;
        DirectX::XMFLOAT4X4 viewProjection{}; // Final render camera, sampled only when choosing a new contact.
    };
    void BeginNormalCast(DirectX::XMFLOAT3 waist, float verticalSpeed, bool groundLaunch);
    void BeginSwingCast(DirectX::XMFLOAT3 waist);
    void BeginReel();
    void AdvanceCast(float dt);
    void PullTaut(float strength = 1.f);
    void UpdateTurn(DirectX::XMFLOAT3 velocity, float dt);
    void Append(std::vector<WireSegment>& wires, const DualWireActionController& traversal,
        const PhysicsWorld& world, ColliderId player, DirectX::XMFLOAT3 waist,
        DirectX::XMFLOAT3 right, DirectX::XMFLOAT3 forward, bool showColors, const View& view);
private:
    std::array<std::optional<WireSegment>,2> m_lastDrawn{};
    std::optional<float> m_reelAge;
    void AppendReel(std::vector<WireSegment>& wires, const View& view, DirectX::XMFLOAT3 right);
    enum class CastPhase { Air, Ground, Swing };
    struct Cast
    {
        DirectX::XMFLOAT3 origin;
        float minTravelSeconds, maxTravelSeconds;
        CastPhase phase;
        float elapsed = 0.f;
        float flightRate = 1.f;
        std::optional<float> loadAge;
        float strength = 0.f;
        bool loadDrawn = false;
    };
    std::optional<Cast> m_cast;
    struct Arrival
    {
        bool pending = false;
        float age = WireSegment::FlashSeconds;
        bool originalContact = false;
        float depthRatio = 0.f;
    };
    bool ShapeCast(WireSegment& wire, DirectX::FXMVECTOR outward, DirectX::FXMVECTOR forward,
                   Arrival& arrival, const View& view) const;
    std::array<Arrival,2> m_arrival{};
    struct Contact
    {
        ColliderId id = InvalidColliderId;
        DirectX::XMFLOAT3 local{};
        void Set(const PhysicsWorld& world, ColliderId collider, DirectX::XMFLOAT3 point);
        bool Resolve(const PhysicsWorld& world, DirectX::XMFLOAT3& point) const;
    };
    // Physical endpoints come directly from traversal. Only the other visual needs caching.
    Contact m_companion{};
    std::optional<DirectX::XMFLOAT3> m_openEnd;
    int m_companionSide = -1;
    std::array<std::uint64_t,2> m_revision{};
    enum class ContactMode { Normal, Bridge, Pillar };
    ContactMode m_contactMode = ContactMode::Normal;
    bool m_hasHeading = false;
    float m_heading = 0.f, m_turn = 0.f;
};
