#pragma once

#include "Transform.h"

class Camera;

/**
 * @brief ゲーム内オブジェクトの基底クラスです。
 */
class GameObject
{
public:
    virtual ~GameObject() = default;

    GameObject(const GameObject&) = delete;
    GameObject& operator=(const GameObject&) = delete;

    virtual bool Initialize() = 0;

    /**
     * @brief 描画フレームごとの更新です。
     */
    virtual void Update(
        float deltaSeconds) = 0;

    /**
     * @brief 固定時間刻みの物理更新です。
     *
     * 必要なGameObjectだけオーバーライドします。
     */
    virtual void FixedUpdate(
        float fixedDeltaSeconds)
    {
    }

    virtual void Draw(
        const Camera& camera) = 0;

    virtual void Shutdown() = 0;

    Transform& GetTransform()
    {
        return m_transform;
    }

    const Transform& GetTransform() const
    {
        return m_transform;
    }

protected:
    GameObject() = default;

    Transform m_transform;
};