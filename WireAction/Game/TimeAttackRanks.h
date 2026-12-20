#pragma once
#include <array>
#include <cmath>

enum class TimeRank : char { Unranked = '-', S = 'S', A = 'A', B = 'B', C = 'C' };

// Thresholds are edited in seconds. Both screens grade the displayed hundredths.
struct TimeAttackRanks
{
    static constexpr int minTicks=100, maxTicks=180000;
    static int Ticks(float seconds) { return static_cast<int>(std::lround(seconds*100)); }

    struct Limits {
        float s, a, b;
        bool Valid() const {
            return s>=minTicks/100.f && b<=maxTicks/100.f && s<a && a<b &&
                   Ticks(s)<Ticks(a) && Ticks(a)<Ticks(b);
        }
    };

    static constexpr std::array<Limits, 3> defaults{{
        {30.f, 35.f, 40.f}, {45.f, 55.f, 65.f}, {120.f, 140.f, 180.f}
    }};
    std::array<Limits, defaults.size()> stages = defaults;

    void ResetInvalidStages() {
        for (std::size_t i=0; i<stages.size(); ++i)
            if (!stages[i].Valid()) stages[i]=defaults[i];
    }

    TimeRank Evaluate(int stage, int centiseconds) const {
        if (centiseconds<=0 || stage<1 || stage>static_cast<int>(stages.size())) return TimeRank::Unranked;
        const auto& limits=stages[stage-1];
        if (centiseconds<=Ticks(limits.s)) return TimeRank::S;
        if (centiseconds<=Ticks(limits.a)) return TimeRank::A;
        if (centiseconds<=Ticks(limits.b)) return TimeRank::B;
        return TimeRank::C;
    }
};
