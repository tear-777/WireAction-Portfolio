#include "Model.h"
#include "../Assets/AssimpModelLoader.h"
#include "../Core/Logger.h"
#include <limits>
#include <algorithm>

#include "../Assets/ObjLoader.h"
#include "../Physics/Collision.h"
#include "Camera.h"
#include "LightingShader.h"
#include "MeshData.h"

Model::~Model()
{
    Shutdown();
}

bool Model::Initialize(
    const wchar_t* modelPath,
    const wchar_t* texturePath)
{
    Shutdown();

    if (modelPath == nullptr ||
        modelPath[0] == L'\0')
    {
        return false;
    }

    MeshData meshData;

    // OBJをCPU側のMeshDataへ読み込む
    if (!ObjLoader::Load(
        modelPath,
        meshData))
    {
        Shutdown();
        return false;
    }

    // 全頂点からローカルAABBを計算
    if (!Collision::CalculateBounds(
        meshData,
        m_localBounds))
    {
        Shutdown();
        return false;
    }

    // GPU側のMeshを作成
    if (!m_mesh.Initialize(
        meshData))
    {
        Shutdown();
        return false;
    }

    bool textureLoaded = false;

    if (texturePath != nullptr &&
        texturePath[0] != L'\0')
    {
        textureLoaded =
            m_texture.LoadFromFile(
                texturePath);
    }

    // 画像がなければ市松模様を使用
    if (!textureLoaded)
    {
        if (!m_texture.InitializeCheckerboard())
        {
            Shutdown();
            return false;
        }
    }

    if (!m_sampler.Initialize())
    {
        Shutdown();
        return false;
    }

    m_initialized = true;

    return true;
}

bool Model::InitializeImported(const wchar_t* modelPath, bool animated, unsigned textureLimit)
{
    Shutdown();
    if(!modelPath || !*modelPath)return false;
    std::vector<ImportedModelPart> imported;
    std::string error;
    if(animated)
    {
        m_animation=std::make_unique<SkeletalAnimation>();
        if(!m_animation->Load(modelPath,imported,error)){LOG_ERROR(error);Shutdown();return false;}
    }
    else if(!AssimpModelLoader::Load(modelPath,imported,error)) {LOG_ERROR(error);return false;}
    return UploadParts(imported,textureLimit,false);
}

bool Model::InitializeStaticParts(const std::vector<ImportedModelPart>& parts,unsigned textureLimit,bool mipmaps,unsigned maxAnisotropy)
{
    Shutdown();
    return !parts.empty() && UploadParts(parts,textureLimit,mipmaps,maxAnisotropy);
}

bool Model::UploadParts(const std::vector<ImportedModelPart>& imported,unsigned textureLimit,bool mipmaps,unsigned maxAnisotropy)
{
    const float extreme=(std::numeric_limits<float>::max)();
    m_localBounds={{extreme,extreme,extreme},{-extreme,-extreme,-extreme}};
    for(const auto& source:imported)
    {
        auto part=std::make_unique<Part>();
        if(m_animation) part->vertices=source.mesh.vertices;
        if(!part->mesh.Initialize(source.mesh)) {Shutdown();return false;}
        bool textured=false;
        if(!source.embeddedTexture.empty())
            textured=part->texture.LoadFromMemory(source.embeddedTexture.data(),source.embeddedTexture.size(),mipmaps);
        else if(!source.texturePath.empty())textured=part->texture.LoadFromFile(source.texturePath.c_str(),textureLimit,mipmaps);
        if(!textured)
        {
            if(!source.embeddedTexture.empty() || !source.texturePath.empty())LOG_WARNING("Model texture unavailable; using diffuse color");
            if(!part->texture.Initialize(1,1,source.diffuse)) {Shutdown();return false;}
        }
        for(const auto& v:source.mesh.vertices)
        {
            m_localBounds.minimum.x=(std::min)(m_localBounds.minimum.x,v.x);
            m_localBounds.minimum.y=(std::min)(m_localBounds.minimum.y,v.y);
            m_localBounds.minimum.z=(std::min)(m_localBounds.minimum.z,v.z);
            m_localBounds.maximum.x=(std::max)(m_localBounds.maximum.x,v.x);
            m_localBounds.maximum.y=(std::max)(m_localBounds.maximum.y,v.y);
            m_localBounds.maximum.z=(std::max)(m_localBounds.maximum.z,v.z);
        }
        m_parts.push_back(std::move(part));
    }
    if(!m_sampler.Initialize(maxAnisotropy)) {Shutdown();return false;}
    m_initialized=true;return true;
}

void Model::Draw(
    const DirectX::XMMATRIX& world,
    const Camera& camera, const DistanceFog& fog) const
{
    if (!m_initialized)
    {
        return;
    }

    const DirectX::XMMATRIX view =
        camera.GetViewMatrix();

    const DirectX::XMMATRIX projection =
        camera.GetProjectionMatrix();

    const DirectX::XMMATRIX
        worldViewProjection =
        world *
        view *
        projection;

    LightingShader::SetMatrices(
        world,
        worldViewProjection, fog);

    LightingShader::Bind();
    DrawTexturedGeometry();
}

void Model::DrawTexturedGeometry() const
{
    if (!m_initialized) return;
    if(!m_parts.empty())
    {
        m_sampler.Bind(0);
        for(const auto& part:m_parts) {part->texture.Bind(0);part->mesh.Draw();}
        return;
    }
    m_texture.Bind(0);
    m_sampler.Bind(0);

    m_mesh.Draw();
}

bool Model::IsInitialized() const
{
    return m_initialized;
}

const AxisAlignedBoundingBox&
Model::GetLocalBounds() const
{
    return m_localBounds;
}

void Model::Shutdown()
{
    m_parts.clear();
    m_animation.reset();
    m_sampler.Shutdown();
    m_texture.Shutdown();
    m_mesh.Shutdown();

    m_localBounds =
        AxisAlignedBoundingBox{};

    m_initialized = false;
}
bool Model::SetAnimationPose(double seconds,unsigned clip,bool loop,bool bindPose)
{
    if(!m_animation || (!bindPose && clip>=GetAnimationCount()))return false;
    m_animation->Evaluate(seconds,clip,loop,bindPose);
    return UploadAnimatedPose();
}
bool Model::SetBonePose(std::span<const BonePoseOffset> offsets)
{
    return SetBonePose(offsets, [](SkeletalAnimation&) {});
}
bool Model::UploadAnimatedPose()
{
    for(unsigned i=0;i<m_parts.size();++i)
    {
        auto& part=*m_parts[i];
        m_animation->Skin(i,part.vertices);
        if(!part.mesh.UpdateVertices(part.vertices.data(),static_cast<UINT>(part.vertices.size()),sizeof(VertexPositionNormalTexture)))return false;
    }
    return true;
}
bool Model::GetAnimatedSocket(const char* bone,const DirectX::XMFLOAT3& bindPoint,
    const DirectX::XMFLOAT3& bindNormal,DirectX::XMFLOAT3& point,DirectX::XMFLOAT3& normal) const
{
    return m_animation && m_animation->GetSocket(bone,bindPoint,bindNormal,point,normal);
}

void Model::DrawGeometry() const
{
    if(!m_initialized)return;
    if(m_parts.empty())m_mesh.Draw();
    else for(const auto& part:m_parts)part->mesh.Draw();
}
