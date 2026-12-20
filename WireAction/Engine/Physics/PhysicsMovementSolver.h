#pragma once

#include <DirectXMath.h>

#include "CollisionTypes.h"
#include "PhysicsWorld.h"

// ワイヤー中の壁衝突に渡す設定。未指定時は従来の衝突解決を使う。
struct WallSlideSettings
{
    float speedRetention = 0.90f;
    float minimumSpeed = 8.0f;
    float frontalImpactThreshold = 0.7f;
    float separationPadding = 0.01f;
    float minimumHardImpactSpeed = 12.0f;

    // 接触が続く間はfalseとし、毎フレームの累積減速を防ぐ。
    bool applyImpactRetention = true;

};


/**
 * @brief AABB移動と衝突解決の結果です。
 */
struct PhysicsMovementResult
{
    // 衝突を考慮した実際の移動量
    DirectX::XMFLOAT3 displacement
    {
        0.0f,
        0.0f,
        0.0f
    };

    // 衝突面へ向かう成分を除去した速度
    DirectX::XMFLOAT3 velocity
    {
        0.0f,
        0.0f,
        0.0f
    };

    // 何らかのColliderに衝突したか
    bool collided = false;

    // 上向きの面に接触したか
    bool grounded = false;

    // 水平に近い法線を持つ壁へ衝突したか
    bool hitWall = false;

    // 最初の壁への入射度。0は平行、1は正面からの衝突。
    float wallImpactDot = 0.0f;
    bool wallObliqueImpact = false;
    bool wallSlideApplied = false;
    bool hardWallImpact = false;
    DirectX::XMFLOAT3 hardWallNormal{};

    // 最初に衝突した壁の法線
    DirectX::XMFLOAT3 wallNormal
    {
        0.0f,
        0.0f,
        0.0f
    };

    // 最初に衝突した壁のCollider
    ColliderId wallColliderId =
        InvalidColliderId;

    // 最後に衝突したCollider
    ColliderId colliderId =
        InvalidColliderId;
};

/**
 * @brief AABBの連続衝突判定と滑り移動を解決します。
 */
class PhysicsMovementSolver
{
public:
    PhysicsMovementSolver() = delete;


    /**
     * @brief AABBを移動させ、衝突を考慮した結果を返します。
     *
     * @param physicsWorld 判定に使用するPhysicsWorld
     * @param startingBox 移動開始時点のAABB
     * @param displacement 移動させたい量
     * @param velocity 現在の速度
     * @param ignoredColliderId 判定から除外するCollider
     * @param collisionMask 判定対象にするレイヤー
     * @param maximumCollisionCount 1回の移動で解決する最大衝突数
     * @param wallSlideSettings ワイヤー斜め衝突の設定。nullptrなら従来の滑り処理
     */
    static PhysicsMovementResult MoveAndSlide(
        const PhysicsWorld& physicsWorld,
        const AxisAlignedBoundingBox& startingBox,
        const DirectX::XMFLOAT3& displacement,
        const DirectX::XMFLOAT3& velocity,
        ColliderId ignoredColliderId =
        InvalidColliderId,
        CollisionMask collisionMask =
        AllCollisionLayers,
        int maximumCollisionCount = 3,
        const WallSlideSettings* wallSlideSettings = nullptr);
};
