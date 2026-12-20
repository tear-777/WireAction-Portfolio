#pragma once

#include <chrono>

/**
 * @brief ゲーム内の時間を計測します。
 */
class GameTime
{
public:
    /**
     * @brief 計測を初期状態へ戻します。
     */
    void Reset();

    /**
     * @brief 前回の呼び出しからの経過時間を計測します。
     * 毎フレームの先頭で呼び出します。
     */
    void Tick();

    /**
     * @brief 前フレームからの経過秒数を取得します。
     */
    float GetDeltaSeconds() const;

    /**
     * @brief Resetからの合計経過秒数を取得します。
     */
    float GetTotalSeconds() const;

private:
    using Clock = std::chrono::steady_clock;

    Clock::time_point m_previousTime{};

    float m_deltaSeconds = 0.0f;
    float m_totalSeconds = 0.0f;
};