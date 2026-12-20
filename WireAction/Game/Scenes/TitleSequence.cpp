#include "TitleSequence.h"
#include "TitleCity.h"
#include "TitleActorPerformance.h"
#include "../GameAudio.h"
#include "../../Engine/Core/Application.h"
#include "../../Engine/Graphics/Camera.h"
#include "../../Engine/Graphics/Renderer.h"
#include "../../Engine/Physics/Collision.h"
#include <algorithm>
#include <cmath>

using namespace DirectX;
namespace
{
    constexpr float landing=2.25f, release=1.63f;
    constexpr float cableRelease=TitleActorPerformance::wireTautTime+.40f;
    constexpr float slackSettle=.08f, slackTakeUp=.075f;
    static_assert(TitleActorPerformance::wireHitTime+slackSettle < TitleActorPerformance::wireTautTime-slackTakeUp);
    constexpr float passTime=TitleActorPerformance::wireTautTime+.63f, exitTime=passTime+.07f;
    constexpr float wipeStart=passTime-.155f, wipeEnd=passTime-.075f;
    // The wind builds for about 80 ms before the shoulder fills the view.
    constexpr float flybyStart=(wipeStart+wipeEnd)*.5f-.08f;
    constexpr float cityVolume=.095f, cityFadeIn=.8f, cityFadeOut=.38f;
    // Keep the performer to the right of the mode list throughout the shot.
    constexpr XMFLOAT3 roofEye{4.4f,15.15f,-4.f}, roofLook{3.46f,14.82f,1.2f};

    float Ease(float start,float end,float t) {
        const float u=std::clamp((t-start)/(end-start),0.f,1.f);
        return u*u*(3.f-2.f*u);
    }
    XMFLOAT3 Mix(XMFLOAT3 a,XMFLOAT3 b,float u) {
        return {std::lerp(a.x,b.x,u),std::lerp(a.y,b.y,u),std::lerp(a.z,b.z,u)};
    }
    XMFLOAT3 CastToBeam(const Camera& camera,XMFLOAT3 nozzle,XMFLOAT3 anchor,float t) {
        if(t>=1.f) return anchor;
        // The beam is closer to the lens than the actor. Interpolate the projected
        // distance so the head leaves the belt visibly and reaches the eye on the cue.
        const auto eye=camera.GetPosition();
        const auto forward=camera.GetForwardDirection();
        const auto depth=[&](XMFLOAT3 p) {
            return XMVectorGetX(XMVector3Dot(XMLoadFloat3(&p)-XMLoadFloat3(&eye),XMLoadFloat3(&forward)));
        };
        const float a=depth(nozzle), b=depth(anchor);
        const float u=t*(.66f+.34f*t);
        return Mix(nozzle,anchor,a>.08f && b>.08f ? u*a/std::lerp(b,a,u) : u);
    }
    XMFLOAT3 Arc(XMFLOAT3 a,XMFLOAT3 b,XMFLOAT3 c,XMFLOAT3 d,float u) {
        const auto mid=Mix(b,c,u);
        return Mix(Mix(Mix(a,b,u),mid,u),Mix(mid,Mix(c,d,u),u),u);
    }
    XMFLOAT3 Position(TitleSequence::Phase phase,float t,float landingAge=0.f) {
        if(phase==TitleSequence::Phase::Arrival)
            return Arc({-2,12,32},{-.8f,-5.5f,20},{4.4f,16,-.32f},TitleCity::roofEdge,
                       std::clamp(t/landing,0.f,1.f));
        const bool waiting=phase==TitleSequence::Phase::Rooftop;
        const float sample=waiting?t:TitleActorPerformance::LandingSampleTime(landingAge,t);
        auto p=TitleActorPerformance::RooftopPosition(sample);
        if(waiting) return p;
        // Accelerate from rest as the cables take the weight. The path passes beside the lens.
        const float u=(std::max)(0.f,(t-TitleActorPerformance::wireTautTime)/(passTime-TitleActorPerformance::wireTautTime));
        const float travel=u*u*(.34f+.66f*u);
        return {p.x-.84f*travel,p.y+.87f*travel,p.z-5.5f*travel};
    }
}

