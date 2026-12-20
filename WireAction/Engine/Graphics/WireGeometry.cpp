#include "WireGeometry.h"
#include "Camera.h"
#include <algorithm>
#include <cmath>
#include <iterator>

using namespace DirectX;

void WireSegment::AddTensionWave(float ageSeconds, float strength, FXMVECTOR outward)
{
    if (!(ageSeconds > 0.f && ageSeconds < WaveSeconds && strength > 0.f)) return;
    const auto chord = XMLoadFloat3(&end) - XMLoadFloat3(&start);
    const float length = XMVectorGetX(XMVector3Length(chord));
    if (!(length > .001f)) return;

    // Lift out of the sag, projecting sideways on steep cables. Never stretch along the line.
    const auto axis = chord / length;
    const auto lift = XMVectorSet(0.f, 1.f, 0.f, 0.f) + outward * .38f;
    const auto across = lift - axis * XMVector3Dot(lift, axis);
    const float amplitude = (std::min)(.16f, .022f * length) * (std::min)(1.f, strength);
    const auto pulse = [ageSeconds](float delay) {
        const float t = (std::max)(0.f, (ageSeconds - delay) / (WaveSeconds - delay));
        return std::sin(XM_2PI * t) * (1.f - t) * (1.f - t);
    };
    const auto displacement = across * amplitude;
    XMStoreFloat3(&bow, XMLoadFloat3(&bow) + displacement * pulse(0.f));
    XMStoreFloat3(&tipBow, XMLoadFloat3(&tipBow) + displacement * (.68f * pulse(.045f)));
}

bool WireSegment::ReelIn(XMFLOAT3 nozzle, FXMVECTOR outward, float progress)
{
    if (!(progress >= 0.f && progress < 1.f)) return false;
    const auto belt = XMLoadFloat3(&nozzle);
    const auto released = XMLoadFloat3(&end);
    const auto delta = released - belt;
    const float distance = XMVectorGetX(XMVector3Length(delta));
    const float span = XMVectorGetX(XMVector3Length(released - XMLoadFloat3(&start)));
    // Accelerate the reel, then ease the head into the socket. Flying away cannot pay out more line.
    const float t = progress;
    const float remaining = (1.f - t) * (1.f - t) * (1.f + 1.25f * t);
    const float length = (std::min)(span, distance) * remaining;
    if (!(length > .035f)) return false;
    start = nozzle;
    contactFlash = 0.f;
    headEmphasis = 0.f;
    reeling = true;
    const float flex = 4.f * t * (1.f - t) * (std::min)(1.f, length / 5.f);
    const auto loose = (outward * .12f - XMVectorSet(0.f,.20f,0.f,0.f)) * flex;
    const auto axis = delta / distance;
    const auto bend = loose - axis * XMVector3Dot(axis, loose);
    XMStoreFloat3(&end, belt + axis * length + bend * .50f);
    const float scale = length / span;
    XMStoreFloat3(&bow, XMLoadFloat3(&bow) * scale + bend * .72f);
    XMStoreFloat3(&tipBow, XMLoadFloat3(&tipBow) * scale + bend * .42f);
    return true;
}

XMVECTOR WireSegment::PointAt(float t) const
{
    if (t <= 0.f) return XMLoadFloat3(&start);
    if (t >= 1.f) return XMLoadFloat3(&end);
    const float waistT = (std::min)(1.f, t / std::clamp(bowFraction, .001f, 1.f));
    const float waistBend = 6.75f * waistT * (1.f - waistT) * (1.f - waistT);
    const float tipBend = 6.75f * t * t * (1.f - t);
    return XMVectorLerp(XMLoadFloat3(&start), XMLoadFloat3(&end), t)
        + XMLoadFloat3(&bow) * waistBend + XMLoadFloat3(&tipBow) * tipBend;
}

namespace WireGeometry
{
    View::View(const Camera& camera, float viewportHeight)
        : eye(camera.GetPosition()), forward(camera.GetForwardDirection()),
          right(camera.GetRightDirection()), up(camera.GetUpDirection())
    {
        const float halfAngle = XMConvertToRadians(camera.GetFieldOfView()) * .5f;
        pixelScale = 2.f * std::tan(halfAngle) / (std::max)(1.f, viewportHeight);
        // A bridge behind the player can send the loose head right past the lens.
        maxReelTipPixels = (std::max)(3.f, .0075f * viewportHeight);
    }

    float View::PixelSize(FXMVECTOR point) const
    {
        const float depth = XMVectorGetX(XMVector3Dot(point - XMLoadFloat3(&eye), XMLoadFloat3(&forward)));
        return (std::max)(.00001f, depth * pixelScale);
    }

    namespace
    {
        // WirePS.hlsl と共通。ケーブル、金具、発光部を同じ頂点バッファに送る。
        constexpr float Cable = 0.f, Metal = 1.f, Unlit = 2.f;
        constexpr float MinRadiusPixels = .82f;

