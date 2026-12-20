#pragma once

#include <DirectXMath.h>

#include "../../Engine/Physics/PhysicsWorld.h"

class Camera;

/**
 * @brief カメラ正面にいる敵から、
 * ワイヤーの接続対象を選択します。
 */
class EnemyTargetSelector
{
public:
    /**
     * @brief 最適な敵を検索します。
     */
    bool FindBestTarget(
        const Camera& camera,
        const PhysicsWorld& physicsWorld,
        ColliderId ignoredColliderId,
        float maximumDistance,
        PhysicsRaycastHit& targetHit);

    /**
     * @brief 新しく敵を選択できる角度を設定します。
     */
    void SetMaximumAngleDegrees(
        float maximumAngleDegrees);

    /**
     * @brief 選択中の敵を維持できる角度を設定します。
     */
    void SetRetentionAngleDegrees(
        float retentionAngleDegrees);

    /**
     * @brief 現在の選択を解除します。
     */
    void ClearTarget();

    /**
     * @brief 現在選択されているCollider IDを取得します。
     */
    ColliderId GetSelectedTargetId() const;

private:
    // 現在選択されている敵
    ColliderId m_selectedTargetId =
        InvalidColliderId;

    // 新しくターゲットを選べる角度
    float m_maximumAngleDegrees =
        35.0f;

    // 選択済みの敵を維持できる角度
    // 新規選択角度より少し広くする
    float m_retentionAngleDegrees =
        50.0f;

    // 選択中の敵に与える優先補正
    float m_retentionScoreBonus =
        0.15f;
};