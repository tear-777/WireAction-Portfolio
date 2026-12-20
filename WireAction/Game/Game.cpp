#include "Game.h"
#include "../Engine/Core/Application.h"

#include <algorithm>
#include <memory>
#include <Windows.h>

#include "../Engine/Core/Logger.h"
#include "../Engine/Graphics/BasicShader.h"
#include "../Engine/Graphics/LightingShader.h"
#include "../Engine/Graphics/Renderer.h"
#include "../Engine/Graphics/TextureShader.h"

#include "Scenes/WirePlaygroundScene.h"
#include "Scenes/MenuScene.h"
#include "Scenes/RaceHud.h"
#include "Scenes/UiFonts.h"
#include "Settings/GameTuning.h"
#ifdef _DEBUG
#include "Debug/GameDebugUI.h"
#endif
#include "../Engine/Graphics/ImGuiBackend.h"

bool Game::Initialize()
{
    if (m_initialized)
    {
        LOG_WARNING(
            "Game is already initialized.");

        return true;
    }

    LOG_INFO(
        "Game initialization started.");

    // DirectX 11を初期化
    GameTuning::ApplyStartupDisplayMode();
    if (!Renderer::Initialize())
    {
        LOG_ERROR(
            "Renderer initialization failed.");

        return false;
    }

    LOG_INFO(
        "Renderer initialized.");

    // 頂点カラー用シェーダーを初期化
    if (!BasicShader::Initialize())
    {
        LOG_ERROR(
            "BasicShader initialization failed.");

        Renderer::Shutdown();

        return false;
    }

    LOG_INFO(
        "BasicShader initialized.");

    // テクスチャ用シェーダーを初期化
    if (!TextureShader::Initialize())
    {
        LOG_ERROR(
            "TextureShader initialization failed.");

        BasicShader::Shutdown();
        Renderer::Shutdown();

        return false;
    }

    LOG_INFO(
        "TextureShader initialized.");

    // ライティング用シェーダーを初期化
    if (!LightingShader::Initialize())
    {
        LOG_ERROR(
            "LightingShader initialization failed.");

        TextureShader::Shutdown();
        BasicShader::Shutdown();
        Renderer::Shutdown();

        return false;
    }

    // スピードブラーを初期化
    if (!m_speedBlurRenderer.Initialize())
    {
        LOG_WARNING(
            "SpeedBlurRenderer initialization failed.");
    }

    LOG_INFO(
        "LightingShader initialized.");

    // -----------------------------------------
    // ステージ別の記録を読み込んでタイトルへ
    // -----------------------------------------

    m_records.Load();
    if (!m_sceneManager.Initialize(std::make_unique<MenuScene>(m_audio, m_records)))
    {
        LOG_ERROR(
            "Title scene initialization failed.");

        LightingShader::Shutdown();
        TextureShader::Shutdown();
        BasicShader::Shutdown();
        Renderer::Shutdown();

        return false;
    }

    LOG_INFO(
        "Title scene initialized.");

    m_input.Reset();
    if (!ImGuiBackend::Initialize())
    {
        LOG_ERROR("Dear ImGui initialization failed.");
        m_sceneManager.Shutdown();
        LightingShader::Shutdown();
        TextureShader::Shutdown();
        BasicShader::Shutdown();
        Renderer::Shutdown();
        return false;
    }
    UiFonts::Load();
    m_audio.Initialize();
    m_lastDisplayRevision = Application::displayRevision;
    m_gameTime.Reset();

    m_physicsAccumulator =
        0.0f;

    m_initialized =
        true;

    LOG_INFO(
        "Game initialization completed.");

    return true;
}

