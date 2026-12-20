#pragma once

#include "../../Engine/Graphics/SkyBoxRenderer.h"
#include <array>

class Mesh;
class Model;
// Animated sole positions in world space; W fades each shadow through dusk and toe-off.
using TitleFootContacts = std::array<DirectX::XMFLOAT4,2>;

struct TitleActorDraw
{
    const Model& model;
    DirectX::XMMATRIX world;
    TitleFootContacts feet;
    std::array<DirectX::XMFLOAT4,2> launchers{}; // World centers and radii.
};

// Mirrored by Shaders/Title/Daylight.hlsli. Light direction points from the city to the sun.
struct TitleLight
{
    DirectX::XMFLOAT4 horizon, zenith, ambient, direct, towardLight;
    float sun, stars, windows, shafts;
};
static_assert(sizeof(TitleLight) == 96);

class TitleDaylight
{
public:
    bool Initialize();
    void Update(float dt);
    void Draw(const Camera& camera, const Mesh& city, const TitleActorDraw& actor);
    const TitleLight& Light() const { return m_light; }
    float Seconds() const { return m_seconds; }

private:
    SkyBoxRenderer m_sky;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_cityShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_actorShader;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_constants;
    TitleLight m_light{};
    float m_seconds = 0.f;
};
