#include "RaceHud.h"
#include "HarborMinimap.h"
#include "UiFonts.h"
#include "../RunProgress.h"
#include "../Stage/HarborIsland.h"
#include "../../Engine/Graphics/Camera.h"
#include "../../ThirdParty/imgui/imgui.h"
#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdio>

namespace
{
using namespace DirectX;
constexpr ImU32 outline = IM_COL32(49, 34, 18, 248);
constexpr ImU32 amber = IM_COL32(255, 173, 34, 255);
constexpr ImU32 highlight = IM_COL32(255, 240, 190, 255);

ImVec2 ScreenPoint(const XMFLOAT4& clip, ImVec2 size)
{
    return {(.5f + .5f * clip.x / clip.w) * size.x, (.5f - .5f * clip.y / clip.w) * size.y};
}

void DrawAirArcs(ImDrawList& draw, ImVec2 center, float height, float scale)
{
    constexpr int segments = 20;
    constexpr float sweep = 1.f; // Radians either side of the widest point.
    const float halfWidth = (std::min)(.029f * height, 6.f * scale);
    for (float side : {-1.f, 1.f}) {
        std::array<ImVec2, 2 * segments> contour;
        std::array<ImVec2, segments - 3> core;
        for (int i = 0; i <= segments; ++i) {
            const float t = static_cast<float>(i) / segments;
            const float angle = (2.f * t - 1.f) * sweep;
            const float x = .80f * height * std::cos(angle);
            const float y = center.y + .5f * height * std::sin(angle) / std::sin(sweep);
            const float width = halfWidth * std::sin(XM_PI * t);
            contour[i] = {center.x + side * (x + width), y};
            if (i > 0 && i < segments)
                contour[2 * segments - i] = {center.x + side * (x - width), y};
            if (i >= 2 && i <= segments - 2)
                core[i - 2] = {center.x + side * x, y};
        }
        // ImGui expects clockwise contours on both sides of the opening.
        if (side < 0) std::reverse(contour.begin(), contour.end());
        draw.AddConcavePolyFilled(contour.data(), static_cast<int>(contour.size()), amber);
        draw.AddPolyline(contour.data(), static_cast<int>(contour.size()), outline, ImDrawFlags_Closed, 1.6f * scale);
        draw.AddPolyline(core.data(), static_cast<int>(core.size()), highlight, ImDrawFlags_None,
                         (std::min)(1.9f * scale, halfWidth));
    }
}

constexpr float finishBadgeHalfWidth = 79.f, finishBadgeHalfHeight = 23.f;

void DrawTargetBadge(ImDrawList& draw, ImVec2 p, float radius, float scale, unsigned number, bool isFinish)
{
    if (!isFinish) {
        HarborMinimap::DrawCheckpointBadge(draw, p, radius, number, false);
        return;
    }
    const ImVec2 a{p.x - finishBadgeHalfWidth * scale, p.y - finishBadgeHalfHeight * scale};
    const ImVec2 b{p.x + finishBadgeHalfWidth * scale, p.y + finishBadgeHalfHeight * scale};
    draw.AddRectFilled(a, b, IM_COL32(22, 30, 35, 250), finishBadgeHalfHeight * scale);
    draw.AddRect(a, b, amber, finishBadgeHalfHeight * scale, ImDrawFlags_None, 2.f * scale);
    HarborMinimap::DrawCheckpointBadge(draw, {a.x + 26.f * scale, p.y}, 18.f * scale, number, true);
    auto* font = ImGui::GetFont();
    const float height = 36.f * scale;
    const auto text = font->CalcTextSizeA(height, 10000.f, 0.f, "GOAL");
    draw.AddText(font, height, {p.x + 19.f * scale - text.x * .5f, p.y - text.y * .5f}, highlight, "GOAL");
}

ImVec2 DrawEdgeArrow(ImDrawList& draw, const XMFLOAT4& clip, ImVec2 size, float scale, unsigned number, bool isFinish)
{
    float x = clip.x * size.x, y = -clip.y * size.y;
    if (clip.w <= 0 && std::abs(x) < .001f && std::abs(y) < .001f) y = 1.f;
    const float hw = (isFinish ? finishBadgeHalfWidth : 13.f) * scale;
    const float hh = (isFinish ? finishBadgeHalfHeight : 13.f) * scale;
    const float rangeX = (std::max)(1.f, (std::min)(.44f * size.x, .5f * size.x - hw - 13.f * scale));
    const float divisor = (std::max)({std::abs(x) / rangeX, std::abs(y) / (.40f * size.y), .001f});
    const ImVec2 p{.5f * size.x + x / divisor, .5f * size.y + y / divisor};
    const float length = (std::max)(std::hypot(x, y), .001f);
    const ImVec2 d{x / length * scale, y / length * scale};
    const float edge = isFinish ? (std::min)(hw / (std::max)(.001f, std::abs(d.x)),
                                             hh / (std::max)(.001f, std::abs(d.y))) : 13.f;
    const ImVec2 tip{p.x + d.x * (edge + 11), p.y + d.y * (edge + 11)};
    const ImVec2 left{p.x + d.x * (edge + 3) - d.y * 4, p.y + d.y * (edge + 3) + d.x * 4};
    const ImVec2 right{p.x + d.x * (edge + 3) + d.y * 4, p.y + d.y * (edge + 3) - d.x * 4};
    draw.AddTriangleFilled(tip, left, right, amber);
    draw.AddTriangle(tip, left, right, outline, 2.f * scale);
    DrawTargetBadge(draw, p, 13.f * scale, scale, number, isFinish);
    return {p.x, p.y + hh + 8.f * scale};
}
}