        bool Finite(const XMFLOAT3& p)
        {
            return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
        }

        template<unsigned N>
        struct Ring
        {
            XMVECTOR normals[N + 1];
            explicit Ring(FXMVECTOR axis)
            {
                const auto ref = std::abs(XMVectorGetY(axis)) > .9f ? g_XMIdentityR0 : g_XMIdentityR1;
                const auto right = XMVector3Normalize(XMVector3Cross(axis, ref));
                const auto up = XMVector3Cross(axis, right);
                for (unsigned i = 0; i < N; ++i) {
                    const float angle = XM_2PI * i / N;
                    normals[i] = right * std::cos(angle) + up * std::sin(angle);
                }
                normals[N] = normals[0];
            }
        };

        void Emit(std::vector<Vertex>& out, FXMVECTOR position, FXMVECTOR normal,
                  const XMFLOAT3& tint, const XMFLOAT4& surface, XMFLOAT2 fade = {0.f,1.f})
        {
            Vertex& v = out.emplace_back();
            XMStoreFloat3(&v.position, position);
            XMStoreFloat3(&v.normal, normal);
            v.tint = tint;
            v.surface = surface;
            v.fade = fade;
        }

        // 接触時だけ金具の外側に短い反射光を出す。壁の裏では通常通り深度で隠れる。
        void AppendGlint(std::vector<Vertex>& out, const View& view, FXMVECTOR center,
                         float radius, float flash)
        {
            const auto x = XMLoadFloat3(&view.right);
            const auto y = XMLoadFloat3(&view.up);
            const auto normal = -XMLoadFloat3(&view.forward);
            const XMFLOAT3 color{.68f + .32f * flash, 1.f, .94f};
            const float span = radius * (1.f + 2.1f * flash);
            const float width = radius * .36f * flash;
            auto streak = [&](FXMVECTOR a, FXMVECTOR b) {
                for (float sign : {-1.f, 1.f}) {
                    Emit(out, center + a * (sign * span), normal, color, {0,0,Unlit,0});
                    Emit(out, center + b * width, normal, color, {0,0,Unlit,0});
                    Emit(out, center - b * width, normal, color, {0,0,Unlit,0});
                }
            };
            streak(x, y);
            streak(y * .76f, x);
        }

        // 接点を先端面として、ケーブル側に向かって小型の円形パッドを成形する。
        void AppendTip(std::vector<Vertex>& out, const View& view, FXMVECTOR end,
                       FXMVECTOR axis, float length, const WireSegment& wire)
        {
            const float flash = std::clamp(wire.contactFlash, 0.f, 1.f);
            const float emphasis = std::clamp(wire.headEmphasis, 0.f, 1.f);
            const float pixelSize = view.PixelSize(end);
            const float normalRadius = (std::max)(wire.tipRadius, 2.6f * pixelSize);
            const float flyingRadius = std::clamp(wire.tipRadius, 4.8f * pixelSize, (std::max)(6.f,view.maxReelTipPixels) * pixelSize);
            const auto towardEye = -XMLoadFloat3(&view.forward);
            const bool faceVisible = XMVectorGetX(XMVector3Dot(axis,towardEye)) > 0.f;
            float radius = (std::min)(length * .45f, std::lerp(normalRadius,flyingRadius,emphasis));
            // A close front view exposes the pad face instead of the luminous rear collar.
            if (faceVisible) radius = (std::max)(radius,(std::min)(wire.radius * 1.5f, length * .45f));
            if (wire.reeling) radius = (std::min)(radius, view.maxReelTipPixels * pixelSize);
            const Ring<TipSides> ring(axis);
            const XMFLOAT3 dark{.29f,.34f,.41f}, silver{.95f,.98f,1.f};
            const XMFLOAT3 mint{.20f + flash * .8f, .94f + flash * .06f, .82f + flash * .18f};
            // 奥行きと半径はパッド半径に対する比。背面から見ても発光環を残す。
            struct Section { float depth, size; XMFLOAT3 tint; float material; bool segmented=false; };
            const Section profile[]{
                {1.76f, 0.f, dark, Metal},
                {1.76f, .39f, silver, Metal},
                {1.67f, .46f, silver, Metal},
                {1.22f, .46f, dark, Metal},
                {1.15f, .52f, silver, Metal},
                { .95f, .73f - .16f * emphasis, dark, Metal},
                { .91f, .82f + .12f * emphasis, mint, Unlit},
                { .79f, .98f, silver, Metal},
                { .51f, 1.f, dark, Metal},
                { .36f, 1.f, mint, Unlit, true},
                { 0.f, .91f, dark, Metal},
                { 0.f, 0.f, dark, Metal}
            };
            static_assert(std::size(profile) == TipBands + 1);
            for (unsigned i = 1; i <= TipBands; ++i) {
                const auto& a = profile[i - 1];
                const auto& b = profile[i];
                auto emit = [&](const Section& part, unsigned side, bool spacer) {
                    const auto radial = ring.normals[side];
                    const auto pos = end + (radial * part.size - axis * part.depth) * radius;
                    const auto n = radial * (a.depth - b.depth) - axis * (b.size - a.size);
                    Emit(out, pos, n, spacer ? dark : b.tint, {0,0,spacer ? Metal : b.material,0});
                };
                for (unsigned s = 0; s < TipSides; ++s) {
                    const bool spacer = b.segmented && s%4 == 0;
                    if (b.size>0.f) { emit(a,s,spacer); emit(b,s,spacer); emit(b,s+1,spacer); }
                    if (a.size>0.f) { emit(a,s,spacer); emit(b,s+1,spacer); emit(a,s+1,spacer); }
                }
            }
            if (flash > 0.f) {
                // Place the reflection on the visible side of the pad. The scene depth
                // still masks it when an obstacle is between the camera and the contact.
                const auto center = faceVisible ? end + towardEye * (.75f * radius) : end - axis * radius;
                AppendGlint(out, view, center, radius * (1.f + .40f * emphasis), flash);
            }
        }
    }

