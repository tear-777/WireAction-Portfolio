#include "SkeletalAnimation.h"
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <unordered_map>

namespace
{
    aiVector3D Sample(const aiVectorKey* keys, unsigned count, double t, aiVector3D fallback)
    {
        if(!count) return fallback;
        if(t<=keys[0].mTime) return keys[0].mValue;
        const auto* next=std::upper_bound(keys,keys+count,t,[](double v,const aiVectorKey& k){return v<k.mTime;});
        if(next==keys+count) return keys[count-1].mValue;
        const auto& prev=*(next-1);
        const double span=next->mTime-prev.mTime;
        const float f=span>0 ? static_cast<float>((t-prev.mTime)/span) : 0.f;
        return prev.mValue*(1-f)+next->mValue*f;
    }
    aiQuaternion Sample(const aiQuatKey* keys,unsigned count,double t,aiQuaternion fallback)
    {
        if(!count) return fallback;
        if(t<=keys[0].mTime) return keys[0].mValue;
        const auto* next=std::upper_bound(keys,keys+count,t,[](double v,const aiQuatKey& k){return v<k.mTime;});
        if(next==keys+count) return keys[count-1].mValue;
        const auto& prev=*(next-1);
        const double span=next->mTime-prev.mTime;
        aiQuaternion result;
        aiQuaternion::Interpolate(result,prev.mValue,next->mValue,
            span>0 ? static_cast<float>((t-prev.mTime)/span) : 0.f);
        return result.Normalize();
    }
}
struct SkeletalAnimation::Impl
{
    Assimp::Importer importer;
    const aiScene* scene=nullptr;
    struct Node { const aiNode* source; int parent; aiMatrix4x4 bind, world; unsigned subtreeEnd; };
    std::vector<Node> nodes;
    std::unordered_map<std::string,unsigned> names;
    std::vector<int> meshNodes;
    std::vector<std::vector<const aiNodeAnim*>> channels;
    std::vector<aiVector3D> rootStarts;
    std::vector<std::vector<unsigned>> boneNodes;
    int rootMotion=-1;

