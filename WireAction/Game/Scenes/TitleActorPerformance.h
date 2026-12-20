#pragma once
#include <DirectXMath.h>

class PhysicsObject;

namespace TitleActorPerformance
{
    inline constexpr float heelDownTime=.70f;
    inline constexpr float standReadyTime=1.24f;
    // Cable travel and the start of the fly-by are independent beats.
    inline constexpr float wireHitTime=.22f;
    inline constexpr float wireTautTime=.55f;
    inline constexpr float toeOffTime=wireTautTime+.12f;
    float LandingSampleTime(float landingAge, float launchAge);
    float RooftopYaw(float landingAge);
    DirectX::XMFLOAT3 RooftopPosition(float landingAge);
    bool PoseArrival(PhysicsObject& actor, float timeFromLanding);
    bool PoseDeparture(PhysicsObject& actor, float launchAge, float landingSample);
}
