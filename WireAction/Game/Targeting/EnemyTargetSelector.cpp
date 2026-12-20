#include "EnemyTargetSelector.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include "../../Engine/Graphics/Camera.h"

bool EnemyTargetSelector::FindBestTarget(
    const Camera& camera,
    const PhysicsWorld& physicsWorld,
    ColliderId ignoredColliderId,
    float maximumDistance,
    PhysicsRaycastHit& targetHit)
{
    targetHit = {};

    if (maximumDistance <= 0.0f)
    {
        ClearTarget();
        return false;
    }

    const DirectX::XMFLOAT3 cameraPosition =
        camera.GetPosition();

    const DirectX::XMFLOAT3 cameraForward =
        camera.GetForwardDirection();

    // カメラを中心とした敵の検索範囲
    const AxisAlignedBoundingBox searchBounds
    {
        DirectX::XMFLOAT3(
            cameraPosition.x -
                maximumDistance,

            cameraPosition.y -
                maximumDistance,

            cameraPosition.z -
                maximumDistance),

        DirectX::XMFLOAT3(
            cameraPosition.x +
                maximumDistance,

            cameraPosition.y +
                maximumDistance,

            cameraPosition.z +
                maximumDistance)
    };

    std::vector<ColliderId> enemyCandidates;

    physicsWorld.OverlapAabb(
        searchBounds,
        enemyCandidates,
        ignoredColliderId,
        ToCollisionMask(
            CollisionLayer::Enemy));

    if (enemyCandidates.empty())
    {
        ClearTarget();
        return false;
    }

    const DirectX::XMVECTOR forward =
        DirectX::XMVector3Normalize(
            DirectX::XMLoadFloat3(
                &cameraForward));

    // 新しく敵を選択するときの角度
    const float acquisitionMinimumDot =
        std::cos(
            DirectX::XMConvertToRadians(
                m_maximumAngleDegrees));

    // 一度選択した敵を維持するときの角度
    const float retentionMinimumDot =
        std::cos(
            DirectX::XMConvertToRadians(
                m_retentionAngleDegrees));

    float bestScore =
        (std::numeric_limits<float>::max)();

    ColliderId bestTargetId =
        InvalidColliderId;

    PhysicsRaycastHit bestTargetHit{};

    for (ColliderId candidateId :
    enemyCandidates)
    {
        DirectX::XMFLOAT3 candidateCenter{};

        if (!physicsWorld.GetColliderCenter(
            candidateId,
            candidateCenter))
        {
            continue;
        }

        const DirectX::XMVECTOR difference =
            DirectX::XMVectorSubtract(
                DirectX::XMLoadFloat3(
                    &candidateCenter),

                DirectX::XMLoadFloat3(
                    &cameraPosition));

        const float distance =
            DirectX::XMVectorGetX(
                DirectX::XMVector3Length(
                    difference));

        constexpr float epsilon =
            0.000001f;

        if (distance <= epsilon ||
            distance > maximumDistance)
        {
            continue;
        }

        const DirectX::XMVECTOR direction =
            DirectX::XMVector3Normalize(
                difference);

        const float directionDot =
            DirectX::XMVectorGetX(
                DirectX::XMVector3Dot(
                    forward,
                    direction));

        const bool isCurrentTarget =
            candidateId ==
            m_selectedTargetId;

        // 選択済みの敵には広い維持角度を使う
        const float requiredMinimumDot =
            isCurrentTarget
            ? retentionMinimumDot
            : acquisitionMinimumDot;

        if (directionDot <
            requiredMinimumDot)
        {
            continue;
        }

        DirectX::XMFLOAT3 rayDirection{};

        DirectX::XMStoreFloat3(
            &rayDirection,
            direction);

        const Ray visibilityRay
        {
            cameraPosition,
            rayDirection
        };

        PhysicsRaycastHit visibilityHit{};

        // 壁なども含めてRaycastし、
        // 敵が見えているか調べる
        if (!physicsWorld.Raycast(
            visibilityRay,
            distance + 0.01f,
            visibilityHit,
            ignoredColliderId,
            AllCollisionLayers))
        {
            continue;
        }

        // 敵より先に壁へ当たった場合は選ばない
        if (visibilityHit.colliderId !=
            candidateId)
        {
            continue;
        }

        const float anglePenalty =
            1.0f -
            directionDot;

        const float distancePenalty =
            distance /
            maximumDistance;

        float score =
            anglePenalty * 0.8f +
            distancePenalty * 0.2f;

        // 現在選択中の敵は少し有利にする
        if (isCurrentTarget)
        {
            score -=
                m_retentionScoreBonus;
        }

        if (bestTargetId ==
            InvalidColliderId ||
            score < bestScore)
        {
            bestScore = score;

            bestTargetId =
                candidateId;

            bestTargetHit =
                visibilityHit;
        }
    }

    if (bestTargetId ==
        InvalidColliderId)
    {
        ClearTarget();
        return false;
    }

    m_selectedTargetId =
        bestTargetId;

    targetHit =
        bestTargetHit;

    return true;
}

void EnemyTargetSelector::SetMaximumAngleDegrees(
    float maximumAngleDegrees)
{
    m_maximumAngleDegrees =
        (std::clamp)(
            maximumAngleDegrees,
            1.0f,
            89.0f);

    // 維持角度が新規選択角度より狭くならないようにする
    m_retentionAngleDegrees =
        (std::max)(
            m_retentionAngleDegrees,
            m_maximumAngleDegrees);
}

void EnemyTargetSelector::SetRetentionAngleDegrees(
    float retentionAngleDegrees)
{
    m_retentionAngleDegrees =
        (std::clamp)(
            retentionAngleDegrees,
            m_maximumAngleDegrees,
            89.0f);
}

void EnemyTargetSelector::ClearTarget()
{
    m_selectedTargetId =
        InvalidColliderId;
}

ColliderId
EnemyTargetSelector::GetSelectedTargetId() const
{
    return m_selectedTargetId;
}