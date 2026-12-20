#include "PortCityRenderer.h"
#include "CityGeometry.h"
#include "PortTraffic.h"
#include "../../Engine/Graphics/Camera.h"
#include "../../Engine/Graphics/Renderer.h"
#include "../../Engine/Graphics/ScopedMeshDrawState.h"
#include <algorithm>
#include <cmath>
#include <d3dcompiler.h>

using namespace DirectX;
using Microsoft::WRL::ComPtr;

namespace
{
    // PS b7 in SurfacePS.hlsl. The city map contains only stationary shadows.
    struct ShipWater
    {
        struct Hull { XMFLOAT4 originAndBow, sizeAndSpeed; };
        unsigned count, padding[3];
        XMFLOAT4 bounds;
        Hull hulls[8];
    };
    static_assert(sizeof(ShipWater) == 288);

    bool Compile(const char* entry, const char* target, ComPtr<ID3DBlob>& code,
                 const wchar_t* source = L"Shaders/Harbor/West.hlsl")
    {
        ComPtr<ID3DBlob> errors;
        const auto hr = D3DCompileFromFile(source, nullptr,
            D3D_COMPILE_STANDARD_FILE_INCLUDE, entry, target, D3DCOMPILE_ENABLE_STRICTNESS,
            0, code.ReleaseAndGetAddressOf(), &errors);
        if (errors) OutputDebugStringA(static_cast<const char*>(errors->GetBufferPointer()));
        return SUCCEEDED(hr);
    }

    unsigned LodModel(unsigned model, float distanceSq)
    {
        using namespace CityModel;
        if (model <= Court && distanceSq > 165.f * 165.f) return model + (FarTerrace - Terrace);
        if (model >= CentralTower && model <= Canyon && distanceSq > 260.f * 260.f)
            return model + (FarTower - CentralTower);
        if (model >= OldTown && model <= Midrise && distanceSq > 155.f * 155.f)
            return model + (FarOldTown - OldTown);
        if (model >= Lattice && model <= SkyGallery && distanceSq > 220.f * 220.f)
            return model + (FarLattice - Lattice);
        return model;
    }

    // Placements never change category during play. Keep the squared limit with
    // the instance so that the frame loop only has to apply the camera range.
    float ModelRangeSquared(unsigned model)
    {
        using namespace CityModel;
        if ((model >= Zelkova && model <= Wait) || model == CitySign ||
            (model >= Baker && model <= Metro) || model == Reeds)
            return 280.f * 280.f;
        if (model == FestivalLamp || model == GardenSeat ||
            (model >= Cafe && model <= PocketTree) || (model >= Coffee && model <= BusStop) ||
            model == Landscape || model == Banner || model == Arbor || model == Fountain)
            return 425.f * 425.f;
        return FLT_MAX;
    }

    float DistanceSquared(const XMFLOAT3& eye, const BoundingBox& box)
    {
        const auto d = XMVectorAbs(XMLoadFloat3(&eye) - XMLoadFloat3(&box.Center));
        const auto gap = XMVectorMax(d - XMLoadFloat3(&box.Extents), XMVectorZero());
        return XMVectorGetX(XMVector3LengthSq(gap));
    }
}