bool TitleSequence::Initialize()
{
    m_actorWireLoad = {};
    m_lines.reserve(WireRenderer::Capacity);
    m_dust.reserve(32);
    m_shafts.clear();
    for(float x : {-5.2f,2.6f,6.9f}) {
        GasParticle shaft{};
        shaft.position={x,6.8f,TitleCity::bridgeZ-1.5f};
        shaft.age=.31f; shaft.lifetime=1; shaft.size=6.4f; shaft.opacity=.075f; shaft.seed=x;
        m_shafts.push_back(shaft);
    }
    return TitleCity::Build(m_city) &&
        m_actor.Initialize() && m_daylight.Initialize() && m_wires.Initialize() &&
        m_shadow.Initialize() && m_particles.Initialize();
}

void TitleSequence::FinishArrival()
{
    m_phase=Phase::Rooftop;
    m_rooftopAmbienceAge=0.f;
    m_age=TitleActorPerformance::standReadyTime;
    m_lastIdleSample=-1.f;
    m_actor.PlayLandingPose(3.f);
}

void TitleSequence::Depart()
{
    m_departureLandingAge=m_lastIdleSample>=0.f ? m_lastIdleSample : m_age;
    m_phase=Phase::Departure;
    m_age=0;
}

float TitleSequence::WipeAmount() const
{
    if(m_phase==Phase::Loading) return 1;
    // Cover the set while the shoulder crosses the lens, before the empty roof is exposed.
    return m_phase==Phase::Departure ? Ease(wipeStart,wipeEnd,m_age) : 0;
}

