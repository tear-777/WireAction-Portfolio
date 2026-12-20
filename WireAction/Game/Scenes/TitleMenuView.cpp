#include "TitleMenuView.h"
#include "TitleLogo.h"
#include "UiFonts.h"
#include "../RunProgress.h"
#include "../TimeAttackRecords.h"
#include "../TimeAttackRanks.h"
#include "../../ThirdParty/imgui/imgui.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>

namespace
{
    using Entry = TitleMenuView::Entry;
    constexpr char gameTitle[] = "WIRE ACTION";
    constexpr ImU32 ink = IM_COL32(250,245,230,255), gold = IM_COL32(241,183,105,255);
    constexpr ImU32 accent = IM_COL32(255,200,113,255);
    constexpr std::array labels = {"FREE RUN", "STAGE 1", "STAGE 2", "STAGE 3",
#ifdef _DEBUG
        "従来の練習場",
#endif
    };
    static_assert(labels.size() == static_cast<int>(Entry::Count));
    static_assert(static_cast<int>(Entry::Stage3)-static_cast<int>(Entry::Stage1)+1 == TimeAttackRecords::stageCount);
    static_assert(TimeAttackRanks::defaults.size()==TimeAttackRecords::stageCount);

    struct Layout {
        ImVec2 screen = ImGui::GetIO().DisplaySize;
        float scale = std::min({screen.x/1280.f, screen.y/720.f, 2.f});
        float left = screen.x*.075f;
        float width = 418.f*scale;
        float firstY = screen.y*.375f + 24.f*scale;
        float stageY = firstY + 103.f*scale;
        float RowY(int i) const {
            if (i == 0) return firstY;
            if (i <= 3) return stageY + (i-1)*62.f*scale;
            return stageY + (2*62.f+67.f+(i-4)*30.f)*scale;
        }
        float Height(int i) const { return (i <= 3 ? 55.f : 26.f)*scale; }
    };

    void OutlinedText(ImDrawList* draw, ImFont* face, float size, ImVec2 pos,
                      const char* label, ImU32 color, float edge) {
        for (ImVec2 offset : {ImVec2{-edge,0}, ImVec2{edge,0}, ImVec2{0,-edge}, ImVec2{0,edge}})
            draw->AddText(face,size,{pos.x+offset.x,pos.y+offset.y},IM_COL32(20,29,32,146),label);
        draw->AddText(face,size,{pos.x+edge,pos.y+edge*2},IM_COL32(20,29,32,150),label);
        draw->AddText(face,size,pos,color,label);
    }
    void DrawTitle(const Layout& layout, float seconds=TitleLogo::introDuration) {
        TitleLogo::Draw(gameTitle,layout.left,layout.firstY-126.f*layout.scale,layout.scale,seconds);
    }
    void DrawBoldLabel(ImDrawList* draw, float size, ImVec2 pos, const char* caption, ImU32 color, float edge) {
        auto* face=UiFonts::Button();
        const float radius=std::max(1.f,std::round(edge));
        const float diagonal=std::round(radius*.7071f);
        const ImVec2 outline[]={{-radius,0},{radius,0},{0,-radius},{0,radius},
            {-diagonal,-diagonal},{diagonal,-diagonal},{-diagonal,diagonal},{diagonal,diagonal}};
        for (const auto offset : outline)
            draw->AddText(face,size,{pos.x+offset.x,pos.y+offset.y},IM_COL32(6,8,10,232),caption);
        draw->AddText(face,size,pos,color,caption);
    }
    void DrawColumnHeading(ImDrawList* draw, const Layout& layout, float x, const char* caption, bool centered=false) {
        auto* face=UiFonts::Button();
        const float s=layout.scale, size=27.f*s;
        if (centered) x-=UiFonts::TextWidth(face,size,caption)*.5f;
        const float y=layout.stageY-19.f*s-UiFonts::GlyphCenterY(face,size,'T');
        DrawBoldLabel(draw,size,{std::round(x),std::round(y)},caption,IM_COL32(255,223,76,255),1.55f*s);
    }