bool PortCityRenderer::Initialize(const PortCityLayout& layout)
{
    auto device = Renderer::GetDevice();
    ComPtr<ID3DBlob> vs, ps;
    if (layout.objects.empty() || !Compile("VS", "vs_5_0", vs) || !Compile("PS", "ps_5_0", ps))
        return false;

    constexpr D3D11_INPUT_ELEMENT_DESC elements[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 32, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"ORIGIN", 0, DXGI_FORMAT_R32G32B32_FLOAT, 1, 0, D3D11_INPUT_PER_INSTANCE_DATA, 1},
        {"SCALE", 0, DXGI_FORMAT_R32G32B32_FLOAT, 1, 12, D3D11_INPUT_PER_INSTANCE_DATA, 1},
        {"ROTATION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 1, 24, D3D11_INPUT_PER_INSTANCE_DATA, 1}
    };
    static_assert(sizeof(Transform) == 36);
    if (FAILED(device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &m_vs)) ||
        FAILED(device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &m_ps)) ||
        FAILED(device->CreateInputLayout(elements, UINT(std::size(elements)),
            vs->GetBufferPointer(), vs->GetBufferSize(), &m_input))) return false;

    D3D11_SAMPLER_DESC sample{};
    sample.Filter = D3D11_FILTER_ANISOTROPIC;
    sample.AddressU = sample.AddressV = sample.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sample.MaxAnisotropy = 8;
    sample.MaxLOD = D3D11_FLOAT32_MAX;
    sample.ComparisonFunc = D3D11_COMPARISON_NEVER;
    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE; // The kit includes double-sided canopies and street surfaces.
    raster.DepthClipEnable = TRUE;
    D3D11_BUFFER_DESC water{};
    water.ByteWidth = sizeof(ShipWater);
    water.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    water.Usage = D3D11_USAGE_DEFAULT;
    const ShipWater initial{};
    const D3D11_SUBRESOURCE_DATA emptySea{&initial};
    if (FAILED(device->CreateSamplerState(&sample, &m_sampler)) ||
        FAILED(device->CreateRasterizerState(&raster, &m_raster)) ||
        FAILED(device->CreateBuffer(&water, &emptySea, &m_shipWater)) ||
        !ReserveTransforms(layout.objects.size()) || !m_kit.Load(device))
        return false;

    m_instances.clear();
    m_instances.reserve(layout.objects.size());
    for (const auto& p : layout.objects)
    {
        if (p.model >= m_kit.models.size()) return false;
        if (p.model >= CityModel::CargoShip && !HasVessels()) continue;
        m_instances.push_back(MakeInstance(p));
    }
    BakeShadows(layout);
    return BakeLampMap(layout) && CreateEffects(layout);
}

bool PortCityRenderer::ReserveTransforms(size_t count)
{
    if (count <= m_transformCapacity) return true;
    const size_t capacity = count + 16;
    D3D11_BUFFER_DESC stream{};
    stream.ByteWidth = static_cast<UINT>(sizeof(Transform) * capacity);
    stream.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    stream.Usage = D3D11_USAGE_DYNAMIC;
    stream.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    ComPtr<ID3D11Buffer> buffer;
    if (FAILED(Renderer::GetDevice()->CreateBuffer(&stream, nullptr, &buffer))) return false;
    m_transforms = std::move(buffer);
    m_transformCapacity = capacity;
    return true;
}

PortCityRenderer::Instance PortCityRenderer::MakeInstance(const PortPlacement& p) const
{
    auto shear = XMMatrixIdentity();
    shear.r[0] = XMVectorSetZ(shear.r[0], p.shear);
    const auto model = shear * XMMatrixScalingFromVector(XMLoadFloat3(&p.scale)) *
        XMMatrixRotationY(p.yaw) * XMMatrixTranslationFromVector(XMLoadFloat3(&p.position));
    BoundingBox box;
    m_kit.models[p.model].bounds.Transform(box, model);
    return {box, {p.position, p.scale, {std::cos(p.yaw), std::sin(p.yaw), p.shear}},
            p.model, ModelRangeSquared(p.model)};
}

void PortCityRenderer::UpdateShipWater(std::span<const PortPlacement> ships) const
{
    ShipWater water{};
    water.bounds = {FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX};
    for (const auto& p : ships)
    {
        if (water.count == std::size(water.hulls)) break;
        if (p.model < CityModel::CargoShip || p.model > CityModel::Ferry) continue;
        auto& h = water.hulls[water.count++];
        const auto& size = m_kit.models[p.model].bounds.Extents;
        const float direction = p.speed < 0 ? 1.f : -1.f;
        h.originAndBow = {p.position.x, p.position.z, direction * std::sin(p.yaw), direction * std::cos(p.yaw)};
        h.sizeAndSpeed = {size.x * p.scale.x, size.z * p.scale.z, size.y * p.scale.y, std::abs(p.speed)};
        const float reach = h.sizeAndSpeed.y + 90.f;
        water.bounds.x = (std::min)(water.bounds.x, p.position.x - reach);
        water.bounds.y = (std::min)(water.bounds.y, p.position.z - reach);
        water.bounds.z = (std::max)(water.bounds.z, p.position.x + reach);
        water.bounds.w = (std::max)(water.bounds.w, p.position.z + reach);
    }
    auto* ctx = Renderer::GetDeviceContext();
    ctx->UpdateSubresource(m_shipWater.Get(), 0, nullptr, &water, 0, 0);
}

