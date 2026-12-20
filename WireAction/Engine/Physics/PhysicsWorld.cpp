#include "PhysicsWorld.h"

#include <algorithm>
#include <cmath>
#include <numeric>

#include "Collision.h"

namespace
{
// 動く船体は静的グリッドに含めない。遠方の部品は回転やSATを行う前に
// 回転しても各軸の半幅を必ず覆う範囲で除外する。
bool MayOverlap(const AxisAlignedBoundingBox& bounds, const OrientedBoundingBox& box)
{
    const float radius = box.extents.x + box.extents.y + box.extents.z + .001f;
    return box.center.x >= bounds.minimum.x - radius && box.center.x <= bounds.maximum.x + radius &&
           box.center.z >= bounds.minimum.z - radius && box.center.z <= bounds.maximum.z + radius &&
           box.center.y >= bounds.minimum.y - radius && box.center.y <= bounds.maximum.y + radius;
}
}

ColliderId PhysicsWorld::AddBox(
    const AxisAlignedBoundingBox& box,
    CollisionMask collisionMask)
{
    if (m_nextColliderId ==
        InvalidColliderId)
    {
        return InvalidColliderId;
    }

    const ColliderId newId =
        m_nextColliderId;

    ++m_nextColliderId;

    m_boxColliders.push_back(
        BoxCollider
        {
            newId,
            box,
            collisionMask
        });

    m_gridDirty=true;
    return newId;
}

ColliderId PhysicsWorld::AddOrientedBox(
    const OrientedBoundingBox& box,
    CollisionMask collisionMask)
{
    if (m_nextColliderId ==
        InvalidColliderId)
    {
        return InvalidColliderId;
    }

    const ColliderId newId =
        m_nextColliderId;

    ++m_nextColliderId;

    m_orientedBoxColliders.push_back(
        OrientedBoxCollider
        {
            newId,
            box,
            collisionMask
        });

    return newId;
}
bool PhysicsWorld::UpdateBox(
    ColliderId colliderId,
    const AxisAlignedBoundingBox& box)
{
    if (colliderId == InvalidColliderId) return false;
    // As in GetAxisAlignedBox, IDs remain ordered when colliders are removed.
    const auto it = std::lower_bound(m_boxColliders.begin(),m_boxColliders.end(),colliderId,
        [](const BoxCollider& c,ColliderId value){ return c.id < value; });
    if (it == m_boxColliders.end() || it->id != colliderId) return false;
    if (it->isStatic) m_gridDirty = true;
    it->box = box;
    return true;
}

bool PhysicsWorld::UpdateOrientedBox(
    ColliderId colliderId,
    const OrientedBoundingBox& box)
{
    const auto it = std::lower_bound(m_orientedBoxColliders.begin(), m_orientedBoxColliders.end(), colliderId,
        [](const OrientedBoxCollider& c, ColliderId value){ return c.id < value; });
    if (it == m_orientedBoxColliders.end() || it->id != colliderId) return false;
    it->box = box;
    return true;
}

bool PhysicsWorld::RemoveCollider(
    ColliderId colliderId)
{
    if (colliderId ==
        InvalidColliderId)
    {
        return false;
    }

    const auto boxFound =
        std::find_if(
            m_boxColliders.begin(),
            m_boxColliders.end(),
            [colliderId](
                const BoxCollider& collider)
            {
                return
                    collider.id ==
                    colliderId;
            });

    if (boxFound !=
        m_boxColliders.end())
    {
        m_gridDirty=true;
        m_boxColliders.erase(
            boxFound);

        return true;
    }

    const auto orientedBoxFound =
        std::find_if(
            m_orientedBoxColliders.begin(),
            m_orientedBoxColliders.end(),
            [colliderId](
                const OrientedBoxCollider& collider)
            {
                return
                    collider.id ==
                    colliderId;
            });

    if (orientedBoxFound !=
        m_orientedBoxColliders.end())
    {
        m_orientedBoxColliders.erase(
            orientedBoxFound);

        return true;
    }

    return false;
}

void PhysicsWorld::RemoveColliders(const std::vector<ColliderId>& ids)
{
    if(ids.empty())return;
    auto sorted=ids;
    std::sort(sorted.begin(),sorted.end());
    const auto selected=[&](const auto& collider){return std::binary_search(sorted.begin(),sorted.end(),collider.id);};
    const auto oldSize=m_boxColliders.size();
    std::erase_if(m_boxColliders,selected);
    std::erase_if(m_orientedBoxColliders,selected);
    if(oldSize!=m_boxColliders.size())m_gridDirty=true;
}

