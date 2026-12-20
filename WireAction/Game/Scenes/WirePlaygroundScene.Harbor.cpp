#include "WirePlaygroundScene.h"
#include "../Objects/PhysicsObject.h"
#include "../Stage/CityGeometry.h"
#include "../Stage/PortIsland.h"
#include "../../Engine/Graphics/BasicShader.h"
#include "../../Engine/Graphics/Renderer.h"
#include "../../Engine/Graphics/VertexTypes.h"
#include "RaceHud.h"
#include <cmath>
#include <d3dcompiler.h>

void WirePlaygroundScene::RecoverFromWater()
{
    const auto start = m_spawnPosition;
    const auto position = m_player->GetPosition();
    const bool port = UsesPortIsland();
    const auto center = [port](float z) {
        return port ? PortIsland::River(z+2000.f)-1400.f : HarborIsland::River(z);
    };
    const auto bank = [port](float z) {
        return port ? PortIsland::ChannelWidth(z+2000.f)*.5f+8.f : 49.f;
    };
    const float across = position.x - center(position.z);
    const bool inCanal = port ? (position.z >= -2000.f && position.z < 650.f &&
        std::abs(across) <= bank(position.z)) : (std::abs(position.z)<1100.f && std::abs(across)<105.f);
    if (inCanal)
    {
        const auto world = ToCollisionMask(CollisionLayer::World);
        auto tryBank = [&](float side) {
            for (float offset : {0.f, 10.f, -10.f, 25.f, -25.f, 40.f, -40.f})
            {
                const float z = position.z + offset;
                const float x = center(z) + side * bank(z);
                PhysicsRaycastHit floor;
                if (!GetPhysicsWorld().Raycast({{x, 180, z}, {0, -1, 0}}, 186, floor, m_playerColliderId, world) ||
                    floor.collision.point.y > 1.f || floor.collision.point.y < -.15f)
                    continue;
                std::vector<ColliderId> nearby;
                GetPhysicsWorld().OverlapAabb({{x-1, .12f, z-1}, {x+1, 3.2f, z+1}}, nearby, m_playerColliderId, world);
                if (nearby.empty()) {
                    m_spawnPosition = {x, 1.3f, z};
                    return true;
                }
            }
            return false;
        };
        const float nearSide = across < 0.f ? -1.f : 1.f;
        if (!tryBank(nearSide)) tryBank(-nearSide);
    }
    RespawnPlayer();
    m_spawnPosition = start;
}