void PortCityRenderer::AddWake(size_t shipIndex, const PortPlacement& ship, const BoundingFrustum& frustum)
{
    if (m_wakeCount >= std::size(m_effects.wakes) || std::abs(ship.speed) <= .15f) return;
    // The wash may remain visible behind a ship that has left the frame.
    const BoundingBox bounds{ship.position,{225.f,8.f,225.f}};
    const auto eye = m_effects.eyeAndTime;
    if (!frustum.Intersects(bounds) || DistanceSquared({eye.x,eye.y,eye.z},bounds)>560.f*560.f) return;

    const auto& size = m_kit.models[ship.model].bounds.Extents;
    const float length = size.z * ship.scale.z;
    const float direction = ship.speed < 0.f ? 1.f : -1.f;
    auto& wake = m_effects.wakes[m_wakeCount++];
    wake.originAndSpeed = {ship.position.x,ship.position.y,ship.position.z,std::abs(ship.speed)};
    wake.bowAndExtents = {direction*std::sin(ship.yaw),direction*std::cos(ship.yaw),
                          size.x*ship.scale.x,length};
    // Reconstruct the last 12 seconds of churn from the actual stern path,
    // even on the first frame after turning the camera towards a moving ship.
    for (size_t j=0; j<std::size(wake.stern); ++j)
    {
        const auto past = j ? PortTraffic::SampleShip(shipIndex,eye.w-.75*j) : ship;
        // The double-ended ferry starts a fresh trail at the opposite end.
        if (j && ship.speed*past.speed <= 0.f)
        {
            std::fill(wake.stern+j,std::end(wake.stern),wake.stern[j-1]);
            break;
        }
        const float x=direction*std::sin(past.yaw), z=direction*std::cos(past.yaw);
        wake.stern[j] = {past.position.x-.90f*length*x,past.position.z-.90f*length*z,z,-x};
    }
}

// One texel per two metres, centred on the island. R is the pool of light
// below a street lamp, G the elevated bridge and canal lights seen in water.
// Their positions never change, so only the intensity varies during play.
bool PortCityRenderer::BakeLampMap(const PortCityLayout& layout)
{
    using namespace CityModel;
    constexpr int width = 1440, height = 2048;
    using Texel = std::array<unsigned char, 2>;
    std::vector<Texel> pixels(width * height);
    const auto spot = [&](float x, float z, float size, int layer) {
        const float u = (x + width - 1.f) * .5f, v = (z + height - 1.f) * .5f;
        const float radius = size * .5f;
        const int hiX = (std::min)(width-1, int(u+radius));
        const int hiY = (std::min)(height-1, int(v+radius));
        for (int j = (std::max)(0, int(v-radius)); j <= hiY; ++j)
            for (int i = (std::max)(0, int(u-radius)); i <= hiX; ++i)
            {
                const float q = ((i-u)*(i-u) + (j-v)*(j-v)) / (radius*radius);
                if (q >= 1) continue;
                auto& value = pixels[j*width + i][layer];
                value = (std::max)(value, static_cast<unsigned char>(255.f*(1-q)*(1-q)*(1-q)));
            }
    };
    for (const auto& obj : layout.objects)
    {
        const auto p = obj.position;
        if (obj.model == Lantern || obj.model == ArmLight || obj.model == FestivalLamp ||
            obj.model == Banner || obj.model == FingerPier || obj.model == QuayEdge)
            spot(p.x,p.z, 8.f,0);
        else if (obj.model == LightHead)
            spot(p.x,p.z, 10.f,1);
        else if (obj.model >= Bridge1 && obj.model <= Bridge6)
        {
            const auto& mesh = m_kit.models[obj.model].bounds;
            const float halfSpan = mesh.Extents.z;
            const int spacing = obj.model == Bridge6 ? 35 : 25;
            for (int i = -int(halfSpan/spacing); i <= int(halfSpan/spacing); ++i)
                spot(p.x + float(spacing*i),p.z, 8.f,1);
        }
    }
    auto* device = Renderer::GetDevice();
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.ArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R8G8_UNORM;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    D3D11_SUBRESOURCE_DATA data{pixels.data(), width * sizeof(Texel)};
    ComPtr<ID3D11Texture2D> texture;
    D3D11_SAMPLER_DESC filter{};
    filter.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    filter.AddressU = filter.AddressV = filter.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
    filter.ComparisonFunc = D3D11_COMPARISON_NEVER;
    filter.MaxAnisotropy = 1;
    return SUCCEEDED(device->CreateTexture2D(&desc, &data, &texture)) &&
           SUCCEEDED(device->CreateShaderResourceView(texture.Get(), nullptr, &m_lampMap)) &&
           SUCCEEDED(device->CreateSamplerState(&filter, &m_lampFilter));
}

