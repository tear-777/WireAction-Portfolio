#pragma once

#include <memory>
#include <vector>

#include "../Graphics/Camera.h"
#include "../Graphics/DebugRenderer.h"
#include "../Physics/PhysicsWorld.h"
#include "GameObject.h"

class Input;

/**
 * @brief カメラ、GameObject、物理空間、
 * デバッグ描画を管理します。
 */
class Scene
{
public:
    Scene() = default;
    virtual ~Scene() = default;

    Scene(const Scene&) = delete;
    Scene& operator=(const Scene&) = delete;

    bool Initialize();

    void Update(
        float deltaSeconds,
        const Input& input);

    void Draw();
    void SetRenderAlpha(float alpha) { m_renderAlpha = alpha; }
    float GetRenderAlpha() const { return m_renderAlpha; }
    void Shutdown();

    Camera& GetCamera();
    const Camera& GetCamera() const;

    PhysicsWorld& GetPhysicsWorld();
    const PhysicsWorld& GetPhysicsWorld() const;

    DebugRenderer& GetDebugRenderer();
    const DebugRenderer& GetDebugRenderer() const;

    /**
    * @brief 固定時間刻みで物理処理を更新します。
    */
    void FixedUpdate(
        float fixedDeltaSeconds);

protected:
    virtual void OnDrawBackground() {}
    virtual void OnDrawEffects() {}
    virtual bool OnInitialize();

    virtual void OnUpdate(
        float deltaSeconds,
        const Input& input);

    virtual void OnShutdown();

    bool AddGameObject(
        std::unique_ptr<GameObject> gameObject);

    /**
     * @brief Rigidbodyの積分前に呼ばれます。
     *
     * 力、入力、ガスブースト、ワイヤー張力などを
     * Rigidbodyへ追加する処理に使用します。
     */
    virtual void OnPrePhysicsUpdate(
        float fixedDeltaSeconds);

    /**
     * @brief Rigidbodyの積分後に呼ばれます。
     *
     * 衝突判定、位置補正、接地判定などに使用します。
     */
    virtual void OnPostPhysicsUpdate(
        float fixedDeltaSeconds);

private:
    float m_renderAlpha = 1.0f;
    std::vector<std::unique_ptr<GameObject>>
        m_gameObjects;

    Camera m_camera;
    PhysicsWorld m_physicsWorld;
    DebugRenderer m_debugRenderer;

    bool m_initialized = false;
};
