#include "HarborMinimap.h"
#include "../Stage/HarborIsland.h"
#include "../../ThirdParty/imgui/imgui.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace
{
constexpr int chartWidth = 1024, chartHeight = 640;
constexpr float metresPerTexel = 2.5f;
constexpr float viewRadius = 215.f;
constexpr ImU32 water = IM_COL32(28, 65, 78, 255);
constexpr ImU32 land = IM_COL32(52, 64, 68, 255);
constexpr ImU32 buildings = IM_COL32(77, 90, 93, 255);
constexpr ImU32 avenue = IM_COL32(135, 146, 144, 255);
constexpr ImU32 bridge = IM_COL32(186, 191, 174, 255);
constexpr ImU32 gold = IM_COL32(255, 182, 65, 255);
constexpr ImU32 ink = IM_COL32(25, 32, 36, 255);

// North up. The canal runs east (+Z), with the warehouse bank to the south (+X).
ImVec2 ChartUV(float x, float z)
{
    return {.5f + z / (metresPerTexel * chartWidth), .5f + x / (metresPerTexel * chartHeight)};
}

ImU32 MapColor(const HarborIsland::Part& part)
{
    using enum HarborIsland::Material;
    if (part.shape != HarborIsland::Shape::Box) return 0;
    switch (part.material) {
    case Ground: return land;
    case Road: return avenue;
    case Steel: return part.bridgeDeck ? bridge : 0;
    case Glass: case Brick: case Plaster:
        return std::abs(part.center.y - part.half.y) < .05f ? buildings : 0;
    default: return 0;
    }
}
}

bool HarborMinimap::Initialize()
{
    // Bake only fixed geography. The live checkpoint never enters this texture.
    std::vector<ImU32> pixels(chartWidth * chartHeight, water);
    for (const auto& part : HarborIsland::Layout()) {
        const auto color = MapColor(part);
        if (!color) continue;
        const auto low = ChartUV(part.center.x - part.half.x, part.center.z - part.half.z);
        const auto high = ChartUV(part.center.x + part.half.x, part.center.z + part.half.z);
        const auto edge = [](float uv, int extent) {
            return std::clamp(static_cast<int>(std::round(uv * extent)), 0, extent);
        };
        const int left = edge(low.x, chartWidth), right = edge(high.x, chartWidth);
        const int top = edge(low.y, chartHeight), bottom = edge(high.y, chartHeight);
        for (int row = top; row < bottom; ++row) {
            auto begin = pixels.begin() + row * chartWidth;
            std::fill(begin + left, begin + right, color);
        }
    }
    return m_chart.Initialize(chartWidth, chartHeight, reinterpret_cast<const std::uint8_t*>(pixels.data()));
}

void HarborMinimap::DrawCheckpointBadge(ImDrawList& draw, ImVec2 center, float radius, unsigned number, bool isFinish)
{
    if (isFinish) {
        draw.AddCircleFilled(center, radius, ink);
        draw.AddCircle(center, radius, gold, 0, (std::max)(1.f, radius * .13f));
        const float cell = radius * .34f;
        const ImVec2 flag{center.x - 2.f * cell, center.y - 1.7f * cell};
        draw.AddLine(flag, {flag.x, center.y + 2.f * cell}, IM_COL32_WHITE, (std::max)(1.f, .33f * cell));
        for (int row = 0; row < 3; ++row)
            for (int col = row % 2; col < 4; col += 2) {
                const ImVec2 a{flag.x + col * cell, flag.y + row * cell};
                draw.AddRectFilled(a, {a.x + cell, a.y + cell}, IM_COL32_WHITE);
            }
        return;
    }
    const ImVec2 top{center.x, center.y - radius}, right{center.x + radius, center.y};
    const ImVec2 bottom{center.x, center.y + radius}, left{center.x - radius, center.y};
    draw.AddQuadFilled(top, right, bottom, left, gold);
    draw.AddQuad(top, right, bottom, left, ink, (std::max)(1.f, radius * .11f));
    char text[16];
    std::snprintf(text, sizeof(text), "%u", number);
    const float fontSize = radius * 1.1f;
    auto* font = ImGui::GetFont();
    const auto size = font->CalcTextSizeA(fontSize, 1000.f, 0.f, text);
    draw.AddText(font, fontSize, {std::round(center.x - size.x * .5f), std::round(center.y - size.y * .5f)}, ink, text);
}