// The static lamps and moving updrafts share the camera and read-only depth
// state. Each is drawn in a single batch after opaque geometry and sky.
bool PortCityRenderer::CreateEffects(const PortCityLayout& layout)
{
    using namespace CityModel;
    std::vector<XMFLOAT4> lamps;
    for (const auto& o : layout.objects)
    {
        const auto p = o.position;
        if (o.model == Banner || o.model == FestivalLamp || o.model == Lantern)
            lamps.push_back({p.x,p.y + (o.model == Lantern ? 5.39f : 6.9f)*o.scale.y,p.z,.48f});
        else if (o.model == LightHead)
            lamps.push_back({p.x,p.y+1.57f*o.scale.y,p.z,2.25f});
        else if (o.model == FingerPier)
        {
            for (float dx : {-1.58f,1.58f})
            {
                const float c = std::cos(o.yaw), s = std::sin(o.yaw);
                lamps.push_back({p.x + dx*c - 11.42f*s, p.y+2.f, p.z - dx*s - 11.42f*c, .29f});
            }
        }
    }
    const auto& plan = PortIsland::CityPlan();
    for (const auto& site : plan.sites)
    {
        if (site.kind != PortIsland::SiteKind::Bridge) continue;
        const bool bay = site.variation == Bridge6 - Bridge1;
        for (size_t i = site.begin; i < site.end; ++i)
        {
            const auto& beam = plan.parts[i];
            if (beam.shape != HarborIsland::Shape::Beam) continue;
            const auto delta = beam.beamDirection;
            const int count = (std::max)(1, int(std::round(std::abs(delta.x)/16.f)));
            for (int k = 0; k < count; ++k)
            {
                const float t = float(k)/count - .5f;
                const auto p = beam.center;
                lamps.push_back({p.x + t*delta.x,p.y + t*delta.y + .54f,p.z,bay ? .95f : .56f});
            }
        }
    }
    m_lampCount = static_cast<UINT>(lamps.size());
    auto* device = Renderer::GetDevice();
    D3D11_BUFFER_DESC points{};
    points.ByteWidth = m_lampCount*sizeof(XMFLOAT4);
    points.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    points.Usage = D3D11_USAGE_IMMUTABLE;
    D3D11_SUBRESOURCE_DATA initial{lamps.data()};
    D3D11_BUFFER_DESC view{};
    view.ByteWidth = sizeof(EffectFrame);
    view.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    const D3D11_INPUT_ELEMENT_DESC lamp{"POSITION",0,DXGI_FORMAT_R32G32B32A32_FLOAT,
                                       0,0,D3D11_INPUT_PER_INSTANCE_DATA,1};
    D3D11_DEPTH_STENCIL_DESC depth{};
    depth.DepthEnable = TRUE;
    depth.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    D3D11_BLEND_DESC mix{};
    mix.RenderTarget[0] = {TRUE,D3D11_BLEND_ONE,D3D11_BLEND_ONE,D3D11_BLEND_OP_ADD,
                            D3D11_BLEND_ZERO,D3D11_BLEND_ONE,D3D11_BLEND_OP_ADD,
                            D3D11_COLOR_WRITE_ENABLE_ALL};
    ComPtr<ID3DBlob> vs, ps;
    constexpr auto lights = L"Shaders/Harbor/PortLamps.hlsl";
    if (!Compile("LampVS","vs_5_0",vs,lights) || !Compile("LampPS","ps_5_0",ps,lights) ||
        FAILED(device->CreateBuffer(&points,&initial,&m_lampPositions)) ||
        FAILED(device->CreateBuffer(&view,nullptr,&m_effectConstants)) ||
        FAILED(device->CreateInputLayout(&lamp,1,vs->GetBufferPointer(),vs->GetBufferSize(),&m_lampInput)) ||
        FAILED(device->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,&m_lampVS)) ||
        FAILED(device->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&m_lampPS)) ||
        FAILED(device->CreateDepthStencilState(&depth,&m_effectDepth)) ||
        FAILED(device->CreateBlendState(&mix,&m_lampBlend))) return false;

    // A little opacity keeps the turquoise fringe visible against the sunlit sky.
    constexpr auto wind = L"Shaders/Harbor/PortUpdraft.hlsl";
    constexpr auto wake = L"Shaders/Harbor/PortWake.hlsl";
    mix.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    return !HasVessels() || (Compile("WindVS","vs_5_0",vs,wind) && Compile("WindPS","ps_5_0",ps,wind) &&
        SUCCEEDED(device->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,&m_windVS)) &&
        SUCCEEDED(device->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&m_windPS)) &&
        Compile("WakeVS","vs_5_0",vs,wake) && Compile("WakePS","ps_5_0",ps,wake) &&
        SUCCEEDED(device->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,&m_wakeVS)) &&
        SUCCEEDED(device->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&m_wakePS)) &&
        SUCCEEDED(device->CreateBlendState(&mix,&m_windBlend)));
}

