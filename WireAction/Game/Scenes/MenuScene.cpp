#include "MenuScene.h"
#include "TitleSequence.h"
#include "TitleLogo.h"
#include "TitleMenuView.h"
#include "../GameAudio.h"
#include "../Settings/GameTuning.h"
#include "../../Engine/Input/Input.h"
#include "../../ThirdParty/imgui/imgui.h"
#include <algorithm>

namespace
{
    MenuRequest Replay(RunMode mode) {
        return mode==RunMode::TimeAttack?MenuRequest::TimeAttack:MenuRequest::FreeRun;
    }
    bool Confirm(const Input& input) {
        return input.IsKeyPressed(VK_SPACE) || input.IsKeyPressed(VK_RETURN);
    }
    void LoadingWipe(float amount) {
        if(amount<=0.f) return;
        const auto size=ImGui::GetIO().DisplaySize;
        const float edge=(size.x*1.27f)*amount, slant=size.x*.25f;
        auto* draw=ImGui::GetForegroundDrawList();
        const ImVec2 shape[]={{-slant-1,0},{edge,0},{edge-slant,size.y},{-slant-1,size.y}};
        draw->AddConvexPolyFilled(shape,4,IM_COL32(19,31,35,255));
        if(amount>.97f) {
            const char* text="読み込み中";
            const auto label=ImGui::CalcTextSize(text);
            draw->AddText({size.x-label.x-size.x*.055f,size.y*.91f},IM_COL32(245,226,193,255),text);
        }
    }
}

MenuScene::MenuScene(GameAudio& audio, const TimeAttackRecords& records) : MenuScene(audio, records, {}, Page::Start) {}
MenuScene::MenuScene(GameAudio& audio, const TimeAttackRecords& records, RunResult run, Page page)
    : m_audio(audio), m_records(records), m_sequence(page==Page::Result ? nullptr : std::make_unique<TitleSequence>(audio)), m_run(run), m_page(page)
{
    if (page==Page::Routes && run.mode==RunMode::TimeAttack)
        m_selected=static_cast<int>(TitleMenuView::Entry::Stage1)+std::clamp(run.stage,1,3)-1;
}
MenuScene::~MenuScene()=default;

bool MenuScene::OnInitialize()
{
    m_ranks=GameTuning::LoadTimeAttackRanks();
    if(m_page==Page::Result) return true;
    if(!m_sequence->Initialize()) return false;
    if(m_page==Page::Routes) m_sequence->FinishArrival();
    m_sequence->Update(GetCamera(),0);
    return true;
}

void MenuScene::ShowLoadFailure()
{
    m_loadFailed=true;
    m_armed=false;
    m_departure=MenuRequest::None;
    if(m_sequence) m_sequence->FinishArrival();
}

void MenuScene::OnDrawBackground()
{
    if(m_sequence) m_sequence->Draw(GetCamera());
}

void MenuScene::OpenPage(Page page)
{
    m_page=page;
    m_showLandingIntro=false;
    m_selected=0;
    m_armed=false;
    m_startQueued=false;
    m_loadFailed=false;
}

void MenuScene::Select(MenuRequest choice)
{
    m_armed=false;
    if(m_sequence && (choice==MenuRequest::TimeAttack || choice==MenuRequest::FreeRun)) {
        m_departure=choice;
        m_sequence->Depart();
    } else m_request=choice;
}

void MenuScene::OnUpdate(float dt,const Input& input)
{
    // ImGui activates a clicked choice on release. Consume that release on a newly opened page too.
    if(!input.IsKeyDown(VK_SPACE) && !input.IsKeyDown(VK_RETURN) && !input.IsKeyDown(VK_LBUTTON) &&
        !ImGui::IsMouseDown(ImGuiMouseButton_Left) && !ImGui::IsMouseReleased(ImGuiMouseButton_Left))
        m_armed=true;
    if(m_sequence) {
        if(m_page==Page::Start && m_armed && (Confirm(input) || input.IsKeyPressed(VK_LBUTTON)
            || ImGui::IsMouseClicked(ImGuiMouseButton_Left))) {
            m_startQueued=true;
            m_armed=false;
        }
        m_sequence->Update(GetCamera(),dt);
        if(m_sequence->GetPhase()!=TitleSequence::Phase::Rooftop) {
            LoadingWipe(m_sequence->WipeAmount());
            if(m_sequence->GetPhase()==TitleSequence::Phase::Loading)
                m_request=std::exchange(m_departure,MenuRequest::None);
            return;
        }
        if(m_page==Page::Start && m_startQueued) OpenPage(Page::Routes);
        else if(m_page==Page::Routes && (input.IsKeyPressed(VK_BACK) || input.IsKeyPressed(VK_GAMEPAD_B))) {
            OpenPage(Page::Start);
        }
    }
    if(m_page==Page::Start)
        TitleMenuView::DrawStart(input.UsesGamepadPrompts(),
            m_showLandingIntro ? m_sequence->RooftopSeconds() : TitleLogo::introDuration);
    else if(m_page==Page::Routes) DrawRoutes(input);
    else DrawResult(input);
}

void MenuScene::Navigate(const Input& input,int count)
{
    const float axis=input.GetMoveY();
    const int stick=axis>.5f?-1:axis<-.5f?1:0;
    const bool up = input.IsKeyPressed(VK_UP) || input.IsKeyPressed(VK_GAMEPAD_DPAD_UP);
    const bool down = input.IsKeyPressed(VK_DOWN) || input.IsKeyPressed(VK_GAMEPAD_DPAD_DOWN);
    int step = static_cast<int>(down) - static_cast<int>(up);
    if (!up && !down && !m_axisHeld)
        step = stick;
    m_selected=(m_selected+count+step)%count;
    m_axisHeld=stick!=0;
}

void MenuScene::DrawRoutes(const Input& input)
{
    using Entry=TitleMenuView::Entry;
    const int previous=m_selected;
    Navigate(input,static_cast<int>(Entry::Count));
    const bool clicked=TitleMenuView::DrawEntries(m_records,m_ranks,m_selected,m_loadFailed,input.UsesGamepadPrompts());
    if(!m_armed) return;
    if(!clicked && !Confirm(input)) {
        if(m_selected!=previous)
            m_audio.Play(GameAudio::Cue::StageSelectMove, .44f);
        return;
    }
    const auto choice=static_cast<Entry>(m_selected);
    switch(choice) {
    case Entry::FreeRun: Select(MenuRequest::FreeRun); break;
    case Entry::Stage1: case Entry::Stage2: case Entry::Stage3:
        m_run.stage=m_selected-static_cast<int>(Entry::Stage1)+1;
        Select(MenuRequest::TimeAttack); break;
#ifdef _DEBUG
    case Entry::Training: Select(MenuRequest::Training); break;
#endif
    default: break;
    }
}

void MenuScene::DrawResult(const Input& input)
{
    Navigate(input,2);
    const bool clicked=TitleMenuView::DrawResult(m_run,m_records,m_ranks,m_selected,m_loadFailed,input.UsesGamepadPrompts());
    if (m_armed && (clicked || Confirm(input)))
        Select(m_selected==0 ? Replay(m_run.mode) : MenuRequest::StageSelect);
}