void Game::RunFrame()
{
    ENGINE_ASSERT(
        m_initialized,
        "Game::RunFrame called before initialization.");

    if (!m_initialized)
    {
        return;
    }

    if (m_lastDisplayRevision != Application::displayRevision)
    {
        m_input.SetMouseCaptured(false);
        m_input.Reset(); // Re-arm the controller only after its controls return to neutral.
        if (!Renderer::Resize(Application::GetWidth(), Application::GetHeight()))
        {
            LOG_ERROR("Window resize failed.");
            PostQuitMessage(1);
            return;
        }
        m_lastDisplayRevision = Application::displayRevision;
        m_gameTime.Reset();
    }
    m_gameTime.Tick();
    m_audio.Update(m_gameTime.GetDeltaSeconds());
    m_input.Update();
    ImGuiBackend::BeginFrame(m_input);
    bool changingScene=false;
    bool enteringTimeAttack=false;
    const auto previousBeat = m_run.countdown.CurrentBeat();
    float simulationDelta = m_gameTime.GetDeltaSeconds();
    const bool finishRequested=Input::ConsumeRunEnd();
    if(auto* menu=dynamic_cast<MenuScene*>(m_sceneManager.GetCurrentScene())) {
        ImGuiBackend::SetDebugOverlayVisible(false);
        const auto request = menu->TakeRequest();
        if(request!=MenuRequest::None) {
            if(request==MenuRequest::TimeAttack || request==MenuRequest::FreeRun) {
                const auto mode=request==MenuRequest::TimeAttack?RunMode::TimeAttack:RunMode::FreeRun;
                enteringTimeAttack = mode == RunMode::TimeAttack;
                m_sceneManager.RequestSceneChange(std::make_unique<WirePlaygroundScene>(m_audio,mode,mode==RunMode::FreeRun?1:menu->StageNumber()));
                m_run={};
                m_resultRetryRequired=false;
            }
            else if(request==MenuRequest::StageSelect) {
                m_sceneManager.RequestSceneChange(std::make_unique<MenuScene>(m_audio,m_records,menu->GetRun(),MenuScene::Page::Routes));
            }
#ifdef _DEBUG
            else if(request==MenuRequest::Training){
                m_sceneManager.RequestSceneChange(WirePlaygroundScene::CreateTraining(m_audio));
                m_run={};m_resultRetryRequired=false;
            }
#endif
            else m_sceneManager.RequestSceneChange(std::make_unique<MenuScene>(m_audio,m_records));
            changingScene=true;
        }
    } else if(auto* playground=dynamic_cast<WirePlaygroundScene*>(m_sceneManager.GetCurrentScene())) {
        const bool finishNow = finishRequested || m_input.IsKeyPressed(VK_F10);
        simulationDelta = m_run.countdown.Advance(simulationDelta);
        const bool timed = playground->GetRunMode() == RunMode::TimeAttack;
        const bool wasOver = m_run.ShowingClear() || m_run.finished;
        m_run.Update(timed || m_playInputArmed ? simulationDelta : 0.f,
            !m_run.countdown.Waiting() && playground->ReachedTimeGoal(), finishNow);
        // Freeze the comparison before saving. A retry of the result screen is not a new run.
        if (!wasOver && (m_run.ShowingClear() || m_run.finished)) {
            const int stage = playground->StageNumber();
            m_result = {m_run.elapsed, playground->GetRunMode(), m_run.ShowingClear(), stage,
                        m_records.ForStage(stage).front()};
            m_records.Record(m_result);
        }
        if(m_run.finished && (!m_resultRetryRequired || finishNow)) {
            m_sceneManager.RequestSceneChange(std::make_unique<MenuScene>(m_audio,m_records,m_result));
            changingScene=true;
        }
    }
    if(changingScene) {
        m_audio.StopLoops();
        m_speedBlurRenderer.ResetMotion();
        m_input.SetMouseCaptured(false);
        if (!enteringTimeAttack) m_input.Reset();
        m_physicsAccumulator=0.f;
        m_playInputArmed=enteringTimeAttack; // Three seconds of neutral scene input consume the menu press.
        ImGuiBackend::SetDebugOverlayVisible(false);
    }
    const auto* activePlayground=dynamic_cast<WirePlaygroundScene*>(m_sceneManager.GetCurrentScene());
    const bool playing=!changingScene && activePlayground;
    const bool waitingForGo = playing && activePlayground->GetRunMode() == RunMode::TimeAttack && m_run.countdown.Waiting();
#ifdef _DEBUG
    if(playing)GameDebugUI::Draw(m_sceneManager.GetCurrentScene(), m_speedBlurRenderer);
#endif
    RaceHud hud;
    bool hudMouse = false;
    if (playing) {
        const auto panel = hud.DrawStatus(activePlayground->GetRunMode(), activePlayground->StageNumber(),
                                          m_run, m_resultRetryRequired);
        if (panel.endRequested) Input::RequestRunEnd();
        hudMouse = panel.hovered && (m_input.IsKeyDown(VK_LBUTTON) || m_input.IsKeyDown(VK_RBUTTON));
    }

    ImGuiBackend::ApplyInputCapture(m_input);
    if (hudMouse) m_input.ApplyUICapture(true, false);
    if(playing && !m_playInputArmed) {
        if(!m_input.IsKeyDown(VK_SPACE) && !m_input.IsKeyDown(VK_LBUTTON) && !m_input.IsKeyDown(VK_F10))
            m_playInputArmed=true;
        else m_input.ApplyUICapture(true,true);
    }

    const float deltaSeconds =
        changingScene ? 0.f : simulationDelta;
    if(!playing)m_input.SetMouseCaptured(false);

    // 右クリックを押したらマウスを固定
    if (playing && !waitingForGo && m_input.IsKeyPressed(
        VK_RBUTTON))
    {
        m_input.SetMouseCaptured(
            true);
    }

    // 右クリックを離したら固定解除
    if (m_input.IsKeyReleased(
        VK_RBUTTON))
    {
        m_input.SetMouseCaptured(
            false);
    }

    constexpr float fixedDeltaSeconds =
        1.0f / 60.0f;

    constexpr int maximumPhysicsSteps =
        8;

    const float maximumAccumulatedTime =
        fixedDeltaSeconds *
        maximumPhysicsSteps;

    // 物理更新にまだ使っていない時間を蓄積
    m_physicsAccumulator =
        (std::min)(
            m_physicsAccumulator +
            deltaSeconds,
            maximumAccumulatedTime);

    int physicsStepCount =
        0;

    // 固定60Hzで物理処理を更新
    while (m_physicsAccumulator >=
        fixedDeltaSeconds &&
        physicsStepCount <
        maximumPhysicsSteps)
    {
        m_sceneManager.FixedUpdate(
            fixedDeltaSeconds);

        m_physicsAccumulator -=
            fixedDeltaSeconds;

        ++physicsStepCount;
    }

    // 入力・カメラ・デバッグ表示を更新
    if (auto* scene = m_sceneManager.GetCurrentScene())
        scene->SetRenderAlpha(m_physicsAccumulator / fixedDeltaSeconds);
    // Keep polling the physical controls during the count so held steering works on GO.
    static const Input neutralInput;
    if (!m_sceneManager.Update(deltaSeconds, enteringTimeAttack || waitingForGo ? neutralInput : m_input)) {
        LOG_ERROR("Scene change failed.");
        if (auto* menu = dynamic_cast<MenuScene*>(m_sceneManager.GetCurrentScene())) menu->ShowLoadFailure();
        else if (m_run.finished) m_resultRetryRequired = true;
    } else if (enteringTimeAttack) {
        m_run.countdown.Start();
    }

    // プレイ中のシーンを取得
    auto* playground =
        dynamic_cast<WirePlaygroundScene*>(
            m_sceneManager.GetCurrentScene());

    // プレイヤーの速度を取得
    const float speed =
        playground
        ? playground->GetPlayerSpeed()
        : 0.0f;

    if (playground) m_speedBlurRenderer.GetSettings() = playground->GetSpeedBlurSettings();
    m_speedBlurRenderer.UpdateWind(playground ? playground->GetFlightVelocityInView() : DirectX::XMFLOAT3{},
        deltaSeconds, playground && playground->ShowsFlightWind(),
        playground ? playground->FlightWindBoost() : 0.f,
        playground ? playground->FlightWindEdges() : DirectX::XMFLOAT4{});

    // ブラー強度を更新
    m_speedBlurRenderer.Update(
        speed,
        deltaSeconds);

    // 描画開始
    auto* output = Renderer::GetBackBufferView();
    auto* sceneTarget = playground ? m_speedBlurRenderer.PrepareSceneTarget(output) : nullptr;
    Renderer::BeginFrame(
        0.05f,
        0.05f,
        0.1f,
        1.0f, sceneTarget);

    // 通常のシーン描画
    m_sceneManager.Draw();

    // プレイ中のみブラーを描画
    if (sceneTarget)
    {
        m_speedBlurRenderer.Draw(output);
    }

    // UIはブラーの後に描画
    if (playground) {
        playground->DrawTargetMarkers();
        if (!changingScene && playground->GetRunMode() == RunMode::TimeAttack)
            playground->DrawCourseTarget(hud);
    }
    const bool showCountdown = playground && playground->GetRunMode() == RunMode::TimeAttack
        && m_run.countdown.CurrentBeat() != RaceCountdown::Beat::Hidden;
    if (showCountdown) RaceHud::DrawCountdown(m_run.countdown);
    ImGuiBackend::Render();

    // 画面へ表示
    Renderer::EndFrame();
    if (showCountdown && (enteringTimeAttack || previousBeat != m_run.countdown.CurrentBeat())) {
        m_audio.Play(m_run.countdown.CurrentBeat() == RaceCountdown::Beat::Go ?
            GameAudio::Cue::RaceGo : GameAudio::Cue::RaceCount);
    }
    if (changingScene) m_gameTime.Reset(); // Exclude loading and the first presentation from the new scene's clock.
}

void Game::Shutdown()
{
    if (!m_initialized)
    {
        return;
    }

    LOG_INFO(
        "Game shutdown started.");

    m_input.SetMouseCaptured(
        false);

    // 初期化と逆順で終了
    ImGuiBackend::Shutdown();
    m_sceneManager.Shutdown();
    m_speedBlurRenderer.Shutdown();
    m_audio.Shutdown();

    LightingShader::Shutdown();
    TextureShader::Shutdown();
    BasicShader::Shutdown();
    Renderer::Shutdown();

    m_physicsAccumulator =
        0.0f;

    m_initialized =
        false;

    LOG_INFO(
        "Game shutdown completed.");
}
