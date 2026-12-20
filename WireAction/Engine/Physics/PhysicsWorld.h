#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>
#include <unordered_map>
#include <algorithm>

#include "CollisionTypes.h"

using ColliderId = std::uint32_t;

constexpr ColliderId InvalidColliderId = 0;

using CollisionMask = std::uint32_t;

/**
 * @brief Colliderの種類を表すビットです。
 */
enum class CollisionLayer : CollisionMask
{
    None = 0,
    World = 1u << 0,
    WireAnchor = 1u << 1,
    Enemy = 1u << 2,
    Player = 1u << 3,
    // A piece of a larger building, not a standalone pillar/bridge support.
    CompositeSurface = 1u << 4,
    StairTread = 1u << 5,
    Vessel = 1u << 6
};

/**
 * @brief CollisionLayerをCollisionMaskへ変換します。
 */
constexpr CollisionMask ToCollisionMask(
    CollisionLayer layer)
{
    return static_cast<CollisionMask>(
        layer);
}

/**
 * @brief すべてのレイヤーを対象にするマスクです。
 */
constexpr CollisionMask AllCollisionLayers =
0xFFFFFFFFu;

/**
 * @brief ワイヤーが接続できるレイヤーです。
 */
constexpr CollisionMask WireAttachableLayers =
ToCollisionMask(
    CollisionLayer::WireAnchor) |
    ToCollisionMask(
        CollisionLayer::Enemy);

/**
 * @brief PhysicsWorldのレイ判定結果です。
 */
struct PhysicsRaycastHit
{
    RaycastHit collision;

    ColliderId colliderId =
        InvalidColliderId;
};

/**
 * @brief PhysicsWorldのSweep判定結果です。
 */
struct PhysicsSweepHit
{
    RaycastHit collision;

    ColliderId colliderId =
        InvalidColliderId;
};

/**
 * @brief ゲーム内のColliderを管理します。
 */
class PhysicsWorld
{
public:
    PhysicsWorld() = default;
    ColliderId AddStaticBox(const AxisAlignedBoundingBox& box,CollisionMask mask);
    void SetSpatialQueriesEnabled(bool enabled) { m_useSpatialQueries=enabled; }
    struct QueryStats { std::uint64_t queries=0,candidates=0,exhaustiveCandidates=0; };
    const QueryStats& GetQueryStats() const { return m_queryStats; }
    void ResetQueryStats() const { m_queryStats={}; }
    CollisionMask GetCollisionLayers(ColliderId id) const
    {
        // IDs are monotonic; insertion and erasure preserve this ordering.
        const auto it=std::lower_bound(m_boxColliders.begin(),m_boxColliders.end(),id,
            [](const auto& c,ColliderId value){return c.id<value;});
        if(it!=m_boxColliders.end() && it->id==id)return it->collisionMask;
        const auto oriented=std::lower_bound(m_orientedBoxColliders.begin(),m_orientedBoxColliders.end(),id,
            [](const auto& c,ColliderId value){return c.id<value;});
        if(oriented!=m_orientedBoxColliders.end() && oriented->id==id)return oriented->collisionMask;
        return 0;
    }
    ~PhysicsWorld() = default;

    PhysicsWorld(const PhysicsWorld&) = delete;
    PhysicsWorld& operator=(const PhysicsWorld&) = delete;

    /**
     * @brief AABBを登録します。
     */
    ColliderId AddBox(
        const AxisAlignedBoundingBox& box,
        CollisionMask collisionMask =
        ToCollisionMask(
            CollisionLayer::World));

    /**
     * @brief OBBを登録します。
     */
    ColliderId AddOrientedBox(
        const OrientedBoundingBox& box,
        CollisionMask collisionMask =
        ToCollisionMask(
            CollisionLayer::World));

    /**
     * @brief 登録済みAABBを更新します。
     */
    bool UpdateBox(
        ColliderId colliderId,
        const AxisAlignedBoundingBox& box);

    /**
     * @brief 登録済みOBBを更新します。
     */
    bool UpdateOrientedBox(
        ColliderId colliderId,
        const OrientedBoundingBox& box);

    /**
     * @brief Colliderを削除します。
     */
    // Remove imported static chunks without repeated vector erases per building strip.
    void RemoveColliders(const std::vector<ColliderId>& ids);
    bool RemoveCollider(
        ColliderId colliderId);

    /**
     * @brief すべてのColliderを削除します。
     */
    void Clear();