unsigned PortCityRenderer::DrawEffects(const Camera& camera, bool lampsOn)
{
    if (!lampsOn && !m_fanCount && !m_wakeCount) return 0;
    auto ctx = Renderer::GetDeviceContext();
    ScopedMeshDrawState saved(ctx);
    XMStoreFloat4x4(&m_effects.viewProjection, XMMatrixTranspose(camera.GetViewMatrix()*camera.GetProjectionMatrix()));
    ctx->UpdateSubresource(m_effectConstants.Get(),0,nullptr,&m_effects,0,0);
    ctx->VSSetConstantBuffers(0,1,m_effectConstants.GetAddressOf());
    ctx->GSSetShader(nullptr,nullptr,0);
    ctx->RSSetState(m_raster.Get());
    ctx->OMSetDepthStencilState(m_effectDepth.Get(),0);
    unsigned draws = 0;
    if (lampsOn)
    {
        const UINT stride = sizeof(XMFLOAT4), offset = 0;
        ctx->IASetVertexBuffers(0,1,m_lampPositions.GetAddressOf(),&stride,&offset);
        ctx->IASetInputLayout(m_lampInput.Get());
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        ctx->VSSetShader(m_lampVS.Get(),nullptr,0);
        ctx->PSSetShader(m_lampPS.Get(),nullptr,0);
        ctx->OMSetBlendState(m_lampBlend.Get(),nullptr,UINT_MAX);
        ctx->DrawInstanced(4,m_lampCount,0,0);
        ++draws;
    }
    if (m_wakeCount || m_fanCount)
    {
        ctx->IASetInputLayout(nullptr);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->OMSetBlendState(m_windBlend.Get(),nullptr,UINT_MAX);
    }
    if (m_wakeCount)
    {
        ctx->VSSetShader(m_wakeVS.Get(),nullptr,0);
        ctx->PSSetShader(m_wakePS.Get(),nullptr,0);
        ctx->DrawInstanced((16 + 144)*6,m_wakeCount,0,0);
        ++draws;
    }
    if (m_fanCount)
    {
        // PortUpdraft.hlsl expands 32 ribbons of 16 segments, then 80 sprites.
        ctx->VSSetShader(m_windVS.Get(),nullptr,0);
        ctx->PSSetShader(m_windPS.Get(),nullptr,0);
        ctx->DrawInstanced((32*16 + 80)*6,m_fanCount,0,0);
        ++draws;
    }
    return draws;
}

