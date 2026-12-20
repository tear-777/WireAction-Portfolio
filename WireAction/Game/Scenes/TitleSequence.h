#pragma once
#include "../Objects/PhysicsObject.h"
#include "../../Engine/Graphics/PlayerShadowRenderer.h"
#include "TitleDaylight.h"
#include "../../Engine/Graphics/WireRenderer.h"
#include "../../Engine/Graphics/ParticleRenderer.h"
#include <array>

class GameAudio;

class TitleSequence
{
public:
    enum class Phase { Arrival, Rooftop, Departure, Loading };
    explicit TitleSequence(GameAudio& audio) : m_audio(audio) {}
    bool Initialize();
    void Update(Camera& camera, float dt);
    void Draw(const Camera& camera);
    void FinishArrival();
    void Depart();
    Phase GetPhase() const { return m_phase; }
    float RooftopSeconds() const { return m_phase==Phase::Rooftop ? m_age : 0.f; }
    float WipeAmount() const;
private:
    void UpdateDust();
    DirectX::XMFLOAT3 BeltPosition() const;
    TitleFootContacts FootContacts() const;
    TitleActorDraw ActorDraw() const;
    GameAudio& m_audio;
    PhysicsObject m_actor{DirectX::XMFLOAT3{}};
    std::array<DirectX::XMFLOAT3,2> m_nozzles{};
    bool m_hasNozzles=false;
    TitleDaylight m_daylight;
    Mesh m_city;
    WireRenderer m_wires;
    ParticleRenderer m_particles;
    std::vector<GasParticle> m_dust,m_shafts;
    PlayerShadowRenderer m_shadow;
    std::vector<WireSegment> m_lines;
    WirePullTracker m_actorWireLoad;
    Phase m_phase=Phase::Arrival;
    float m_age=0.f;
    float m_departureLandingAge=0.f;
    float m_rooftopAmbienceAge=0.f;
    float m_lastIdleSample=-1.f;
};