void PhysicsWorld::Clear()
{
    m_orientedBoxColliders.clear();
    m_boxColliders.clear();
    m_staticGrid.clear();m_globalBoxes.clear();m_gridDirty=true;m_queryStats={};

    m_nextColliderId = 1;
}

bool PhysicsWorld::Raycast(
    const Ray& ray,
    float maximumDistance,
    PhysicsRaycastHit& hit,
    ColliderId ignoredColliderId,
    CollisionMask collisionMask) const
{
    hit = {};

    if (maximumDistance <= 0.0f)
    {
        return false;
    }

    bool foundCollision = false;

    float nearestDistance =
        maximumDistance;

    // AABBを検索
    const float length=std::sqrt(ray.direction.x*ray.direction.x+ray.direction.y*ray.direction.y+ray.direction.z*ray.direction.z);
    const float scale=length>.000001f?maximumDistance/length:0.f;
    const DirectX::XMFLOAT3 end{ray.origin.x+ray.direction.x*scale,ray.origin.y+ray.direction.y*scale,ray.origin.z+ray.direction.z*scale};
    const AxisAlignedBoundingBox queryBounds{{(std::min)(ray.origin.x,end.x),(std::min)(ray.origin.y,end.y),(std::min)(ray.origin.z,end.z)},
        {(std::max)(ray.origin.x,end.x),(std::max)(ray.origin.y,end.y),(std::max)(ray.origin.z,end.z)}};
    for (const auto index : BoxCandidates(queryBounds))
    {
        const auto& collider=m_boxColliders[index];
        if (collider.id ==
            ignoredColliderId)
        {
            continue;
        }

        // 指定されたレイヤーに含まれなければ無視
        if ((collider.collisionMask &
            collisionMask) == 0)
        {
            continue;
        }

        RaycastHit currentHit;

        if (!Collision::Raycast(
            ray,
            collider.box,
            nearestDistance,
            currentHit))
        {
            continue;
        }

        foundCollision = true;

        nearestDistance =
            currentHit.distance;

        hit.collision =
            currentHit;

        hit.colliderId =
            collider.id;
    }

    // OBBを検索
    for (const OrientedBoxCollider& collider :
        m_orientedBoxColliders)
    {
        if (collider.id ==
            ignoredColliderId)
        {
            continue;
        }

        // 指定されたレイヤーに含まれなければ無視
        if ((collider.collisionMask &
            collisionMask) == 0)
        {
            continue;
        }

        if (m_useSpatialQueries && !MayOverlap(queryBounds, collider.box)) continue;
        RaycastHit currentHit;

        if (!Collision::Raycast(
            ray,
            collider.box,
            nearestDistance,
            currentHit))
        {
            continue;
        }

        foundCollision = true;

        nearestDistance =
            currentHit.distance;

        hit.collision =
            currentHit;

        hit.colliderId =
            collider.id;
    }

    return foundCollision;
}

