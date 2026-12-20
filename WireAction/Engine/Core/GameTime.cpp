#include "GameTime.h"

#include <algorithm>

void GameTime::Reset()
{
    m_previousTime = Clock::now();

    m_deltaSeconds = 0.0f;
    m_totalSeconds = 0.0f;
}

void GameTime::Tick()
{
    const Clock::time_point currentTime =
        Clock::now();

    const std::chrono::duration<float> elapsed =
        currentTime - m_previousTime;

    m_previousTime = currentTime;

    m_deltaSeconds = elapsed.count();

    // デバッグ停止やウィンドウ移動などで時間が大きく
    // 飛んだ場合に、物理計算が暴走するのを防ぐ
    constexpr float maximumDeltaSeconds = 0.1f;

    m_deltaSeconds = std::clamp(
        m_deltaSeconds,
        0.0f,
        maximumDeltaSeconds);

    m_totalSeconds += m_deltaSeconds;
}

float GameTime::GetDeltaSeconds() const
{
    return m_deltaSeconds;
}

float GameTime::GetTotalSeconds() const
{
    return m_totalSeconds;
}