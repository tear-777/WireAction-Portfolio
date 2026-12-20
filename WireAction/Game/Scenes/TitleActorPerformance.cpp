#include "TitleActorPerformance.h"
#include "TitleCity.h"
#include "../Objects/PhysicsObject.h"
#include "../Player/PlayerIdlePose.h"
#include <algorithm>

using namespace DirectX;
namespace
{
    using Rig = PlayerVisualProfile::StagingRig;
    using Pose = PlayerIdlePose::Pose;

    // Belt, chest and neck; arms and elbows; thighs, knees and ankles, in rig bind axes.
    constexpr Pose swing{{{{-30,9,-9},{12,-12,8},{18,15,2},
        {-5,34,-34},{10,-14,55},{12,46,-5},{15,-24,5},
        {14,0,9},{-6,0,-10},{-32,0,0},{-41,0,0},{8,0,0},{-9,0,0}}},0};
    constexpr Pose glide{{{{-21,4,-5},{9,-6,3},{14,8,0},
        {0,24,-41},{7,-12,51},{11,32,0},{14,-20,0},
        {8,0,7},{-5,0,-8},{-23,0,0},{-28,0,0},{4,0,0},{-6,0,0}}},0};
    constexpr Pose lift{{{{-14,3,-2},{-4,9,-4},{18,10,1},
        {13,24,-35},{-8,-20,42},{14,32,0},{10,-30,0},
        {72,0,12},{-15,0,-10},{-85,0,0},{-46,0,0},{19,0,0},{-10,0,0}}},-.01f};
    constexpr Pose reach{{{{-12,-8,7},{-8,18,-10},{21,14,3},
        {18,22,-40},{-12,-30,44},{16,30,0},{8,-38,0},
        {40,0,10},{-17,0,-10},{-32,0,0},{-53,0,0},{7,0,0},{-11,0,0}}},-.025f};
    constexpr Pose absorb{{{{-7,3,8},{-28,14,-9},{23,-6,2},
        {13,24,-48},{5,-25,53},{10,37,0},{12,-30,0},
        {66,0,12},{24,0,-12},{-101,0,0},{-78,0,0},{43,0,0},{31,0,0}}},-.155f};
    constexpr Pose heelDown{{{{-2,0,1},{-9,5,-2},{9,-3,0},
        {4,15,-65},{-2,-12,68},{12,23,0},{10,-17,0},
        {23,0,5},{11,0,-5},{-42,0,0},{-25,0,0},{21,0,-6},{16,0,4}}},-.070f};
    constexpr Pose brace{{{{-6,-3,2},{-9,-10,-3},{15,-14,0},
        {-2,30,-41},{7,-22,43},{14,36,0},{12,-24,0},
        {23,0,4},{20,0,-4},{-48,0,0},{-43,0,0},{31,0,-6},{29,0,2}}},-.085f};
    constexpr Pose flyBy{{{{-55,2,-7},{9,-4,5},{23,5,0},
        {-12,27,-43},{10,-18,52},{15,30,0},{14,-22,0},
        {-15,0,6},{50,0,-12},{-23,0,0},{-85,0,0},{-7,0,0},{17,0,0}}},.012f};

    float Smooth(float start, float end, float time) {
        const float u=std::clamp((time-start)/(end-start),0.f,1.f);
        return u*u*(3.f-2.f*u);
    }
    XMFLOAT3 Blend(XMFLOAT3 a, XMFLOAT3 b, float t) {
        return {std::lerp(a.x,b.x,t), std::lerp(a.y,b.y,t), std::lerp(a.z,b.z,t)};
    }
    constexpr XMFLOAT3 leadToe{TitleCity::roofEdge.x-.16f,TitleCity::roofEdge.y+.01f,TitleCity::roofEdge.z-.11f};
    constexpr XMFLOAT3 rearToe{TitleCity::roofEdge.x+.14f,TitleCity::roofEdge.y+.004f,TitleCity::roofEdge.z+.015f};
    // Foot placement before the step turns toward the title camera.
    constexpr XMFLOAT3 gatheredToe{leadToe.x-.044f,leadToe.y,leadToe.z+.154f};
    constexpr float landingYaw=-1.85f, waitingYaw=-2.87f;

    float TurnWeight(float landingAge) {
        return Smooth(.79f,1.12f,landingAge);
    }
    float RiseWeight(float landingAge) {
        return Smooth(TitleActorPerformance::heelDownTime,TitleActorPerformance::standReadyTime,landingAge);
    }
    XMFLOAT3 PivotOnLeftToe(XMFLOAT3 point,float landingAge) {
        const float angle=(waitingYaw-landingYaw)*TurnWeight(landingAge);
        const float c=std::cos(angle),s=std::sin(angle);
        const float x=point.x-leadToe.x,z=point.z-leadToe.z;
        return {leadToe.x+c*x+s*z,point.y,leadToe.z-s*x+c*z};
    }

