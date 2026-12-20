#pragma once
#include <vector>
#include "../../Engine/Scene/GameObject.h"
#include "../../Engine/Graphics/Mesh.h"
#include "../../Engine/Physics/PhysicsWorld.h"
#include <memory>
#include <span>
namespace HarborIsland { struct Part; }
class PortCityRenderer;
class PortTraffic;

// One object for the whole static city: no per-building updates or per-frame mesh uploads.
class TrainingCityObject final : public GameObject {
public:
    enum class District { Default, Port };
    explicit TrainingCityObject(PhysicsWorld& world, std::span<const HarborIsland::Part> island = {},
                                District district = District::Default);
    ~TrainingCityObject() override;
    bool Initialize() override;
    void Update(float) override {}
    void Draw(const Camera& camera) override;
    void DrawEffects(const Camera& camera, bool lampsOn);
    PortTraffic* Traffic() { return m_traffic.get(); }
    void Shutdown() override;
    float drawDistance=460.f,detailDistance=140.f;
    unsigned visibleChunks=0,drawCalls=0;
    unsigned ChunkCount() const { return static_cast<unsigned>(m_chunks.size()); }
    std::span<const ColliderId> BridgeDecks() const { return m_bridgeDecks; }
    double drawCpuMs=0;
private:
    struct Chunk { Mesh main,detail; DirectX::XMFLOAT3 minimum{},maximum{};bool hasDetail=false; };
    PhysicsWorld& m_world;
    std::span<const HarborIsland::Part> m_island;
    District m_district;
    std::unique_ptr<PortCityRenderer> m_port;
    std::unique_ptr<PortTraffic> m_traffic;
    Mesh m_ocean;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_harborShader;
    std::vector<std::unique_ptr<Chunk>> m_chunks;
    std::vector<ColliderId> m_colliders;
    std::vector<ColliderId> m_bridgeDecks;
};
