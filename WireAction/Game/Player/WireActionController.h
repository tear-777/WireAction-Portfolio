#pragma once

#include <DirectXMath.h>
#include "WireReelState.h"

#include "../../Engine/Physics/PhysicsWorld.h"
#include "../Targeting/EnemyTargetSelector.h"

class Camera;
class Input;
class Rigidbody;
class Transform;

/**
 * @brief ワイヤーの射出、接続、長さ変更を管理します。
 */
class WireActionController
{
public:
    // Visual-only combat tether. Does not apply forces or modify a camera.
    bool UpdateCombatVisual(const PhysicsWorld& world, const DirectX::XMFLOAT3& player,
        const DirectX::XMFLOAT3& heading, float side, bool held, float dt,
        float interval, bool allowRefresh, ColliderId ignored);
    void SetEnemyTargetingEnabled(bool enabled) { m_enemyTargetingEnabled = enabled; }
    // Normal dual-wire traversal supplies velocity for predictive anchor scoring.
    void SetSwingSearch(bool enabled) { m_swingSearch = enabled; }
    void SetTraversalVelocity(const DirectX::XMFLOAT3& velocity) { m_traversalVelocity = velocity; }
    /**
     * @brief ワイヤー操作の入力を処理します。
     */
    void UpdateInput(
        const Input& input,
        const Camera& camera,
        const DirectX::XMFLOAT3& playerPosition,
        const PhysicsWorld& physicsWorld,
        ColliderId ignoredColliderId);
    enum class ManualShot { Preview, Fire, Transfer };
    void UpdateInput(const Input& input, const Camera& camera,
        const DirectX::XMFLOAT3& playerPosition, const PhysicsWorld& physicsWorld,
        ColliderId ignoredColliderId, const PhysicsRaycastHit* manualCandidate, ManualShot request = ManualShot::Preview);

    /**
     * @brief ワイヤーの長さ制限と張力を適用します。
     */
    void FixedUpdate(
        Rigidbody& rigidbody,
        Transform& transform,
        float fixedDeltaSeconds);

    /**
     * @brief ワイヤー長を超えないよう位置と速度を補正します。
    *
    * 左右2本のワイヤーを安定させるため、
    * 1回の固定更新内で複数回呼び出せます。
    */
    void SolveConstraint(
        Rigidbody& rigidbody,
        Transform& transform) const;

    /**
     * @brief ワイヤーを強制的に解除します。
     */
    void Detach();

    bool IsAttached() const;
    void UpdateConnectionTimers(float fixedDeltaSeconds);
    std::uint64_t GetAttachmentRevision() const { return m_attachmentRevision; }
    int GetFireKey() const { return m_fireKey; }

    /**
    * @brief 現在、自動照準の候補が存在するか返します。
    */
    bool HasTargetCandidate() const;

    /**
     * @brief 現在の接続候補が敵かどうか返します。
    */
    bool IsTargetCandidateEnemy() const;

    /**
     * @brief ワイヤーが接続された瞬間か確認します。
     *
     * 呼び出すと接続通知は消費されます。
     */
    bool ConsumeAttachmentStarted();

    /**
     * @brief 自動照準で選ばれている候補地点を返します。
     */
    const DirectX::XMFLOAT3&
        GetTargetCandidatePoint() const;

    const DirectX::XMFLOAT3&
        GetAnchorPoint() const;

    float GetWireLength() const;
    float GetMaximumDistance() const { return m_maximumDistance; }
    float GetAnchorHeightOffset() const { return m_anchorHeightOffset; }
    void SetShotHeightBoost(float height) { m_shotHeightBoost = height; }
    float GetHeightBonusWeight() const { return m_heightBonusWeight; }
    void SetAnchorHeightOffset(float offset);
    void SetHeightBonusWeight(float weight);

    ColliderId GetAnchorColliderId() const;

    /**
     * @brief ワイヤーを射出するキーを設定します。
    */
    void SetFireKey(
        int keyCode);

    /**
    * @brief 自動照準の探索範囲を設定します。
    */
    void SetAutoAimSpread(
        float autoAimSpread);

    /**
    * @brief 自動照準の左右方向の偏りを設定します。
    *
    * 負の値で左、正の値で右を優先します。
    */
    void SetAutoAimHorizontalBias(
        float horizontalBias);

    /**
     * @brief 反対側ワイヤーとほぼ同じ地点を選ばないための一時制約を設定します。
     *
     * 敵ターゲットには適用せず、通常地形のアンカー探索だけに使用します。
     */
    void SetPairedAnchorConstraint(
        bool active,
        const DirectX::XMFLOAT3& pairedAnchorPoint = {},
        float minimumSeparation = 0.0f);

    void SetMaximumDistance(
        float maximumDistance);

