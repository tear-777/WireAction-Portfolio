#pragma once

#include <DirectXMath.h>
#include <memory>
#include <vector>

#include "../Physics/CollisionTypes.h"
#include "Mesh.h"
#include "DistanceFog.h"
#include "../Assets/SkeletalAnimation.h"
#include "Sampler.h"
#include "Texture.h"

class Camera;

/**
 * @brief 3Dモデルの描画リソースと境界を管理します。
 */
class Model
{
public:
    Model() = default;
    ~Model();

    Model(const Model&) = delete;
    Model& operator=(const Model&) = delete;

    /**
     * @brief OBJとテクスチャを読み込みます。
     */
    bool Initialize(
        const wchar_t* modelPath,
        const wchar_t* texturePath);

    /**
     * @brief モデルを描画します。
     */
    bool InitializeImported(const wchar_t* modelPath, bool animated = false, unsigned textureLimit = 0);
    bool InitializeStaticParts(const std::vector<ImportedModelPart>& parts, unsigned textureLimit, bool mipmaps, unsigned maxAnisotropy = 1);
    bool SetAnimationPose(double seconds, unsigned clip=0, bool loop=true, bool bindPose=false);
    bool SetBonePose(std::span<const BonePoseOffset> offsets);
    template<class AdjustPose>
    bool SetBonePose(std::span<const BonePoseOffset> offsets, AdjustPose adjust)
    {
        if (!m_animation) return false;
        m_animation->EvaluatePose(offsets);
        adjust(*m_animation);
        return UploadAnimatedPose();
    }
    unsigned GetAnimationCount() const { return m_animation ? m_animation->GetClipCount() : 0; }
    double GetAnimationDuration(unsigned clip) const { return m_animation ? m_animation->GetDuration(clip) : 0; }
    bool GetAnimatedSocket(const char* bone, const DirectX::XMFLOAT3& bindPoint,
        const DirectX::XMFLOAT3& bindNormal, DirectX::XMFLOAT3& point, DirectX::XMFLOAT3& normal) const;


    void Draw(
        const DirectX::XMMATRIX& world,
        const Camera& camera, const DistanceFog& fog = {}) const;

    void DrawTexturedGeometry() const; // Caller binds shaders. Material uses t0 and s0.
    void DrawGeometry() const; // Reuse animated geometry with a caller-owned shader.
    bool IsInitialized() const;

    /**
     * @brief モデルのローカルAABBを取得します。
     */
    const AxisAlignedBoundingBox&
        GetLocalBounds() const;

    void Shutdown();

private:
    bool UploadAnimatedPose();
    bool UploadParts(const std::vector<ImportedModelPart>& parts, unsigned textureLimit, bool mipmaps, unsigned maxAnisotropy = 1);
    struct Part { Mesh mesh; Texture texture; std::vector<VertexPositionNormalTexture> vertices; };
    std::unique_ptr<SkeletalAnimation> m_animation;
    std::vector<std::unique_ptr<Part>> m_parts;
    Mesh m_mesh;
    Texture m_texture;
    Sampler m_sampler;

    AxisAlignedBoundingBox m_localBounds;

    bool m_initialized = false;
};
