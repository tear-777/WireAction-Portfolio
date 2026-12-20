#include "TitleLogo.h"
#include "UiFonts.h"
#include "../../ThirdParty/imgui/imgui.h"
#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstring>

namespace
{
    constexpr ImU32 navy=IM_COL32(8,23,43,255);
    constexpr ImU32 orange=IM_COL32(255,131,19,255);
    constexpr ImU32 amber=IM_COL32(255,184,50,255);
    constexpr ImU32 white=IM_COL32(255,254,246,255);

    float Ease(float from, float to, float seconds)
    {
        const float t=std::clamp((seconds-from)/(to-from),0.f,1.f);
        return t*t*(3.f-2.f*t);
    }

    // Coordinates relative to the cap center, in screen pixels along the rising baseline.
    struct Mark
    {
        ImVec2 origin;
        float width, height;

        ImVec2 At(float x, float y) const
        {
            return {origin.x+x,origin.y+y+.058f*(width*.5f-x)};
        }

        ImVec2 Wire(float t) const
        {
            // Keep the wire clear of the last glyph until it turns up to the anchor.
            const float span=width+.59f*height;
            const float turn=std::max(0.f,1.f-(1.f-t)*span/(1.75f*height));
            const float arc=.515f+.89f*t*(1-t)-.41f*turn*turn*turn;
            return At(t*span-.02f*height,height*arc);
        }
    };

    void Lettering(ImDrawList& draw, const Mark& mark, const char* title, ImFont* face, float size, float middle)
    {
        const float h=mark.height;
        // Move the baked quads together so the intro never requests a new font size per frame.
        const auto layer=[&](float dx, float dy, ImU32 top, ImU32 bottom) {
            const int first=draw.VtxBuffer.Size;
            draw.AddText(face,size,{0,0},top,title);
            for(int i=first;i<draw.VtxBuffer.Size;++i) {
                auto& vertex=draw.VtxBuffer[i];
                const float y=vertex.pos.y-middle;
                vertex.pos=mark.At(vertex.pos.x-.12f*y+dx,y+dy);
                if(y>0.f) vertex.col=bottom;
            }
        };
        for(int i=0;i<12;++i) {
            const float a=i*3.14159265f/6.f;
            layer((.057f*std::cos(a)-.016f)*h,(.078f*std::sin(a)+.027f)*h,navy,navy);
        }
        layer(-.013f*h,.036f*h,IM_COL32(45,72,99,255),IM_COL32(45,72,99,255));
        layer(0,0,white,IM_COL32(217,231,239,255));
    }

    void Slash(ImDrawList& draw, const Mark& mark, float split)
    {
        const float h=mark.height;
        const auto cut=[&](float extra, ImU32 color) {
            const ImVec2 corners[]={
                mark.At(split+(.16f-extra)*h,(-.55f-extra)*h),
                mark.At(split+(.30f+extra)*h,(-.55f-extra)*h),
                mark.At(split-(.18f-extra)*h,(.56f+extra)*h),
                mark.At(split-(.28f+extra)*h,(.56f+extra)*h)};
            draw.AddConvexPolyFilled(corners,4,color);
        };
        cut(.046f,navy);
        cut(0,orange);
        draw.AddTriangleFilled(mark.At(split+.16f*h,-.55f*h),mark.At(split+.30f*h,-.55f*h),
            mark.At(split-.10f*h,.10f*h),amber);
    }

    void Cable(ImDrawList& draw, const Mark& mark, float seconds)
    {
        const float progress=Ease(.14f,.55f,seconds);
        if(progress<=0.f) return;
        const float h=mark.height;
        constexpr int segments=56;
        std::array<ImVec2,segments+1> path;
        for(int i=0;i<=segments;++i) path[i]=mark.Wire(progress*i/segments);
        const auto tail=[&](float length,float radius,ImU32 color) {
            const auto p=path.front();
            draw.AddTriangleFilled({p.x-length*h,p.y-.05f*h},{p.x+1,p.y-radius*h},
                {p.x+1,p.y+radius*h},color);
        };
        tail(.48f,.0575f,navy);
        draw.AddPolyline(path.data(),segments+1,navy,0,h*.115f);
        tail(.34f,.0275f,orange);
        draw.AddPolyline(path.data(),segments+1,orange,0,h*.055f);

        const float sweep=Ease(.48f,.84f,seconds);
        if(sweep>0.f && sweep<1.f) {
            const float t=sweep*1.22f-.11f;
            for(int i=0;i<segments;++i) {
                const float glow=1.f-Ease(.01f,.11f,std::abs((i+.5f)/segments-t));
                if(glow<=0.f) continue;
                draw.AddLine(path[i],path[i+1],IM_COL32(255,174,41,int(70*glow)),h*.14f);
                draw.AddLine(path[i],path[i+1],IM_COL32(255,253,201,int(255*glow)),h*.048f);
            }
        }
        const ImVec2 pin=path.back();
        const float r=h*(.056f+.060f*Ease(.45f,.56f,seconds));
        draw.AddCircleFilled(pin,r,navy,32);
        draw.AddCircle(pin,r*.64f,amber,32,r*.29f);
        draw.AddCircleFilled(pin,r*.21f,white,16);
        const float flash=Ease(.73f,.79f,seconds)*(1-Ease(.79f,.94f,seconds));
        if(flash>0.f) {
            draw.AddCircle(pin,r*(1.15f+Ease(.76f,.94f,seconds)),IM_COL32(255,208,104,int(255*flash)),32,h*.025f);
            draw.AddCircleFilled(pin,r*.72f*flash,white,24);
        }
    }
}

void TitleLogo::Draw(const char* title, float left, float centerY, float scale, float seconds)
{
    if(scale<=0 || seconds<=0 || !title || !*title) return;
    const bool latin=std::all_of(title,title+std::strlen(title),[](unsigned char c){ return c<128; });
    auto* face=latin ? UiFonts::Display() : UiFonts::Menu();
    const float preferred=(latin ? 150.f : 102.f)*scale;
    const float maxWidth=548.f*scale;
    const float size=preferred*std::min(1.f,maxWidth/std::max(1.f,UiFonts::TextWidth(face,preferred,title)));
    const float width=UiFonts::TextWidth(face,size,title);
    const auto* cap=face->GetFontBaked(size)->FindGlyph(latin ? 'I' : U'全');
    const float middle=(cap->Y0+cap->Y1)*.5f;
    const float height=std::max(1.f,cap->Y1-cap->Y0);
    const float enter=Ease(0.f,.24f,seconds);
    const Mark mark{{left-42.f*scale*(1-enter),centerY+6.f*scale*(1-enter)},width,height};
    auto& draw=*ImGui::GetBackgroundDrawList();
    if(enter<1.f) {
        const float reveal=mark.origin.x-.58f*height+(width+1.2f*height)*enter;
        draw.PushClipRect({0,0},{reveal,ImGui::GetIO().DisplaySize.y},true);
    }
    Lettering(draw,mark,title,face,size,middle);
    const char* space=std::strchr(title,' ');
    const float split=space ? face->CalcTextSizeA(size,FLT_MAX,0,title,space).x
        +UiFonts::TextWidth(face,size," ")*.5f : -.22f*height;
    Slash(draw,mark,split);
    if(enter<1.f) draw.PopClipRect();
    Cable(draw,mark,seconds);
}

float TitleLogo::PromptOpacity(float seconds)
{
    return Ease(.84f,introDuration,seconds);
}