// The district and the shadow projection are static. Render the depth map once
// on a separate context so scene startup leaves the active camera and targets intact.
void PortCityRenderer::BakeShadows(const PortCityLayout& layout)
{
    auto device = Renderer::GetDevice();
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<ID3DBlob> code;
    ComPtr<ID3D11VertexShader> depthVS;
    if (FAILED(device->CreateDeferredContext(0, &ctx)) || !Compile("ShadowVS", "vs_5_0", code) ||
        FAILED(device->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &depthVS)))
        return;

    constexpr UINT resolution = 4096;
    D3D11_TEXTURE2D_DESC texture{};
    texture.Width = texture.Height = resolution;
    texture.ArraySize = texture.MipLevels = texture.SampleDesc.Count = 1;
    texture.Format = DXGI_FORMAT_R16_TYPELESS;
    texture.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> depth;
    ComPtr<ID3D11DepthStencilView> dsv;
    D3D11_DEPTH_STENCIL_VIEW_DESC view{};
    view.Format = DXGI_FORMAT_D16_UNORM;
    view.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    D3D11_SAMPLER_DESC filter{};
    filter.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
    filter.ComparisonFunc = D3D11_COMPARISON_GREATER;
    filter.AddressU = filter.AddressV = filter.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    filter.MaxAnisotropy = 1;
    if (FAILED(device->CreateTexture2D(&texture, nullptr, &depth)) ||
        FAILED(device->CreateDepthStencilView(depth.Get(), &view, &dsv)) ||
        FAILED(device->CreateSamplerState(&filter, &m_sunFilter))) return;

    for (const auto& item : m_instances)
    {
        if ((item.model >= CityModel::Boulevard && item.model < CityModel::Zelkova) ||
            item.model == CityModel::Compass || item.model == CityModel::Footpath ||
            item.model == CityModel::Apron ||
            (item.model >= CityModel::OldWalk && item.model <= CityModel::BayWalk)) continue;
        m_visible[LodModel(item.model, FLT_MAX)].push_back(item.transform);
    }

    const D3D11_VIEWPORT viewport{0, 0, float(resolution), float(resolution), 0, 1};
    ctx->RSSetViewports(1, &viewport);
    ctx->OMSetRenderTargets(0, nullptr, dsv.Get());
    ctx->ClearDepthStencilView(dsv.Get(), D3D11_CLEAR_DEPTH, 1, 0);
    ctx->VSSetShader(depthVS.Get(), nullptr, 0);
    if (!DrawInstances(ctx.Get(), true)) return;
    DrawGlassShadows(ctx.Get(), layout);
    ComPtr<ID3D11CommandList> commands;
    if (FAILED(ctx->FinishCommandList(FALSE, &commands))) return;
    Renderer::GetDeviceContext()->ExecuteCommandList(commands.Get(), TRUE);
    D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srv.Format = DXGI_FORMAT_R16_UNORM;
    srv.Texture2D.MipLevels = 1;
    device->CreateShaderResourceView(depth.Get(), &srv, &m_sunDepth);
}

