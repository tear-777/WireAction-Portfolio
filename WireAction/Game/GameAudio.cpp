#include "GameAudio.h"
#include "../Engine/Core/Logger.h"
#include <Audio.h>
#include <algorithm>
#include <array>
#include <exception>
#include <filesystem>
#include <string>

namespace {
    constexpr float effectsGain = .63f; // -4 dB before individual cue levels.
    constexpr std::array files = {
        L"Assets/Audio/wire_shot.wav", L"Assets/Audio/wire_tension.wav", L"Assets/Audio/title_flyby.wav",
        L"Assets/Audio/title_wire_shot.wav", L"Assets/Audio/title_wire_hit.wav", L"Assets/Audio/stage_select_move.wav",
        L"Assets/Audio/race_count.wav", L"Assets/Audio/race_go.wav",
        // 効果音ラボ「風が吹く1」「風が吹く2」 https://soundeffect-lab.info/sound/environment/
        L"Assets/Audio/flight_wind.wav", L"Assets/Audio/flight_wind_fast.wav",
        L"Assets/Audio/rooftop_city.wav", L"Assets/Audio/swing_jump.wav"
    };
    static_assert(files.size() == static_cast<size_t>(GameAudio::Cue::SwingJump) + 1);
}

struct GameAudio::Playback
{
    // COM must outlive XAudio and all voices on the game thread.
    struct Apartment {
        HRESULT status = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        ~Apartment() { if (SUCCEEDED(status)) CoUninitialize(); }
    } apartment;
    struct Clip {
        std::unique_ptr<DirectX::SoundEffect> sound;
        std::unique_ptr<DirectX::SoundEffectInstance> loop;
    };
    std::array<Clip, files.size()> clips;
    // Drain the engine's voice callbacks while their SoundEffect buffer contexts still exist.
    DirectX::AudioEngine engine;
    float retryIn = 0.f;
    ~Playback() { engine.Suspend(); }
};

GameAudio::GameAudio() = default;
GameAudio::~GameAudio() = default;

void GameAudio::Initialize()
{
    try {
        m_playback = std::make_unique<Playback>();
    } catch (const std::exception& error) {
        LOG_WARNING(std::string("Audio initialization: ") + error.what());
        return;
    }
    for (size_t i = 0; i < files.size(); ++i) {
        try {
            m_playback->clips[i].sound = std::make_unique<DirectX::SoundEffect>(&m_playback->engine, files[i]);
        } catch (const std::exception& error) {
            LOG_WARNING(std::filesystem::path(files[i]).string() + ": " + error.what());
        }
    }
}

void GameAudio::Shutdown() { m_playback.reset(); }

void GameAudio::Update(float dt)
{
    if (!m_playback) return;
    auto& audio = *m_playback;
    if (audio.engine.Update()) return;
    audio.retryIn -= dt;
    if (audio.retryIn > 0.f) return;
    audio.retryIn = 2.f;
    try {
        audio.engine.Reset();
    } catch (const std::exception& error) {
        LOG_WARNING(error.what());
    }
}

void GameAudio::Play(Cue cue, float volume)
{
    if (!m_playback || !m_playback->engine.IsAudioDevicePresent() || volume <= 0.f) return;
    auto& clip = m_playback->clips[static_cast<size_t>(cue)];
    if (clip.sound) {
        try { clip.sound->Play(std::clamp(volume, 0.f, 1.f) * effectsGain, 0.f, 0.f); }
        catch (const std::exception& error) { LOG_WARNING(error.what()); }
    }
}

void GameAudio::StartLoop(Cue cue, float volume)
{
    if (volume <= .0001f) {
        StopLoop(cue);
        return;
    }
    if (!m_playback || !m_playback->engine.IsAudioDevicePresent()) return;
    auto& clip = m_playback->clips[static_cast<size_t>(cue)];
    if (!clip.sound) return;
    try {
        if (!clip.loop) clip.loop = clip.sound->CreateInstance();
        clip.loop->SetVolume(std::clamp(volume, 0.f, 1.f) * effectsGain);
        if (clip.loop->GetState() != DirectX::PLAYING) clip.loop->Play(true);
    } catch (const std::exception& error) { LOG_WARNING(error.what()); }
}

void GameAudio::StopLoop(Cue cue)
{
    if (!m_playback) return;
    auto& loop = m_playback->clips[static_cast<size_t>(cue)].loop;
    if (loop && loop->GetState() != DirectX::STOPPED) loop->Stop(true);
}

void GameAudio::StopLoops()
{
    if (m_playback)
        for (auto& clip : m_playback->clips)
            if (clip.loop) clip.loop->Stop();
}