    void AddNode(const aiNode* n,int parent)
    {
        const unsigned id=static_cast<unsigned>(nodes.size());
        auto world=parent<0 ? n->mTransformation : nodes[parent].bind*n->mTransformation;
        nodes.push_back({n,parent,world,world,0}); names.emplace(n->mName.C_Str(),id);
        for(unsigned i=0;i<n->mNumMeshes;++i) meshNodes[n->mMeshes[i]]=static_cast<int>(id);
        for(unsigned i=0;i<n->mNumChildren;++i) AddNode(n->mChildren[i],static_cast<int>(id));
        nodes[id].subtreeEnd = static_cast<unsigned>(nodes.size());
    }
    void Pose(double ticks,unsigned clip,bool bindPose)
    {
        for(unsigned i=0;i<nodes.size();++i)
        {
            auto& n=nodes[i]; auto local=n.source->mTransformation;
            const auto* ch=clip<channels.size() ? channels[clip][i] : nullptr;
            if(!bindPose && ch)
            {
                aiVector3D scale,position; aiQuaternion rotation;
                local.Decompose(scale,rotation,position);
                local=aiMatrix4x4(Sample(ch->mScalingKeys,ch->mNumScalingKeys,ticks,scale),
                    Sample(ch->mRotationKeys,ch->mNumRotationKeys,ticks,rotation),
                    Sample(ch->mPositionKeys,ch->mNumPositionKeys,ticks,position));
            }
            n.world=n.parent<0 ? local : nodes[n.parent].world*local;
        }
    }
};
SkeletalAnimation::SkeletalAnimation()=default;
SkeletalAnimation::~SkeletalAnimation()=default;
bool SkeletalAnimation::Load(const std::filesystem::path& path,std::vector<ImportedModelPart>& parts,std::string& error)
{
    m_impl.reset();
    if(!AssimpModelLoader::Load(path,parts,error,false)) return false;
    auto data=std::make_unique<Impl>();
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    if(!file){error="Animation file unavailable";return false;}
    const auto size=file.tellg();
    if(size<=0 || size>512ll*1024*1024){error="Invalid animation file size";return false;}
    std::vector<char> bytes(static_cast<size_t>(size));file.seekg(0);
    if(!file.read(bytes.data(),bytes.size())){error="Animation read failed";return false;}
    const auto extension=path.extension().string();
    data->scene=data->importer.ReadFileFromMemory(bytes.data(),bytes.size(),aiProcess_Triangulate|
        aiProcess_JoinIdenticalVertices|aiProcess_GenSmoothNormals|aiProcess_ConvertToLeftHanded|
        aiProcess_ValidateDataStructure,extension.empty()?"":extension.c_str()+1);
    if(!data->scene || !data->scene->mRootNode){error=data->importer.GetErrorString();return false;}
    const auto* scene=data->scene;
    if(parts.size()!=scene->mNumMeshes){error="Animated mesh mapping mismatch";return false;}
    data->meshNodes.resize(scene->mNumMeshes,-1);
    data->AddNode(scene->mRootNode,-1);
    auto hips=data->names.find("mixamorig:Hips");
    if(hips!=data->names.end()) data->rootMotion=static_cast<int>(hips->second);
    data->boneNodes.resize(scene->mNumMeshes);
    for(unsigned m=0;m<scene->mNumMeshes;++m)
    {
        if(data->meshNodes[m]<0 || parts[m].mesh.vertices.size()!=scene->mMeshes[m]->mNumVertices)
        {error="Animated mesh instance unsupported";return false;}
        for(unsigned b=0;b<scene->mMeshes[m]->mNumBones;++b)
        {
            auto it=data->names.find(scene->mMeshes[m]->mBones[b]->mName.C_Str());
            if(it==data->names.end()){error="Missing skeleton bone";return false;}
            data->boneNodes[m].push_back(it->second);
        }
    }
    for(unsigned a=0;a<scene->mNumAnimations;++a)
    {
        const auto* anim=scene->mAnimations[a];
        data->channels.emplace_back(data->nodes.size(),nullptr);
        for(unsigned c=0;c<anim->mNumChannels;++c)
        {
            auto it=data->names.find(anim->mChannels[c]->mNodeName.C_Str());
            if(it!=data->names.end())data->channels[a][it->second]=anim->mChannels[c];
        }
        data->Pose(0,a,false);
        const auto root=data->rootMotion>=0 ? data->nodes[data->rootMotion].world : aiMatrix4x4();
        data->rootStarts.push_back({root.a4,root.b4,root.c4});
    }
    m_impl=std::move(data);
    Evaluate(0,0,true,true);
    for(unsigned m=0;m<parts.size();++m)Skin(m,parts[m].mesh.vertices);
    return true;
}
void SkeletalAnimation::Evaluate(double seconds,unsigned clip,bool loop,bool bindPose)
{
    if(!m_impl)return;
    auto& d=*m_impl;
    if(!std::isfinite(seconds))seconds=0;
    const bool animated=!bindPose && clip<GetClipCount();
    double ticks=0;
    if(animated)
    {
        const auto* anim=d.scene->mAnimations[clip];
        const double rate=anim->mTicksPerSecond>0 ? anim->mTicksPerSecond : 25;
        const double duration=GetDuration(clip);
        const double time=duration>0 ? (loop ? std::fmod((std::max)(0.,seconds),duration) : std::clamp(seconds,0.,duration)) : 0;
        ticks=time*rate;
    }
    d.Pose(ticks,clip,!animated);
    if(animated && d.rootMotion>=0)
    {
        const auto& root=d.nodes[d.rootMotion];
        // Horizontal root motion never drives gameplay. Retain only vertical bobbing.
        const aiVector3D shift(root.bind.a4-root.world.a4,
            root.bind.b4-d.rootStarts[clip].y,root.bind.c4-root.world.c4);
        for(auto& n:d.nodes){n.world.a4+=shift.x;n.world.b4+=shift.y;n.world.c4+=shift.z;}
    }
}
void SkeletalAnimation::EvaluatePose(std::span<const BonePoseOffset> offsets)
{
    if (!m_impl) return;
    auto& data = *m_impl;
    for (auto& node : data.nodes) node.world = node.source->mTransformation;
    for (const auto& offset : offsets)
    {
        if (!offset.name) continue;
        const auto it = data.names.find(offset.name);
        if (it == data.names.end()) continue;
        auto& node = data.nodes[it->second];
        aiMatrix4x4 pitch, yaw, roll;
        aiMatrix4x4::RotationX(DirectX::XMConvertToRadians(offset.degrees.x), pitch);
        aiMatrix4x4::RotationY(DirectX::XMConvertToRadians(offset.degrees.y), yaw);
        aiMatrix4x4::RotationZ(DirectX::XMConvertToRadians(offset.degrees.z), roll);
        auto target = yaw * pitch * roll * node.bind;
        target.a4 = node.bind.a4 + offset.sideOffset;
        target.b4 = node.bind.b4 + offset.heightOffset;
        target.c4 = node.bind.c4 + offset.depthOffset;
        if (node.parent >= 0)
        {
            auto parentBind = data.nodes[node.parent].bind;
            target = parentBind.Inverse() * target;
        }
        node.world = target;
    }
    // Parents precede their descendants, including FBX pivot helper nodes.
    for (auto& node : data.nodes)
        if (node.parent >= 0) node.world = data.nodes[node.parent].world * node.world;
}

