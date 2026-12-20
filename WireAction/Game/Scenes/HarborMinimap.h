#pragma once

#include "../../Engine/Graphics/Texture.h"
#include <DirectXMath.h>

struct ImDrawList;
struct ImVec2;

class HarborMinimap
{
public:
    bool Initialize();
    void Shutdown() { m_chart.Shutdown(); }
    void Draw(ImDrawList& draw, ImVec2 origin, const DirectX::XMFLOAT3& player,
              float heading, const DirectX::XMFLOAT3& target, unsigned number, bool isFinish) const;
    static void DrawCheckpointBadge(ImDrawList& draw, ImVec2 center, float radius, unsigned number, bool isFinish);

private:
    Texture m_chart;
};