void TitleSequence::Update(Camera& camera,float dt)
{
    if(m_phase==Phase::Loading) return;
    const float before=m_age;
    m_age+=dt;
    if(m_phase==Phase::Arrival) {
        if(before<release && m_age>=release) m_actor.PlayWireReleasePose(m_actor.GetRigidbody().GetVelocity());
        if(m_age>=landing) {
            const float remainder=m_age-landing;
            FinishArrival();
            m_age=remainder;
        }
    }
    const bool departing=m_phase==Phase::Departure;
    if(m_phase==Phase::Rooftop || departing) {
        if(!departing)
            m_rooftopAmbienceAge=(std::min)(cityFadeIn,m_rooftopAmbienceAge+dt);
        const float pull=departing ? Ease(TitleActorPerformance::wireTautTime,
            TitleActorPerformance::wireTautTime+cityFadeOut,m_age) : 0.f;
        m_audio.StartLoop(GameAudio::Cue::RooftopCity,
            cityVolume*Ease(0.f,cityFadeIn,m_rooftopAmbienceAge)*(1.f-pull));
    }
    if(departing) {
        if(before==0.f && m_age>0.f)
            m_audio.Play(GameAudio::Cue::TitleWireShot, .68f);
        if(before<TitleActorPerformance::wireHitTime && m_age>=TitleActorPerformance::wireHitTime)
            m_audio.Play(GameAudio::Cue::TitleWireHit, .43f);
        if(before<TitleActorPerformance::wireTautTime && m_age>=TitleActorPerformance::wireTautTime)
            m_audio.Play(GameAudio::Cue::WireTension, .90f);
        if(before<flybyStart && m_age>=flybyStart)
            m_audio.Play(GameAudio::Cue::TitleFlyby, .85f);
    }
    if(departing && before<TitleActorPerformance::toeOffTime && m_age>=TitleActorPerformance::toeOffTime) m_actor.PlayJumpPose();
    if(departing && m_age>=exitTime) { m_phase=Phase::Loading; return; }

    const auto p=Position(m_phase,m_age,m_departureLandingAge);
    const auto next=Position(m_phase,m_age+.002f,m_departureLandingAge);
    const XMFLOAT3 velocity{(next.x-p.x)*500,(next.y-p.y)*500,(next.z-p.z)*500};
    const bool waiting=m_phase==Phase::Rooftop;
    const bool grounded=waiting || (departing && m_age<TitleActorPerformance::toeOffTime);
    const bool incoming=m_phase==Phase::Arrival;
    const bool attached=incoming ? m_age<release : departing && m_age>=TitleActorPerformance::wireTautTime && m_age<cableRelease;
    m_actor.SetPosition(p.x,p.y,p.z);
    m_actor.PrepareRender(1);
    m_actor.GetRigidbody().SetGrounded(grounded);
    m_actor.GetRigidbody().SetVelocity(velocity);
    m_actor.SetPerched(grounded);
    const float landingSample=departing ? TitleActorPerformance::LandingSampleTime(m_departureLandingAge,m_age) :
        waiting ? m_age : m_age-landing;
    const float footYaw=TitleActorPerformance::RooftopYaw(landingSample);
    const float yaw=incoming ? std::lerp(-3.25f,footYaw,Ease(landing-.98f,landing-.045f,m_age)) :
        waiting ? footYaw : std::lerp(footYaw,-2.99f,Ease(-.11f,.19f,m_age-TitleActorPerformance::wireTautTime));
    m_actor.GetTransform().SetRotation(0,yaw,0);
    // Breathing moves slowly. Limit CPU skinning only after both feet have settled.
    const bool idle=waiting && m_age>=TitleActorPerformance::standReadyTime;
    if(!idle || m_lastIdleSample<0.f || m_age-m_lastIdleSample>=1.f/30.f-.00001f) {
        const bool staged=departing
            ? TitleActorPerformance::PoseDeparture(m_actor,m_age,landingSample)
            : TitleActorPerformance::PoseArrival(m_actor,landingSample);
        if (!staged) {
            m_actor.UpdatePlayerPose(dt, 5.f, grounded ? 0.f : p.y, {
                .attached = attached,
                .pulling = attached,
                .normalAirPhase = m_actorWireLoad.SampleNormal(attached, attached)
            });
        }
        m_lastIdleSample=staged && idle ? m_age : -1.f;
    }
    m_hasNozzles=m_actor.TryGetRenderWireNozzles(m_nozzles);

    XMFLOAT3 eye=roofEye, look=roofLook;
    if(incoming) {
        const float approach=Ease(.43f,landing,m_age);
        eye=Mix({.45f,6.8f,11.4f},roofEye,approach);
        // Come up over the edge before the camera reaches the roof.
        eye.y+=2.f*std::sin(approach*XM_PI);
        const float pass=Ease(.58f,1.29f,m_age)*(1-Ease(1.32f,1.83f,m_age));
        eye.x-=1.05f*pass;
        eye.y-=2.35f*pass;
        eye.z+=2.15f*pass;
        // Stay on the street side a little longer so the roof lip clears the approaching toes.
        eye.z+=1.25f*Ease(1.38f,1.70f,m_age)*(1-Ease(1.91f,2.21f,m_age));
        // Let the performer cross the frame before the pan catches the landing.
        const auto earlier=Position(m_phase,(std::max)(0.f,m_age-.065f*pass));
        look=Mix({earlier.x,earlier.y+.60f,earlier.z},roofLook,Ease(1.68f,landing,m_age));
    }
    camera.SetPosition(eye.x,eye.y,eye.z);
    camera.SetTarget(look.x,look.y,look.z);
    const float fov=incoming?std::lerp(58.f,47.f,Ease(1.5f,landing,m_age)):47.f;
    camera.SetPerspective(fov,
        float(Application::GetWidth())/(std::max)(1,int(Application::GetHeight())),.08f,330.f);
    m_daylight.Update(dt);
    const auto& light=m_daylight.Light();
    DistanceFog fog{{p.x,p.y,p.z,20},{light.horizon.x,light.horizon.y,light.horizon.z,.65f}};
    camera.SetDistanceFog(fog);
    UpdateDust();

    m_lines.clear();
    const float reelAge=m_age-(incoming ? release : cableRelease);
    const float reelDuration=incoming ? .115f : .05f;
    const float extension=incoming ? 1.f : departing ? (std::min)(1.f,m_age/TitleActorPerformance::wireHitTime) : 0.f;
    if(extension>0 && reelAge<reelDuration) {
        const bool useSockets=departing && m_hasNozzles;
        const auto waist=useSockets ? XMFLOAT3{} : BeltPosition();
        const XMFLOAT3 cableColor=Mix({1.f,.93f,.78f},{1.10f,1.34f,1.52f},light.stars);
        // The beam holds the tip while a short length of cable settles at the belt.
        const float slack=departing
            ? Ease(TitleActorPerformance::wireHitTime,TitleActorPerformance::wireHitTime+slackSettle,m_age)
              * (1.f-Ease(TitleActorPerformance::wireTautTime-slackTakeUp,TitleActorPerformance::wireTautTime,m_age))
            : 0.f;
        for(size_t i=0;i<m_nozzles.size();++i) {
            const float sign=i==0?-1.f:1.f;
            const auto start=useSockets ? m_nozzles[i] :
                XMFLOAT3{waist.x+sign*.14f*std::cos(yaw),waist.y,waist.z-sign*.14f*std::sin(yaw)};
            const auto end=incoming ? TitleCity::bridgeAnchors[1-i] :
                CastToBeam(camera,start,TitleCity::LaunchContact(i),extension);
            const float age=incoming ? -1.f : m_age-TitleActorPerformance::wireTautTime;
            m_lines.push_back({start,end,incoming?WireSegment::CableRadius:.014f,cableColor,{0,-.09f*slack,0},{},.45f});
            auto& cable=m_lines.back();
            if(departing) cable.tipRadius=.022f;
            const auto outward=XMVectorSet(sign*std::cos(yaw),0.f,-sign*std::sin(yaw),0.f);
            if (reelAge>=0.f) {
                if (!cable.ReelIn(start,outward,reelAge/reelDuration)) m_lines.pop_back();
                continue;
            }
            if (departing) {
                // Against the bright sky, let the glint fade linearly over the same interval.
                cable.contactFlash=std::sqrt(WireSegment::ContactFlashAt(m_age-TitleActorPerformance::wireHitTime));
                cable.headEmphasis=extension<1.f ? 1.f : cable.contactFlash;
                if (age>=0.f) {
                    cable.bowFraction=1.f;
                    cable.AddTensionWave(age,.55f,outward);
                }
            }
            if(age>=0 && age<.19f) {
                const float pulse=std::sin(XM_PI*age/.19f);
                const float along=.05f+.71f*age/.19f;
                const float width=.065f*pulse;
                XMFLOAT3 from,to;
                XMStoreFloat3(&from,cable.PointAt(along-width));
                XMStoreFloat3(&to,cable.PointAt(along+width));
                m_lines.push_back({from,to,
                    .014f+.005f*pulse,{1.f+1.9f*pulse,.93f+1.1f*pulse,.78f+.40f*pulse}});
                m_lines.back().showTip=false; // The moving highlight is part of the same cable.
            }
        }
    }
}