bool PhysicsWorld::FindClosestCollider(
    const DirectX::XMFLOAT3& position,
    float maximumDistance,
    ColliderId& colliderId,
    DirectX::XMFLOAT3& colliderCenter,
    ColliderId ignoredColliderId,
    CollisionMask collisionMask) const
{
    colliderId =
        InvalidColliderId;

    colliderCenter =
    {
        0.0f,
        0.0f,
        0.0f
    };

    if (maximumDistance <= 0.0f)
    {
        return false;
    }

    const float maximumDistanceSquared =
        maximumDistance *
        maximumDistance;

    float nearestDistanceSquared =
        maximumDistanceSquared;

    bool foundCollider = false;

    // Collider中心を候補として調べる補助関数
    const auto testCandidate =
        [&position,
        &colliderId,
        &colliderCenter,
        &nearestDistanceSquared,
        &foundCollider](
            ColliderId candidateId,
            const DirectX::XMFLOAT3&
            candidateCenter)
        {
            const float differenceX =
                candidateCenter.x -
                position.x;

            const float differenceY =
                candidateCenter.y -
                position.y;

            const float differenceZ =
                candidateCenter.z -
                position.z;

            const float distanceSquared =
                differenceX * differenceX +
                differenceY * differenceY +
                differenceZ * differenceZ;

            if (distanceSquared >
                nearestDistanceSquared)
            {
                return;
            }

            foundCollider = true;

            nearestDistanceSquared =
                distanceSquared;

            colliderId =
                candidateId;

            colliderCenter =
                candidateCenter;
        };

    // -----------------------------------------
    // AABB Colliderを検索
    // -----------------------------------------

    const AxisAlignedBoundingBox queryBounds{{position.x-maximumDistance,position.y-maximumDistance,position.z-maximumDistance},
        {position.x+maximumDistance,position.y+maximumDistance,position.z+maximumDistance}};
    for (const auto index : BoxCandidates(queryBounds))
    {
        const auto& collider=m_boxColliders[index];
        if (collider.id ==
            ignoredColliderId)
        {
            continue;
        }

        if ((collider.collisionMask &
            collisionMask) == 0)
        {
            continue;
        }

        const DirectX::XMFLOAT3 center
        {
            (collider.box.minimum.x +
                collider.box.maximum.x) *
                0.5f,

            (collider.box.minimum.y +
                collider.box.maximum.y) *
                0.5f,

            (collider.box.minimum.z +
                collider.box.maximum.z) *
                0.5f
        };

        testCandidate(
            collider.id,
            center);
    }

    // -----------------------------------------
    // OBB Colliderを検索
    // -----------------------------------------

    for (const OrientedBoxCollider& collider :
        m_orientedBoxColliders)
    {
        if (collider.id ==
            ignoredColliderId)
        {
            continue;
        }

        if ((collider.collisionMask &
            collisionMask) == 0)
        {
            continue;
        }

        testCandidate(
            collider.id,
            collider.box.center);
    }

    return foundCollider;
}

void PhysicsWorld::OverlapAabb(
    const AxisAlignedBoundingBox& queryBox,
    std::vector<ColliderId>& results,
    ColliderId ignoredColliderId,
    CollisionMask collisionMask) const
{
    results.clear();

    // 不正なAABBは検索しない
    if (queryBox.minimum.x >
        queryBox.maximum.x ||
        queryBox.minimum.y >
        queryBox.maximum.y ||
        queryBox.minimum.z >
        queryBox.maximum.z)
    {
        return;
    }

    // -----------------------------------------
    // AABB Colliderを検索
    // -----------------------------------------

    const auto& queryBounds=queryBox;
    for (const auto index : BoxCandidates(queryBounds))
    {
        const auto& collider=m_boxColliders[index];
        if (collider.id ==
            ignoredColliderId)
        {
            continue;
        }

        if ((collider.collisionMask &
            collisionMask) == 0)
        {
            continue;
        }

        if (!Collision::Intersects(
            queryBox,
            collider.box))
        {
            continue;
        }

        results.push_back(
            collider.id);
    }

    // -----------------------------------------
    // 検索AABBを回転なしのOBBへ変換
    // -----------------------------------------

    const OrientedBoundingBox queryOrientedBox
    {
        DirectX::XMFLOAT3(
            (queryBox.minimum.x +
                queryBox.maximum.x) *
                0.5f,

            (queryBox.minimum.y +
                queryBox.maximum.y) *
                0.5f,

            (queryBox.minimum.z +
                queryBox.maximum.z) *
                0.5f),

        DirectX::XMFLOAT3(
            (queryBox.maximum.x -
                queryBox.minimum.x) *
                0.5f,

            (queryBox.maximum.y -
                queryBox.minimum.y) *
                0.5f,

            (queryBox.maximum.z -
                queryBox.minimum.z) *
                0.5f),

            // 回転なしのQuaternion
            DirectX::XMFLOAT4(
                0.0f,
                0.0f,
                0.0f,
                1.0f)
    };

    // -----------------------------------------
    // OBB Colliderを検索
    // -----------------------------------------

    for (const OrientedBoxCollider& collider :
        m_orientedBoxColliders)
    {
        if (collider.id ==
            ignoredColliderId)
        {
            continue;
        }

        if ((collider.collisionMask &
            collisionMask) == 0)
        {
            continue;
        }

        if (m_useSpatialQueries && !MayOverlap(queryBox, collider.box)) continue;
        if (!Collision::Intersects(
            queryOrientedBox,
            collider.box))
        {
            continue;
        }

        results.push_back(
            collider.id);
    }
}


