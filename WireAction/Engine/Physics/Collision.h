#pragma once

#include "CollisionTypes.h"

/**
 * @brief 基本的な3D当たり判定を提供します。
 */
struct MeshData;

class Collision
{
public:
    Collision() = delete;

    static bool Intersects(
        const BoundingSphere& first,
        const BoundingSphere& second);

    static bool Intersects(
        const AxisAlignedBoundingBox& first,
        const AxisAlignedBoundingBox& second);

    static bool Intersects(
        const BoundingSphere& sphere,
        const AxisAlignedBoundingBox& box);

    static bool Contains(
        const AxisAlignedBoundingBox& box,
        const DirectX::XMFLOAT3& point);

    /**
    * @brief OBB同士が重なっているか調べます。
    */
    static bool Intersects(
        const OrientedBoundingBox& first,
        const OrientedBoundingBox& second);

    /**
     * @brief レイとAABBの衝突を調べます。
     *
     * @param ray 判定するレイ
     * @param box 判定するAABB
     * @param maximumDistance 判定する最大距離
     * @param hit 衝突結果
     */
    static bool Raycast(
        const Ray& ray,
        const AxisAlignedBoundingBox& box,
        float maximumDistance,
        RaycastHit& hit);

    /**
     * @brief 移動するAABBと静止AABBの連続衝突判定を行います。
    *
    * @param movingBox 移動開始時点のAABB
    * @param displacement 1回の更新で移動する量
    * @param staticBox 衝突対象となる静止AABB
    * @param hit 衝突位置、距離、法線
    *
    * @return 移動途中で衝突する場合はtrue
    */
    static bool SweepAabb(
        const AxisAlignedBoundingBox& movingBox,
        const DirectX::XMFLOAT3& displacement,
        const AxisAlignedBoundingBox& staticBox,
        RaycastHit& hit);

    /** @brief 移動するAABBと現在の向きのOBBを連続判定します。 */
    static bool SweepAabb(
        const AxisAlignedBoundingBox& movingBox,
        const DirectX::XMFLOAT3& displacement,
        const OrientedBoundingBox& obstacle,
        RaycastHit& hit,
        float* initialDepth = nullptr);

    /**
     * @brief レイとOBBの衝突を調べます。
    */
    static bool Raycast(
        const Ray& ray,
        const OrientedBoundingBox& box,
        float maximumDistance,
        RaycastHit& hit);

    /**
     * @brief MeshDataの全頂点からAABBを計算します。
    */
    static bool CalculateBounds(
        const MeshData& meshData,
        AxisAlignedBoundingBox& bounds);

    /**
    * @brief ローカルAABBとワールド行列から
    * ワールド座標のOBBを作成します。
    */
    static bool CalculateOrientedBounds(
        const AxisAlignedBoundingBox& localBounds,
        const DirectX::XMMATRIX& world,
        OrientedBoundingBox& bounds);

    /**
     * @brief firstをsecondの外へ出すための
    * 最小移動ベクトルを計算します。
    */
    static bool CalculateMinimumTranslation(
        const AxisAlignedBoundingBox& first,
        const AxisAlignedBoundingBox& second,
        DirectX::XMFLOAT3& translation);

};
