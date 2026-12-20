#include "PhysicsMovementSolver.h"
#include "Collision.h"

#include <algorithm>
#include <cmath>

PhysicsMovementResult
PhysicsMovementSolver::MoveAndSlide(
    const PhysicsWorld& physicsWorld,
    const AxisAlignedBoundingBox& startingBox,
    const DirectX::XMFLOAT3& displacement,
    const DirectX::XMFLOAT3& velocity,
    ColliderId ignoredColliderId,
    CollisionMask collisionMask,
    int maximumCollisionCount,
    const WallSlideSettings* wallSlideSettings)
{
    PhysicsMovementResult result{};

    result.velocity =
        velocity;

    // 衝突解決回数が無効なら、
    // 判定せず要求された移動をそのまま返す
    if (maximumCollisionCount <= 0)
    {
        result.displacement =
            displacement;

        return result;
    }

    AxisAlignedBoundingBox sweepBox =
        startingBox;

    DirectX::XMFLOAT3 remainingDisplacement =
        displacement;

    // AABBを移動させる補助関数
    const auto translateSweepBox =
        [&sweepBox](
            const DirectX::XMFLOAT3& movement)
        {
            sweepBox.minimum.x +=
                movement.x;

            sweepBox.minimum.y +=
                movement.y;

            sweepBox.minimum.z +=
                movement.z;

            sweepBox.maximum.x +=
                movement.x;

            sweepBox.maximum.y +=
                movement.y;

            sweepBox.maximum.z +=
                movement.z;
        };

    constexpr float epsilon =
        0.000001f;

    constexpr float collisionPadding =
        0.001f;


    for (int collisionIndex = 0;
        collisionIndex <
        maximumCollisionCount;
        ++collisionIndex)
    {
        const float remainingLengthSquared =
            remainingDisplacement.x *
            remainingDisplacement.x +
            remainingDisplacement.y *
            remainingDisplacement.y +
            remainingDisplacement.z *
            remainingDisplacement.z;

        const float remainingLength =
            std::sqrt(
                remainingLengthSquared);
        const float inverseLength = remainingLengthSquared > epsilon ? 1.f / remainingLength : 0.f;

        const DirectX::XMFLOAT3 direction
        {
            remainingDisplacement.x * inverseLength,

            remainingDisplacement.y * inverseLength,

            remainingDisplacement.z * inverseLength
        };

        PhysicsSweepHit currentHit{};

        if (!physicsWorld.SweepAabb(
            sweepBox,
            remainingDisplacement,
            currentHit,
            ignoredColliderId,
            collisionMask))
        {
            if (inverseLength == 0.f) break;
            // 衝突がなければ残りをすべて移動
            result.displacement.x +=
                remainingDisplacement.x;

            result.displacement.y +=
                remainingDisplacement.y;

            result.displacement.z +=
                remainingDisplacement.z;

            translateSweepBox(
                remainingDisplacement);

            remainingDisplacement =
            {
                0.0f,
                0.0f,
                0.0f
            };

            break;
        }

        RaycastHit& collision =
            currentHit.collision;
        if (collision.distance == 0.f)
        {
            AxisAlignedBoundingBox obstacle{};
            DirectX::XMFLOAT3 separation{};
            bool penetrated = false;
            if (physicsWorld.GetAxisAlignedBox(currentHit.colliderId, obstacle))
            {
                penetrated = Collision::CalculateMinimumTranslation(sweepBox, obstacle, separation);
                if (penetrated)
                {
                    const float depth = std::abs(separation.x) + std::abs(separation.y) + std::abs(separation.z);
                    collision.normal = {separation.x / depth, separation.y / depth, separation.z / depth};
                }
            }
            else
            {
                // 船が進んでプレイヤーと重なった場合は、回転した面に沿って押し戻す。
                OrientedBoundingBox oriented{};
                float depth = 0.f;
                RaycastHit overlap{};
                if (physicsWorld.GetOrientedBox(currentHit.colliderId, oriented) &&
                    Collision::SweepAabb(sweepBox, {}, oriented, overlap, &depth) && depth > 0.f)
                {
                    penetrated = true;
                    collision.normal = overlap.normal;
                    separation = {depth * overlap.normal.x, depth * overlap.normal.y, depth * overlap.normal.z};
                }
            }
            if (penetrated)
            {
                separation.x += collision.normal.x * collisionPadding;
                separation.y += collision.normal.y * collisionPadding;
                separation.z += collision.normal.z * collisionPadding;
                translateSweepBox(separation);
                result.displacement.x += separation.x;
                result.displacement.y += separation.y;
                result.displacement.z += separation.z;
            }
        }

        // 床・天井は既存の判定を維持し、ほぼ垂直な壁だけを対象にする。
        const bool isWall = std::abs(collision.normal.y) < 0.5f;
        const DirectX::XMVECTOR normal = DirectX::XMLoadFloat3(&collision.normal);
        const DirectX::XMVECTOR incomingVelocity = DirectX::XMLoadFloat3(&result.velocity);
        const float inwardVelocity = DirectX::XMVectorGetX(
            DirectX::XMVector3Dot(incomingVelocity, normal));
        const float incomingSpeed = DirectX::XMVectorGetX(
            DirectX::XMVectorSqrt(DirectX::XMVector3LengthSq(incomingVelocity)));
        const float impactDot = incomingSpeed > epsilon ?
            std::clamp(-inwardVelocity / incomingSpeed, 0.0f, 1.0f) : 0.0f;
        const float frontalThreshold = wallSlideSettings != nullptr ?
            wallSlideSettings->frontalImpactThreshold : 0.7f;
        const bool obliqueImpact = isWall && inwardVelocity < 0.0f &&
            impactDot < frontalThreshold;
        // 補正前の速度で記録する。角の2枚目への正面衝突も見落とさない。
        if (wallSlideSettings != nullptr && !result.hardWallImpact && isWall &&
            inwardVelocity < 0.0f && impactDot >= frontalThreshold &&
            incomingSpeed >= wallSlideSettings->minimumHardImpactSpeed)
        {
            result.hardWallImpact = true;
            result.hardWallNormal = collision.normal;
        }
        const bool applyWallSlide = wallSlideSettings != nullptr && obliqueImpact &&
            incomingSpeed >= wallSlideSettings->minimumSpeed;

        if (isWall && !result.hitWall)
        {
            result.wallImpactDot = impactDot;
            result.wallObliqueImpact = obliqueImpact;
        }

        const float padding = (applyWallSlide || result.hardWallImpact) ?
            (std::max)(collisionPadding, wallSlideSettings->separationPadding) :
            collisionPadding;

        result.collided = true;
        result.colliderId =
            currentHit.colliderId;

        // 衝突地点の少し手前まで移動する
        const float allowedDistance =
            (std::max)(
                collision.distance -
                padding,
                0.0f);

        const DirectX::XMFLOAT3
            movementToCollision
        {
            direction.x *
                allowedDistance,

            direction.y *
                allowedDistance,

            direction.z *
                allowedDistance
        };

        result.displacement.x +=
            movementToCollision.x;

        result.displacement.y +=
            movementToCollision.y;

        result.displacement.z +=
            movementToCollision.z;

        translateSweepBox(
            movementToCollision);

        // 衝突地点までに使った移動量を引く
        const float consumedDistance =
            (std::min)(
                collision.distance,
                remainingLength);


        remainingDisplacement.x -=
            direction.x *
            consumedDistance;

        remainingDisplacement.y -=
            direction.y *
            consumedDistance;

        remainingDisplacement.z -=
            direction.z *
            consumedDistance;

        // 壁内部へ向かう成分だけを除去する。外向きの速度はそのまま残す。
        DirectX::XMVECTOR remainingVector =
            DirectX::XMLoadFloat3(&remainingDisplacement);
        const float remainingAlongNormal = DirectX::XMVectorGetX(
            DirectX::XMVector3Dot(remainingVector, normal));
        if (remainingAlongNormal < 0.0f)
        {
            remainingVector = DirectX::XMVectorSubtract(
                remainingVector, DirectX::XMVectorScale(normal, remainingAlongNormal));
        }

        DirectX::XMVECTOR correctedVelocity = incomingVelocity;
        if (inwardVelocity < 0.0f)
        {
            correctedVelocity = DirectX::XMVectorSubtract(
                correctedVelocity, DirectX::XMVectorScale(normal, inwardVelocity));
        }

        if (applyWallSlide)
        {
            // 接線速度と衝突後の移動量に同じ保持率を使う。
            // 同一更新の複数接触や継続接触では、保持率を重ね掛けしない。
            if (wallSlideSettings->applyImpactRetention && !result.wallSlideApplied)
            {
                const float retention = std::clamp(
                    wallSlideSettings->speedRetention, 0.0f, 1.0f);
                correctedVelocity = DirectX::XMVectorScale(correctedVelocity, retention);
                remainingVector = DirectX::XMVectorScale(remainingVector, retention);
            }
            result.wallSlideApplied = true;
        }

        DirectX::XMStoreFloat3(&remainingDisplacement, remainingVector);
        DirectX::XMStoreFloat3(&result.velocity, correctedVelocity);

        // 最初の壁の情報を保存する。続く衝突も同じループで解決するため、
        // 角で別の壁へ向かう速度を後から復元しない。
        if (isWall &&
            !result.hitWall)
        {
            // 最初に衝突した壁を保存する
            result.hitWall =
                true;

            result.wallNormal =
                collision.normal;

            result.wallColliderId =
                currentHit.colliderId;
        }

        // 上向きの面に接触した場合は接地
        if (collision.normal.y > 0.5f)
        {
            result.grounded = true;
        }

        // 上向きの面に接触した場合は接地
        if (collision.normal.y > 0.5f)
        {
            result.grounded = true;
        }
    }

    return result;
}
