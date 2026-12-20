#include "SceneManager.h"

#include <utility>

bool SceneManager::Initialize(
    std::unique_ptr<Scene> initialScene)
{
    if (!initialScene)
    {
        return false;
    }

    m_currentScene =
        std::move(initialScene);

    if (!m_currentScene->Initialize())
    {
        m_currentScene.reset();
        return false;
    }

    return true;
}

void SceneManager::RequestSceneChange(
    std::unique_ptr<Scene> nextScene)
{
    m_pendingScene =
        std::move(nextScene);
}

bool SceneManager::Update(
    float deltaSeconds,
    const Input& input)
{
    const bool entered = ApplyPendingSceneChange();

    if (m_currentScene)
    {
        m_currentScene->Update(
            deltaSeconds,
            input);
    }

    return entered && ApplyPendingSceneChange();
}

void SceneManager::FixedUpdate(
    float fixedDeltaSeconds)
{
    if (m_currentScene)
    {
        m_currentScene->FixedUpdate(
            fixedDeltaSeconds);
    }
}

void SceneManager::Draw()
{
    if (m_currentScene)
    {
        m_currentScene->Draw();
    }
}

void SceneManager::Shutdown()
{
    m_pendingScene.reset();

    if (m_currentScene)
    {
        m_currentScene->Shutdown();
        m_currentScene.reset();
    }
}

Scene* SceneManager::GetCurrentScene()
{
    return m_currentScene.get();
}

const Scene* SceneManager::GetCurrentScene() const
{
    return m_currentScene.get();
}

bool SceneManager::ApplyPendingSceneChange()
{
    if (!m_pendingScene)
    {
        return true;
    }

    // 新しいシーンを先に初期化
    if (!m_pendingScene->Initialize())
    {
        m_pendingScene.reset();
        return false;
    }

    // 現在のシーンを終了
    if (m_currentScene)
    {
        m_currentScene->Shutdown();
    }

    m_currentScene =
        std::move(m_pendingScene);

    return true;
}
