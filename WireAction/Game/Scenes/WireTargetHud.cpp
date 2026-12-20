#include "WireTargetHud.h"
#include "../../Engine/Graphics/Camera.h"
#include "../../ThirdParty/imgui/imgui.h"
#include <algorithm>
#include <cmath>

namespace
{
using namespace DirectX;
using WireTargetHud::Mark;

constexpr ImU32 ink = IM_COL32(5, 14, 30, 245);
constexpr ImU32 cyan = IM_COL32(57, 240, 255, 255);
constexpr ImU32 violet = IM_COL32(212, 153, 255, 255);
constexpr ImU32 gold = IM_COL32(255, 206, 58, 255);

// The sight stays centered on the candidate. Its outer band describes the action.
void DrawGlyph(ImDrawList& draw, ImVec2 center, Mark mark, float scale, bool next)
{
    const float size = scale * (next ? .91f : 1.f);
    const ImVec2 orbit{26.f * size, 10.f * size};
    constexpr float tilt = -.36f;

    if (mark == Mark::Pillar) {
        // Use a closed ellipse so there are no seams at the two narrow ends.
        draw.AddEllipse(center, orbit, ink, tilt, 48, 7.2f * scale);
        draw.AddEllipse(center, orbit, gold, tilt, 48, 3.6f * scale);
    }

    draw.AddCircleFilled(center, 11.f * size, IM_COL32(4, 16, 32, 122), 32);
    draw.AddCircle(center, 11.f * size, ink, 32, 5.5f * scale);
    draw.AddCircle(center, 11.f * size, IM_COL32(236, 249, 255, 255), 32, 2.3f * scale);
    draw.AddCircleFilled(center, 4.9f * scale, ink, 20);
    draw.AddCircleFilled(center, 3.f * scale, IM_COL32_WHITE, 20);

    if (mark == Mark::Pillar) {
        // Bring the near side in front of the sight, following the same 48 segments.
        draw.PathEllipticalArcTo(center, orbit, tilt, XM_PIDIV4, 3.f * XM_PIDIV4, 12);
        draw.PathStroke(ink, ImDrawFlags_None, 7.2f * scale);
        draw.PathEllipticalArcTo(center, orbit, tilt, XM_PIDIV4, 3.f * XM_PIDIV4, 12);
        draw.PathStroke(gold, ImDrawFlags_None, 3.6f * scale);
        return;
    }

    // A side arc identifies the wire even if only one candidate is in view.
    // The underpass is symmetric to avoid implying a left or right turn.
    const bool bridge = mark == Mark::Swing;
    const ImVec2 radius{(bridge ? 22.f : 18.f) * size, 18.f * size};
    const float axis = bridge ? XM_PIDIV2 : (mark == Mark::Left ? XM_PI : 0.f);
    const float halfAngle = bridge ? XM_PIDIV2 + .12f : 1.04f;
    const float edge = halfAngle + .09f;
    draw.PathEllipticalArcTo(center, radius, 0.f, axis - edge, axis + edge, 24);
    draw.PathStroke(ink, ImDrawFlags_None, 8.1f * scale);
    draw.PathEllipticalArcTo(center, radius, 0.f, axis - halfAngle, axis + halfAngle, 24);
    draw.PathStroke(bridge ? violet : cyan, ImDrawFlags_None, 4.5f * scale);
}
}

void WireTargetHud::Draw(const Camera& camera, const DirectX::XMFLOAT3& point, Mark mark, bool next)
{
    if (!ImGui::GetCurrentContext()) return;
    const auto screen = ImGui::GetIO().DisplaySize;
    if (screen.x <= 0 || screen.y <= 0) return;

    using namespace DirectX;
    XMFLOAT4 clip;
    XMStoreFloat4(&clip, XMVector3Transform(XMLoadFloat3(&point),
        camera.GetViewMatrix() * camera.GetProjectionMatrix()));
    if (!(clip.w > .001f && clip.z >= 0 && clip.z <= clip.w &&
          std::abs(clip.x) <= clip.w && std::abs(clip.y) <= clip.w)) return;

    // Clip the drawing at the edge instead of moving the dot off its anchor.
    const ImVec2 center{(1.f + clip.x / clip.w) * screen.x * .5f,
                        (1.f - clip.y / clip.w) * screen.y * .5f};
    const float scale = std::clamp(screen.y / 1080.f, .8f, 2.5f);
    DrawGlyph(*ImGui::GetBackgroundDrawList(), center, mark, scale, next);
}