    void DrawRank(ImDrawList* draw, ImVec2 center, float s, TimeRank rank) {
        ImU32 fill=ink;
        switch (rank) {
        case TimeRank::Unranked:
            draw->AddLine({center.x-8*s,center.y},{center.x+8*s,center.y},IM_COL32(9,15,20,210),6*s);
            draw->AddLine({center.x-7*s,center.y},{center.x+7*s,center.y},IM_COL32(193,201,204,255),3*s);
            return;
        case TimeRank::S: fill=IM_COL32(255,224,75,255); break;
        case TimeRank::A: fill=IM_COL32(199,223,244,255); break;
        case TimeRank::B: fill=IM_COL32(236,157,98,255); break;
        case TimeRank::C: break;
        }
        const char text[]={static_cast<char>(rank),0};
        const float size=(rank==TimeRank::S ? 47.f : 44.f)*s;
        auto* face=UiFonts::Button();
        const auto* g=face->GetFontBaked(size)->FindGlyph(text[0]);
        const ImVec2 pos{std::round(center.x-(g->X0+g->X1)*.5f),std::round(center.y-(g->Y0+g->Y1)*.5f)};
        if (rank==TimeRank::S) {
            // Fade the halo outwards so the enlarged result badge has no repeated glyph edges.
            for (int i=0;i<16;++i) {
                const float spread=i*.63f;
                draw->AddEllipseFilled(center,{(8.5f+spread)*s,(14.f+spread)*s},IM_COL32(255,189,23,17-i));
            }
        }
        DrawBoldLabel(draw,size,pos,text,fill,1.8f*s);
    }

    // The stage number stays in its own column as the selected word grows.
    void DrawEntryLabel(ImDrawList* draw, int index, bool focused, float x, float mid, float s) {
        const ImU32 color=focused?ink:IM_COL32(241,237,225,255);
        if (index>static_cast<int>(Entry::Stage3)) {
            auto* font=UiFonts::Menu();
            OutlinedText(draw,font,20*s,{x,mid-UiFonts::GlyphCenterY(font,20*s,U'従')},labels[index],color,1.2f*s);
            return;
        }
        const bool freeRun=index==static_cast<int>(Entry::FreeRun);
        auto* face=UiFonts::Button();
        const float size=s*(freeRun ? (focused?52.f:48.f) : (focused?41.f:39.f));
        const float spacing=s*(freeRun?1.35f:1.1f);
        const float y=std::round(mid-UiFonts::GlyphCenterY(face,size,'E'));
        auto* baked=face->GetFontBaked(size);
        const char* label=labels[index];
        float pen=x-baked->FindGlyph(*label)->X0;
        for (const char* p=label; *p; ++p) {
            if (*p==' ') {pen+=size*.215f; continue;}
            const auto* glyph=baked->FindGlyph(*p);
            if (*p>='0' && *p<='9') pen=x+97.f*s-(glyph->X0+glyph->X1)*.5f;
            const char letter[]={*p,0};
            OutlinedText(draw,face,size,{std::round(pen),y},letter,color,1.4f*s);
            pen+=glyph->AdvanceX+spacing;
        }
    }

    std::string FormatTime(int ticks) {
        char text[24];
        std::snprintf(text,sizeof(text),"%02d:%02d.%02d",ticks/6000,ticks/100%60,ticks%100);
        return text;
    }

    // Keep the punctuation and all six digits aligned even for narrow glyphs such as 1.
    void DrawTimeDigits(ImDrawList* draw, ImVec2 center, int ticks, ImU32 color,
                        float size, float digitWidth, float edge=0.f) {
        const std::string text=ticks ? FormatTime(ticks) : "--:--.--";
        // Fit long runs (100+ minutes) inside the same column.
        const float fit=7.f/(static_cast<float>(text.size())-1);
        size*=fit;
        auto* face=UiFonts::Button();
        const float digitY=center.y-UiFonts::GlyphCenterY(face,size,'0');
        auto* baked=face->GetFontBaked(size);
        float x=center.x-3.5f*digitWidth;
        digitWidth*=fit;
        for (const char c : text) {
            const float cell=(c==':' || c=='.') ? digitWidth*.5f : digitWidth;
            const auto* glyph=baked->FindGlyph(c);
            const float px=x+(cell-glyph->X0-glyph->X1)*.5f;
            const float py=(c=='-' || c==':') ? center.y-(glyph->Y0+glyph->Y1)*.5f : digitY;
            const char letter[]={c,0};
            const ImVec2 pos{std::round(px),std::round(py)};
            if (edge>0.f) OutlinedText(draw,face,size,pos,letter,color,edge);
            else draw->AddText(face,size,pos,color,letter);
            x+=cell;
        }
    }

