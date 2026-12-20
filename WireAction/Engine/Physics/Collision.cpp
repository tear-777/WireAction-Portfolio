#include "Collision.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include <DirectXCollision.h>

#include "../Graphics/MeshData.h"

bool Collision::Intersects(
    const BoundingSphere& first,
    const BoundingSphere& second)
{
    const float differenceX =
        first.center.x -
        second.center.x;

    const float differenceY =
        first.center.y -
        second.center.y;

    const float differenceZ =
        first.center.z -
        second.center.z;

    const float distanceSquared =
        differenceX * differenceX +
        differenceY * differenceY +
        differenceZ * differenceZ;

    const float combinedRadius =
        first.radius +
        second.radius;

    return
        distanceSquared <=
        combinedRadius *
        combinedRadius;
}

bool Collision::Intersects(
    const AxisAlignedBoundingBox& first,
    const AxisAlignedBoundingBox& second)
{
    const bool overlapsX =
        first.minimum.x <=
        second.maximum.x &&
        first.maximum.x >=
        second.minimum.x;

    const bool overlapsY =
        first.minimum.y <=
        second.maximum.y &&
        first.maximum.y >=
        second.minimum.y;

    const bool overlapsZ =
        first.minimum.z <=
        second.maximum.z &&
        first.maximum.z >=
        second.minimum.z;

    return
        overlapsX &&
        overlapsY &&
        overlapsZ;
}

bool Collision::Intersects(
    const BoundingSphere& sphere,
    const AxisAlignedBoundingBox& box)
{
    const float closestX =
        std::clamp(
            sphere.center.x,
            box.minimum.x,
            box.maximum.x);

    const float closestY =
        std::clamp(
            sphere.center.y,
            box.minimum.y,
            box.maximum.y);

    const float closestZ =
        std::clamp(
            sphere.center.z,
            box.minimum.z,
            box.maximum.z);

    const float differenceX =
        sphere.center.x -
        closestX;

    const float differenceY =
        sphere.center.y -
        closestY;

    const float differenceZ =
        sphere.center.z -
        closestZ;

    const float distanceSquared =
        differenceX * differenceX +
        differenceY * differenceY +
        differenceZ * differenceZ;

    return
        distanceSquared <=
        sphere.radius *
        sphere.radius;
}

bool Collision::Intersects(
    const OrientedBoundingBox& first,
    const OrientedBoundingBox& second)
{
    if (first.extents.x < 0.0f ||
        first.extents.y < 0.0f ||
        first.extents.z < 0.0f ||
        second.extents.x < 0.0f ||
        second.extents.y < 0.0f ||
        second.extents.z < 0.0f)
    {
        return false;
    }

    DirectX::XMVECTOR firstOrientation =
        DirectX::XMLoadFloat4(
            &first.orientation);

    DirectX::XMVECTOR secondOrientation =
        DirectX::XMLoadFloat4(
            &second.orientation);

    constexpr float epsilon =
        0.000001f;

    const float firstLengthSquared =
        DirectX::XMVectorGetX(
            DirectX::XMVector4LengthSq(
                firstOrientation));

    const float secondLengthSquared =
        DirectX::XMVectorGetX(
            DirectX::XMVector4LengthSq(
                secondOrientation));

    if (firstLengthSquared <= epsilon ||
        secondLengthSquared <= epsilon)
    {
        return false;
    }

    firstOrientation =
        DirectX::XMQuaternionNormalize(
            firstOrientation);

    secondOrientation =
        DirectX::XMQuaternionNormalize(
            secondOrientation);

    DirectX::XMFLOAT4
        normalizedFirstOrientation{};

    DirectX::XMFLOAT4
        normalizedSecondOrientation{};

    DirectX::XMStoreFloat4(
        &normalizedFirstOrientation,
        firstOrientation);

    DirectX::XMStoreFloat4(
        &normalizedSecondOrientation,
        secondOrientation);

    const DirectX::BoundingOrientedBox firstBox
    {
        first.center,
        first.extents,
        normalizedFirstOrientation
    };

    const DirectX::BoundingOrientedBox secondBox
    {
        second.center,
        second.extents,
        normalizedSecondOrientation
    };

    return firstBox.Intersects(
        secondBox);
}

