#pragma once
#include <DirectXMath.h>
#include <vector>

class Camera;

struct WireSegment
{
    static constexpr float CableRadius = .015f;
    static constexpr float FlashSeconds = .12f;
    static constexpr float WaveSeconds = .20f;

    DirectX::XMFLOAT3 start{}, end{};
    float radius = CableRadius;
    DirectX::XMFLOAT3 tint{1,1,1};
    DirectX::XMFLOAT3 bow{};    // 最大のたるみは腰寄り
    DirectX::XMFLOAT3 tipBow{}; // 射出中の先端寄りのしなり
    float bowFraction = 1.f;
    bool showTip = true;
    bool fadeOut = false; // An open-ended visual cable has no hardware at its far end.
    float contactFlash = 0.f;
    bool reeling = false;
    float headEmphasis = 0.f; // 射出中の金具を見やすくし、接触後に通常の大きさへ戻す
    float tipRadius = .06f;

    // Both ends stay pinned. Only the two interior bends receive the travelling pulse.
    void AddTensionWave(float ageSeconds, float strength, DirectX::FXMVECTOR outward);
    // Sample a fresh copy of the released cable. The moving belt remains the only fixed end.
    bool ReelIn(DirectX::XMFLOAT3 nozzle, DirectX::FXMVECTOR outward, float progress);
    DirectX::XMVECTOR PointAt(float t) const;

    static float ContactFlashAt(float age)
    {
        if (age < 0.f || age >= FlashSeconds) return 0.f;
        const float remaining = 1.f - age / FlashSeconds;
        return remaining * remaining;
    }
};

namespace WireGeometry
{
    struct Vertex
    {
        DirectX::XMFLOAT3 position, normal, tint;
        DirectX::XMFLOAT4 surface; // 円周位置、長さ、材質、投影直径（px）
        DirectX::XMFLOAT2 fade; // Distance fraction and end/start depth ratio.
    };

    struct View
    {
        DirectX::XMFLOAT3 eye, forward, right, up;
        float pixelScale;
        float maxReelTipPixels;
        View(const Camera& camera, float viewportHeight);
        float PixelSize(DirectX::FXMVECTOR point) const;
    };

    inline constexpr unsigned Sides = 8, CurveSteps = 16, TipSides = 16, TipBands = 11;
    inline constexpr unsigned MaxVertices = 6 * (CurveSteps * Sides + TipSides * TipBands + 2);

    // 無効な入力の場合は追加せず false を返す。
    bool Append(std::vector<Vertex>& vertices, const WireSegment& wire, const View& view);
}