    void DrawRecordNotice(const Layout& layout, TimeAttackRecords::Status status, float y) {
        using Status=TimeAttackRecords::Status;
        const char* message=nullptr;
        switch (status) {
        case Status::Ready: return;
        case Status::Recovered: message="バックアップから記録を読み込みました。"; break;
        case Status::NewerVersion: message="新しいバージョンの記録があるため、今回は保存できません。"; break;
        case Status::Unreadable: message="記録を読み込めません。今回の記録は終了時に消えます。"; break;
        case Status::WriteFailed: message="記録を保存できませんでした。次の完走時に再試行します。"; break;
        }
        OutlinedText(ImGui::GetForegroundDrawList(),ImGui::GetFont(),22.f*layout.scale,
                     {layout.left,y},message,accent,layout.scale);
    }
    void DrawTopThree(ImDrawList* draw, const Layout& layout, float top,
                      const TimeAttackRecords::Times& times, int current) {
        const float s=layout.scale, x=layout.left+650.f*s;
        auto* face=UiFonts::Button();
        draw->AddText(face,30*s,{x,top},gold,"TOP 3");
        constexpr std::array places={"01","02","03"};
        static_assert(places.size()==TimeAttackRecords::Times{}.size());
        for (size_t i=0;i<times.size();++i) {
            const float mid=top+(71.f+61.f*static_cast<float>(i))*s;
            const bool highlight=times[i] && times[i]==current;
            const ImU32 color=highlight ? accent : ink;
            if (highlight) {
                draw->AddRectFilled({x-16*s,mid-26*s},{x+390*s,mid+26*s},IM_COL32(49,65,68,255),3*s);
                draw->AddRectFilled({x-16*s,mid-26*s},{x-12*s,mid+26*s},accent);
            }
            draw->AddText(face,30*s,{x,mid-UiFonts::GlyphCenterY(face,30*s,'0')},highlight ? accent : gold,places[i]);
            DrawTimeDigits(draw,{x+140*s,mid},times[i],times[i] ? color : IM_COL32(150,162,165,255),45*s,20*s);
            if (highlight)
                draw->AddText(face,24*s,{x+284*s,mid-UiFonts::GlyphCenterY(face,24*s,'N')},accent,"THIS RUN");
        }
    }

    void DrawRunSummary(ImDrawList* draw, const Layout& layout, float top, const RunResult& run,
                        const TimeAttackRecords& records, const TimeAttackRanks& ranks) {
        const bool timed=run.mode==RunMode::TimeAttack;
        const float s=layout.scale, x=layout.left;
        auto* face=UiFonts::Button();
        const std::string mode=timed ? "TIME ATTACK    /    STAGE "+std::to_string(run.stage) : "FREE RUN";
        draw->AddText(face,66*s,{x,top},ink,"RESULT");
        draw->AddText(face,34*s,{x+207*s,top+23*s},gold,mode.c_str());
        draw->AddLine({x,top+78*s},{x+1088*s,top+78*s},IM_COL32(96,114,118,255),1.5f*s);
        const int ticks=RunCentiseconds(run.elapsedSeconds);
        const char* metric=timed && run.cleared ? "CLEAR TIME" : "ELAPSED TIME";
        draw->AddText(face,30*s,{x,top+102*s},gold,metric);
        const auto time=FormatTime(ticks);
        const float timeSize=122*s*std::min(1.f,410*s/UiFonts::TextWidth(face,122*s,time.c_str()));
        draw->AddText(face,timeSize,{x-4*s,top+188*s-timeSize*.5f},ink,time.c_str());
        if (!timed) return;

        DrawTopThree(draw,layout,top+102*s,records.ForStage(run.stage),run.cleared ? ticks : 0);
        const ImVec2 comparison{x,top+251*s};
        if (!run.cleared) {
            draw->AddText(ImGui::GetFont(),25*s,comparison,ink,"途中終了のため、記録には残りません。");
            return;
        }
        const float rankCenter=x+501*s;
        draw->AddText(face,30*s,{rankCenter-UiFonts::TextWidth(face,30*s,"RANK")*.5f,top+102*s},gold,"RANK");
        DrawRank(draw,{rankCenter,top+193*s},2.35f*s,ranks.Evaluate(run.stage,ticks));
        const int delta=ticks-run.previousBest;
        if (!run.previousBest || delta<0) {
            draw->AddText(face,33*s,comparison,accent,"NEW BEST");
            if (run.previousBest)
                draw->AddText(face,33*s,{x+143*s,comparison.y},accent,("-"+FormatTime(-delta)).c_str());
        } else if (!delta) {
            draw->AddText(face,33*s,comparison,accent,"BEST TIME TIED");
        } else {
            draw->AddText(face,33*s,comparison,ink,("VS BEST    +"+FormatTime(delta)).c_str());
        }
    }