bool Collision::Contains(
    const AxisAlignedBoundingBox& box,
    const DirectX::XMFLOAT3& point)
{
    return
        point.x >= box.minimum.x &&
        point.x <= box.maximum.x &&

        point.y >= box.minimum.y &&
        point.y <= box.maximum.y &&

        point.z >= box.minimum.z &&
        point.z <= box.maximum.z;
}

bool Collision::Raycast(
    const Ray& ray,
    const AxisAlignedBoundingBox& box,
    float maximumDistance,
    RaycastHit& hit)
{
    hit = {};

    if (maximumDistance <= 0.0f)
    {
        return false;
    }

    const float directionLengthSquared =
        ray.direction.x *
        ray.direction.x +
        ray.direction.y *
        ray.direction.y +
        ray.direction.z *
        ray.direction.z;

    constexpr float epsilon =
        0.000001f;

    if (directionLengthSquared <=
        epsilon)
    {
        return false;
    }

    const float inverseLength =
        1.0f /
        std::sqrt(
            directionLengthSquared);

    const DirectX::XMFLOAT3 direction
    {
        ray.direction.x *
            inverseLength,

        ray.direction.y *
            inverseLength,

        ray.direction.z *
            inverseLength
    };

    float nearestDistance = 0.0f;
    float farthestDistance =
        maximumDistance;

    DirectX::XMFLOAT3 hitNormal
    {
        -direction.x,
        -direction.y,
        -direction.z
    };

    const auto testAxis =
        [&nearestDistance,
        &farthestDistance,
        &hitNormal,
        epsilon](
            float origin,
            float axisDirection,
            float minimum,
            float maximum,
            const DirectX::XMFLOAT3&
            minimumNormal,
            const DirectX::XMFLOAT3&
            maximumNormal)
        {
            if (std::abs(
                axisDirection) <=
                epsilon)
            {
                return
                    origin >= minimum &&
                    origin <= maximum;
            }

            const float inverseDirection =
                1.0f /
                axisDirection;

            float nearDistance =
                (minimum - origin) *
                inverseDirection;

            float farDistance =
                (maximum - origin) *
                inverseDirection;

            DirectX::XMFLOAT3 nearNormal =
                minimumNormal;

            if (nearDistance >
                farDistance)
            {
                std::swap(
                    nearDistance,
                    farDistance);

                nearNormal =
                    maximumNormal;
            }

            if (nearDistance >
                nearestDistance)
            {
                nearestDistance =
                    nearDistance;

                hitNormal =
                    nearNormal;
            }

            farthestDistance =
                (std::min)(
                    farthestDistance,
                    farDistance);

            return
                nearestDistance <=
                farthestDistance;
        };

    if (!testAxis(
        ray.origin.x,
        direction.x,
        box.minimum.x,
        box.maximum.x,
        DirectX::XMFLOAT3(
            -1.0f, 0.0f, 0.0f),
        DirectX::XMFLOAT3(
            1.0f, 0.0f, 0.0f)))
    {
        return false;
    }

    if (!testAxis(
        ray.origin.y,
        direction.y,
        box.minimum.y,
        box.maximum.y,
        DirectX::XMFLOAT3(
            0.0f, -1.0f, 0.0f),
        DirectX::XMFLOAT3(
            0.0f, 1.0f, 0.0f)))
    {
        return false;
    }

    if (!testAxis(
        ray.origin.z,
        direction.z,
        box.minimum.z,
        box.maximum.z,
        DirectX::XMFLOAT3(
            0.0f, 0.0f, -1.0f),
        DirectX::XMFLOAT3(
            0.0f, 0.0f, 1.0f)))
    {
        return false;
    }

    if (nearestDistance >
        maximumDistance)
    {
        return false;
    }

    hit.hit = true;
    hit.distance =
        nearestDistance;

    hit.normal =
        hitNormal;

    hit.point =
    {
        ray.origin.x +
            direction.x *
            nearestDistance,

        ray.origin.y +
            direction.y *
            nearestDistance,

        ray.origin.z +
            direction.z *
            nearestDistance
    };

    return true;
}