void HarborMinimap::Draw(ImDrawList& draw, ImVec2 origin, const DirectX::XMFLOAT3& player,
                        float heading, const DirectX::XMFLOAT3& target, unsigned number, bool isFinish) const
{
    const auto screen = ImGui::GetIO().DisplaySize;
    const float side = (std::min)({std::clamp(screen.y * .18f, 112.f, 210.f),
                                   screen.x * .28f, screen.y - origin.y - 8.f});
    const auto texture = m_chart.GetShaderResourceView();
    if (!texture || side < 72.f) return;
    const float scale = std::clamp(side / 175.f, .76f, 1.2f);
    const float half = .5f * side;
    const ImVec2 center{origin.x + half, origin.y + half}, end{origin.x + side, origin.y + side};
    draw.AddImageRounded(reinterpret_cast<ImTextureID>(texture), origin, end,
                         ChartUV(player.x - viewRadius, player.z - viewRadius),
                         ChartUV(player.x + viewRadius, player.z + viewRadius), IM_COL32_WHITE, 5.f);
    draw.AddRect(origin, end, IM_COL32(173, 187, 182, 230), 5.f);
    draw.AddText(ImGui::GetFont(), 13.f * scale, {origin.x + 5.f, origin.y + 3.f}, IM_COL32_WHITE, "N");

    const float radius = 12.f * scale;
    const float dx = (target.z - player.z) * half / viewRadius;
    const float dy = (target.x - player.x) * half / viewRadius;
    const float distance = std::hypot(dx, dy);
    const float margin = radius + 7.f * scale;
    const float divisor = (std::max)({1.f, std::abs(dx) / (half - margin), std::abs(dy) / (half - margin)});
    ImVec2 pin{center.x + dx / divisor, center.y + dy / divisor};
    if (divisor > 1.f) {
        const ImVec2 unit{dx / distance, dy / distance};
        const ImVec2 base{pin.x + radius * unit.x, pin.y + radius * unit.y};
        draw.AddTriangleFilled({base.x + 5.f * scale * unit.x, base.y + 5.f * scale * unit.y},
                               {base.x - 3.f * scale * unit.y, base.y + 3.f * scale * unit.x},
                               {base.x + 3.f * scale * unit.y, base.y - 3.f * scale * unit.x}, gold);
    } else if (distance < radius + 8.f * scale) {
        // Near a gate (or directly under it), leave both the player and the true location readable.
        const ImVec2 location = pin;
        pin.y -= radius + 15.f * scale;
        draw.AddLine(location, pin, gold, 1.5f * scale);
        draw.AddCircleFilled(location, 2.f * scale, gold);
    }
    DrawCheckpointBadge(draw, pin, radius, number, isFinish);
    const ImVec2 forward{std::cos(heading), std::sin(heading)};
    const ImVec2 back{center.x - 5.f * scale * forward.x, center.y - 5.f * scale * forward.y};
    const ImVec2 tip{center.x + 8.f * scale * forward.x, center.y + 8.f * scale * forward.y};
    const ImVec2 left{back.x - 4.8f * scale * forward.y, back.y + 4.8f * scale * forward.x};
    const ImVec2 right{back.x + 4.8f * scale * forward.y, back.y - 4.8f * scale * forward.x};
    draw.AddTriangleFilled(tip, left, right, IM_COL32_WHITE);
    draw.AddTriangle(tip, left, right, ink, 1.5f * scale);
}