bool PhysicsWorld::SweepAabb(
    const AxisAlignedBoundingBox& movingBox,
    const DirectX::XMFLOAT3& displacement,
    PhysicsSweepHit& hit,
    ColliderId ignoredColliderId,
    CollisionMask collisionMask) const
{
    hit = {};

    bool foundCollision = false;

    // 両端のAABBを包む領域を候補検索に使う
    const AxisAlignedBoundingBox queryBounds{{movingBox.minimum.x+(std::min)(0.f,displacement.x),movingBox.minimum.y+(std::min)(0.f,displacement.y),movingBox.minimum.z+(std::min)(0.f,displacement.z)},
        {movingBox.maximum.x+(std::max)(0.f,displacement.x),movingBox.maximum.y+(std::max)(0.f,displacement.y),movingBox.maximum.z+(std::max)(0.f,displacement.z)}};
    for (const auto index : BoxCandidates(queryBounds))
    {
        const auto& collider=m_boxColliders[index];
        // 指定されたColliderは無視する
        if (collider.id ==
            ignoredColliderId)
        {
            continue;
        }

        // 指定されたレイヤーに含まれていなければ無視する
        if ((collider.collisionMask &
            collisionMask) == 0)
        {
            continue;
        }

        RaycastHit currentHit{};

        if (!Collision::SweepAabb(
            movingBox,
            displacement,
            collider.box,
            currentHit))
        {
            continue;
        }

        // 最初の衝突、または今までより近い衝突を保存する
        if (!foundCollision ||
            currentHit.distance <
            hit.collision.distance)
        {
            foundCollision = true;

            hit.collision =
                currentHit;

            hit.colliderId =
                collider.id;
        }
    }

    for (const auto& collider : m_orientedBoxColliders)
    {
        if (collider.id == ignoredColliderId || !(collider.collisionMask & collisionMask)) continue;
        if (m_useSpatialQueries && !MayOverlap(queryBounds, collider.box)) continue;

        RaycastHit candidate{};
        if (Collision::SweepAabb(movingBox, displacement, collider.box, candidate) &&
            (!foundCollision || candidate.distance < hit.collision.distance))
        {
            foundCollision = true;
            hit.collision = candidate;
            hit.colliderId = collider.id;
        }
    }

    return foundCollision;
}

bool PhysicsWorld::ContainsCollider(
    ColliderId colliderId) const
{
    if (colliderId ==
        InvalidColliderId)
    {
        return false;
    }

    // AABB Colliderを検索
    for (const BoxCollider& collider :
        m_boxColliders)
    {
        if (collider.id ==
            colliderId)
        {
            return true;
        }
    }

    // OBB Colliderを検索
    for (const OrientedBoxCollider& collider :
        m_orientedBoxColliders)
    {
        if (collider.id ==
            colliderId)
        {
            return true;
        }
    }

    return false;
}

bool PhysicsWorld::GetAxisAlignedBox(
    ColliderId colliderId,
    AxisAlignedBoundingBox& box) const
{
    if (colliderId ==
        InvalidColliderId)
    {
        return false;
    }

    const auto it=std::lower_bound(m_boxColliders.begin(),m_boxColliders.end(),colliderId,
        [](const BoxCollider& c,ColliderId value){return c.id<value;});
    if(it!=m_boxColliders.end() && it->id==colliderId) { box=it->box;return true; }

    // 指定されたColliderが存在しないか、
    // OBB Colliderの場合
    return false;
}

bool PhysicsWorld::GetOrientedBox(ColliderId colliderId, OrientedBoundingBox& box) const
{
    const auto it = std::lower_bound(m_orientedBoxColliders.begin(), m_orientedBoxColliders.end(), colliderId,
        [](const OrientedBoxCollider& c, ColliderId value){ return c.id < value; });
    if (it == m_orientedBoxColliders.end() || it->id != colliderId) return false;
    box = it->box;
    return true;
}

bool PhysicsWorld::GetColliderCenter(
    ColliderId colliderId,
    DirectX::XMFLOAT3& center) const
{
    if (colliderId ==
        InvalidColliderId)
    {
        return false;
    }

    // AABBの中心位置を計算
    for (const BoxCollider& collider :
        m_boxColliders)
    {
        if (collider.id !=
            colliderId)
        {
            continue;
        }

        center.x =
            (collider.box.minimum.x +
                collider.box.maximum.x) *
            0.5f;

        center.y =
            (collider.box.minimum.y +
                collider.box.maximum.y) *
            0.5f;

        center.z =
            (collider.box.minimum.z +
                collider.box.maximum.z) *
            0.5f;

        return true;
    }

    // OBBは中心位置を直接持っている
    for (const OrientedBoxCollider& collider :
        m_orientedBoxColliders)
    {
        if (collider.id !=
            colliderId)
        {
            continue;
        }

        center =
            collider.box.center;

        return true;
    }

    return false;
}