bool Collision::SweepAabb(
    const AxisAlignedBoundingBox& movingBox,
    const DirectX::XMFLOAT3& displacement,
    const AxisAlignedBoundingBox& staticBox,
    RaycastHit& hit)
{
    hit = {};

    // 移動するAABBの中心
    const DirectX::XMFLOAT3 movingCenter
    {
        (movingBox.minimum.x +
         movingBox.maximum.x) * 0.5f,

        (movingBox.minimum.y +
         movingBox.maximum.y) * 0.5f,

        (movingBox.minimum.z +
         movingBox.maximum.z) * 0.5f
    };

    // 移動するAABBの半分の大きさ
    const DirectX::XMFLOAT3 movingExtents
    {
        (movingBox.maximum.x -
         movingBox.minimum.x) * 0.5f,

        (movingBox.maximum.y -
         movingBox.minimum.y) * 0.5f,

        (movingBox.maximum.z -
         movingBox.minimum.z) * 0.5f
    };

    // 移動量の長さ
    const float displacementLengthSquared =
        displacement.x * displacement.x +
        displacement.y * displacement.y +
        displacement.z * displacement.z;

    constexpr float epsilon =
        0.000001f;

    // すでに重なっている場合
    DirectX::XMFLOAT3 minimumTranslation{};

    if (CalculateMinimumTranslation(
        movingBox,
        staticBox,
        minimumTranslation))
    {
        hit.hit = true;
        hit.distance = 0.0f;
        hit.point = movingCenter;

        const float translationLengthSquared =
            minimumTranslation.x *
            minimumTranslation.x +
            minimumTranslation.y *
            minimumTranslation.y +
            minimumTranslation.z *
            minimumTranslation.z;

        if (translationLengthSquared > epsilon)
        {
            const float inverseLength =
                1.0f /
                std::sqrt(
                    translationLengthSquared);

            hit.normal =
            {
                minimumTranslation.x *
                    inverseLength,

                minimumTranslation.y *
                    inverseLength,

                minimumTranslation.z *
                    inverseLength
            };
        }

        return true;
    }

    // 移動していなければ、これ以上判定できない
    if (displacementLengthSquared <= epsilon)
    {
        return false;
    }

    const float displacementLength =
        std::sqrt(
            displacementLengthSquared);

    // AABBを点として判定できるように、
    // 静止AABBを移動AABBの大きさだけ広げる
    const AxisAlignedBoundingBox expandedBox
    {
        DirectX::XMFLOAT3(
            staticBox.minimum.x -
                movingExtents.x,

            staticBox.minimum.y -
                movingExtents.y,

            staticBox.minimum.z -
                movingExtents.z),

        DirectX::XMFLOAT3(
            staticBox.maximum.x +
                movingExtents.x,

            staticBox.maximum.y +
                movingExtents.y,

            staticBox.maximum.z +
                movingExtents.z)
    };

    // -----------------------------------------
// 接触面から離れる移動を衝突扱いしない
// -----------------------------------------

    bool touchingBoundary = false;
    bool movingIntoBox = false;

    // expandedBoxの左面に接触
    if (std::abs(
        movingCenter.x -
        expandedBox.minimum.x) <=
        epsilon)
    {
        touchingBoundary = true;

        // 右方向ならBox内部へ向かっている
        if (displacement.x > epsilon)
        {
            movingIntoBox = true;
        }
    }

    // expandedBoxの右面に接触
    if (std::abs(
        movingCenter.x -
        expandedBox.maximum.x) <=
        epsilon)
    {
        touchingBoundary = true;

        // 左方向ならBox内部へ向かっている
        if (displacement.x < -epsilon)
        {
            movingIntoBox = true;
        }
    }

    // expandedBoxの下面に接触
    if (std::abs(
        movingCenter.y -
        expandedBox.minimum.y) <=
        epsilon)
    {
        touchingBoundary = true;

        // 上方向ならBox内部へ向かっている
        if (displacement.y > epsilon)
        {
            movingIntoBox = true;
        }
    }

    // expandedBoxの上面に接触
    if (std::abs(
        movingCenter.y -
        expandedBox.maximum.y) <=
        epsilon)
    {
        touchingBoundary = true;

        // 下方向ならBox内部へ向かっている
        if (displacement.y < -epsilon)
        {
            movingIntoBox = true;
        }
    }

    // expandedBoxの手前面に接触
    if (std::abs(
        movingCenter.z -
        expandedBox.minimum.z) <=
        epsilon)
    {
        touchingBoundary = true;

        // 奥方向ならBox内部へ向かっている
        if (displacement.z > epsilon)
        {
            movingIntoBox = true;
        }
    }

    // expandedBoxの奥面に接触
    if (std::abs(
        movingCenter.z -
        expandedBox.maximum.z) <=
        epsilon)
    {
        touchingBoundary = true;

        // 手前方向ならBox内部へ向かっている
        if (displacement.z < -epsilon)
        {
            movingIntoBox = true;
        }
    }

    // 表面に触れているだけで、内部へ向かっていなければ
    // 衝突として扱わない
    if (touchingBoundary &&
        !movingIntoBox)
    {
        return false;
    }

    const Ray movementRay
    {
        movingCenter,

        DirectX::XMFLOAT3(
            displacement.x /
                displacementLength,

            displacement.y /
                displacementLength,

            displacement.z /
                displacementLength)
    };

    RaycastHit centerHit{};

    if (!Raycast(
        movementRay,
        expandedBox,
        displacementLength,
        centerHit))
    {
        return false;
    }

    hit = centerHit;

    // Raycastで得られる位置はAABB中心の位置なので、
    // 移動するAABB表面の接触位置へ補正する
    hit.point.x -=
        hit.normal.x *
        movingExtents.x;

    hit.point.y -=
        hit.normal.y *
        movingExtents.y;

    hit.point.z -=
        hit.normal.z *
        movingExtents.z;

    return true;
}

