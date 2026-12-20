#pragma once
#include <algorithm>
#include <DirectXMath.h>

// Interpolate completed physics states; never extrapolate through a collider.
inline DirectX::XMFLOAT3 InterpolateRenderPosition(const DirectX::XMFLOAT3& previous,
    const DirectX::XMFLOAT3& current, float alpha)
{
    const float t = std::clamp(alpha, 0.0f, 1.0f);
    return {previous.x+(current.x-previous.x)*t,
        previous.y+(current.y-previous.y)*t, previous.z+(current.z-previous.z)*t};
}