bool PhysicsWorld::GetColliderOrientation(
    ColliderId colliderId,
    DirectX::XMFLOAT4& orientation) const
{
    if (colliderId ==
        InvalidColliderId)
    {
        return false;
    }

    // AABBは回転しないため単位Quaternionを返す
    for (const BoxCollider& collider :
        m_boxColliders)
    {
        if (collider.id !=
            colliderId)
        {
            continue;
        }

        orientation =
        {
            0.0f,
            0.0f,
            0.0f,
            1.0f
        };

        return true;
    }

    // OBBは自身の回転を返す
    for (const OrientedBoxCollider& collider :
        m_orientedBoxColliders)
    {
        if (collider.id !=
            colliderId)
        {
            continue;
        }

        orientation =
            collider.box.orientation;

        return true;
    }

    return false;
}

std::size_t
PhysicsWorld::GetColliderCount() const
{
    return
        m_boxColliders.size() +
        m_orientedBoxColliders.size();
}
namespace {
// Dense city blocks contain many narrow facade and roof colliders.
constexpr float GridCell=16.f;
std::uint64_t CellKey(int x,int z) { return (std::uint64_t(std::uint32_t(x))<<32)|std::uint32_t(z); }
bool CellRange(const AxisAlignedBoundingBox& b,int& x0,int& x1,int& z0,int& z1) {
    for(float v:{b.minimum.x,b.maximum.x,b.minimum.z,b.maximum.z})
        if(!std::isfinite(v) || std::abs(v)>1000000.f)return false;
    if(b.minimum.x>b.maximum.x || b.minimum.z>b.maximum.z)return false;
    // Include touching boundaries and floating point roundoff conservatively.
    x0=int(std::floor((b.minimum.x-.01f)/GridCell));x1=int(std::floor((b.maximum.x+.01f)/GridCell));
    z0=int(std::floor((b.minimum.z-.01f)/GridCell));z1=int(std::floor((b.maximum.z+.01f)/GridCell));return true;
}
}
ColliderId PhysicsWorld::AddStaticBox(const AxisAlignedBoundingBox& box,CollisionMask mask) {
    const auto id=AddBox(box,mask);if(id!=InvalidColliderId)m_boxColliders.back().isStatic=true;return id;
}
void PhysicsWorld::RebuildGrid() const {
    m_staticGrid.clear();m_globalBoxes.clear();
    for(std::size_t i=0;i<m_boxColliders.size();++i) {
        const auto& collider=m_boxColliders[i];int x0,x1,z0,z1;
        if(!collider.isStatic || !CellRange(collider.box,x0,x1,z0,z1) ||
            std::int64_t(x1-x0+1)*(z1-z0+1)>256) {m_globalBoxes.push_back(i);continue;}
        for(int x=x0;x<=x1;++x)for(int z=z0;z<=z1;++z)m_staticGrid[CellKey(x,z)].push_back(i);
    }
    m_gridDirty=false;
}
std::vector<std::size_t> PhysicsWorld::BoxCandidates(const AxisAlignedBoundingBox& bounds) const {
    std::vector<std::size_t> result;int x0,x1,z0,z1;
    ++m_queryStats.queries;m_queryStats.exhaustiveCandidates+=m_boxColliders.size();
    if(!m_useSpatialQueries || !CellRange(bounds,x0,x1,z0,z1) || std::int64_t(x1-x0+1)*(z1-z0+1)>4096) {
        result.resize(m_boxColliders.size());std::iota(result.begin(),result.end(),0);
    } else {
        if(m_gridDirty)RebuildGrid();result=m_globalBoxes;
        for(int x=x0;x<=x1;++x)for(int z=z0;z<=z1;++z) {
            const auto it=m_staticGrid.find(CellKey(x,z));
            if(it!=m_staticGrid.end())result.insert(result.end(),it->second.begin(),it->second.end());
        }
        std::sort(result.begin(),result.end());result.erase(std::unique(result.begin(),result.end()),result.end());
    }
    m_queryStats.candidates+=result.size();return result;
}
