#pragma once
#include <memory>

class GameAudio
{
public:
    enum class Cue { WireShot, WireTension, TitleFlyby, TitleWireShot, TitleWireHit, StageSelectMove, RaceCount, RaceGo,
        FlightWind, FastFlightWind, RooftopCity, SwingJump };
    GameAudio();
    ~GameAudio();
    void Initialize();
    void Update(float dt);
    void Shutdown();
    void Play(Cue cue, float volume = 1.f);
    void StartLoop(Cue cue, float volume = 1.f);
    void StopLoop(Cue cue);
    void StopLoops();

private:
    struct Playback;
    std::unique_ptr<Playback> m_playback;
};
