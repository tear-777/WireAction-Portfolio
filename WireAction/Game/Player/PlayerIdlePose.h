#pragma once

#include "PlayerVisualProfile.h"
#include <algorithm>
#include <cmath>

// Sample in the rig's bind axes. A rooftop departure can sample the exact
// instant shown on screen, even halfway through a gesture.
namespace PlayerIdlePose
{
    using Rig = PlayerVisualProfile::StagingRig;
    enum class View { Gameplay, Rooftop };
    struct Pose
    {
        std::array<DirectX::XMFLOAT3, Rig::Count> angle{};
        float beltHeight = 0, chestLift = 0, beltDepth = 0, beltSide = 0; // Fractions of height.
    };

    inline float Ease(float t)
    {
        t = std::clamp(t, 0.f, 1.f);
        return t*t*(3.f - 2.f*t);
    }

    inline float Gesture(float age, float rise, float hold, float fall)
    {
        return Ease(age/rise) * (1.f - Ease((age-rise-hold)/fall));
    }

    inline Pose Sample(float seconds, View view)
    {
        const float t = (std::max)(seconds, 0.f);
        const float expression = view == View::Rooftop ? 1.f : .66f;
        const float breath = Gesture(std::fmod(t, 3.6f), 1.46f, .08f, 2.06f) * expression;

        // Shift onto the other leg every eight seconds, with a long quiet hold.
        const float side = 1.f - 2.f*Gesture(std::fmod(t, 16.f)-6.f, 2.f, 6.f, 2.f);
        const float tilt = 2.6f*side;
        Pose pose;
        auto& a = pose.angle;
        pose.beltSide = .011f*side;
        pose.beltHeight = -.0065f;
        pose.chestLift = .0036f*breath;
        a[Rig::Belt] = {0, 0, tilt};
        a[Rig::Chest] = {-1.5f + 2.4f*breath, 3.f*side, -1.6f*tilt};
        a[Rig::Neck] = {-3.f - 1.3f*breath, -2.f*side, .4f*tilt};
        a[Rig::ArmL] = {-5, 7, -78.f + 1.4f*breath + 1.4f*side};
        a[Rig::ArmR] = {-2,-7,  78.f - 1.4f*breath + 1.4f*side};
        a[Rig::ElbowL] = {10, 16.f + 3.f*side, 0};
        a[Rig::ElbowR] = {10,-16.f + 3.f*side, 0};
        a[Rig::WristL] = {0,-6, 3};
        a[Rig::WristR] = {0, 6,-3};
        // Keep soles level. The supporting leg opens while the other knee softens.
        const float left = 8.f - 2.f*side, right = 8.f + 2.f*side;
        a[Rig::ThighL] = {left, 0, -tilt};
        a[Rig::ThighR] = {right, 0, -tilt};
        a[Rig::KneeL].x = -2.f*left;
        a[Rig::KneeR].x = -2.f*right;
        a[Rig::AnkleL].x = left;
        a[Rig::AnkleR].x = right;

        // The head leads the shoulders. Stagger the gestures so they never
        // compete for an arm, or restart when a menu entry changes.
        const float beat = std::fmod(t, 60.f);
        const float look = std::fmod(t+2.5f, 12.f);
        const float direction = std::fmod(t+2.5f, 24.f) < 12.f ? 1.f : -1.f;
        a[Rig::Neck].y += direction*expression*23.f*Gesture(look, .54f, .82f, .86f);
        a[Rig::Chest].y += direction*expression*5.f*Gesture(look-.14f, .62f, .54f, .94f);

        const auto reach = [&](Rig::Joint joint, DirectX::XMFLOAT3 target, float weight) {
            auto& v = a[joint];
            v = {std::lerp(v.x,target.x,weight),std::lerp(v.y,target.y,weight),std::lerp(v.z,target.z,weight)};
        };
        // Glance at the right hip, lift the elbow, check the reel, then relax.
        const float check = beat - (beat < 30.f ? 16.f : beat < 50.f ? 37.f : 54.f);
        if (check > 0.f && check < 3.f) {
            const float glance = expression*Gesture(check,.52f,1.04f,.72f);
            const float hand = Gesture(check-.18f,.61f,.82f,.97f);
            const float tap = Gesture(check-.88f,.19f,.12f,.26f);
            a[Rig::Neck].x -= 23.f*glance;
            a[Rig::Neck].y += 25.f*glance;
            a[Rig::Chest].x -= 4.f*glance;
            a[Rig::Chest].y += 4.f*glance;
            reach(Rig::ArmR, {-8, -4, 56}, hand);
            reach(Rig::ElbowR, {6, -54.f - 2.f*side, 35}, hand);
            reach(Rig::WristR, {4, 4, -4.f + 9.f*tap}, hand);
        }

        // A rarer glove check with a small roll of the left wrist.
        const float glove = beat-28.f;
        if (glove > 0.f && glove < 3.f) {
            const float raise = Gesture(glove, .68f, .95f, .94f);
            const float roll = Gesture(glove-.60f, .42f, .19f, .50f);
            const float glance = expression*Gesture(glove-.1f,.58f,.84f,.68f);
            a[Rig::Neck].x -= 13.f*glance;
            a[Rig::Neck].y -= 14.f*glance;
            reach(Rig::ArmL, {15, 9,-65}, raise);
            reach(Rig::ElbowL, {8, 86,-25}, raise);
            reach(Rig::WristL, {-12.f + 46.f*roll*expression, -9, -6}, raise);
        }
        return pose;
    }
}