    void SetMinimumWireLength(
        float minimumWireLength);

    void SetReelSpeed(
        float reelSpeed);

    void SetExtendSpeed(
        float extendSpeed);

    void SetSpringStrength(
        float springStrength);

    void SetDamping(
        float damping);

    /**
     * @brief 接続直後の自動巻き取り速度を設定します。
     */
    void SetAutomaticReelSpeed(
        float speed);

    /**
     * @brief 接続直後に自動巻き取りする時間を設定します。
     */
    void SetAutomaticReelDuration(
        float duration);

    /**
     * @brief 接続してから自動巻き取りを始めるまでの時間を設定します。
     */
    void SetAutomaticReelDelay(
        float delay);

    /**
     * @brief プレイヤーから接続地点までに必要な最低距離を設定します。
     */
    void SetMinimumAttachmentDistance(
        float minimumDistance);

    /**
     * @brief 自動再接続までの待機時間を設定します。
     */
    void SetAutomaticReattachDelay(
        float delay);

    /**
     * @brief 直前のアンカーを再び選ばない時間を設定します。
     */
    void SetSameAnchorCooldown(
        float duration);

private:
    float m_combatVisualAge = 0;
    friend class GameDebugUI;
    friend class GameTuning;

    DirectX::XMFLOAT3 m_traversalVelocity{};
    bool m_swingSearch = false;

    /**
     * @brief カメラ前方から最適な接続地点を探します。
    */
    bool FindBestAnchor(
        const Camera& camera,
        const DirectX::XMFLOAT3& playerPosition,
        const DirectX::XMFLOAT3& preferredDirection,
        const PhysicsWorld& physicsWorld,
        ColliderId ignoredColliderId,
        CollisionMask collisionMask,
        PhysicsRaycastHit& bestHit) const;

    // プレイヤーから接続地点までに必要な最低距離
    float m_minimumAttachmentDistance = 3.0f;

   // 敵専用のターゲット選択
    bool m_enemyTargetingEnabled = true;
    EnemyTargetSelector m_enemyTargetSelector;

    // 現在、自動照準の候補が見つかっているか
    bool m_hasTargetCandidate = false;

    // 現在の候補が敵かどうか
    bool m_targetCandidateIsEnemy = false;

    // ワイヤーが新しく接続されたことを通知する
    bool m_attachmentStarted = false;

    // 射出前に選択されている接続候補地点
    DirectX::XMFLOAT3 m_targetCandidatePoint
    {
        0.0f,
        0.0f,
        0.0f
    };

    DirectX::XMFLOAT3 m_anchorPoint
    {
        0.0f,
        0.0f,
        0.0f
    };

    // Colliderのローカル座標で表したアンカー相対位置
    DirectX::XMFLOAT3 m_anchorOffset
    {
        0.0f,
        0.0f,
        0.0f
    };

    ColliderId m_anchorColliderId =
        InvalidColliderId;

    // 直前に解除したアンカーのCollider
    ColliderId m_lastDetachedColliderId =
        InvalidColliderId;

    // 同じColliderを再選択しない時間
    float m_sameAnchorCooldown =
        0.35f;

    // 現在残っている同一アンカーのクールダウン
    float m_sameAnchorCooldownRemaining =
        0.0f;

    // ワイヤーの射出・接続維持に使用するキー
    // 0x01はマウス左ボタン
    int m_fireKey = 0x01;

    // 単独ワイヤーを使用するSampleScene向け。Dualでは移動に使用しない。
    WireReelState m_reelState;
    std::uint64_t m_attachmentRevision = 0;

    // 射出可能な最大距離
    float m_maximumDistance = 100.0f;
    // プレイヤー位置から上へ狙う高さ。建物上端からの下げ幅ではない。
    float m_anchorHeightOffset = 6.0f;
    float m_shotHeightBoost = 0.0f;
    float m_heightBonusWeight = 0.35f;

    // カメラ正面からどこまで周囲を探索するか
    float m_autoAimSpread = 0.25f;

    // 自動照準の左右方向の偏り
    // 負の値は左、正の値は右
    float m_autoAimHorizontalBias = 0.0f;

    // DualWireActionControllerが左右を順番に探索するときだけ有効にする。
    bool m_hasPairedAnchorConstraint = false;
    DirectX::XMFLOAT3 m_pairedAnchorPoint{};
    float m_minimumPairedAnchorSeparation = 0.0f;

    // 長押し中に再接続するまでの待機時間
    float m_automaticReattachDelay =
        0.08f;

    // 現在残っている再接続待機時間
    float m_automaticReattachDelayRemaining =
        0.0f;

    float m_springStrength = 80.0f;
    float m_damping = 10.0f;

    bool m_attached = false;
    bool m_reeling = false;
    bool m_extending = false;
};