XMFLOAT3 TitleSequence::BeltPosition() const
{
    const auto& model=m_actor.GetRenderModel();
    const auto& bounds=model.GetLocalBounds();
    const auto& belt=m_actor.GetVisualProfile().staging.bones[PlayerVisualProfile::StagingRig::Belt];
    XMFLOAT3 bindPoint=Mix(bounds.minimum,bounds.maximum,.5f);
    bindPoint.y=std::lerp(bounds.minimum.y,bounds.maximum.y,.53f);
    XMFLOAT3 socket{},normal{},world{};
    if(belt.empty() || !model.GetAnimatedSocket(belt.c_str(),bindPoint,{0,1,0},socket,normal))
        return m_actor.GetRenderWaist();
    XMStoreFloat3(&world,XMVector3TransformCoord(XMLoadFloat3(&socket),m_actor.GetRenderModelWorld()));
    return world;
}

TitleFootContacts TitleSequence::FootContacts() const
{
    TitleFootContacts contacts{};
    float weight=1.f-m_daylight.Light().sun;
    if(m_phase==Phase::Departure)
        weight*=1.f-Ease(TitleActorPerformance::toeOffTime,
            TitleActorPerformance::toeOffTime+.14f,m_age);
    if(weight<=0.f) return contacts;

    const auto world=m_actor.GetRenderModelWorld();
    size_t count=0;
    for(const auto& foot:m_actor.GetVisualProfile().plantedFeet) {
        XMFLOAT3 point{},normal{};
        if(!m_actor.GetRenderModel().GetAnimatedSocket(foot.end.c_str(),foot.bindPoint,{0,1,0},point,normal))
            continue;
        XMStoreFloat4(&contacts[count],XMVector3TransformCoord(XMLoadFloat3(&point),world));
        contacts[count].w=weight;
        if(++count==contacts.size()) break;
    }
    if(count==0) {
        const auto& base=m_actor.GetPosition();
        contacts[0]={base.x,base.y,base.z,weight};
    }
    return contacts;
}