    bool Append(std::vector<Vertex>& out, const WireSegment& wire, const View& view)
    {
        if (!Finite(wire.start) || !Finite(wire.end) || !Finite(wire.bow) || !Finite(wire.tipBow) ||
            !Finite(wire.tint) || !std::isfinite(wire.radius) || wire.radius <= 0.f ||
            !std::isfinite(wire.bowFraction) || !std::isfinite(wire.contactFlash) ||
            !std::isfinite(wire.headEmphasis) || !std::isfinite(wire.tipRadius) || wire.tipRadius <= 0.f) return false;
        const auto start = XMLoadFloat3(&wire.start), end = XMLoadFloat3(&wire.end);
        const auto delta = end - start;
        const float length = XMVectorGetX(XMVector3Length(delta));
        if (!std::isfinite(length) || length < .001f) return false;
        const auto axis = delta / length;
        const Ring<Sides> ring(axis);
        const auto bow = XMLoadFloat3(&wire.bow), tipBow = XMLoadFloat3(&wire.tipBow);
        const bool curved = XMVectorGetX(XMVector3LengthSq(bow) + XMVector3LengthSq(tipBow)) > .000001f;
        const float fraction = std::clamp(wire.bowFraction, .001f, 1.f);
        const float minStart = view.PixelSize(start) * MinRadiusPixels;
        const float minEnd = view.PixelSize(end) * MinRadiusPixels;
        // A receding cable would otherwise fade over just a few pixels at the vanishing point.
        const float fadeRatio = wire.fadeOut ? std::clamp(minEnd / minStart, 1.f, 28.f) : 1.f;
        // 直線でも、実寸から最小表示幅に切り替わる地点で一度だけ分割する。
        const bool splitWidth = (minStart < wire.radius) != (minEnd < wire.radius);
        const unsigned steps = curved ? CurveSteps : (splitWidth ? 2u : 1u);
        auto from = start;
        float fromPixels = wire.radius * 2.f / view.PixelSize(from);
        float fromRadius = (std::max)(wire.radius, minStart);
        float distance = 0.f;
        float previousT = 0.f;
        auto tipAxis = axis;
        for (unsigned i = 1; i <= steps; ++i) {
            float t = float(i) / steps;
            if (curved && fraction < 1.f) {
                const float split = 2.f * t;
                t = split <= 1.f ? split * fraction : std::lerp(fraction, 1.f, split - 1.f);
            } else if (!curved && i < steps) {
                t = (wire.radius - minStart) / (minEnd - minStart);
            }
            const auto to = wire.PointAt(t);
            const float stepLength = XMVectorGetX(XMVector3Length(to - from));
            const float pixelSize = view.PixelSize(to);
            const float toRadius = (std::max)(wire.radius, pixelSize * MinRadiusPixels);
            const float toPixels = wire.radius * 2.f / pixelSize;
            auto emit = [&](unsigned side, bool next) {
                const auto n = ring.normals[side];
                const auto pos = next ? to + n * toRadius : from + n * fromRadius;
                Emit(out, pos, n, wire.tint, {float(side)/Sides, next ? distance+stepLength : distance,
                                             Cable, next ? toPixels : fromPixels},
                     {wire.fadeOut ? (next ? t : previousT) : 0.f, fadeRatio});
            };
            for (unsigned s = 0; s < Sides; ++s) {
                emit(s,false); emit(s,true); emit(s+1,true);
                emit(s,false); emit(s+1,true); emit(s+1,false);
            }
            if (i == steps && stepLength > .0001f) tipAxis = (to - from) / stepLength;
            distance += stepLength;
            previousT = t;
            from = to;
            fromRadius = toRadius;
            fromPixels = toPixels;
        }
        if (wire.showTip && !wire.fadeOut)
            AppendTip(out, view, end, tipAxis, length, wire);
        return true;
    }
}
