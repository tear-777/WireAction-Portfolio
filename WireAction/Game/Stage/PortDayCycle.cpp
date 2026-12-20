#include "PortDayCycle.h"
#include "../../Engine/Graphics/Renderer.h"
#include "../../Shaders/Harbor/PortSun.hlsli"
#include <algorithm>
#include <cmath>

using namespace DirectX;

namespace
{
    constexpr UINT portLightingSlot = 6;

    float Fade(float start, float end, float t)
    {
        const float a = std::clamp((t - start) / (end - start), 0.f, 1.f);
        return a * a * (3.f - 2.f * a);
    }
}

bool PortDayCycle::Initialize()
{
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = sizeof(Frame);
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    desc.Usage = D3D11_USAGE_DEFAULT;
    m_elapsed = 0;
    Advance(0);
    return SUCCEEDED(Renderer::GetDevice()->CreateBuffer(&desc, nullptr, m_constants.ReleaseAndGetAddressOf()));
}

void PortDayCycle::Advance(float deltaSeconds)
{
    if (deltaSeconds > 0 && std::isfinite(deltaSeconds))
        m_elapsed = std::fmod(m_elapsed + deltaSeconds, Period);

    const float t = static_cast<float>(m_elapsed * (600.0 / Period));
    const float night = Fade(345, 425, t) * (1 - Fade(505, 600, t));
    const float morning = 1 - Fade(0, 150, t) + Fade(505, 600, t);
    const float evening = Fade(190, 320, t) * (1 - Fade(345, 425, t));
    const float lamps = Fade(295, 380, t) * (1 - Fade(523, 594, t));
    m_frame.phase = {morning, evening, night, lamps};
    // Closed paths keep clouds and ripples moving through midnight. Both
    // offsets pass through zero at noon to preserve the original daylight.
    const float a = (t - 170.f) * (XM_2PI / 600.f);
    m_frame.drift = {.84f*std::sin(a), .45f*(1-std::cos(a)),
                     .42f*std::sin(6*a), .27f*(1-std::cos(6*a))};

    // Keep the midday direction identical to the baked shadow projection.
    // The sun travels below the horizon before switching back to the eastern sky.
    const auto noon = XMVector3Normalize(XMVectorNegate(XMLoadFloat3(&PortIsland::SunRay)));
    const auto east = XMVectorSet(-.58f, .19f, .81f, 0);
    auto sun = XMVectorLerp(east, noon, Fade(0, 150, t));
    if (t >= 505)
        sun = XMVectorLerp(XMVectorSet(-.58f, -.24f, .81f, 0), east, Fade(505, 600, t));
    else if (t > 190)
    {
        const float altitude = .17f - .41f * Fade(303, 405, t);
        sun = XMVectorLerp(noon, XMVectorSet(.55f, altitude, -.84f, 0), Fade(190, 310, t));
    }
    XMStoreFloat4(&m_frame.skySun, XMVector3Normalize(sun));
    m_frame.skySun.w = Fade(-.065f, .035f, m_frame.skySun.y) * (1 - night);
}

void PortDayCycle::Bind() const
{
    auto* ctx = Renderer::GetDeviceContext();
    ctx->UpdateSubresource(m_constants.Get(), 0, nullptr, &m_frame, 0, 0);
    ctx->PSSetConstantBuffers(portLightingSlot, 1, m_constants.GetAddressOf());
}

void PortDayCycle::Unbind()
{
    ID3D11Buffer* empty = nullptr;
    Renderer::GetDeviceContext()->PSSetConstantBuffers(portLightingSlot, 1, &empty);
}

XMFLOAT4 PortDayCycle::PlayerKey() const
{
    const auto& p = m_frame.phase;
    return {1.f - .62f*p.z, 1.f - .10f*p.x - .30f*p.y - .54f*p.z,
            1.f - .17f*p.x - .52f*p.y - .32f*p.z, 1.f};
}

XMFLOAT4 PortDayCycle::PlayerFill() const
{
    const auto& p = m_frame.phase;
    return {.20f + .08f*p.y - .04f*p.z, .20f, .25f + .10f*p.z, 1.f};
}

float PortDayCycle::ShadowOpacity() const
{
    return .15f + .85f*m_frame.skySun.w;
}
