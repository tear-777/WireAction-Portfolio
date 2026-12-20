#pragma once
#include "AssimpModelLoader.h"
#include <memory>
#include <span>
#include <string>
#include <DirectXMath.h>

// Rotation is relative to the bind pose, expressed in the imported model's axes.
struct BonePoseOffset
{
    const char* name;
    DirectX::XMFLOAT3 degrees;
    float heightOffset=0.f;
    float depthOffset=0.f; // Translation along the imported model's bind Z axis.
    float sideOffset=0.f;  // Local weight shift along bind X, independent of the physics root.
};

struct TwoBoneContact
{
    std::string upper, lower, end;
    DirectX::XMFLOAT3 bindPoint; // Contact on the end effector, in bind coordinates.
    DirectX::XMFLOAT3 bendDirection; // Model-space pole for a nearly straight limb.
};

// CPU skinning foundation for a small number of actors. Owns the imported scene.
// FBX pivot nodes are preserved and evaluated as part of the complete hierarchy.
class SkeletalAnimation
{
public:
    SkeletalAnimation();
    ~SkeletalAnimation();
    bool Load(const std::filesystem::path& path, std::vector<ImportedModelPart>& parts, std::string& error);
    void Evaluate(double seconds, unsigned clip, bool loop, bool bindPose);
    void EvaluatePose(std::span<const BonePoseOffset> offsets);
    enum class ContactLimit { ClosestPoint, PreserveXZ };
    void OffsetContact(const TwoBoneContact& chain, DirectX::XMFLOAT3 displacement,
        ContactLimit limit = ContactLimit::ClosestPoint);
    void Skin(unsigned mesh, std::vector<VertexPositionNormalTexture>& vertices) const;
    bool GetSocket(const char* bone, const DirectX::XMFLOAT3& bindPoint,
        const DirectX::XMFLOAT3& bindNormal, DirectX::XMFLOAT3& point, DirectX::XMFLOAT3& normal) const;
    unsigned GetClipCount() const;
    double GetDuration(unsigned clip) const;
    const char* GetClipName(unsigned clip) const;
private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};