// Solve against the freshly evaluated pose. Keep its bend plane and both link
// lengths, including any intervening FBX pivot nodes.
void SkeletalAnimation::OffsetContact(const TwoBoneContact& chain, DirectX::XMFLOAT3 displacement, ContactLimit limit)
{
    const aiVector3D delta(displacement.x, displacement.y, displacement.z);
    if (!m_impl || delta.SquareLength() < 1e-10f) return;
    auto& data = *m_impl;
    const auto upper = data.names.find(chain.upper), lower = data.names.find(chain.lower), tip = data.names.find(chain.end);
    if (upper == data.names.end() || lower == data.names.end() || tip == data.names.end()) return;
    const auto u = upper->second, k = lower->second, e = tip->second;
    const auto& root = data.nodes[u];
    const auto& hinge = data.nodes[k];
    const auto& end = data.nodes[e];
    if (k <= u || k >= root.subtreeEnd || e <= k || e >= hinge.subtreeEnd) return;

    const aiVector3D hip(root.world.a4, root.world.b4, root.world.c4);
    const aiVector3D knee(hinge.world.a4, hinge.world.b4, hinge.world.c4);
    const aiVector3D ankle(end.world.a4, end.world.b4, end.world.c4);
    const aiVector3D thigh = knee - hip, shin = ankle - knee;
    const float a = thigh.Length(), b = shin.Length();
    auto target = ankle + delta - hip;
    constexpr float epsilon = 1e-5f;
    if (a <= epsilon || b <= epsilon || target.Length() <= epsilon || (ankle-hip).Length() <= epsilon) return;
    // When settling a planted foot, lower it as far as the two segments
    // can reach at its current XZ. A radial clamp would drag it sideways.
    if (limit == ContactLimit::PreserveXZ) {
        const float radius = a + b - epsilon;
        const float verticalSq = radius*radius - target.x*target.x - target.z*target.z;
        if (verticalSq > 0.f && target.y*target.y > verticalSq)
            target.y = std::copysign(std::sqrt(verticalSq), target.y);
    }
    const auto axis = target / target.Length();
    const float reach = std::clamp(target.Length(), std::abs(a-b) + epsilon, a+b-epsilon);
    const float along = (a*a - b*b + reach*reach) / (2.f*reach);
    const auto previousAxis = (ankle-hip) / (ankle-hip).Length();
    aiMatrix4x4 transport;
    aiMatrix4x4::FromToMatrix(previousAxis, axis, transport);
    const aiVector3D pole(chain.bendDirection.x, chain.bendDirection.y, chain.bendDirection.z);
    const auto fallback = pole - axis * (pole * axis);
    auto bend = transport * (thigh - previousAxis * (thigh * previousAxis));
    if (bend.Length() < .02f*a) bend = fallback;
    if (bend.Length() <= epsilon) return;
    const auto newKnee = hip + axis * along + bend / bend.Length() * std::sqrt((std::max)(0.f, a*a-along*along));
    const auto newAnkle = hip + axis * reach;
    const auto align = [](const aiVector3D& from, const aiVector3D& to, const aiVector3D& pivot, const aiVector3D& newPivot) {
        aiMatrix4x4 transform;
        aiMatrix4x4::FromToMatrix(from / from.Length(), to / to.Length(), transform);
        const auto translation = newPivot - transform * pivot;
        transform.a4 = translation.x; transform.b4 = translation.y; transform.c4 = translation.z;
        return transform;
    };
    const auto thighTransform = align(thigh, newKnee-hip, hip, hip);
    const auto shinTransform = align(shin, newAnkle-newKnee, knee, newKnee);
    // Keep the authored foot orientation so the ankle-to-toe offset stays intact.
    aiMatrix4x4 footTransform;
    aiMatrix4x4::Translation(newAnkle - ankle, footTransform);
    for (unsigned i = u; i < root.subtreeEnd; ++i) {
        const auto& transform = i >= e && i < end.subtreeEnd ? footTransform
            : i >= k && i < hinge.subtreeEnd ? shinTransform : thighTransform;
        data.nodes[i].world = transform * data.nodes[i].world;
    }
}

