#pragma once

#include <memory>

#include "Scene.h"

/**
 * @brief 現在のSceneとScene切り替えを管理します。
 */
class Input;

class SceneManager
{
public:
    SceneManager() = default;
    ~SceneManager() = default;

    SceneManager(const SceneManager&) = delete;
    SceneManager& operator=(const SceneManager&) = delete;

    /**
     * @brief 最初のSceneを設定して初期化します。
     */
    bool Initialize(
        std::unique_ptr<Scene> initialScene);

    /**
     * @brief 次のSceneへの切り替えを予約します。
     */
    void RequestSceneChange(
        std::unique_ptr<Scene> nextScene);

    bool Update(
        float deltaSeconds,
        const Input& input);

    void FixedUpdate(
        float fixedDeltaSeconds);

    void Draw();
    void Shutdown();

    Scene* GetCurrentScene();
    const Scene* GetCurrentScene() const;

private:
    /**
     * @brief 予約されたScene切り替えを実行します。
     */
    bool ApplyPendingSceneChange();

    std::unique_ptr<Scene> m_currentScene;
    std::unique_ptr<Scene> m_pendingScene;
};