// Curved towers, the wedge and launch supports are drawn by the ground pass.
// Bake their actual slices in a single batch using the same ShadowVS and input layout.
void PortCityRenderer::DrawGlassShadows(ID3D11DeviceContext* ctx, const PortCityLayout& layout)
{
    std::vector<Transform> slices;
    for (const auto& p : layout.pavement)
        if (p.material == HarborIsland::Material::WestGlass && p.shape == HarborIsland::Shape::Box)
            slices.push_back({p.center, p.half, {1, 0, 0}});
    if (slices.empty()) return;

    CityGeometry::Geometry cube;
    CityGeometry::Box(cube, {}, {1, 1, 1}, {});
    std::vector<PortModelKit::Vertex> vertices;
    vertices.reserve(cube.indices.size());
    for (const auto index : cube.indices)
    {
        const auto& v = cube.vertices[index];
        vertices.push_back({{v.x, v.y, v.z}});
    }
    const auto upload = [](const auto& data, ComPtr<ID3D11Buffer>& buffer) {
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = static_cast<UINT>(data.size() * sizeof(data[0]));
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA initial{data.data()};
        return SUCCEEDED(Renderer::GetDevice()->CreateBuffer(&desc, &initial, &buffer));
    };
    ComPtr<ID3D11Buffer> vertexBuffer, instances;
    if (!upload(vertices, vertexBuffer) || !upload(slices, instances)) return;
    ID3D11Buffer* streams[] = {vertexBuffer.Get(), instances.Get()};
    constexpr UINT strides[] = {sizeof(PortModelKit::Vertex), sizeof(Transform)};
    constexpr UINT offsets[] = {0, 0};
    ctx->IASetVertexBuffers(0, 2, streams, strides, offsets);
    ctx->DrawInstanced(UINT(vertices.size()), UINT(slices.size()), 0, 0);
}

void PortCityRenderer::SetCityLighting(bool enabled) const
{
    auto ctx = Renderer::GetDeviceContext();
    ID3D11SamplerState* filters[2]{};
    ID3D11ShaderResourceView* views[2]{};
    if (enabled)
    {
        filters[0] = m_sunFilter.Get();
        filters[1] = m_lampFilter.Get();
        views[0] = m_sunDepth.Get();
        views[1] = m_lampMap.Get();
        ctx->PSSetConstantBuffers(7, 1, m_shipWater.GetAddressOf());
    }
    else
    {
        ID3D11Buffer* empty = nullptr;
        ctx->PSSetConstantBuffers(7, 1, &empty);
    }
    ctx->PSSetSamplers(9, 2, filters);
    ctx->PSSetShaderResources(11, 2, views);
}

