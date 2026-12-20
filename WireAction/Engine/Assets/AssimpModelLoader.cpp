#include "AssimpModelLoader.h"
#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include <assimp/material.h>
#include <algorithm>
#include <cmath>
#include <fstream>

bool AssimpModelLoader::Load(const std::filesystem::path& path,
    std::vector<ImportedModelPart>& parts, std::string& error, bool pretransform,
    DirectX::XMFLOAT3 sourceOrigin)
{
    parts.clear(); error.clear();
    // Windows Unicode paths are read through filesystem, not Assimp's narrow fopen.
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    if(!file) { error="Model file could not be opened"; return false; }
    const auto length=file.tellg();
    if(length<=0 || length>512ll*1024*1024) { error="Invalid model file size"; return false; }
    std::vector<char> bytes(static_cast<size_t>(length));
    file.seekg(0);
    if(!file.read(bytes.data(),bytes.size())) { error="Model read failed"; return false; }
    Assimp::Importer importer;
    const std::string extension=path.extension().string();
    const aiScene* scene=importer.ReadFileFromMemory(bytes.data(),bytes.size(),
        aiProcess_Triangulate|aiProcess_JoinIdenticalVertices|aiProcess_GenSmoothNormals|
        aiProcess_ConvertToLeftHanded|(pretransform ? aiProcess_PreTransformVertices : 0)|aiProcess_ValidateDataStructure,
        extension.empty() ? "" : extension.c_str()+1);
    if(!scene || !scene->HasMeshes()) { error=importer.GetErrorString();return false; }
    std::vector<ImportedModelPart> loaded;
    for(unsigned m=0;m<scene->mNumMeshes;++m)
    {
        const auto& mesh=*scene->mMeshes[m];
        if(!mesh.HasPositions() || !mesh.HasNormals()) continue;
        ImportedModelPart part;
        part.mesh.vertices.reserve(mesh.mNumVertices);
        for(unsigned i=0;i<mesh.mNumVertices;++i)
        {
            const auto& p=mesh.mVertices[i]; const auto& n=mesh.mNormals[i];
            const aiVector3D uv=mesh.HasTextureCoords(0) ? mesh.mTextureCoords[0][i] : aiVector3D{};
            if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z)||
               !std::isfinite(n.x)||!std::isfinite(n.y)||!std::isfinite(n.z))
            { error="Non-finite model vertex";return false; }
            part.mesh.vertices.push_back({p.x-sourceOrigin.x,p.y-sourceOrigin.y,p.z-sourceOrigin.z,
                n.x,n.y,n.z,uv.x,uv.y});
        }
        for(unsigned i=0;i<mesh.mNumFaces;++i)
        {
            const auto& f=mesh.mFaces[i];if(f.mNumIndices!=3)continue;
            for(unsigned j=0;j<3;++j)
            {
                if(f.mIndices[j]>=mesh.mNumVertices) {error="Invalid model index";return false;}
                part.mesh.indices.push_back(f.mIndices[j]);
            }
        }
        if(part.mesh.IsEmpty())continue;
        if(mesh.mMaterialIndex<scene->mNumMaterials)
        {
            const auto* material=scene->mMaterials[mesh.mMaterialIndex];
            aiColor4D color(1,1,1,1);
            aiGetMaterialColor(material,AI_MATKEY_COLOR_DIFFUSE,&color);
            for(int i=0;i<4;++i)part.diffuse[i]=static_cast<std::uint8_t>(std::clamp(color[i],0.f,1.f)*255.f);
            aiString texture;
            if(material->GetTexture(aiTextureType_DIFFUSE,0,&texture)==AI_SUCCESS)
            {
                if(const auto* embedded=scene->GetEmbeddedTexture(texture.C_Str()))
                {
                    if(embedded->mHeight==0)
                    {
                        const auto* data=reinterpret_cast<const std::uint8_t*>(embedded->pcData);
                        part.embeddedTexture.assign(data,data+embedded->mWidth);
                    }
                    else { error="Uncompressed embedded texture is not supported yet";return false; }
                }
                else
                {
                    // Do not use absolute paths saved on the artist's machine.
                    auto relative=std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(texture.C_Str())));
                    auto candidate=path.parent_path()/relative.filename();
                    if(std::filesystem::exists(candidate))part.texturePath=candidate;
                    else
                    {
                        candidate=(path.parent_path()/relative).lexically_normal();
                        const auto local=candidate.lexically_relative(path.parent_path());
                        if(!local.empty() && *local.begin()!=L".." && std::filesystem::exists(candidate))part.texturePath=candidate;
                    }
                }
            }
        }
        loaded.push_back(std::move(part));
    }
    if(loaded.empty()) {error="Model has no triangles";return false;}
    parts=std::move(loaded);return true;
}