    void DrawWireFrame(ImDrawList* draw, const Layout& layout, float top, float height) {
        const float s=layout.scale, left=layout.left, right=left+layout.width, bottom=top+height;
        const ImVec2 pin{right-6*s,top+6*s};
        const ImVec2 plate[]={{left,top+9*s},{left+9*s,top},{right-20*s,top},
            {right-29*s,bottom-17*s},{right-50*s,bottom},{left,bottom}};
        draw->AddConvexPolyFilled(plate,6,IM_COL32(27,41,45,239));
        const ImVec2 wire[]={{left,top+9*s},{left,bottom},{right-49*s,bottom},
            {right-23*s,bottom-23*s},pin};
        draw->AddPolyline(wire,5,IM_COL32(32,39,40,255),0,4.5f*s);
        draw->AddPolyline(wire,5,gold,0,2.2f*s);
        draw->AddCircleFilled(pin,4.8f*s,IM_COL32(29,40,43,255),24);
        draw->AddCircle(pin,4.6f*s,gold,24,1.7f*s);
    }

    void DrawPadButton(ImDrawList* draw, ImVec2 center, float radius, char button) {
        draw->AddCircleFilled(center,radius*1.05f,IM_COL32(25,31,34,245),48);
        draw->AddCircle(center,radius,gold,48,radius*.10f);
        const float size=radius*1.77f;
        auto* font=UiFonts::Button();
        const auto* key=font->GetFontBaked(size)->FindGlyph(button);
        const char label[]={button,0};
        draw->AddText(font,size,{center.x-(key->X0+key->X1)*.5f,center.y-(key->Y0+key->Y1)*.5f},ink,label);
    }

    void DrawGuide(const Layout& layout, float mid, bool gamepad, bool showBack) {
        auto* draw=ImGui::GetBackgroundDrawList();
        auto* font=ImGui::GetFont();
        const float s=layout.scale, size=23.f*s, radius=14.f*s, gap=9.f*s;
        const char* select=gamepad ? "十字キー / 左スティック" : "↑ ↓ / W S";
        const char* confirm="Enter / 左クリック";
        const float selectWidth=UiFonts::TextWidth(font,size,select);
        const float confirmWidth=gamepad ? 2*radius : UiFonts::TextWidth(font,size,confirm);
        const float backWidth=gamepad ? 2*radius : UiFonts::TextWidth(font,size,"Backspace");
        const float selectLabel=UiFonts::TextWidth(font,size,"選択");
        const float confirmLabel=UiFonts::TextWidth(font,size,"決定");
        const float spacing=26.f*s;
        const float width=selectWidth+gap+selectLabel+spacing+confirmWidth+gap+confirmLabel+
            (showBack ? spacing+backWidth+gap+UiFonts::TextWidth(font,size,"戻る") : 0.f);
        const float top=mid-UiFonts::GlyphCenterY(font,size,U'選');
        float x=layout.left+14.f*s;
        draw->AddRectFilled({layout.left,mid-22*s},{x+width+14*s,mid+22*s},IM_COL32(15,27,33,216),5*s);
        draw->AddText(font,size,{x,top},gold,select);
        x+=selectWidth+gap;
        draw->AddText(font,size,{x,top},ink,"選択");
        x+=selectLabel+spacing;
        if (gamepad) DrawPadButton(draw,{x+radius,mid},radius,'A');
        else draw->AddText(font,size,{x,top},gold,confirm);
        x+=confirmWidth+gap;
        draw->AddText(font,size,{x,top},ink,"決定");
        if (!showBack) return;
        x+=confirmLabel+spacing;
        if (gamepad) DrawPadButton(draw,{x+radius,mid},radius,'B');
        else draw->AddText(font,size,{x,top},gold,"Backspace");
        draw->AddText(font,size,{x+backWidth+gap,top},ink,"戻る");
    }
}

