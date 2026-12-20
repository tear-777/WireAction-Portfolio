#include "Scene.h"

#include <utility>

#include "../Input/Input.h"

bool Scene::Initialize()
{
    if (m_initialized)
    {
        return true;
    }

    m_physicsWorld.Clear();

    // デバッグ描画用の動的バッファを作成
    if (!m_debugRenderer.Initialize())
    {
        return false;
    }

    // 派生Scene固有の初期化
    if (!OnInitialize())
    {
        m_gameObjects.clear();
        m_physicsWorld.Clear();
        m_debugRenderer.Shutdown();

        return false;
    }

    std::size_t initializedCount = 0;

    // GameObjectを初期化
    for (const auto& gameObject :
        m_gameObjects)
    {
        if (!gameObject->Initialize())
        {
            // 初期化済みGameObjectを逆順で終了
            while (initializedCount > 0)
            {
                --initializedCount;

                m_gameObjects[
                    initializedCount]->
                    Shutdown();
            }

            m_gameObjects.clear();
            m_physicsWorld.Clear();
            m_debugRenderer.Shutdown();

            return false;
        }

        ++initializedCount;
    }

    m_initialized = true;

    return true;
}

void Scene::Update(
    float deltaSeconds,
    const Input& input)
{
    if (!m_initialized)
    {
        return;
    }

    // 先にGameObjectを更新
    // Rigidbodyによる移動もここで行われる
    for (const auto& gameObject :
        m_gameObjects)
    {
        gameObject->Update(
            deltaSeconds);
    }

    // 移動後にScene側で
    // Collider更新・衝突解決・入力処理を行う
    OnUpdate(
        deltaSeconds,
        input);
}

void Scene::FixedUpdate(
    float fixedDeltaSeconds)
{
    if (!m_initialized)
    {
        return;
    }

    // -----------------------------------------
    // Rigidbody積分前の処理
    // -----------------------------------------

    // 入力、力、ガス、ワイヤー張力など
    OnPrePhysicsUpdate(
        fixedDeltaSeconds);

    // -----------------------------------------
    // GameObjectの物理積分
    // -----------------------------------------

    for (const auto& gameObject :
        m_gameObjects)
    {
        gameObject->FixedUpdate(
            fixedDeltaSeconds);
    }

    // -----------------------------------------
    // Rigidbody積分後の処理
    // -----------------------------------------

    OnPostPhysicsUpdate(
        fixedDeltaSeconds);
}

void Scene::Draw()
{
    if (!m_initialized)
    {
        return;
    }

    // スカイボックスを描画
    OnDrawBackground();

    // 通常のGameObjectを描画
    for (const auto& gameObject :
        m_gameObjects)
    {
        gameObject->Draw(
            m_camera);
    }

    OnDrawEffects();
    // 通常描画の後にデバッグ線を描画
    m_debugRenderer.Draw(
        m_camera);
}

void Scene::Shutdown()
{
    if (!m_initialized)
    {
        m_gameObjects.clear();
        m_physicsWorld.Clear();
        m_debugRenderer.Shutdown();

        return;
    }

    // GameObjectを追加時と逆順で終了
    for (auto iterator =
        m_gameObjects.rbegin();
        iterator !=
        m_gameObjects.rend();
        ++iterator)
    {
        (*iterator)->Shutdown();
    }

    m_gameObjects.clear();

    OnShutdown();

    m_physicsWorld.Clear();
    m_debugRenderer.Shutdown();

    m_initialized = false;
}

Camera& Scene::GetCamera()
{
    return m_camera;
}

const Camera& Scene::GetCamera() const
{
    return m_camera;
}

PhysicsWorld&
Scene::GetPhysicsWorld()
{
    return m_physicsWorld;
}

const PhysicsWorld&
Scene::GetPhysicsWorld() const
{
    return m_physicsWorld;
}

DebugRenderer&
Scene::GetDebugRenderer()
{
    return m_debugRenderer;
}

const DebugRenderer&
Scene::GetDebugRenderer() const
{
    return m_debugRenderer;
}

bool Scene::AddGameObject(
    std::unique_ptr<GameObject> gameObject)
{
    if (!gameObject)
    {
        return false;
    }

    // シーン初期化後に追加された場合は
    // その場でGameObjectを初期化
    if (m_initialized)
    {
        if (!gameObject->Initialize())
        {
            return false;
        }
    }

    m_gameObjects.push_back(
        std::move(gameObject));

    return true;
}

bool Scene::OnInitialize()
{
    return true;
}

void Scene::OnUpdate(
    float,
    const Input&)
{
}

void Scene::OnPrePhysicsUpdate(
    float)
{
}

void Scene::OnPostPhysicsUpdate(
    float)
{
}

void Scene::OnShutdown()
{
}