bool Collision::SweepAabb(
    const AxisAlignedBoundingBox& movingBox,
    const DirectX::XMFLOAT3& displacement,
    const OrientedBoundingBox& obstacle,
    RaycastHit& hit,
    float* initialDepth)
{
    using namespace DirectX;
    hit = {};
    if (initialDepth) *initialDepth = 0.f;
    const auto q = XMLoadFloat4(&obstacle.orientation);
    if (XMVectorGetX(XMVector4LengthSq(q)) <= .000001f ||
        obstacle.extents.x < 0 || obstacle.extents.y < 0 || obstacle.extents.z < 0)
        return false;

    const auto minPoint = XMLoadFloat3(&movingBox.minimum);
    const auto half = XMVectorScale(XMLoadFloat3(&movingBox.maximum) - minPoint, .5f);
    const auto center = minPoint + half;
    const auto delta = center - XMLoadFloat3(&obstacle.center);
    const auto move = XMLoadFloat3(&displacement);
    const auto axes = XMMatrixRotationQuaternion(XMQuaternionNormalize(q));
    const auto world = XMMatrixIdentity();
    const auto& ext = obstacle.extents;

    // 連続SAT。両方の箱が各軸上で重なる時間を [0,1] に絞り込む。
    float enter = 0, exit = 1;
    float depth = (std::numeric_limits<float>::max)();
    XMVECTOR entryNormal = XMVectorZero(), separatingNormal = XMVectorZero();
    const auto dot = [](FXMVECTOR a, FXMVECTOR b) { return XMVectorGetX(XMVector3Dot(a,b)); };
    const auto clip = [&](FXMVECTOR axis)
    {
        const float radius = dot(half, XMVectorAbs(axis)) +
            ext.x*std::abs(dot(axes.r[0], axis)) +
            ext.y*std::abs(dot(axes.r[1], axis)) +
            ext.z*std::abs(dot(axes.r[2], axis));
        const float offset = dot(delta, axis);
        const float speed = dot(move, axis);
        const float overlap = radius - std::abs(offset);
        const float side = offset < 0.f ? -1.f : 1.f;
        // 接触面を滑る動き、離れる動きを止めない。
        constexpr float epsilon = 1e-6f;
        if (overlap <= epsilon && side*speed >= -epsilon) return false;
        if (overlap < depth)
        {
            depth = overlap;
            separatingNormal = axis * side;
        }
        if (std::abs(speed) <= epsilon) return true;
        const float facing = speed > 0.f ? -1.f : 1.f;
        const float nearTime = (facing * radius - offset) / speed;
        const float farTime = (-facing * radius - offset) / speed;
        if (nearTime > enter)
        {
            enter = nearTime;
            entryNormal = axis * facing;
        }
        exit = (std::min)(exit, farTime);
        return enter <= exit;
    };
    for (int i = 0; i < 3; ++i)
        if (!clip(world.r[i])) return false;
    if (!clip(axes.r[0]) || !clip(axes.r[2])) return false;

    // 水平旋回する船は上下軸を共有するため、必要な分離軸は5本。
    // 傾いたOBBだけは残りの面と辺の外積も調べる。
    if (obstacle.orientation.x != 0.f || obstacle.orientation.z != 0.f)
    {
        if (!clip(axes.r[1])) return false;
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
            {
                const auto axis = XMVector3Cross(world.r[i], axes.r[j]);
                if (dot(axis, axis) > 1e-12f && !clip(XMVector3Normalize(axis))) return false;
            }
    }
    if (initialDepth && enter == 0.f) *initialDepth = (std::max)(0.f, depth);
    hit.hit = true;
    hit.distance = enter * XMVectorGetX(XMVector3Length(move));
    const auto normal = enter > 0.f ? entryNormal : separatingNormal;
    XMStoreFloat3(&hit.normal, normal);
    const auto contact = center + move * enter;
    const auto face = XMVectorSelect(g_XMOne, g_XMNegativeOne, XMVectorLess(normal, XMVectorZero()));
    const auto tangent = XMVectorLess(XMVectorAbs(normal), XMVectorReplicate(1e-6f));
    XMStoreFloat3(&hit.point, XMVectorSelect(contact - face * half, contact, tangent));
    return true;
}