void TitleMenuView::DrawStart(bool gamepad, float landingSeconds)
{
    const Layout layout;
    if (layout.scale<=0.f) return;
    DrawTitle(layout,landingSeconds);
    const float opacity=TitleLogo::PromptOpacity(landingSeconds);
    if (opacity<=0.f) return;
    auto* draw=ImGui::GetBackgroundDrawList();
    const int promptStart=draw->VtxBuffer.Size;
    auto* words=ImGui::GetFont();
    const float s=layout.scale, size=52*s, radius=26*s, gap=13*s;
    const float mid=layout.screen.y*.70f, top=mid-UiFonts::GlyphCenterY(words,size,'P');
    const float pressWidth=UiFonts::TextWidth(words,size,"Press");
    const float keySize=39*s;
    auto* keyFont=UiFonts::Button();
    const float enterWidth=UiFonts::TextWidth(keyFont,keySize,"Enter");
    const float keyWidth=gamepad ? 2*radius : enterWidth+30*s;
    const float width=pressWidth+2*gap+keyWidth+UiFonts::TextWidth(words,size,"to Start");
    const float left=(layout.screen.x-width)*.5f;
    const float keyLeft=left+pressWidth+gap;
    OutlinedText(draw,words,size,{left,top},"Press",ink,1.25f*s);
    if (gamepad) {
        DrawPadButton(draw,{keyLeft+radius,mid},radius,'A');
    } else {
        const ImVec2 min{keyLeft,mid-radius}, max{keyLeft+keyWidth,mid+radius};
        draw->AddRectFilled(min,max,IM_COL32(25,31,34,245),8*s);
        draw->AddRect(min,max,gold,8*s,0,2.5f*s);
        draw->AddText(keyFont,keySize,{keyLeft+15*s,mid-UiFonts::GlyphCenterY(keyFont,keySize,'E')},ink,"Enter");
        const char* click="左クリックでも開始";
        const float clickWidth=UiFonts::TextWidth(words,21*s,click);
        OutlinedText(draw,words,21*s,{(layout.screen.x-clickWidth)*.5f,mid+36*s},click,ink,1.3f*s);
    }
    OutlinedText(draw,words,size,{keyLeft+keyWidth+gap,top},"to Start",ink,1.25f*s);
    if (opacity<1.f) {
        for (int i=promptStart;i<draw->VtxBuffer.Size;++i) {
            auto& vertex=draw->VtxBuffer[i];
            vertex.pos.y+=7.f*s*(1.f-opacity);
            const auto alpha=(vertex.col & IM_COL32_A_MASK)>>IM_COL32_A_SHIFT;
            vertex.col=(vertex.col & ~IM_COL32_A_MASK) | (ImU32(alpha*opacity)<<IM_COL32_A_SHIFT);
        }
    }
}