    XMFLOAT3 RightFoot(float landingAge) {
        const float step=Smooth(.75f,1.15f,landingAge);
        auto toe=Blend(rearToe,gatheredToe,step);
        toe.y+=.078f*std::sin(XM_PI*step);
        return PivotOnLeftToe(toe,landingAge);
    }

    Pose ArrivalPose(float t,float rise) {
        const auto standing = PlayerIdlePose::Sample(t-TitleActorPerformance::standReadyTime, PlayerIdlePose::View::Rooftop);
        if (rise >= 1.f) return standing;
        const float arc=Smooth(-2.25f,-1.32f,t)*(1-Smooth(-1.17f,-.50f,t));
        Pose result{};
        for(int j=0; j<Rig::Count; ++j) {
            const bool rearLeg=j==Rig::ThighR || j==Rig::KneeR || j==Rig::AnkleR;
            const float lead=j==Rig::Neck ? .13f : j==Rig::Chest ? .065f : 0.f;
            const float lag=rearLeg ? .10f : 0.f;
            auto angle=Blend(glide.angle[j],swing.angle[j],arc);
            angle=Blend(angle,lift.angle[j],Smooth(-.36f-lead,-.18f-lead,t));
            angle=Blend(angle,reach.angle[j],Smooth(-.18f,-.025f,t));
            angle=Blend(angle,absorb.angle[j],Smooth(-.012f+lag,.115f+lag,t));
            // Let the rear toes touch first, then roll the sole flat as the knees extend.
            angle=Blend(angle,heelDown.angle[j],
                Smooth(.14f+lag,TitleActorPerformance::heelDownTime-.10f+lag,t));
            const bool arm=j==Rig::ArmL || j==Rig::ArmR || j==Rig::ElbowL || j==Rig::ElbowR || j==Rig::WristL || j==Rig::WristR;
            const float settle=arm ? Smooth(.16f,1.f,rise) :
                j==Rig::Chest || j==Rig::Neck ? Smooth(.06f,.94f,rise) : rise;
            result.angle[j]=Blend(angle,standing.angle[j],settle);
        }
        result.beltHeight=std::lerp(reach.beltHeight,absorb.beltHeight,Smooth(0,.115f,t))*Smooth(-.30f,-.025f,t);
        result.beltHeight=std::lerp(result.beltHeight,heelDown.beltHeight,
            Smooth(.18f,TitleActorPerformance::heelDownTime,t));
        result.beltHeight=std::lerp(result.beltHeight,standing.beltHeight,rise);
        result.beltSide=standing.beltSide*rise;
        // Unweight the supporting heel before pivoting, then lower it as the right foot lands.
        result.angle[Rig::AnkleL].x-=14.f*Smooth(.72f,.84f,t)*(1.f-Smooth(1.04f,1.18f,t));
        return result;
    }

    bool Apply(PhysicsObject& actor, const Pose& pose, float leadContact, float rearContact,
               XMFLOAT3 rightToeTarget,float leftToeLift=0.f) {
        const auto& profile=actor.GetVisualProfile();
        if(profile.staging.bones[Rig::Belt].empty()) return false;
        auto& model=actor.GetRenderModel();
        const auto& bounds=model.GetLocalBounds();
        const float height=bounds.maximum.y-bounds.minimum.y;
        std::array<BonePoseOffset,Rig::Count> offsets;
        for(int i=0;i<Rig::Count;++i)
            offsets[i]={profile.staging.bones[i].c_str(),pose.angle[i],
                height*(i==Rig::Belt ? pose.beltHeight : i==Rig::Chest ? pose.chestLift : 0.f),
                i==Rig::Belt ? height*pose.beltDepth : 0.f,
                i==Rig::Belt ? height*pose.beltSide : 0.f};
        return model.SetBonePose(offsets,[&](SkeletalAnimation& skeleton) {
            if(leadContact<=0 && rearContact<=0) return;
            const auto inverse=XMMatrixInverse(nullptr,actor.GetRenderModelWorld());
            for(const auto& foot:profile.plantedFeet) {
                const bool left=foot.end==profile.staging.bones[Rig::AnkleL];
                if(!left && foot.end!=profile.staging.bones[Rig::AnkleR]) continue;
                const float weight=left ? leadContact : rearContact;
                XMFLOAT3 toe{},normal{};
                if(weight<=0 || !skeleton.GetSocket(foot.end.c_str(),foot.bindPoint,{0,1,0},toe,normal)) continue;
                const auto target=left ? XMVectorSet(leadToe.x,leadToe.y+leftToeLift,leadToe.z,1.f)
                                       : XMLoadFloat3(&rightToeTarget);
                XMFLOAT3 correction;
                XMStoreFloat3(&correction,(XMVector3TransformCoord(target,inverse)-XMLoadFloat3(&toe))*weight);
                skeleton.OffsetContact(foot,correction);
            }
        });
    }
}