bool Collision::Raycast(
    const Ray& ray,
    const OrientedBoundingBox& box,
    float maximumDistance,
    RaycastHit& hit)
{
    hit = {};

    if (maximumDistance <= 0.0f)
    {
        return false;
    }

    if (box.extents.x < 0.0f ||
        box.extents.y < 0.0f ||
        box.extents.z < 0.0f)
    {
        return false;
    }

    const DirectX::XMVECTOR orientation =
        DirectX::XMLoadFloat4(
            &box.orientation);

    const float orientationLengthSquared =
        DirectX::XMVectorGetX(
            DirectX::XMVector4LengthSq(
                orientation));

    constexpr float epsilon =
        0.000001f;

    if (orientationLengthSquared <=
        epsilon)
    {
        return false;
    }

    const DirectX::XMVECTOR
        normalizedOrientation =
        DirectX::XMQuaternionNormalize(
            orientation);

    const DirectX::XMVECTOR
        inverseOrientation =
        DirectX::XMQuaternionInverse(
            normalizedOrientation);

    const DirectX::XMVECTOR boxCenter =
        DirectX::XMLoadFloat3(
            &box.center);

    const DirectX::XMVECTOR rayOrigin =
        DirectX::XMLoadFloat3(
            &ray.origin);

    const DirectX::XMVECTOR rayDirection =
        DirectX::XMLoadFloat3(
            &ray.direction);

    const DirectX::XMVECTOR
        relativeOrigin =
        DirectX::XMVectorSubtract(
            rayOrigin,
            boxCenter);

    const DirectX::XMVECTOR
        localOriginVector =
        DirectX::XMVector3Rotate(
            relativeOrigin,
            inverseOrientation);

    const DirectX::XMVECTOR
        localDirectionVector =
        DirectX::XMVector3Rotate(
            rayDirection,
            inverseOrientation);

    Ray localRay;

    DirectX::XMStoreFloat3(
        &localRay.origin,
        localOriginVector);

    DirectX::XMStoreFloat3(
        &localRay.direction,
        localDirectionVector);

    const AxisAlignedBoundingBox localBox
    {
        DirectX::XMFLOAT3(
            -box.extents.x,
            -box.extents.y,
            -box.extents.z),

        DirectX::XMFLOAT3(
             box.extents.x,
             box.extents.y,
             box.extents.z)
    };

    RaycastHit localHit;

    if (!Raycast(
        localRay,
        localBox,
        maximumDistance,
        localHit))
    {
        return false;
    }

    const DirectX::XMVECTOR
        localHitPoint =
        DirectX::XMLoadFloat3(
            &localHit.point);

    const DirectX::XMVECTOR
        rotatedHitPoint =
        DirectX::XMVector3Rotate(
            localHitPoint,
            normalizedOrientation);

    const DirectX::XMVECTOR
        worldHitPoint =
        DirectX::XMVectorAdd(
            rotatedHitPoint,
            boxCenter);

    const DirectX::XMVECTOR
        localHitNormal =
        DirectX::XMLoadFloat3(
            &localHit.normal);

    const DirectX::XMVECTOR
        worldHitNormal =
        DirectX::XMVector3Normalize(
            DirectX::XMVector3Rotate(
                localHitNormal,
                normalizedOrientation));

    hit.hit = true;
    hit.distance =
        localHit.distance;

    DirectX::XMStoreFloat3(
        &hit.point,
        worldHitPoint);

    DirectX::XMStoreFloat3(
        &hit.normal,
        worldHitNormal);

    return true;
}

