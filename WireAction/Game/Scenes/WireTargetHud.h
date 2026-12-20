#pragma once

#include <DirectXMath.h>

class Camera;

namespace WireTargetHud
{
enum class Mark { Left, Right, Pillar, Swing };

// Draw only the supplied candidate. Target selection belongs to the wire controller.
void Draw(const Camera& camera, const DirectX::XMFLOAT3& point, Mark mark, bool next);
}