unsigned PortCityRenderer::Draw(const Camera& camera, const BoundingFrustum& frustum, float range,
                                std::span<const PortPlacement> movingShips, float elapsedSeconds)
{
    m_fanCount = m_wakeCount = 0;
    if (!HasVessels()) movingShips = {};
    UpdateShipWater(movingShips);
    if (!ReserveTransforms(m_instances.size() + 3 * movingShips.size())) return 0;
    for (auto& group : m_visible) group.clear();
    const auto eye = camera.GetPosition();
    m_effects.eyeAndTime = {eye.x, eye.y, eye.z, elapsedSeconds};
    const float rangeSq = range * range;
    XMVECTOR planes[6];
    frustum.GetPlanes(&planes[0], &planes[1], &planes[2], &planes[3], &planes[4], &planes[5]);
    bool anyVisible = false;
    const auto submit = [&](const Instance& item)
    {
        const float d2 = DistanceSquared(eye, item.bounds);
        if (d2 > rangeSq || d2 > item.maxDistanceSq) return;
        // At kilometre-scale coordinates the world-space planes and the
        // frustum-local SAT can round differently. Send the last 2 cm on
        // either side of a plane to the original test with the exact bounds.
        auto broad = item.bounds;
        constexpr float margin = .02f;
        broad.Extents.x += margin;
        broad.Extents.y += margin;
        broad.Extents.z += margin;
        const auto location = broad.ContainedBy(planes[0], planes[1], planes[2],
                                                 planes[3], planes[4], planes[5]);
        if (location == DISJOINT || (location == INTERSECTS && !frustum.Intersects(item.bounds))) return;
        m_visible[LodModel(item.model, d2)].push_back(item.transform);
        anyVisible = true;
    };
    for (const auto& item : m_instances) submit(item);
    for (size_t i = 0; i < movingShips.size(); ++i)
    {
        const auto& ship = movingShips[i];
        if (ship.model < CityModel::CargoShip || ship.model > CityModel::Ferry) continue;
        submit(MakeInstance(ship));
        AddWake(i,ship,frustum);
        const auto base = PortTraffic::FanPosition(ship);
        submit(MakeInstance({CityModel::FanBase, base, ship.scale, ship.yaw}));
        const float time = elapsedSeconds + float(i)*.73f;
        submit(MakeInstance({CityModel::FanRotor, base, ship.scale, ship.yaw - time*1.86f}));

        // A high pass can see just the plume. Cull its whole volume independently
        // of the deck, and keep the animation phase tied to the ship's lane.
        const auto& fan = m_kit.models[CityModel::FanBase].bounds;
        const float y = base.y + (fan.Center.y + fan.Extents.y) * ship.scale.y;
        constexpr float height = PortTraffic::PlumeHeight, radius = PortTraffic::PlumeRadius;
        const BoundingBox plume{{base.x, y + height*.5f, base.z}, {radius+3, height*.5f+3, radius+3}};
        if (m_fanCount == std::size(m_effects.fans) || !frustum.Intersects(plume) ||
            DistanceSquared(eye,plume) > (std::min)(rangeSq,650.f*650.f)) continue;
        m_effects.fans[m_fanCount++] = {{base.x,y,base.z,ship.scale.x},
                                       {ship.updraftPulse,float(i)*.73f,radius,height}};
    }
    if (!anyVisible) return 0;

    auto ctx = Renderer::GetDeviceContext();
    // b0 is the same world/view/fog buffer as the island pass.
    ScopedMeshDrawState saved(ctx);
    ctx->VSSetShader(m_vs.Get(), nullptr, 0);
    ctx->PSSetShader(m_ps.Get(), nullptr, 0);
    ctx->PSSetSamplers(8, 1, m_sampler.GetAddressOf());
    const unsigned draws = DrawInstances(ctx, false);

    // Release only model materials. The ocean still uses the shared shadow.
    ID3D11ShaderResourceView* empty[3]{};
    ID3D11SamplerState* noSampler = nullptr;
    ID3D11Buffer* noBuffer = nullptr;
    constexpr UINT zero = 0;
    ctx->PSSetShaderResources(8, 3, empty);
    ctx->PSSetSamplers(8, 1, &noSampler);
    ctx->PSSetConstantBuffers(2, 1, &noBuffer);
    ctx->IASetVertexBuffers(1, 1, &noBuffer, &zero, &zero);
    return draws;
}

unsigned PortCityRenderer::DrawInstances(ID3D11DeviceContext* ctx, bool depthOnly)
{
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(ctx->Map(m_transforms.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return 0;
    auto dst = static_cast<Transform*>(mapped.pData);
    for (const auto& group : m_visible)
        dst = std::copy(group.begin(), group.end(), dst);
    ctx->Unmap(m_transforms.Get(), 0);
    ctx->RSSetState(m_raster.Get());
    ctx->IASetInputLayout(m_input.Get());
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    UINT first = 0, draws = 0;
    constexpr UINT strides[] = {sizeof(PortModelKit::Vertex), sizeof(Transform)};
    constexpr UINT offsets[] = {0, 0};
    for (size_t id = 0; id < m_visible.size(); ++id)
    {
        const auto count = UINT(m_visible[id].size());
        if (!count) continue;
        const auto& mesh = m_kit.models[id];
        ID3D11Buffer* streams[] = {mesh.vertices.Get(), m_transforms.Get()};
        ctx->IASetVertexBuffers(0, 2, streams, strides, offsets);
        ctx->IASetIndexBuffer(mesh.indices.Get(), DXGI_FORMAT_R32_UINT, 0);
        for (const auto& range : mesh.ranges)
        {
            if (!depthOnly)
            {
                const auto& material = m_kit.materials[range.material];
                ID3D11ShaderResourceView* maps[] = {
                    material.maps[0].Get(), material.maps[1].Get(), material.maps[2].Get()};
                ctx->PSSetShaderResources(8, 3, maps);
                ctx->PSSetConstantBuffers(2, 1, material.constants.GetAddressOf());
            }
            ctx->DrawIndexedInstanced(range.count, count, range.firstIndex, 0, first);
            ++draws;
        }
        first += count;
    }

    return draws;
}