bool Collision::CalculateBounds(
    const MeshData& meshData,
    AxisAlignedBoundingBox& bounds)
{
    if (meshData.vertices.empty())
    {
        return false;
    }

    const VertexPositionNormalTexture&
        firstVertex =
        meshData.vertices.front();

    DirectX::XMFLOAT3 minimum
    {
        firstVertex.x,
        firstVertex.y,
        firstVertex.z
    };

    DirectX::XMFLOAT3 maximum =
        minimum;

    for (const VertexPositionNormalTexture& vertex :
        meshData.vertices)
    {
        minimum.x =
            (std::min)(
                minimum.x,
                vertex.x);

        minimum.y =
            (std::min)(
                minimum.y,
                vertex.y);

        minimum.z =
            (std::min)(
                minimum.z,
                vertex.z);

        maximum.x =
            (std::max)(
                maximum.x,
                vertex.x);

        maximum.y =
            (std::max)(
                maximum.y,
                vertex.y);

        maximum.z =
            (std::max)(
                maximum.z,
                vertex.z);
    }

    bounds.minimum =
        minimum;

    bounds.maximum =
        maximum;

    return true;
}

bool Collision::CalculateOrientedBounds(
    const AxisAlignedBoundingBox& localBounds,
    const DirectX::XMMATRIX& world,
    OrientedBoundingBox& bounds)
{
    if (localBounds.minimum.x >
        localBounds.maximum.x ||
        localBounds.minimum.y >
        localBounds.maximum.y ||
        localBounds.minimum.z >
        localBounds.maximum.z)
    {
        return false;
    }

    DirectX::XMVECTOR scale;
    DirectX::XMVECTOR orientation;
    DirectX::XMVECTOR translation;

    if (!DirectX::XMMatrixDecompose(
        &scale,
        &orientation,
        &translation,
        world))
    {
        return false;
    }

    const DirectX::XMFLOAT3 localCenter
    {
        (
            localBounds.minimum.x +
            localBounds.maximum.x
        ) * 0.5f,

        (
            localBounds.minimum.y +
            localBounds.maximum.y
        ) * 0.5f,

        (
            localBounds.minimum.z +
            localBounds.maximum.z
        ) * 0.5f
    };

    const DirectX::XMFLOAT3 localExtents
    {
        (
            localBounds.maximum.x -
            localBounds.minimum.x
        ) * 0.5f,

        (
            localBounds.maximum.y -
            localBounds.minimum.y
        ) * 0.5f,

        (
            localBounds.maximum.z -
            localBounds.minimum.z
        ) * 0.5f
    };

    const DirectX::XMVECTOR
        localCenterVector =
        DirectX::XMLoadFloat3(
            &localCenter);

    const DirectX::XMVECTOR
        worldCenterVector =
        DirectX::XMVector3TransformCoord(
            localCenterVector,
            world);

    DirectX::XMStoreFloat3(
        &bounds.center,
        worldCenterVector);

    DirectX::XMFLOAT3 worldScale{};

    DirectX::XMStoreFloat3(
        &worldScale,
        scale);

    bounds.extents =
    {
        localExtents.x *
            std::abs(worldScale.x),

        localExtents.y *
            std::abs(worldScale.y),

        localExtents.z *
            std::abs(worldScale.z)
    };

    DirectX::XMStoreFloat4(
        &bounds.orientation,
        DirectX::XMQuaternionNormalize(
            orientation));

    return true;
}

