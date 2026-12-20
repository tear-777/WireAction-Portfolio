#pragma once
#include <algorithm>
#include <limits>
enum class RunMode { TimeAttack, FreeRun };

// Use the same hundredths as the race clock, including its truncation.
inline int RunCentiseconds(float seconds) {
    const float ticks = seconds * 100.f;
    return ticks > 0.f && ticks < static_cast<float>((std::numeric_limits<int>::max)())
        ? static_cast<int>(ticks) : 0;
}

struct RunResult {
    float elapsedSeconds;
    RunMode mode;
    bool cleared;
    int stage=1;
    int previousBest=0; // Centiseconds before this finish. Zero means no prior clear.
};

class RaceCountdown
{
public:
    enum class Beat { Three, Two, One, Go, Hidden };
    static constexpr double goDuration = .8;

    void Start() { m_time = 0.; }
    Beat CurrentBeat() const {
        if (m_time >= endTime) return Beat::Hidden;
        return static_cast<Beat>(static_cast<int>(m_time));
    }
    bool Waiting() const { return m_time < goTime; }
    float BeatAge() const { return static_cast<float>(m_time - static_cast<int>(m_time)); }

    // Only the part of this frame at or after GO belongs to the run and its physics.
    float Advance(float dt) {
        dt = (std::max)(0.f, dt);
        const double wait = (std::max)(0., goTime - m_time);
        m_time = (std::min)(endTime, m_time + dt);
        return static_cast<float>((std::max)(0., dt - wait));
    }
private:
    static constexpr double goTime = 3.;
    static constexpr double endTime = goTime + goDuration;
    double m_time = endTime;
};

// Leave the finishing time on screen briefly before switching to the result.
struct RunProgress
{
    RaceCountdown countdown;
    float elapsed=0.f;
    float clearRemaining=-1.f;
    bool finished=false;
    bool ShowingClear() const { return clearRemaining>=0.f; }
    void Update(float dt,bool cleared,bool manualEnd) {
        if(finished)return;
        dt=(std::max)(0.f,dt);
        if(!ShowingClear() && cleared) { clearRemaining=1.5f;return; }
        if(ShowingClear()) {
            clearRemaining=(std::max)(0.f,clearRemaining-dt);
            finished=clearRemaining<=0.f;
        } else if(manualEnd) finished=true;
        else elapsed+=dt;
    }
};
