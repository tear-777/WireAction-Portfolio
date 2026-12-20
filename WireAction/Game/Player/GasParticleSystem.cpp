#include "GasParticleSystem.h"
#include <algorithm>
#include <cmath>
using namespace DirectX;
float GasParticleSystem::Random()
{
    m_random=m_random*1664525u+1013904223u;
    return float(m_random>>8)/16777216.f;
}
void GasParticleSystem::Clear()
{
    m_particles.clear(); m_hasPrevious=false; m_emission=0;
}
void GasParticleSystem::Update(float dt,const XMFLOAT3& waist,const XMFLOAT3& forward,
    const XMFLOAT3& right,const XMFLOAT3& velocity,float intensity)
{
    if(!std::isfinite(dt) || dt<=0) return;
    if(!m_enabled) { Clear(); return; }
    const auto travel=XMVectorSubtract(XMLoadFloat3(&waist),XMLoadFloat3(&m_previousWaist));
    // No long ribbon across respawns, teleports, pauses or a debugger stall.
    if(dt>.15f || (m_hasPrevious && XMVectorGetX(XMVector3LengthSq(travel))>400.f))
    { Clear(); dt=(std::min)(dt,.033f); }
    if(!m_hasPrevious) { m_previousWaist=waist;m_previousForward=forward;m_previousRight=right;m_hasPrevious=true; }
    auto advance=[](GasParticle& p,float seconds)
    {
        p.age+=seconds;
        p.position.x+=p.velocity.x*seconds;
        p.position.y+=p.velocity.y*seconds;
        p.position.z+=p.velocity.z*seconds;
    };
    for(auto& p:m_particles) advance(p,dt);
    std::erase_if(m_particles,[](const auto& p){return p.age>=p.lifetime;});
    intensity=std::clamp(intensity,0.f,2.5f);
    if(intensity>0)
    {
        // Keep a continuous fine trail at speed instead of isolated beads.
        // Bound the spatial emission rate for unusually fast traversal.
        const float speed=XMVectorGetX(XMVector3Length(XMLoadFloat3(&velocity)));
        const float rate=(std::max)(m_rate*intensity,(std::min)(360.f,speed/.22f));
        const float oldEmission=m_emission;
        m_emission+=rate*dt;
        const unsigned pairs=static_cast<unsigned>(m_emission);
        m_emission-=pairs;
        for(unsigned i=0;i<pairs && m_particles.size()+2<=ParticleRenderer::Capacity;++i)
        {
            const float time=std::clamp((float(i+1)-oldEmission)/rate,0.f,dt);
            const float blend=time/dt;
            const auto origin=XMVectorLerp(XMLoadFloat3(&m_previousWaist),XMLoadFloat3(&waist),blend);
            const auto f=XMVector3Normalize(XMVectorLerp(XMLoadFloat3(&m_previousForward),XMLoadFloat3(&forward),blend));
            const auto r=XMVector3Normalize(XMVectorLerp(XMLoadFloat3(&m_previousRight),XMLoadFloat3(&right),blend));
            for(float side:{-1.f,1.f})
            {
                GasParticle p;
                XMStoreFloat3(&p.position,XMVectorAdd(origin,XMVectorAdd(XMVectorScale(r,side*m_nozzleSpacing),
                    XMVectorSet(0,m_nozzleHeight,0,0))));
                const auto exhaust=XMVectorAdd(XMVectorScale(f,-m_exhaustSpeed*(.8f+.3f*intensity)),XMVectorScale(r,side*.7f));
                XMStoreFloat3(&p.velocity,XMVectorAdd(exhaust,XMVectorScale(XMLoadFloat3(&velocity),.08f)));
                p.velocity.y+=(Random()-.5f)*1.2f;
                p.lifetime=m_lifetime*(.8f+.4f*Random())*(intensity>1.5f ? 1.15f : 1.f);
                p.size=m_size*(.8f+.4f*Random())*std::sqrt(intensity);
                p.opacity=m_opacity; p.seed=Random()*30;
                advance(p,dt-time);
                if(p.age<p.lifetime)m_particles.push_back(p);
            }
        }
    }
    else m_emission=0;
    m_previousWaist=waist;m_previousForward=forward;m_previousRight=right;
}