RaceHud::StatusInput RaceHud::DrawStatus(RunMode mode, int stage, const RunProgress& run, bool resultLoadFailed)
{
    ImGui::SetNextWindowPos({16, 16}, ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(.65f);
    ImGui::Begin("Run status", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove);
    const bool timed = mode == RunMode::TimeAttack;
    if (timed) {
        const int time = RunCentiseconds(run.elapsed);
        ImGui::Text("STAGE %d    %02d:%02d.%02d", stage, time / 6000, time / 100 % 60, time % 100);
    } else {
        ImGui::TextUnformatted("FREE RUN");
    }
    ImGui::TextUnformatted(timed ? "F10 / START：プレイ終了" : "F10 / START（メニュー）：リザルトへ");
    const bool showHint = run.elapsed < 10.f && !run.ShowingClear();
    if (showHint) ImGui::TextUnformatted(timed ? "目標を順番に通過しよう。" : "好きなルートで街を飛ぼう。");
    const bool endRequested = ImGui::Button("体験を終了");
    if (resultLoadFailed) ImGui::TextWrapped("リザルトを読み込めませんでした。「体験を終了」で再試行できます。");

    m_mapLeft = ImGui::GetWindowPos().x;
    m_mapTop = ImGui::GetCursorScreenPos().y + ImGui::GetStyle().WindowPadding.y + 5.f;
    if (!showHint) m_mapTop += ImGui::GetTextLineHeightWithSpacing();
    const bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    ImGui::End();

    if (run.ShowingClear()) {
        const auto screen = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowPos({screen.x * .5f, screen.y * .32f}, ImGuiCond_Always, {.5f, .5f});
        ImGui::SetNextWindowBgAlpha(.8f);
        ImGui::Begin("Target defeated", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
            ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings);
        ImGui::SetWindowFontScale(2.5f);
        ImGui::TextColored({.3f, .9f, 1.f, 1}, "ゴール！");
        ImGui::End();
    }
    return {endRequested, hovered};
}

void RaceHud::DrawCountdown(const RaceCountdown& countdown)
{
    using Beat = RaceCountdown::Beat;
    const auto beat = countdown.CurrentBeat();
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const float scale = (std::min)({screen.x / 1280.f, screen.y / 720.f, 2.f});
    if (beat == Beat::Hidden || scale <= 0.f) return;
    constexpr std::array labels = {"3", "2", "1", "GO!"};
    const auto index = static_cast<int>(beat);
    const char* label = labels[index];
    const bool go = beat == Beat::Go;
    const float age = countdown.BeatAge();
    const float pop = (std::max)(0.f, 1.f - age / .22f);
    const float alpha = go ? std::clamp((float(RaceCountdown::goDuration) - age) / .23f, 0.f, 1.f) : 1.f;
    const float s = scale, size = (go ? 165.f : 169.f) * s * (1.f + .08f * pop * pop);
    const ImVec2 center{screen.x * .418f, screen.y * .336f};
    auto* titleFace = UiFonts::Display();
    const ImVec2 pos{center.x - UiFonts::TextWidth(titleFace, size, label) * .5f,
                     center.y - UiFonts::GlyphCenterY(titleFace, size, label[0])};
    auto* draw = ImGui::GetForegroundDrawList();
    const ImU32 edge = IM_COL32(17, 27, 31, int(245 * alpha));
    for (const ImVec2 offset : {ImVec2{-3,0}, {3,0}, {0,-3}, {0,3}, {2,5}})
        draw->AddText(titleFace,size,{pos.x+offset.x*s,pos.y+offset.y*s},edge,label);
    draw->AddText(titleFace,size,pos,go ? IM_COL32(255,187,69,int(255*alpha)) : IM_COL32(255,249,230,255),label);
    if (!go) {
        for (int i = 0; i < 3; ++i) {
            const float x = center.x + (i * 25.f - 35.f) * s, y = center.y + 73.f * s;
            const ImVec2 bar[] = {{x,y},{x+21*s,y},{x+18*s,y+5*s},{x-3*s,y+5*s}};
            draw->AddConvexPolyFilled(bar,4,i <= index ? IM_COL32(255,187,69,255) : IM_COL32(27,36,42,220));
        }
    }
}

void RaceHud::DrawCheckpoint(const Checkpoint& point, const Camera& camera, const HarborMinimap& minimap) const
{
    using namespace DirectX;
    const auto& g = point.gate;
    const auto& p = point.playerPosition;
    const bool isFinish = point.isFinish;
    const bool terrace = g.kind == HarborIsland::GateKind::Terrace;
    auto target = g.center;
    if (terrace) {
        const auto& deck = HarborIsland::TowerTerraceDeck();
        target.z = deck.center.z - deck.half.z + 4.f;
    }
    const int metres =
        static_cast<int>(XMVectorGetX(XMVector3Length(XMLoadFloat3(&target) - XMLoadFloat3(&p))));
    const auto projection = camera.GetProjectionMatrix();
    const auto viewProjection = camera.GetViewMatrix() * projection;
    const auto project = [&](const XMFLOAT3& position) {
        XMFLOAT4 clip;
        XMStoreFloat4(&clip, XMVector3Transform(XMLoadFloat3(&position), viewProjection));
        return clip;
    };
    const auto clip = project(target);
    const auto size = ImGui::GetIO().DisplaySize;
    if (size.x < 80 || size.y < 80)
        return;
    auto *draw = ImGui::GetForegroundDrawList();
    const float scale = (std::max)(.65f, size.y / 1080.f);
    const unsigned number = point.number;
    ImVec2 labelAt;
    if (clip.w <= .01f || std::abs(clip.x) > clip.w || std::abs(clip.y) > clip.w) {
        labelAt = DrawEdgeArrow(*draw, clip, size, scale, number, isFinish);
    } else {
        const auto center = ScreenPoint(clip, size);
        ImVec2 badge = center;
        const float radius = 15.f * scale;
        if (terrace) {
            badge.y -= (finishBadgeHalfHeight + 13.f) * scale;
            labelAt = {center.x, center.y + 4.f * scale};
            draw->AddCircleFilled(center, 4.f * scale, outline);
            draw->AddCircleFilled(center, 2.5f * scale, amber);
        } else if (g.kind == HarborIsland::GateKind::AirArc || g.pairedPierLights) {
            // Put the label over the gate or beside the mouth of the bridge; keep the flight line clear.
            auto marker = g.center;
            if (g.pairedPierLights) {
                marker.x -= HarborIsland::Bridge::pierOffset;
                marker.y += 2.f;
                marker.z -= g.bridge->halfDepth + HarborIsland::Bridge::pierHalfDepth;
            } else {
                marker.y += g.AirHalfHeight();
            }
            const auto top = project(marker);
            if (top.w > .01f) badge = ScreenPoint(top, size);
            badge.y -= (isFinish ? finishBadgeHalfHeight * scale : radius) + 3.f * scale;
            labelAt = badge;
        } else if (g.bridge) {
            const auto& bridge = *g.bridge;
            const auto foot = project({g.center.x, HarborIsland::WaterSurfaceY + .55f, g.center.z});
            labelAt = foot.w > .01f ? ScreenPoint(foot, size) : center;
            // From a distance the badge sits below the lintel. Inside the span, guide
            // towards the crossing itself so the player never has to look back at the lip.
            const float approach = std::clamp((bridge.z - p.z - bridge.halfDepth) / (3.f * bridge.halfDepth), 0.f, 1.f);
            const float lipWeight = approach * approach * (3.f - 2.f * approach);
            const auto pin = project({g.center.x, std::lerp(g.center.y, bridge.deckY - bridge.deckHalfHeight, lipWeight),
                                      bridge.z - bridge.halfDepth * lipWeight});
            if (pin.w > .01f) {
                badge = ScreenPoint(pin, size);
                badge.y += lipWeight * (radius + 2.f * scale);
            }
        } else {
            const float bodyHeight = point.playerHeight;
            const float depth = (std::max)(.1f, project({p.x, p.y + bodyHeight * .5f, p.z}).w);
            const float playerPixels = bodyHeight * XMVectorGetY(projection.r[1]) * size.y / (2.f * depth);
            const float limit = (std::min)(.48f * size.y, .58f * size.x);
            const float height = (std::min)(4.f * playerPixels, limit);
            DrawAirArcs(*draw, center, height, scale);
            labelAt = {center.x, center.y + .5f * height};
            badge.y -= .5f * height + (isFinish ? finishBadgeHalfHeight * scale : radius) + 2.f * scale;
        }
        const float hw = isFinish ? (std::min)(size.x * .49f, finishBadgeHalfWidth * scale) : radius;
        const float hh = isFinish ? finishBadgeHalfHeight * scale : radius;
        badge.x = std::clamp(badge.x, hw, size.x - hw);
        badge.y = std::clamp(badge.y, hh, size.y - hh);
        if (g.kind == HarborIsland::GateKind::AirArc || g.pairedPierLights)
            labelAt = {badge.x + hw + 29.f * scale, badge.y - ImGui::GetFontSize() * .5f - 6.f * scale};
        if (terrace) {
            if (badge.y + hh < center.y)
                draw->AddLine({badge.x, badge.y + hh}, center, amber, 1.8f * scale);
            labelAt.y = (std::max)(labelAt.y, badge.y + hh);
        }
        DrawTargetBadge(*draw, badge, radius, scale, number, isFinish);
    }
    char label[16];
    std::snprintf(label, sizeof(label), "%d m", metres);
    auto* font = ImGui::GetFont();
    const float labelSize = isFinish ? (std::max)(ImGui::GetFontSize(), 22.f * scale) : ImGui::GetFontSize();
    const auto width = font->CalcTextSizeA(labelSize, FLT_MAX, 0.f, label).x;
    const ImVec2 at{std::clamp(labelAt.x - width * .5f, 4.f, (std::max)(4.f, size.x - width - 4)),
                    std::clamp(labelAt.y + 6.f * scale, 4.f, size.y - labelSize - 4.f)};
    draw->AddRectFilled({at.x - 3, at.y - 1}, {at.x + width + 3, at.y + labelSize + 1},
                        IM_COL32(20, 30, 33, 198), 3);
    draw->AddText(font, labelSize, at, IM_COL32(252, 244, 223, 255), label);
    minimap.Draw(*draw, {m_mapLeft, m_mapTop}, p, point.heading, target, number, isFinish);
}