void SkeletalAnimation::Skin(unsigned mesh,std::vector<VertexPositionNormalTexture>& output) const
{
    if(!m_impl || mesh>=m_impl->scene->mNumMeshes)return;
    const auto& d=*m_impl; const auto* source=d.scene->mMeshes[mesh];
    output.resize(source->mNumVertices);
    std::vector<aiVector3D> positions(source->mNumVertices),normals(source->mNumVertices);
    std::vector<float> weights(source->mNumVertices,0);
    for(unsigned b=0;b<source->mNumBones;++b)
    {
        const auto* bone=source->mBones[b];
        const auto matrix=d.nodes[d.boneNodes[mesh][b]].world*bone->mOffsetMatrix;
        auto normalMatrix=aiMatrix3x3(matrix);normalMatrix.Inverse().Transpose();
        for(unsigned w=0;w<bone->mNumWeights;++w)
        {
            const auto influence=bone->mWeights[w]; const unsigned v=influence.mVertexId;
            if(v>=source->mNumVertices || influence.mWeight<=0)continue;
            positions[v]+=(matrix*source->mVertices[v])*influence.mWeight;
            normals[v]+=(normalMatrix*source->mNormals[v])*influence.mWeight;
            weights[v]+=influence.mWeight;
        }
    }
    const auto fallback=d.nodes[d.meshNodes[mesh]].world;
    auto fallbackNormal=aiMatrix3x3(fallback);fallbackNormal.Inverse().Transpose();
    for(unsigned v=0;v<source->mNumVertices;++v)
    {
        auto p=weights[v]>0 ? positions[v]/weights[v] : fallback*source->mVertices[v];
        auto n=weights[v]>0 ? normals[v]/weights[v] : fallbackNormal*source->mNormals[v];
        n.NormalizeSafe();
        const auto uv=source->HasTextureCoords(0)?source->mTextureCoords[0][v]:aiVector3D();
        output[v]={p.x,p.y,p.z,n.x,n.y,n.z,uv.x,uv.y};
    }
}
bool SkeletalAnimation::GetSocket(const char* bone,const DirectX::XMFLOAT3& bindPoint,
    const DirectX::XMFLOAT3& bindNormal,DirectX::XMFLOAT3& point,DirectX::XMFLOAT3& normal) const
{
    if(!m_impl || !bone)return false;
    const auto it=m_impl->names.find(bone);if(it==m_impl->names.end())return false;
    const auto& n=m_impl->nodes[it->second];auto inverse=n.bind;inverse.Inverse();
    const auto delta=n.world*inverse;
    const auto p=delta*aiVector3D(bindPoint.x,bindPoint.y,bindPoint.z);
    auto matrix=aiMatrix3x3(delta);matrix.Inverse().Transpose();
    auto dir=matrix*aiVector3D(bindNormal.x,bindNormal.y,bindNormal.z);dir.NormalizeSafe();
    point={p.x,p.y,p.z};normal={dir.x,dir.y,dir.z};return true;
}
unsigned SkeletalAnimation::GetClipCount() const {return m_impl ? m_impl->scene->mNumAnimations : 0;}
double SkeletalAnimation::GetDuration(unsigned clip) const
{
    if(clip>=GetClipCount())return 0;
    const auto* a=m_impl->scene->mAnimations[clip];
    return a->mDuration/(a->mTicksPerSecond>0 ? a->mTicksPerSecond : 25);
}
const char* SkeletalAnimation::GetClipName(unsigned clip) const
{ return clip<GetClipCount() ? m_impl->scene->mAnimations[clip]->mName.C_Str() : ""; }
