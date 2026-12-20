#pragma once

#include <string>

#include "../../Engine/Graphics/Model.h"
#include "../../Engine/Scene/GameObject.h"

/**
 * @brief OBJモデルをシーンへ配置するGameObjectです。
 */
class ModelObject final : public GameObject
{
public:
    ModelObject(
        std::wstring modelPath,
        std::wstring texturePath);

    bool Initialize() override;

    void Update(
        float deltaSeconds) override;

    void Draw(
        const Camera& camera) override;

    void Shutdown() override;

    /**
     * @brief 位置・回転・拡大率を反映したAABBを取得します。
     */
    AxisAlignedBoundingBox
        GetWorldBounds() const;

    /**
    * @brief 位置・回転・拡大率を反映したOBBを取得します。
    */
    OrientedBoundingBox
        GetOrientedBounds() const;


private:
    std::wstring m_modelPath;
    std::wstring m_texturePath;

    Model m_model;

    float m_rotationSpeed = 0.0f;
};