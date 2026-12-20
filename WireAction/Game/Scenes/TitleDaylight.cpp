#include "TitleDaylight.h"
#include "TitleRooftop.h"
#include "../../Engine/Graphics/BasicShader.h"
#include "../../Engine/Graphics/Camera.h"
#include "../../Engine/Graphics/LightingShader.h"
#include "../../Engine/Graphics/Mesh.h"
#include "../../Engine/Graphics/Model.h"
#include "../../Engine/Graphics/Renderer.h"
#include <d3dcompiler.h>
#include <cmath>
#include <cstddef>
#include <iterator>

using namespace DirectX;
namespace
{
    struct TitleFrame
    {
        TitleLight light;
        TitleFootContacts feet;
        TitleRooftop::Housing condenser;
        XMFLOAT4 eye;
        std::array<XMFLOAT4,2> launchers;
    };
    static_assert(offsetof(TitleFrame, eye) == 160 && offsetof(TitleFrame, launchers) == 176
        && sizeof(TitleFrame) == 208);

    bool CreateTitleShader(ID3D11Device* device, const wchar_t* path,
        Microsoft::WRL::ComPtr<ID3D11PixelShader>& result)
    {
        Microsoft::WRL::ComPtr<ID3DBlob> shader, errors;
        const HRESULT hr = D3DCompileFromFile(path, nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE,
            "main", "ps_5_0", D3DCOMPILE_ENABLE_STRICTNESS, 0, &shader, &errors);
        if (errors) OutputDebugStringA(static_cast<const char*>(errors->GetBufferPointer()));
        return SUCCEEDED(hr) && SUCCEEDED(device->CreatePixelShader(shader->GetBufferPointer(),
            shader->GetBufferSize(), nullptr, result.ReleaseAndGetAddressOf()));
    }

    constexpr TitleLight morning{
        {.91f,.89f,.78f,1}, {.39f,.68f,.86f,1}, {.52f,.62f,.72f,1},
        {1.f,.90f,.72f,1}, {.71f,.40f,.58f,0}, 1,0,0,.62f};
    constexpr TitleLight noon{
        {.68f,.84f,.91f,1}, {.23f,.54f,.86f,1}, {.57f,.63f,.70f,1},
        {.78f,.80f,.82f,1}, {.19f,.96f,.18f,0}, 1,0,0,.25f};
    constexpr TitleLight sunset{
        {.93f,.69f,.53f,1}, {.32f,.43f,.65f,1}, {.54f,.46f,.48f,1},
        {1.f,.71f,.46f,1}, {-.32f,.22f,.92f,0}, 1,0,.12f,1};
    constexpr TitleLight dusk{
        {.53f,.42f,.50f,1}, {.12f,.19f,.35f,1}, {.36f,.36f,.47f,1},
        {.79f,.56f,.53f,1}, {-.47f,.19f,.87f,0}, .06f,.16f,.56f,.13f};
    constexpr TitleLight night{
        {.14f,.20f,.31f,1}, {.023f,.045f,.12f,1}, {.17f,.23f,.36f,1},
        {.34f,.46f,.68f,1}, {-.54f,.54f,.65f,0}, 0,1,1,0};
    constexpr TitleLight dawn{
        {.65f,.65f,.72f,1}, {.27f,.39f,.58f,1}, {.40f,.47f,.59f,1},
        {.82f,.72f,.66f,1}, {.64f,.21f,.73f,0}, .20f,.08f,.29f,.22f};

    struct Key { float seconds; TitleLight light; };
    constexpr Key day[] = {{0,morning},{9,morning},{21,noon},{33,noon},{46,sunset},
        {50,sunset},{57,dusk},{66,night},{75,night},{84,dawn},{90,morning}};

    XMFLOAT4 Mix(const XMFLOAT4& a, const XMFLOAT4& b, float t)
    {
        XMFLOAT4 out;
        XMStoreFloat4(&out, XMVectorLerp(XMLoadFloat4(&a), XMLoadFloat4(&b), t));
        return out;
    }
}

bool TitleDaylight::Initialize()
{
    auto* device = Renderer::GetDevice();
    if (!device || !m_sky.InitializeProcedural(L"Shaders/Title/SkyPS.hlsl")) return false;
    if (!CreateTitleShader(device,L"Shaders/Title/CityPS.hlsl",m_cityShader) ||
        !CreateTitleShader(device,L"Shaders/Title/ActorPS.hlsl",m_actorShader)) return false;
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = sizeof(TitleFrame);
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    desc.Usage = D3D11_USAGE_DEFAULT;
    m_light = morning;
    return SUCCEEDED(device->CreateBuffer(&desc, nullptr, &m_constants));
}

void TitleDaylight::Update(float dt)
{
    m_seconds = std::fmod(m_seconds + dt, day[std::size(day)-1].seconds);
    for (size_t i=1; i<std::size(day); ++i) {
        const auto& [start,a] = day[i-1];
        const auto& [end,b] = day[i];
        if (m_seconds > end) continue;
        const float u = (m_seconds-start)/(end-start);
        const float t = u*u*(3.f-2.f*u);
        m_light = {Mix(a.horizon,b.horizon,t), Mix(a.zenith,b.zenith,t),
            Mix(a.ambient,b.ambient,t), Mix(a.direct,b.direct,t), Mix(a.towardLight,b.towardLight,t),
            std::lerp(a.sun,b.sun,t), std::lerp(a.stars,b.stars,t),
            std::lerp(a.windows,b.windows,t), std::lerp(a.shafts,b.shafts,t)};
        break;
    }
}

void TitleDaylight::Draw(const Camera& camera, const Mesh& city, const TitleActorDraw& actor)
{
    auto* context = Renderer::GetDeviceContext();
    const auto eye = camera.GetPosition();
    const TitleFrame frame{m_light,actor.feet,TitleRooftop::condenser,
        {eye.x,eye.y,eye.z,1.f},actor.launchers};
    context->UpdateSubresource(m_constants.Get(), 0, nullptr, &frame, 0, 0);
    context->PSSetConstantBuffers(2, 1, m_constants.GetAddressOf());
    m_sky.Draw(camera);
    BasicShader::Bind();
    BasicShader::SetWorldViewProjection(camera.GetViewMatrix()*camera.GetProjectionMatrix(),
        XMMatrixIdentity(), camera.GetDistanceFog());
    context->PSSetShader(m_cityShader.Get(), nullptr, 0);
    city.Draw();

    LightingShader::SetMatrices(actor.world, actor.world*camera.GetViewMatrix()*camera.GetProjectionMatrix());
    LightingShader::Bind();
    context->PSSetShader(m_actorShader.Get(), nullptr, 0);
    actor.model.DrawTexturedGeometry();

    ID3D11Buffer* empty = nullptr;
    context->PSSetConstantBuffers(2, 1, &empty);
}
