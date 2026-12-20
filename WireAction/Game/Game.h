#pragma once

#include "../Engine/Core/GameTime.h"
#include "../Engine/Input/Input.h"
#include "../Engine/Scene/SceneManager.h"
#include "../Engine/Graphics/SpeedBlurRenderer.h"
#include "RunProgress.h"
#include "TimeAttackRecords.h"
#include "GameAudio.h"

/**
 * @brief ゲーム全体を管理します。
 */
class Game
{
public:
    Game() = default;
    ~Game() = default;

    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;

    bool Initialize();
    void RunFrame();
    void Shutdown();

private:
    GameAudio m_audio;
    TimeAttackRecords m_records;
    SceneManager m_sceneManager;
    GameTime m_gameTime;
    Input m_input;

    float m_physicsAccumulator = 0.0f;
    unsigned m_lastDisplayRevision = 0;
    RunProgress m_run;
    RunResult m_result{};
    bool m_resultRetryRequired = false;
    bool m_playInputArmed = false;

    bool m_initialized = false;

    SpeedBlurRenderer m_speedBlurRenderer;
};