float TitleActorPerformance::LandingSampleTime(float landingAge,float launchAge)
{
    constexpr float carryDuration=.12f;
    const float u=std::clamp(launchAge/carryDuration,0.f,1.f);
    return landingAge+carryDuration*u*(1.f-.5f*u);
}

float TitleActorPerformance::RooftopYaw(float landingAge)
{
    return std::lerp(landingYaw,waitingYaw,TurnWeight(landingAge));
}

XMFLOAT3 TitleActorPerformance::RooftopPosition(float landingAge)
{
    const float contact=Smooth(.18f,heelDownTime,landingAge);
    const float rise=RiseWeight(landingAge);
    auto p=TitleCity::roofEdge;
    p.x-=.035f*contact+.038f*rise;
    p.z+=-.02f*contact+.019f*rise-.025f*std::sin(rise*XM_PI);
    return PivotOnLeftToe(p,landingAge);
}

bool TitleActorPerformance::PoseArrival(PhysicsObject& actor, float timeFromLanding)
{
    return Apply(actor,ArrivalPose(timeFromLanding,RiseWeight(timeFromLanding)),
        Smooth(-.075f,0,timeFromLanding),Smooth(.055f,.19f,timeFromLanding),RightFoot(timeFromLanding));
}

bool TitleActorPerformance::PoseDeparture(PhysicsObject& actor,float t,float landingSample)
{
    auto pose=ArrivalPose(landingSample,RiseWeight(landingSample));
    // Open the arms on the shot, then sink into the planted stance as the slack comes out.
    constexpr float braceStart=.105f;
    const float shot=Smooth(.018f,braceStart+.025f,t);
    const float load=std::lerp(.30f*shot,1.f,Smooth(braceStart,wireTautTime-.04f,t));
    const float pullAge=t-wireTautTime;
    const float pull=Smooth(0,.08f,pullAge)*(1.f-Smooth(.10f,.30f,pullAge));
    const float torsoFollow=Smooth(.075f,.30f,pullAge);
    const float rightTuck=Smooth(.021f,.185f,pullAge);
    const float leftTrail=Smooth(.098f,.32f,pullAge);
    const float aimTurn=std::lerp(1.f,.25f,TurnWeight(landingSample));
    for(int j=0;j<Rig::Count;++j) {
        const bool arm=j==Rig::ArmL || j==Rig::ArmR || j==Rig::ElbowL || j==Rig::ElbowR || j==Rig::WristL || j==Rig::WristR;
        const float aim=j==Rig::Neck ? Smooth(0,.11f,t) : arm ? shot : load;
        const bool rightLeg=j==Rig::ThighR || j==Rig::KneeR || j==Rig::AnkleR;
        const float follow=rightLeg ? rightTuck : (j>=Rig::ThighL && j<=Rig::AnkleR) ? leftTrail : torsoFollow;
        auto braced=brace.angle[j];
        if(j==Rig::Belt || j==Rig::Chest || j==Rig::Neck) braced.y*=aimTurn;
        const auto angle=Blend(pose.angle[j],braced,aim);
        pose.angle[j]=Blend(angle,flyBy.angle[j],follow);
    }
    // The belt moves into the lines while the chest stays back. Unroll the support foot about its toe.
    pose.beltDepth=-.037f*pull;
    pose.beltSide*=1.f-load;
    pose.angle[Rig::Belt].x+=7.f*pull;
    pose.angle[Rig::Chest].x+=11.f*pull;
    pose.angle[Rig::AnkleL].x-=32.f*Smooth(0,.11f,pullAge)*(1.f-Smooth(.14f,.29f,pullAge));
    pose.chestLift*=1.f-load;
    pose.beltHeight=std::lerp(std::lerp(pose.beltHeight,brace.beltHeight,load),
        flyBy.beltHeight,Smooth(0,.23f,pullAge));
    auto right=RightFoot(landingSample);
    // If the gathering step was in midair, place that foot from its current position.
    right.y=std::lerp(right.y,gatheredToe.y,shot);
    const float liftRight=Smooth(.012f,.114f,pullAge);
    right.y+=.104f*liftRight;
    right.z-=.035f*liftRight;
    // Keep the left toe planted through the heel roll. Blend to the trailing leg only in the air.
    const float releaseLeft=Smooth(toeOffTime,toeOffTime+.14f,t);
    return Apply(actor,pose,1.f-releaseLeft,
        Smooth(.055f,.19f,landingSample)*(1.f-Smooth(.09f,.17f,pullAge)),right,.23f*releaseLeft);
}