    /**
     * @brief 最も近いColliderとのレイ衝突を調べます。
     *
     * @param ignoredColliderId
     * 判定から除外するCollider ID
     */
    bool Raycast(
        const Ray& ray,
        float maximumDistance,
        PhysicsRaycastHit& hit,
        ColliderId ignoredColliderId =
        InvalidColliderId,
        CollisionMask collisionMask =
        AllCollisionLayers) const;

    /**
     * @brief 移動するAABBと登録Colliderの連続衝突判定を行います。
     *
     * 最初に衝突するAABBまたはOBB Colliderの情報を返します。
     *
     * @param movingBox 移動開始時点のAABB
     * @param displacement 1回の更新で移動する量
     * @param hit 最初に衝突したColliderの情報
     * @param ignoredColliderId 判定から除外するCollider
     * @param collisionMask 判定対象にするレイヤー
     */
    bool SweepAabb(
        const AxisAlignedBoundingBox& movingBox,
        const DirectX::XMFLOAT3& displacement,
        PhysicsSweepHit& hit,
        ColliderId ignoredColliderId =
        InvalidColliderId,
        CollisionMask collisionMask =
        AllCollisionLayers) const;

    /**
     * @brief 指定したAABBと重なるColliderをすべて取得します。
     *
     * @param queryBox 検索範囲
     * @param results 重なったCollider IDの格納先
     * @param ignoredColliderId 判定から除外するCollider
     * @param collisionMask 判定対象にするレイヤー
     */
    void OverlapAabb(
        const AxisAlignedBoundingBox& queryBox,
        std::vector<ColliderId>& results,
        ColliderId ignoredColliderId =
        InvalidColliderId,
        CollisionMask collisionMask =
        AllCollisionLayers) const;

    /**
     * @brief 指定位置から最も近いColliderを検索します。
     *
     * @param position 検索の基準位置
     * @param maximumDistance 検索する最大距離
     * @param colliderId 最も近いColliderのID
     * @param colliderCenter 最も近いColliderの中心位置
     * @param ignoredColliderId 判定から除外するCollider
     * @param collisionMask 判定対象にするレイヤー
     *
     * @return 範囲内にColliderが見つかった場合はtrue
     */
    bool FindClosestCollider(
        const DirectX::XMFLOAT3& position,
        float maximumDistance,
        ColliderId& colliderId,
        DirectX::XMFLOAT3& colliderCenter,
        ColliderId ignoredColliderId =
        InvalidColliderId,
        CollisionMask collisionMask =
        AllCollisionLayers) const;

    /**
     * @brief 指定されたColliderが登録されているか確認します。
     */
    bool ContainsCollider(
        ColliderId colliderId) const;

    /**
     * @brief AABB Colliderの範囲を取得します。
     *
     * OBB Colliderの場合はfalseを返します。
     */
    bool GetAxisAlignedBox(
        ColliderId colliderId,
        AxisAlignedBoundingBox& box) const;

    /** @brief 回転を含む実形状を取得します。AABBの場合はfalseを返します。 */
    bool GetOrientedBox(
        ColliderId colliderId,
        OrientedBoundingBox& box) const;

    /**
     * @brief Colliderの現在の中心位置を取得します。
     */
    bool GetColliderCenter(
        ColliderId colliderId,
        DirectX::XMFLOAT3& center) const;

    /**
    * @brief Colliderの現在の回転をQuaternionで取得します。
    */
    bool GetColliderOrientation(
        ColliderId colliderId,
        DirectX::XMFLOAT4& orientation) const;

    /**
     * @brief 登録Collider数を取得します。
     */
    std::size_t GetColliderCount() const;

private:
    struct BoxCollider
    {
        ColliderId id =
            InvalidColliderId;

        AxisAlignedBoundingBox box;

        CollisionMask collisionMask =
            ToCollisionMask(
                CollisionLayer::World);
        bool isStatic = false;
    };

    struct OrientedBoxCollider
    {
        ColliderId id =
            InvalidColliderId;

        OrientedBoundingBox box;

        CollisionMask collisionMask =
            ToCollisionMask(
                CollisionLayer::World);
    };

    std::vector<BoxCollider>
        m_boxColliders;

    std::vector<OrientedBoxCollider>
        m_orientedBoxColliders;

    ColliderId m_nextColliderId = 1;
    bool m_useSpatialQueries=true;
    mutable bool m_gridDirty=true;
    mutable std::unordered_map<std::uint64_t,std::vector<std::size_t>> m_staticGrid;
    mutable std::vector<std::size_t> m_globalBoxes;
    mutable QueryStats m_queryStats;
    std::vector<std::size_t> BoxCandidates(const AxisAlignedBoundingBox& bounds) const;
    void RebuildGrid() const;
};