bool Collision::CalculateMinimumTranslation(
    const AxisAlignedBoundingBox& first,
    const AxisAlignedBoundingBox& second,
    DirectX::XMFLOAT3& translation)
{
    translation =
    {
        0.0f,
        0.0f,
        0.0f
    };

    const float overlapX =
        (std::min)(
            first.maximum.x,
            second.maximum.x) -
        (std::max)(
            first.minimum.x,
            second.minimum.x);

    const float overlapY =
        (std::min)(
            first.maximum.y,
            second.maximum.y) -
        (std::max)(
            first.minimum.y,
            second.minimum.y);

    const float overlapZ =
        (std::min)(
            first.maximum.z,
            second.maximum.z) -
        (std::max)(
            first.minimum.z,
            second.minimum.z);

    if (overlapX <= 0.0f ||
        overlapY <= 0.0f ||
        overlapZ <= 0.0f)
    {
        return false;
    }

    const DirectX::XMFLOAT3 firstCenter
    {
        (
            first.minimum.x +
            first.maximum.x
        ) * 0.5f,

        (
            first.minimum.y +
            first.maximum.y
        ) * 0.5f,

        (
            first.minimum.z +
            first.maximum.z
        ) * 0.5f
    };

    const DirectX::XMFLOAT3 secondCenter
    {
        (
            second.minimum.x +
            second.maximum.x
        ) * 0.5f,

        (
            second.minimum.y +
            second.maximum.y
        ) * 0.5f,

        (
            second.minimum.z +
            second.maximum.z
        ) * 0.5f
    };

    if (overlapX <= overlapY &&
        overlapX <= overlapZ)
    {
        translation.x =
            firstCenter.x <
            secondCenter.x
            ? -overlapX
            : overlapX;

        return true;
    }

    if (overlapY <= overlapX &&
        overlapY <= overlapZ)
    {
        translation.y =
            firstCenter.y <
            secondCenter.y
            ? -overlapY
            : overlapY;

        return true;
    }

    translation.z =
        firstCenter.z <
        secondCenter.z
        ? -overlapZ
        : overlapZ;

    return true;
}