bool TitleMenuView::DrawEntries(const TimeAttackRecords& records, const TimeAttackRanks& ranks,
                                int& selection, bool loadFailed, bool gamepad)
{
    const Layout layout;
    if (layout.scale<=0.f) return false;
    DrawTitle(layout);
    const float s=layout.scale, labelX=layout.left+17*s;
    constexpr int count=static_cast<int>(Entry::Count);
    const int last=count-1;
    ImGui::SetNextWindowPos({layout.left-4*s,layout.firstY-4*s});
    ImGui::SetNextWindowSize({layout.width+8*s,layout.RowY(last)+layout.Height(last)-layout.firstY+8*s});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{0,0});
    ImGui::Begin("##TitleRoutes",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|
        ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoScrollWithMouse);
    bool clicked=false;
    const auto mouse=ImGui::GetIO().MouseDelta;
    for (int i=0;i<count;++i) {
        ImGui::SetCursorScreenPos({layout.left,layout.RowY(i)});
        const bool hit=ImGui::InvisibleButton(labels[i],{layout.width,layout.Height(i)});
        if (hit || (!gamepad && ImGui::IsItemHovered() && (mouse.x || mouse.y))) selection=i;
        clicked|=hit;
    }

    auto* draw=ImGui::GetWindowDrawList();
    const float timeCenter=layout.left+layout.width-111.f*s;
    const float rankCenter=layout.left+188.f*s;
    DrawColumnHeading(draw,layout,labelX,"TIME ATTACK");
    DrawColumnHeading(draw,layout,rankCenter,"RANK",true);
    DrawColumnHeading(draw,layout,timeCenter,"BEST TIME",true);
    for (int i=0;i<count;++i) {
        const bool focused=i==selection;
        const float top=layout.RowY(i),height=layout.Height(i);
        if (focused) DrawWireFrame(draw,layout,top,height);
        const float mid=top+height*.5f-s;
        DrawEntryLabel(draw,i,focused,labelX,mid,s);
        const int stage=i-static_cast<int>(Entry::Stage1)+1;
        if (stage>=1 && stage<=TimeAttackRecords::stageCount) {
            const int ticks=records.ForStage(stage).front();
            DrawRank(draw,{rankCenter,mid},s,ranks.Evaluate(stage,ticks));
            const ImU32 color=!ticks ? IM_COL32(223,225,222,255) : (focused ? accent : ink);
            DrawTimeDigits(draw,{timeCenter,mid},ticks,color,(focused && ticks ? 35.f : 32.f)*s,16*s,1.25f*s);
        }
    }
    ImGui::End();
    ImGui::PopStyleVar();
    DrawGuide(layout,layout.screen.y-53*s,gamepad,true);
    DrawRecordNotice(layout,records.GetStatus(),layout.firstY-39*s);
    if (loadFailed)
        OutlinedText(ImGui::GetForegroundDrawList(),ImGui::GetFont(),19*s,{layout.left,layout.screen.y-101*s},
            "読み込めませんでした。もう一度選択してください。",ink,s);
    return clicked;
}

bool TitleMenuView::DrawResult(const RunResult& run, const TimeAttackRecords& records, const TimeAttackRanks& ranks,
                               int& selection, bool loadFailed, bool gamepad)
{
    Layout layout;
    const float s=layout.scale;
    if (s<=0.f) return false;
    layout.left=(layout.screen.x-1088*s)*.5f;
    layout.width=366*s;
    const bool timed=run.mode==RunMode::TimeAttack;
    const float x=layout.left, top=(layout.screen.y-500.f*s)*.5f;
    auto* back=ImGui::GetBackgroundDrawList();
    constexpr ImU32 dark=IM_COL32(17,29,34,255), light=IM_COL32(33,51,57,255);
    back->AddRectFilledMultiColor({0,0},layout.screen,dark,light,light,dark);

    DrawRunSummary(back,layout,top,run,records,ranks);

    const std::array actions={timed ? "もう一度走る" : "もう一度飛ぶ","ステージ選択へ"};
    const float firstY=top+322.f*s, height=52.f*s, step=61.f*s;
    ImGui::SetNextWindowPos({x-4.f*s,firstY-4.f*s});
    ImGui::SetNextWindowSize({layout.width+8.f*s,step+height+8.f*s});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{0,0});
    ImGui::Begin("##RunResultActions",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|
        ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoScrollWithMouse);
    bool clicked=false;
    const auto mouse=ImGui::GetIO().MouseDelta;
    for (int i=0;i<static_cast<int>(actions.size());++i) {
        ImGui::SetCursorScreenPos({x,firstY+step*i});
        const bool hit=ImGui::InvisibleButton(actions[i],{layout.width,height});
        if (hit || (!gamepad && ImGui::IsItemHovered() && (mouse.x || mouse.y))) selection=i;
        clicked|=hit;
    }
    auto* draw=ImGui::GetWindowDrawList();
    for (int i=0;i<static_cast<int>(actions.size());++i) {
        const float y=firstY+step*i;
        if (i==selection) DrawWireFrame(draw,layout,y,height);
        const float size=32.f*s;
        draw->AddText(UiFonts::Menu(),size,{x+17.f*s,y+height*.5f-UiFonts::GlyphCenterY(UiFonts::Menu(),size,U'ス')},
            i==selection ? ink : IM_COL32(200,208,205,255),actions[i]);
    }
    ImGui::End();
    ImGui::PopStyleVar();
    DrawGuide(layout,top+488*s,gamepad,false);
    if (timed) DrawRecordNotice(layout,records.GetStatus(),top+535*s);
    if (loadFailed)
        back->AddText(ImGui::GetFont(),19.f*s,{x,top+564.f*s},gold,"読み込めませんでした。もう一度選択してください。");
    return clicked;
}