namespace
{
using namespace DirectX;
constexpr float lampBaseY = 3.5f; // Clear the stone footings.
constexpr float mountOffset = .07f;
constexpr float gateLightWidthScale = 1.5f;
bool CreateAirArcLights(Mesh& mesh)
{
    std::vector<VertexPositionColor> vertices;
    std::vector<std::uint32_t> indices;
    constexpr unsigned segments = 32;
    for (float side : {-1.f, 1.f}) {
        const auto first = static_cast<std::uint32_t>(vertices.size());
        for (unsigned i = 0; i <= segments; ++i) {
            const float t = static_cast<float>(i) / segments;
            const float angle = (2.f * t - 1.f) * XMConvertToRadians(76.f);
            const float width = (.012f + .043f * std::sin(XM_PI * t)) * gateLightWidthScale;
            for (float edge : {0.f, 1.f}) {
                const float r = 1.f + edge * width;
                vertices.push_back({side * std::cos(angle) * r, std::sin(angle) * r, 0, edge,gateLightWidthScale,0,1});
            }
            if (i == segments) break;
            const auto j = first + i * 2;
            indices.insert(indices.end(), {j,j+1,j+2, j+2,j+1,j+3, j+2,j+1,j, j+3,j+1,j+2});
        }
    }
    return mesh.Initialize(vertices.data(), static_cast<UINT>(vertices.size()), sizeof(VertexPositionColor),
                           indices.data(), static_cast<UINT>(indices.size()));
}
bool CreateAscentRoofTrim(Mesh& mesh)
{
    const auto deck = HarborIsland::RooftopAscentDeck();
    const float top = deck.center.y + deck.half.y;
    const float front = deck.center.z - deck.half.z;
    // Fold a warm trim over the stone lip so its face also reads from below.
    CityGeometry::Geometry trim;
    CityGeometry::Box(trim, {deck.center.x, top - .27f, front + .18f},
                      {deck.half.x - .6f, .32f, .24f}, {1.f, .85f, .54f, 1.f});
    return mesh.Initialize(trim.vertices.data(), static_cast<UINT>(trim.vertices.size()), sizeof(VertexPositionColor),
                           trim.indices.data(), static_cast<UINT>(trim.indices.size()));
}

bool CreateTerraceLights(Mesh& mesh)
{
    const auto& deck = HarborIsland::TowerTerraceDeck();
    const float x = deck.half.x + mountOffset, z = deck.half.z + mountOffset;
    std::vector<VertexPositionColor> vertices;
    std::vector<std::uint32_t> indices;
    auto strip = [&](XMFLOAT3 a, XMFLOAT3 b, XMFLOAT3 width) {
        const auto i = static_cast<std::uint32_t>(vertices.size());
        vertices.insert(vertices.end(), {{a.x, a.y, a.z, 0,0,0,1}, {b.x, b.y, b.z, 0,0,0,1},
            {b.x+width.x,b.y+width.y,b.z+width.z, 1,0,0,1}, {a.x+width.x,a.y+width.y,a.z+width.z, 1,0,0,1}});
        indices.insert(indices.end(), {i,i+1,i+2, i,i+2,i+3, i+2,i+1,i, i+3,i+2,i});
    };
    // Light the three exposed faces and their upper edges, so a low and a high approach see the same lip.
    strip({-x,-1.15f,-z}, {x,-1.15f,-z}, {0,1.05f,0});
    strip({-x,mountOffset,-z}, {x,mountOffset,-z}, {0,0,1.05f});
    for (float side : {-1.f, 1.f}) {
        strip({side*x,-1.15f,-z}, {side*x,-1.15f,z}, {0,1.05f,0});
        strip({side*x,mountOffset,-z+1.05f}, {side*x,mountOffset,z}, {-side*1.05f,0,0});
    }
    // A two-row finish stripe just inside the lit edge, within the final gate.
    const float stripeFront = -deck.half.z + 3.f;
    const auto first = static_cast<std::uint32_t>(vertices.size());
    vertices.insert(vertices.end(), {{-12,mountOffset,stripeFront, 0,0,1,1},
        {12,mountOffset,stripeFront, 16,0,1,1}, {12,mountOffset,stripeFront+3, 16,2,1,1},
        {-12,mountOffset,stripeFront+3, 0,2,1,1}});
    indices.insert(indices.end(), {first,first+2,first+1, first,first+3,first+2});
    return mesh.Initialize(vertices.data(), static_cast<UINT>(vertices.size()), sizeof(VertexPositionColor),
                           indices.data(), static_cast<UINT>(indices.size()));
}
bool CreateBridgeLights(Mesh& mesh, bool paired)
{
    std::vector<VertexPositionColor> vertices;
    std::vector<std::uint32_t> indices;
    auto lamp = [&](float left, float bottom, float right, float top, float z, bool horizontal) {
        const auto start = static_cast<std::uint32_t>(vertices.size());
        vertices.insert(vertices.end(), {
            {left, bottom, z, 0, 0, 0, 1}, {left, top, z, horizontal ? 1.f : 0.f, 0, 0, 1},
            {right, top, z, 1, 0, 0, 1}, {right, bottom, z, horizontal ? 0.f : 1.f, 0, 0, 1}});
        indices.insert(indices.end(), {start, start+1, start+2, start, start+2, start+3});
    };
    if (paired) {
        // One inward-pointing light on each pier, centred at the suggested flight height.
        constexpr float halfWidth = .6f * gateLightWidthScale;
        for (float side : {-1.f, 1.f}) {
            const float x = side * HarborIsland::Bridge::pierOffset;
            const auto i = static_cast<std::uint32_t>(vertices.size());
            for (float y : {-1.85f, 0.f, 1.85f}) {
                const float tip = y == 0.f ? -2.45f : .85f;
                vertices.push_back({x + side * (tip - halfWidth), y, 0, 0,gateLightWidthScale,0,1});
                vertices.push_back({x + side * (tip + halfWidth), y, 0, 1,gateLightWidthScale,0,1});
            }
            indices.insert(indices.end(), {i,i+1,i+2, i+1,i+3,i+2, i+2,i+3,i+4, i+3,i+5,i+4,
                                           i+2,i+1,i, i+2,i+3,i+1, i+4,i+3,i+2, i+4,i+5,i+3});
        }
    } else {
        for (float side : {-1.f, 1.f}) {
            const float x = side * (HarborIsland::Bridge::pierOffset - .35f);
            lamp(x - .67f, .02f, x + .67f, .46f, 0, false);
            lamp(x - .67f, .55f, x + .67f, .98f, 0, false);
        }
        lamp(-5.5f, 1.004f, 5.5f, 1.04f, HarborIsland::Bridge::pierHalfDepth, true);
    }
    return mesh.Initialize(vertices.data(), static_cast<UINT>(vertices.size()), sizeof(VertexPositionColor),
                           indices.data(), static_cast<UINT>(indices.size()));
}
}

