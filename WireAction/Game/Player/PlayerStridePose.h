#pragma once

#include "PlayerVisualProfile.h"
#include <algorithm>
#include <cmath>

// One cycle is two steps. Both gaits use the same phase, even while blending.
// Distances are in standing heights until they reach the imported skeleton.
struct PlayerStridePose
{
    static float Cadence(float speedRatio)
    {
        // Shorter steps at intermediate speeds keep the foot within reach.
        return .45f + 1.55f * speedRatio + 1.65f * speedRatio * (1.f - speedRatio);
    }

    struct Foot
    {
        float pitch = 0.f;
        float lift = 0.f;
        float depth = 0.f;
        float support = 0.f;
        float contact = 0.f;
    };
    float weight = 0.f;
    float run = 0.f;
    float swing = 0.f;
    float step = 0.f;
    Foot left{}, right{};

    static PlayerStridePose Sample(float phase, float weight, float run, float travel)
    {
        PlayerStridePose pose;
        if (weight <= 0.f) return pose;
        pose.weight = weight;
        pose.run = std::clamp(run / weight, 0.f, 1.f);
        pose.swing = std::sin(phase * DirectX::XM_2PI);
        pose.step = std::cos(phase * DirectX::XM_2PI);
        pose.left = FootAt(phase - .5f, pose.run, travel);
        pose.right = FootAt(std::remainder(phase, 1.f), pose.run, travel);
        return pose;
    }

private:
    static Foot FootAt(float phase, float run, float travel)
    {
        const auto smooth = [](float t) {
            t = std::clamp(t, 0.f, 1.f);
            return t*t*(3.f - 2.f*t);
        };
        // Zero is mid-stance. The foot travels back as far as the body
        // travels forward, then rolls off the toe and folds behind the knee.
        const float half = (std::min)(std::lerp(.245f,.135f,run), .17f / (std::max)(travel,.01f));
        const float away = std::abs(phase) - half;
        // The soles briefly overlap at a walk. Only a run has a flight phase.
        const float contact = std::lerp(.255f,half,run);
        const float recovery = std::clamp(((phase < 0.f ? phase + 1.f : phase) - contact) / (1.f - 2.f*contact), 0.f, 1.f);
        const float lift = std::sin(DirectX::XM_PI * recovery);
        const float heel = smooth((-phase - .02f) / half);
        const float toe = smooth((phase - .01f) / half);
        const float roll = heel * std::lerp(9.f,12.f,run) - toe * std::lerp(22.f,38.f,run);
        const float swingRoll = std::lerp(-31.f,-60.f,run) * (1.f - smooth((recovery-.23f)/.52f));
        const float support = 1.f - smooth(away / .13f);
        const float onFloor = 1.f - smooth((std::abs(phase) - contact) / .11f);
        return {std::lerp(swingRoll, roll, onFloor),
            lift * lift * std::lerp(.042f,.098f,run),
            std::clamp(phase,-half-.035f,half+.035f) * travel, support, onFloor};
    }
};
