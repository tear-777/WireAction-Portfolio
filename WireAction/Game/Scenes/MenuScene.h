#pragma once
#include "../../Engine/Scene/Scene.h"
#include "../RunProgress.h"
#include "../TimeAttackRanks.h"
#include <memory>
#include <utility>

class GameAudio;
class TimeAttackRecords;
class TitleSequence;
enum class MenuRequest { None, TimeAttack, FreeRun, StageSelect, Training };

class MenuScene final : public Scene
{
public:
    enum class Page { Start, Routes, Result };
    MenuScene(GameAudio& audio, const TimeAttackRecords& records);
    MenuScene(GameAudio& audio, const TimeAttackRecords& records, RunResult run, Page page=Page::Result);
    ~MenuScene() override;
    MenuRequest TakeRequest() { return std::exchange(m_request, MenuRequest::None); }
    int StageNumber() const {return m_run.stage;}
    const RunResult& GetRun() const { return m_run; }
    void ShowLoadFailure();
protected:
    bool OnInitialize() override;
    void OnUpdate(float dt, const Input& input) override;
    void OnDrawBackground() override;
private:
    void OpenPage(Page page);
    void Select(MenuRequest choice);
    void Navigate(const Input& input, int count);
    void DrawRoutes(const Input& input);
    void DrawResult(const Input& input);
    GameAudio& m_audio;
    const TimeAttackRecords& m_records;
    TimeAttackRanks m_ranks;
    std::unique_ptr<TitleSequence> m_sequence;
    RunResult m_run{};
    MenuRequest m_request=MenuRequest::None, m_departure=MenuRequest::None;
    Page m_page=Page::Start;
    bool m_startQueued=false, m_armed=false, m_axisHeld=false, m_loadFailed=false;
    bool m_showLandingIntro=true;
    int m_selected=0;
};
