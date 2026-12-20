#pragma once
#include "../../Engine/Graphics/ParticleRenderer.h"
#include <cstdint>
// Visual only: never writes movement, camera or fuel state.
class GasParticleSystem
{
public:
    void Update(float dt, const DirectX::XMFLOAT3& waist, const DirectX::XMFLOAT3& forward,
        const DirectX::XMFLOAT3& right, const DirectX::XMFLOAT3& velocity, float intensity);
    void Clear();
    const std::vector<GasParticle>& GetParticles() const { return m_particles; }
private:
    friend class GameDebugUI;
    friend class GameTuning;
    bool m_enabled=true, m_hasPrevious=false;
    float m_rate=90.f, m_lifetime=.26f, m_size=.22f, m_opacity=.48f;
    float m_nozzleSpacing=.38f, m_nozzleHeight=-.12f, m_exhaustSpeed=7.f;
    float m_emission=0;
    DirectX::XMFLOAT3 m_previousWaist{},m_previousForward{},m_previousRight{};
    std::uint32_t m_random=1234567;
    float Random();
    std::vector<GasParticle> m_particles;
};