TitleActorDraw TitleSequence::ActorDraw() const
{
    TitleActorDraw actor{m_actor.GetRenderModel(),m_actor.GetRenderModelWorld(),FootContacts()};
    if(!m_hasNozzles) return actor;
    // Match the spool lighting to the same animated sockets as the cables.
    const float radius=6.f*XMVectorGetX(XMVector3Length(actor.world.r[0]));
    for(size_t i=0;i<actor.launchers.size();++i) {
        const auto& p=m_nozzles[i];
        actor.launchers[i]={p.x,p.y,p.z,radius};
    }
    return actor;
}

void TitleSequence::UpdateDust()
{
    m_dust.clear();
    const float shafts=m_daylight.Light().shafts;
    for(auto& shaft:m_shafts) shaft.opacity=.075f*shafts;
    const int moteCount=shafts>0.f ? 21 : 0;
    for(int i=0;i<moteCount;++i) {
        const auto& shaft=m_shafts[i%m_shafts.size()];
        const float phase=std::fmod(m_daylight.Seconds()/5.f+i*.618034f,1.f);
        const float along=2.f*phase-1.f;
        const float drift=XM_2PI*phase+i*2.4f;
        GasParticle p{};
        p.position={shaft.position.x+1.6f*along+.48f*std::sin(drift),
            shaft.position.y-3.f*along+.25f*std::cos(drift),shaft.position.z-4.f*along};
        p.age=phase; p.lifetime=1; p.size=.026f+.009f*(i%3); p.opacity=.82f*shafts; p.seed=float(i);
        m_dust.push_back(p);
    }
    const float flightTime=m_age-TitleActorPerformance::toeOffTime;
    if(m_phase!=Phase::Departure || flightTime<0 || flightTime>.46f) return;
    for(int i=0;i<7;++i) {
        const float t=flightTime-i*.009f;
        if(t<0 || t>.39f) continue;
        const float spread=i*2.4f;
        GasParticle p{};
        p.position={TitleCity::roofEdge.x-.16f+t*.49f*std::cos(spread),
            TitleCity::roofEdge.y+.025f+t*(.33f+.04f*(i%3)),TitleCity::roofEdge.z-.11f+t*(.6f+.2f*std::sin(spread))};
        p.age=t; p.lifetime=.39f; p.size=.095f; p.opacity=.54f; p.seed=float(i+30);
        m_dust.push_back(p);
    }
}

void TitleSequence::Draw(const Camera& camera)
{
    if(m_phase==Phase::Loading) return;
    const auto actor=ActorDraw();
    m_daylight.Draw(camera,m_city,actor);
    const auto& light=m_daylight.Light();
    XMFLOAT3 ray;
    XMStoreFloat3(&ray,XMVector3Normalize(-XMLoadFloat4(&light.towardLight)));
    const auto waist=BeltPosition();
    RaycastHit hit{};
    const AxisAlignedBoundingBox roof{{-3,13.72f,-10},{9,TitleCity::roofEdge.y,0}};
    if(light.sun>0.f && Collision::Raycast({waist,ray},roof,PlayerShadowRenderer::range,hit))
        m_shadow.Draw(actor.model,actor.world,camera,waist,ray,hit,Renderer::GetSceneDepth(),
            light.sun);
    m_wires.Draw(camera,m_lines);
    if(light.shafts>0.f) m_particles.Draw(camera,m_shafts,ParticleRenderer::Style::SunShaft);
    m_particles.Draw(camera,m_dust,ParticleRenderer::Style::SunlitDust);
}