bool WirePlaygroundScene::CreateCourseLights()
{
    Microsoft::WRL::ComPtr<ID3DBlob> shader, errors;
    if (FAILED(D3DCompileFromFile(L"Shaders/Harbor/CheckpointLightPS.hlsl", nullptr, nullptr, "main",
        "ps_5_0", D3DCOMPILE_ENABLE_STRICTNESS, 0, &shader, &errors))) {
        if (errors) OutputDebugStringA(static_cast<const char*>(errors->GetBufferPointer()));
        return false;
    }
    if (FAILED(Renderer::GetDevice()->CreatePixelShader(shader->GetBufferPointer(), shader->GetBufferSize(),
                                                        nullptr, &m_courseLightShader))) return false;
    const auto gates = HarborIsland::GetCourse(m_stageNumber).gates;
    for (const auto& gate : gates) {
        if (gate.kind == HarborIsland::GateKind::AirArc && !m_airArcLights.GetIndexCount() &&
            !CreateAirArcLights(m_airArcLights)) return false;
        if (gate.bridge) {
            auto& lights = gate.pairedPierLights ? m_pairedPierLights : m_bridgeLights;
            if (!lights.GetIndexCount() && !CreateBridgeLights(lights, gate.pairedPierLights)) return false;
        }
    }
    return gates.back().kind != HarborIsland::GateKind::Terrace ||
           (CreateTerraceLights(m_terraceLights) && CreateAscentRoofTrim(m_ascentRoofTrim));
}

void WirePlaygroundScene::DrawCourseLights() const
{
    if (!m_harbor || m_mode != RunMode::TimeAttack) return;
    const auto gates = HarborIsland::GetCourse(m_stageNumber).gates;
    if (m_nextCheckpoint >= gates.size()) return;
    const auto& gate = gates[m_nextCheckpoint];
    XMMATRIX world;
    const Mesh* lights;
    if (gate.kind == HarborIsland::GateKind::AirArc) {
        world = XMMatrixScaling(gate.radius, gate.AirHalfHeight(), 1.f) * XMMatrixRotationY(gate.heading) *
                XMMatrixTranslation(gate.center.x, gate.center.y, gate.center.z);
        lights = &m_airArcLights;
    } else if (gate.bridge) {
        const auto& bridge = *gate.bridge;
        const float front = bridge.z - bridge.halfDepth - bridge.pierHalfDepth - mountOffset;
        world = gate.pairedPierLights ? XMMatrixTranslation(gate.center.x, gate.center.y, front) :
                XMMatrixScaling(1, bridge.deckY - bridge.deckHalfHeight - lampBaseY, 1) *
                XMMatrixTranslation(gate.center.x, lampBaseY, front);
        lights = gate.pairedPierLights ? &m_pairedPierLights : &m_bridgeLights;
    } else if (gate.kind == HarborIsland::GateKind::Terrace) {
        const auto& deck = HarborIsland::TowerTerraceDeck();
        world = XMMatrixTranslation(deck.center.x, deck.center.y + deck.half.y, deck.center.z);
        lights = &m_terraceLights;
    } else if (gate.kind == HarborIsland::GateKind::RooftopAscent) {
        world = XMMatrixIdentity();
        lights = &m_ascentRoofTrim;
    } else return;
    BasicShader::Bind();
    BasicShader::SetWorldViewProjection(world * GetCamera().GetViewMatrix() * GetCamera().GetProjectionMatrix(), world);
    if (gate.kind != HarborIsland::GateKind::RooftopAscent)
        Renderer::GetDeviceContext()->PSSetShader(m_courseLightShader.Get(), nullptr, 0);
    lights->Draw();
    BasicShader::Bind();
}

void WirePlaygroundScene::DrawCourseTarget(const RaceHud& hud) const
{
    const auto gates = HarborIsland::GetCourse(m_stageNumber).gates;
    if (!m_player || !m_harbor || m_nextCheckpoint >= gates.size()) return;

    const auto& velocity = m_player->GetRigidbody().GetVelocity();
    const float heading = std::hypot(velocity.x, velocity.z) >= .5f ? std::atan2(velocity.x, velocity.z)
                                                                    : m_player->GetTransform().GetRotation().y;
    const auto bounds = m_player->GetRenderBounds();
    const RaceHud::Checkpoint checkpoint{
        gates[m_nextCheckpoint], static_cast<unsigned>(m_nextCheckpoint + 1), m_nextCheckpoint + 1 == gates.size(),
        m_player->GetRenderPosition(), bounds.maximum.y - bounds.minimum.y, heading
    };
    hud.DrawCheckpoint(checkpoint, GetCamera(), m_minimap);
}
