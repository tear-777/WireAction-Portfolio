#include "TrainingCityObject.h"
#include "TrainingCityLayout.h"
#include "PortCityRenderer.h"
#include "PortTraffic.h"
#include "../../Engine/Core/Logger.h"
#include "../../Engine/Graphics/BasicShader.h"
#include "../../Engine/Graphics/Camera.h"
#include "CityGeometry.h"
#include "HarborGeometry.h"
#include "../../Engine/Graphics/Renderer.h"
#include <d3dcompiler.h>
#include <DirectXCollision.h>
#include <algorithm>
#include <chrono>
#include <map>
#include <limits>
using namespace DirectX;
namespace {
using CityGeometry::Geometry;
using CityGeometry::Box;
struct BuildChunk {
    Geometry main,detail;
    XMFLOAT3 low{1e9f,1e9f,1e9f},high{-1e9f,-1e9f,-1e9f};
};
}
TrainingCityObject::TrainingCityObject(PhysicsWorld& world, std::span<const HarborIsland::Part> island,
                                       District district)
    : m_world(world), m_island(island), m_district(district) {}

TrainingCityObject::~TrainingCityObject() = default;

bool TrainingCityObject::Initialize() {
    Shutdown();
    std::map<std::pair<int,int>,BuildChunk> builders;
    Geometry ocean;
    if(!m_island.empty()){
        PortCityLayout city;
        if(m_district == District::Port && m_island.data() == PortIsland::Layout().data() &&
           m_island.size() == PortIsland::Layout().size()){
            city = PortCityLayout::Build(PortIsland::CityPlan());
            m_port = std::make_unique<PortCityRenderer>();
            if(!m_port->Initialize(city)){
                LOG_WARNING("Port models unavailable. Keeping the original port geometry.");
                m_port.reset();
            }
        }
        Microsoft::WRL::ComPtr<ID3DBlob> shader,error;
        const D3D_SHADER_MACRO district[] = {{"PORT_ISLAND","1"}, {nullptr,nullptr}};
        if(FAILED(D3DCompileFromFile(L"Shaders/Harbor/SurfacePS.hlsl",m_port ? district : nullptr,D3D_COMPILE_STANDARD_FILE_INCLUDE,
            "main","ps_5_0",D3DCOMPILE_ENABLE_STRICTNESS,0,&shader,&error))){
            if(error)OutputDebugStringA(static_cast<const char*>(error->GetBufferPointer()));
            return false;
        }
        if(FAILED(Renderer::GetDevice()->CreatePixelShader(shader->GetBufferPointer(),shader->GetBufferSize(),nullptr,&m_harborShader)))return false;
        // Instanced buildings are culled independently. Batch the remaining
        // pavement and cut street strips in larger cells on the port island.
        const float cellSize=m_port ? 180.f : 90.f;
        auto cell = [&](XMFLOAT3 p, XMFLOAT3 h) -> BuildChunk& {
            auto& chunk=builders[{int(std::floor(p.x/cellSize)),int(std::floor(p.z/cellSize))}];
            const AxisAlignedBoundingBox box{{p.x-h.x,p.y-h.y,p.z-h.z},{p.x+h.x,p.y+h.y,p.z+h.z}};
            XMStoreFloat3(&chunk.low,XMVectorMin(XMLoadFloat3(&chunk.low),XMLoadFloat3(&box.minimum)));
            XMStoreFloat3(&chunk.high,XMVectorMax(XMLoadFloat3(&chunk.high),XMLoadFloat3(&box.maximum)));
            return chunk;
        };
        auto append = [&](const HarborIsland::Part& item){
            if(m_port && PortStreet::IsGridSurface(item)) return;
            // The ocean spans the whole island. Keep its bounds out of the centre
            // cell and leave the raised park pond in its normal local chunk.
            if(m_port && item.material==HarborIsland::Material::Sea && item.center.y<0.f){
                HarborIsland::AppendGeometry(ocean,item);
                return;
            }
            auto& chunk=cell(item.center,item.half);
            auto& mesh = item.detail ? chunk.detail : chunk.main;
            if(m_port && item.material==HarborIsland::Material::Road) HarborIsland::AppendPortRoad(mesh,item);
            else if(m_port && (item.layers & ToCollisionMask(CollisionLayer::StairTread)))
                HarborIsland::AppendBridgeStep(mesh,item);
            else HarborIsland::AppendGeometry(mesh,item);
        };
        if(m_port) for(const auto& road : city.streets) {
            const float mid=(road.end+road.start)*.5f, half=(road.end-road.start)*.5f;
            const auto p=road.eastWest ? PortIsland::Point(mid,road.axis,0) : PortIsland::Point(road.axis,mid,0);
            const auto h=road.eastWest ? XMFLOAT3{road.halfWidth,.1f,half} : XMFLOAT3{half,.1f,road.halfWidth};
            HarborIsland::AppendStreetPanel(cell(p,h).main,road);
        }
        if(m_port) for(const auto& section : city.coast) {
            const auto& a=section.a.rim;
            const auto& b=section.b.rim;
            // Bounds include the 14 m inland path and the ramps down to water level.
            auto& chunk=cell({(a.x+b.x)*.5f,0,(a.z+b.z)*.5f},
                             {std::abs(b.x-a.x)*.5f+16,5,std::abs(b.z-a.z)*.5f+16});
            HarborIsland::AppendSeawall(chunk.main,chunk.detail,section);
        }
        if(m_port) for(const auto& strip : city.pavement) append(strip);
        for(size_t i=0; i<m_island.size(); ++i){
            const auto& item = m_island[i];
            if(!m_port || !city.replaced[i]) append(item);
            if(item.layers){
                const auto p=item.center,h=item.half;
                const AxisAlignedBoundingBox box{{p.x-h.x,p.y-h.y,p.z-h.z},{p.x+h.x,p.y+h.y,p.z+h.z}};
                const auto id=m_world.AddStaticBox(box,item.layers);
                if(id==InvalidColliderId){Shutdown();return false;}m_colliders.push_back(id);
                if (item.bridgeDeck) m_bridgeDecks.push_back(id);
            }
        }
        if (m_port && m_port->HasVessels()) {
            m_traffic = std::make_unique<PortTraffic>(m_world);
            if (!m_traffic->Initialize()) { Shutdown(); return false; }
        }
    }else for(const auto& item:TrainingCity::Build()) {
        auto& chunk=builders[{int(std::floor(item.center.x/90)),int(std::floor(item.center.z/90))}];
        const auto p=item.center,h=item.half;
        chunk.low={ (std::min)(chunk.low.x,p.x-h.x-1),(std::min)(chunk.low.y,p.y-h.y), (std::min)(chunk.low.z,p.z-h.z-1)};
        chunk.high={(std::max)(chunk.high.x,p.x+h.x+1),(std::max)(chunk.high.y,p.y+h.y+1),(std::max)(chunk.high.z,p.z+h.z+1)};
        XMFLOAT3 collisionCenter=p,collisionHalf=h;
        if(item.kind==CityKind::Tree) {
            const float base=p.y-h.y,height=h.y*2;
            collisionCenter={p.x,base+height*.28f,p.z};collisionHalf={.65f,height*.28f,.65f};
            Box(chunk.main,collisionCenter,collisionHalf,{.32f,.23f,.15f,1});
            Box(chunk.main,{p.x,base+height*.72f,p.z},{h.x,height*.28f,h.z},item.color);
            Box(chunk.detail,{p.x,base+height*.92f,p.z},{h.x*.65f,height*.12f,h.z*.65f},{.30f,.49f,.26f,1});
        } else {
            const bool hasRoof=item.kind==CityKind::House || item.kind==CityKind::Tower;
            // The roof owns the top surface; a coplanar body face causes z-fighting.
            Box(chunk.main,p,h,item.color,!hasRoof);
            if(hasRoof) {
                Box(chunk.main,{p.x,p.y+h.y-.4f,p.z},{h.x+.3f,.4f,h.z+.3f},
                    item.kind==CityKind::House?XMFLOAT4{.40f,.24f,.19f,1}:XMFLOAT4{.27f,.32f,.35f,1});
                // Thin window bands are visual-only and appear near the camera.
                for(float y=p.y-h.y+3;y<p.y+h.y-1;y+=4) {
                    const XMFLOAT4 glass{.22f,.31f,.35f,1};
                    for(float side:{-1.f,1.f}) {
                        Box(chunk.detail,{p.x,y,p.z+side*(h.z+.025f)},{h.x*.8f,.55f,.025f},glass);
                        Box(chunk.detail,{p.x+side*(h.x+.025f),y,p.z},{.025f,.55f,h.z*.8f},glass);
                    }
                }
            }
        }
        AxisAlignedBoundingBox box{};
        if(TrainingCity::CollisionProxy(item,box)) {
            const auto id=m_world.AddStaticBox(box,ToCollisionMask(CollisionLayer::World)|ToCollisionMask(CollisionLayer::WireAnchor));
            if(id==InvalidColliderId){Shutdown();return false;}m_colliders.push_back(id);
        }
    }
    auto initialize=[](Mesh& mesh,const Geometry& g){
        return mesh.Initialize(g.vertices.data(),static_cast<UINT>(g.vertices.size()),
                               sizeof(VertexPositionColor),g.indices.data(),static_cast<UINT>(g.indices.size()));
    };
    if(!ocean.vertices.empty()&&!initialize(m_ocean,ocean)){Shutdown();return false;}
    for(auto& [key,b]:builders) {
        auto chunk=std::make_unique<Chunk>();chunk->minimum=b.low;chunk->maximum=b.high;
        if(!b.main.vertices.empty()&&!initialize(chunk->main,b.main)){Shutdown();return false;}
        if(!b.detail.vertices.empty()) {
            if(!initialize(chunk->detail,b.detail)){Shutdown();return false;}chunk->hasDetail=true;
        }
        m_chunks.push_back(std::move(chunk));
    }
    return true;
}
void TrainingCityObject::Draw(const Camera& camera) {
    const auto start=std::chrono::steady_clock::now();visibleChunks=drawCalls=0;
    BoundingFrustum viewFrustum,frustum;
    BoundingFrustum::CreateFromMatrix(viewFrustum,camera.GetProjectionMatrix());
    viewFrustum.Transform(frustum,XMMatrixInverse(nullptr,camera.GetViewMatrix()));
    const auto eye=camera.GetPosition();
    BasicShader::Bind();
    BasicShader::SetWorldViewProjection(camera.GetViewMatrix()*camera.GetProjectionMatrix(),
        XMMatrixIdentity(), camera.GetDistanceFog());
    if(m_harborShader)Renderer::GetDeviceContext()->PSSetShader(m_harborShader.Get(),nullptr,0);
    if(m_port) m_port->SetCityLighting(true);
    const float range=m_harborShader?drawDistance+900.f:drawDistance;
    for(const auto& chunk:m_chunks) {
        const auto a=chunk->minimum,b=chunk->maximum;
        const BoundingBox bounds{{(a.x+b.x)*.5f,(a.y+b.y)*.5f,(a.z+b.z)*.5f},{(b.x-a.x)*.5f,(b.y-a.y)*.5f,(b.z-a.z)*.5f}};
        const float dx=eye.x-std::clamp(eye.x,a.x,b.x),dy=eye.y-std::clamp(eye.y,a.y,b.y),dz=eye.z-std::clamp(eye.z,a.z,b.z);
        const float squared=dx*dx+dy*dy+dz*dz;
        if(squared>range*range || !frustum.Intersects(bounds))continue;
        ++visibleChunks;if(chunk->main.GetIndexCount()){chunk->main.Draw();++drawCalls;}
        if(chunk->hasDetail && squared<detailDistance*detailDistance){chunk->detail.Draw();++drawCalls;}
    }
    if(m_port) {
        const auto ships = m_traffic ? m_traffic->MovingShips() : std::span<const PortPlacement>{};
        drawCalls+=m_port->Draw(camera,frustum,range,ships,m_traffic ? m_traffic->ElapsedSeconds() : 0.f);
        // Reject ocean pixels hidden by terrain and buildings before shading
        // reflections. The model pass restores the ground shader.
        if(m_ocean.GetIndexCount()){
            m_ocean.Draw();
            ++drawCalls;
        }
        m_port->SetCityLighting(false);
    }
    drawCpuMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    if(m_harborShader)BasicShader::Bind();
}
void TrainingCityObject::DrawEffects(const Camera& camera, bool lampsOn) {
    if (m_port) drawCalls+=m_port->DrawEffects(camera,lampsOn);
}
void TrainingCityObject::Shutdown() {
    m_traffic.reset();
    m_ocean.Shutdown();
    m_port.reset();
    m_bridgeDecks.clear();
    m_chunks.clear();m_world.RemoveColliders(m_colliders);m_colliders.clear();m_harborShader.Reset();
}
