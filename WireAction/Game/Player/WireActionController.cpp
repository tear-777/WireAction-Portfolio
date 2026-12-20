#include "WireActionController.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <DirectXMath.h>
#include <limits>
#include <Windows.h>

#include "../../Engine/Graphics/Camera.h"
#include "../../Engine/Input/Input.h"
#include "../../Engine/Physics/Rigidbody.h"
#include "../../Engine/Scene/Transform.h"

bool WireActionController::FindBestAnchor(
    const Camera& camera,
    const DirectX::XMFLOAT3& playerPosition,
    const DirectX::XMFLOAT3& preferredDirection,
    const PhysicsWorld& physicsWorld,
    ColliderId ignoredColliderId,
    CollisionMask collisionMask,
    PhysicsRaycastHit& bestHit) const
{
    // カメラを基準とした3方向
    const DirectX::XMFLOAT3 forwardDirection =
        camera.GetForwardDirection();

    const DirectX::XMFLOAT3 rightDirection =
        camera.GetRightDirection();

    const DirectX::XMFLOAT3 upDirection =
        camera.GetUpDirection();

    const DirectX::XMVECTOR forward =
        DirectX::XMLoadFloat3(
            &forwardDirection);

    const DirectX::XMVECTOR right =
        DirectX::XMLoadFloat3(
            &rightDirection);

    const DirectX::XMVECTOR up =
        DirectX::XMLoadFloat3(
            &upDirection);

    // 正面を最初にし、その後で周囲16方向を調べる
    const std::array<DirectX::XMFLOAT2, 16>
        searchOffsets
    {
        // 中央
        DirectX::XMFLOAT2(
            0.0f,
            0.0f),

            // 左右
            DirectX::XMFLOAT2(
                -1.0f,
                0.0f),

            DirectX::XMFLOAT2(
                1.0f,
                0.0f),

            // 上下
            DirectX::XMFLOAT2(
                0.0f,
                1.0f),

            DirectX::XMFLOAT2(
                0.0f,
                -1.0f),

            // 斜め
            DirectX::XMFLOAT2(
                -1.0f,
                1.0f),

            DirectX::XMFLOAT2(
                1.0f,
                1.0f),

            DirectX::XMFLOAT2(
                -1.0f,
                -1.0f),

            DirectX::XMFLOAT2(
                1.0f,
                -1.0f),

            // 壁際から上へ脱出する候補
            DirectX::XMFLOAT2(
                0.0f,
                2.0f),

            DirectX::XMFLOAT2(
                -1.0f,
                2.0f),

            DirectX::XMFLOAT2(
                1.0f,
                2.0f),

            // -----------------------------------------
            // 建物より上にいる場合の屋上候補
            // -----------------------------------------

            // 中央下
            DirectX::XMFLOAT2(
                0.0f,
                -2.0f),

            // 左下・右下
            DirectX::XMFLOAT2(
                -1.0f,
                -2.0f),

            DirectX::XMFLOAT2(
                1.0f,
                -2.0f),

            // さらに下方向
            DirectX::XMFLOAT2(
                0.0f,
                -3.0f)
    };

    bool foundAnchor = false;

    float bestScore =
        (std::numeric_limits<float>::max)();

    // 正面候補がないときは、視線の上下に依存しないプレイヤー基準の前方半円を補助探索。
    DirectX::XMVECTOR horizontalForward = DirectX::XMVectorSetY(
        DirectX::XMLoadFloat3(&preferredDirection), 0.0f);
    if (DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(horizontalForward)) < 0.000001f)
        horizontalForward = DirectX::XMVectorSet(0, 0, 1, 0);
    horizontalForward = DirectX::XMVector3Normalize(horizontalForward);
    const DirectX::XMVECTOR horizontalRight = DirectX::XMVector3Cross(
        DirectX::XMVectorSet(0, 1, 0, 0), horizontalForward);
    constexpr std::array<float, 7> angles = { 0, -30, 30, -60, 60, -90, 90 };
    constexpr std::array<float, 3> slopes = { 0, 0.5f, -0.5f };
    const size_t primaryCount = searchOffsets.size();
    for (size_t index = 0; index < primaryCount + angles.size() * slopes.size(); ++index)
    {
        if (index == primaryCount && foundAnchor && DirectX::XMVectorGetX(
            DirectX::XMVector3LengthSq(DirectX::XMLoadFloat3(&m_traversalVelocity))) <= 64.0f) break;
        const bool supplemental = index >= primaryCount;
        DirectX::XMFLOAT2 offset{};
        DirectX::XMVECTOR searchDirection;
        if (!supplemental)
        {
            offset = searchOffsets[index];
            searchDirection = DirectX::XMVectorAdd(forward, DirectX::XMVectorScale(
                right, m_autoAimHorizontalBias + offset.x * m_autoAimSpread));
            searchDirection = DirectX::XMVectorAdd(searchDirection,
                DirectX::XMVectorScale(up, offset.y * m_autoAimSpread));
        }
        else
        {
            const size_t sample = index - primaryCount;
            const float angle = angles[sample % angles.size()];
            const float radians = DirectX::XMConvertToRadians(angle);
            offset = { angle / 90.0f, slopes[sample / angles.size()] };
            searchDirection = DirectX::XMVectorAdd(
                DirectX::XMVectorScale(horizontalForward, std::cos(radians)),
                DirectX::XMVectorScale(horizontalRight, std::sin(radians)));
            searchDirection = DirectX::XMVectorSetY(searchDirection, offset.y);
        }
        searchDirection = DirectX::XMVector3Normalize(searchDirection);
        DirectX::XMFLOAT3 rayDirection{};
        DirectX::XMStoreFloat3(&rayDirection, searchDirection);
        const Ray searchRay { supplemental ? playerPosition : camera.GetPosition(), rayDirection };

        PhysicsRaycastHit candidateHit{};

        if (!physicsWorld.Raycast(
            searchRay,
            m_maximumDistance,
            candidateHit,
            ignoredColliderId,
            collisionMask))
        {
            continue;
        }

        // -----------------------------------------
        // プレイヤーに近すぎる接続地点を除外
        // -----------------------------------------

        // 元々レイが命中したColliderを保存
        const ColliderId candidateColliderId =
            candidateHit.colliderId;

        // 自動切り替え直後に同じ建物へ再接続することを防ぐ
        if (m_sameAnchorCooldownRemaining >
            0.0f &&
            candidateColliderId ==
            m_lastDetachedColliderId)
        {
            continue;
        }

        // -----------------------------------------
        // 建物壁面の接続位置をプレイヤーの高度基準で補正
        // -----------------------------------------

        const bool hitVerticalWall =
            std::abs(
                candidateHit.collision.normal.y) <
            0.5f;

        if (hitVerticalWall)
        {
            AxisAlignedBoundingBox candidateBounds{};

            if (physicsWorld.GetAxisAlignedBox(
                candidateColliderId,
                candidateBounds))
            {
                // 現在高度から調整可能な高さだけ上を狙い、建物の上下端に収める。
                // 薄い建物では余白を半分の高さまで縮め、clampの上下限を保つ。
                const float wallHeight = (std::max)(
                    0.0f, candidateBounds.maximum.y - candidateBounds.minimum.y);
                const float edgePadding = (std::min)(0.5f, wallHeight * 0.5f);
                // Explicit up/down aiming keeps the ray's hit height. Near-level
                // aiming retains the configurable lift for convenient traversal.
                const float correctedHeight = m_swingSearch ?
                    (std::max)(candidateHit.collision.point.y, playerPosition.y + 18.f) :
                    std::abs(forwardDirection.y) > 0.12f ?
                    candidateHit.collision.point.y : playerPosition.y + m_anchorHeightOffset;

                candidateHit.collision.point.y =
                    std::clamp(
                        correctedHeight + m_shotHeightBoost,
                        candidateBounds.minimum.y + edgePadding,
                        candidateBounds.maximum.y - edgePadding);
            }
        }

        // -----------------------------------------
        // 補正後の接続地点への方向を計算
        // -----------------------------------------

        const DirectX::XMFLOAT3 connectionOrigin = playerPosition;

        const DirectX::XMVECTOR visibilityOffset =
            DirectX::XMVectorSubtract(
                DirectX::XMLoadFloat3(&candidateHit.collision.point),
                DirectX::XMLoadFloat3(&connectionOrigin));

        const float visibilityDistanceSquared =
            DirectX::XMVectorGetX(
                DirectX::XMVector3LengthSq(visibilityOffset));

        constexpr float visibilityEpsilon =
            0.000001f;

        if (visibilityDistanceSquared <=
            visibilityEpsilon)
        {
            continue;
        }

        const float visibilityDistance =
            DirectX::XMVectorGetX(
                DirectX::XMVectorSqrt(
                    DirectX::XMVectorReplicate(visibilityDistanceSquared)));

        if (visibilityDistance >
            m_maximumDistance)
        {
            continue;
        }

        const float inverseVisibilityDistance =
            1.0f /
            visibilityDistance;

        DirectX::XMFLOAT3 visibilityDirection{};

        DirectX::XMStoreFloat3(
            &visibilityDirection,
            DirectX::XMVectorScale(
                visibilityOffset,
                inverseVisibilityDistance));

        const Ray visibilityRay
        {
            connectionOrigin,
            visibilityDirection
        };

        // -----------------------------------------
        // 補正後の接続地点までの遮蔽物を確認
        // -----------------------------------------

        PhysicsRaycastHit visibilityHit{};

        if (!physicsWorld.Raycast(
            visibilityRay,
            visibilityDistance +
            0.01f,
            visibilityHit,
            ignoredColliderId,
            AllCollisionLayers))
        {
            continue;
        }

        // 補正地点へ向かう途中で別のColliderへ当たった場合は接続候補にしない
        if (visibilityHit.colliderId !=
            candidateColliderId)
        {
            continue;
        }

        // レイで実際に確認できた地点を採用する
        candidateHit =
            visibilityHit;

        // -----------------------------------------
        // プレイヤーに近すぎる接続地点を除外
        // -----------------------------------------

        const DirectX::XMVECTOR difference =
            DirectX::XMVectorSubtract(
                DirectX::XMLoadFloat3(&candidateHit.collision.point),
                DirectX::XMLoadFloat3(&playerPosition));

        const float attachmentDistanceSquared =
            DirectX::XMVectorGetX(
                DirectX::XMVector3LengthSq(difference));

        const float minimumDistanceSquared =
            m_minimumAttachmentDistance *
            m_minimumAttachmentDistance;

        if (attachmentDistanceSquared <
            minimumDistanceSquared)
        {
            continue;
        }

        // 左右のワイヤーが同じ壁の同一点付近へ重なるのを防ぐ。
        // Colliderは比較しないため、十分に離れていれば同じ壁へ2本とも接続できる。
        if (m_hasPairedAnchorConstraint)
        {
            const DirectX::XMVECTOR pairedDifference =
                DirectX::XMVectorSubtract(
                    DirectX::XMLoadFloat3(&candidateHit.collision.point),
                    DirectX::XMLoadFloat3(&m_pairedAnchorPoint));
            const float pairedDistanceSquared = DirectX::XMVectorGetX(
                DirectX::XMVector3LengthSq(pairedDifference));
            const float minimumSeparationSquared =
                m_minimumPairedAnchorSeparation * m_minimumPairedAnchorSeparation;
            if (pairedDistanceSquared < minimumSeparationSquared)
            {
                continue;
            }
        }

        // -----------------------------------------
        // アンカー候補の採点
        // -----------------------------------------

        const float attachmentDistance =
            DirectX::XMVectorGetX(
                DirectX::XMVectorSqrt(
                    DirectX::XMVectorReplicate(attachmentDistanceSquared)));

        // カメラ中央から離れた候補への減点
        const float offsetAmount =
            std::abs(offset.x) +
            std::abs(offset.y);

        const float centerPenalty =
            offsetAmount * 5.0f +
            ((supplemental && offset.x * m_autoAimHorizontalBias < 0.0f) ? 20.0f : 0.0f);

        // -----------------------------------------
        // WASD入力方向との一致度
        // -----------------------------------------

        float directionPenalty =
            0.0f;
        float sidePenalty = 0.0f;

        const DirectX::XMVECTOR horizontalDifference =
            DirectX::XMVectorSetY(
                difference,
                0.0f);

        const float horizontalCandidateLength =
            DirectX::XMVectorGetX(
                DirectX::XMVector3Length(horizontalDifference));

        if (horizontalCandidateLength >
            0.000001f)
        {
            const DirectX::XMVECTOR candidateDirection =
                DirectX::XMVectorDivide(
                    horizontalDifference,
                    DirectX::XMVectorReplicate(horizontalCandidateLength));

            const float directionDot =
                std::clamp(
                    DirectX::XMVectorGetX(
                        DirectX::XMVector3Dot(
                            candidateDirection,
                            DirectX::XMVectorSetY(
                                DirectX::XMLoadFloat3(&preferredDirection),
                                0.0f))),
                    -1.0f,
                    1.0f);

            // 入力方向の正面なら0、真横なら18、後方なら最大36の減点
            directionPenalty =
                (1.0f -
                    directionDot) *
                80.0f;

            // 仮想的な進行方向を中心として、左ワイヤーは左側、右ワイヤーは右側を優先する。
            // 正しい側に候補がない場合も接続できるよう、除外ではなく採点だけに留める。
            if (std::abs(m_autoAimHorizontalBias) > 0.0001f)
            {
                const float sideDot = DirectX::XMVectorGetX(
                    DirectX::XMVector3Dot(candidateDirection, horizontalRight));
                const float desiredSide = m_autoAimHorizontalBias < 0.0f ? -1.0f : 1.0f;
                const float sideAlignment = std::clamp(sideDot * desiredSide, -1.0f, 1.0f);
                sidePenalty = (1.0f - sideAlignment) * 8.0f;
            }
        }

        // -----------------------------------------
        // 少し高いアンカーを優先
        // -----------------------------------------

        const float upwardHeight =
            (std::max)(
                DirectX::XMVectorGetY(difference),
                0.0f);

        const float heightBonus =
            (std::min)(
                upwardHeight,
                12.0f) *
                (m_heightBonusWeight + (m_shotHeightBoost > 0 ? 0.35f : 0.0f));

        // Prefer anchors that remain useful after a short interval of travel.
        // This is a score, not an exclusion: manual turns and wall escape can
        // still choose a side/rear anchor when no forward anchor is reachable.
        const auto travel = DirectX::XMLoadFloat3(&m_traversalVelocity);
        const float travelSpeed = DirectX::XMVectorGetX(DirectX::XMVector3Length(travel));
        float travelPenalty = 0.0f;
        if (travelSpeed > 0.001f)
        {
            const auto travelDirection = DirectX::XMVectorScale(travel, 1.0f / travelSpeed);
            const auto futureOffset = DirectX::XMVectorSubtract(difference,
                DirectX::XMVectorScale(travelDirection, (std::min)(travelSpeed * 0.25f, 12.0f)));
            const float futureDistance = DirectX::XMVectorGetX(DirectX::XMVector3Length(futureOffset));
            const float futureDot = futureDistance > 0.001f ? DirectX::XMVectorGetX(
                DirectX::XMVector3Dot(travelDirection,
                    DirectX::XMVectorScale(futureOffset, 1.0f / futureDistance))) : -1.0f;
            const float weight = std::clamp((travelSpeed - 8.0f) / 22.0f, 0.0f, 1.0f);
            const float intentAlignment = std::clamp(DirectX::XMVectorGetX(DirectX::XMVector3Dot(
                travelDirection, DirectX::XMLoadFloat3(&preferredDirection))), 0.0f, 1.0f);
            travelPenalty = weight * intentAlignment * (8.0f * (1.0f - futureDot) +
                12.0f * (std::max)(-futureDot, 0.0f));
        }

        // 点数が低い候補を優先する
        const float score =
            attachmentDistance * 0.25f +
            centerPenalty +
            directionPenalty + sidePenalty + travelPenalty -
            heightBonus;

        if (!foundAnchor ||
            score < bestScore)
        {
            foundAnchor = true;
            bestScore = score;
            bestHit = candidateHit;
        }
    }

    return foundAnchor;
}



void WireActionController::UpdateInput(const Input& input, const Camera& camera,
    const DirectX::XMFLOAT3& playerPosition, const PhysicsWorld& physicsWorld, ColliderId ignoredColliderId)
{
    UpdateInput(input, camera, playerPosition, physicsWorld, ignoredColliderId, nullptr);
}

void WireActionController::UpdateInput(
    const Input& input,
    const Camera& camera,
    const DirectX::XMFLOAT3& playerPosition,
    const PhysicsWorld& physicsWorld,
    ColliderId ignoredColliderId,
    const PhysicsRaycastHit* manualCandidate, ManualShot request)
{
    // 接続先Colliderの現在位置にアンカーを追従させる
    if (m_attached)
    {
        DirectX::XMFLOAT3 colliderCenter{};
        DirectX::XMFLOAT4 colliderOrientation{};

        const bool foundCenter =
            physicsWorld.GetColliderCenter(
                m_anchorColliderId,
                colliderCenter);

        const bool foundOrientation =
            physicsWorld.GetColliderOrientation(
                m_anchorColliderId,
                colliderOrientation);

        if (foundCenter &&
            foundOrientation)
        {
            const DirectX::XMVECTOR orientation =
                DirectX::XMQuaternionNormalize(
                    DirectX::XMLoadFloat4(
                        &colliderOrientation));

            const DirectX::XMVECTOR localOffset =
                DirectX::XMLoadFloat3(
                    &m_anchorOffset);

            // ローカル相対位置を現在の回転で回す
            const DirectX::XMVECTOR worldOffset =
                DirectX::XMVector3Rotate(
                    localOffset,
                    orientation);

            DirectX::XMStoreFloat3(
                &m_anchorPoint,
                DirectX::XMVectorAdd(
                    DirectX::XMLoadFloat3(&colliderCenter),
                    worldOffset));
        }
        else
        {
            // 接続先が削除された場合
            Detach();
        }

    }

    // -----------------------------------------
    // 接続中のワイヤーと障害物を確認
    // -----------------------------------------

    if (m_attached)
    {
        const DirectX::XMVECTOR difference =
            DirectX::XMVectorSubtract(
                DirectX::XMLoadFloat3(&m_anchorPoint),
                DirectX::XMLoadFloat3(&playerPosition));

        const float distanceSquared =
            DirectX::XMVectorGetX(
                DirectX::XMVector3LengthSq(difference));

        constexpr float epsilon =
            0.000001f;

        if (distanceSquared > epsilon)
        {
            const float distance =
                DirectX::XMVectorGetX(
                    DirectX::XMVectorSqrt(
                        DirectX::XMVectorReplicate(distanceSquared)));

            const float inverseDistance =
                1.0f /
                distance;

            DirectX::XMFLOAT3 connectionDirection{};

            DirectX::XMStoreFloat3(
                &connectionDirection,
                DirectX::XMVectorScale(
                    difference,
                    inverseDistance));

            const Ray connectionRay
            {
                playerPosition,
                connectionDirection
            };

            PhysicsRaycastHit connectionHit{};

            const bool foundCollision =
                physicsWorld.Raycast(
                    connectionRay,
                    distance +
                    0.01f,
                    connectionHit,
                    ignoredColliderId,
                    AllCollisionLayers);

            // 最初に当たったColliderが接続先と違う場合、ワイヤーの途中に壁などが入っている
            if ((!manualCandidate && !foundCollision) ||
                (foundCollision && connectionHit.colliderId != m_anchorColliderId) ||
                (!manualCandidate && m_swingSearch && foundCollision && DirectX::XMVectorGetX(DirectX::XMVector3Length(
                    DirectX::XMVectorSubtract(DirectX::XMLoadFloat3(&connectionHit.collision.point),
                        DirectX::XMLoadFloat3(&m_anchorPoint)))) > .15f))
            {
                Detach();
            }
        }
    }

    // -----------------------------------------
    // WASDから次に進みたい方向を作る
    // -----------------------------------------

    // W/S controls vertical flight, never backward anchor selection.
    const float forwardInput = 1.0f;

    const float rightInput = input.GetMoveX();


    DirectX::XMFLOAT3 cameraForward =
        camera.GetForwardDirection();

    DirectX::XMFLOAT3 cameraRight =
        camera.GetRightDirection();

    // アンカー選択方向は水平方向だけを使う
    cameraForward.y =
        0.0f;

    cameraRight.y =
        0.0f;

    DirectX::XMVECTOR cameraForwardVector =
        DirectX::XMLoadFloat3(&cameraForward);

    DirectX::XMVECTOR cameraRightVector =
        DirectX::XMLoadFloat3(&cameraRight);

    const float cameraForwardLength =
        DirectX::XMVectorGetX(
            DirectX::XMVector3Length(cameraForwardVector));

    const float cameraRightLength =
        DirectX::XMVectorGetX(
            DirectX::XMVector3Length(cameraRightVector));

    constexpr float directionEpsilon =
        0.000001f;

    if (cameraForwardLength >
        directionEpsilon)
    {
        cameraForwardVector =
            DirectX::XMVectorDivide(
                cameraForwardVector,
                DirectX::XMVectorReplicate(cameraForwardLength));
    }

    if (cameraRightLength >
        directionEpsilon)
    {
        cameraRightVector =
            DirectX::XMVectorDivide(
                cameraRightVector,
                DirectX::XMVectorReplicate(cameraRightLength));
    }

    DirectX::XMVECTOR preferredDirectionVector =
        DirectX::XMVectorSetY(
            DirectX::XMVectorAdd(
                DirectX::XMVectorScale(
                    cameraForwardVector,
                    forwardInput),
                DirectX::XMVectorScale(
                    cameraRightVector,
                    rightInput * 0.57735027f)),
            0.0f);

    const float preferredDirectionLength =
        DirectX::XMVectorGetX(
            DirectX::XMVector3Length(preferredDirectionVector));

    // 入力がない場合はカメラ正面を優先する
    if (preferredDirectionLength <=
        directionEpsilon)
    {
        preferredDirectionVector =
            cameraForwardVector;
    }
    else
    {
        preferredDirectionVector =
            DirectX::XMVectorDivide(
                preferredDirectionVector,
                DirectX::XMVectorReplicate(preferredDirectionLength));
    }

    DirectX::XMFLOAT3 preferredDirection{};

    DirectX::XMStoreFloat3(
        &preferredDirection,
        preferredDirectionVector);

    // -----------------------------------------
    // 射出前の接続候補を毎フレーム探索
    // -----------------------------------------

    PhysicsRaycastHit targetCandidate{};

    m_hasTargetCandidate = false;
    m_targetCandidateIsEnemy = false;

    if (manualCandidate)
    {
        // Release the old wire before publishing this frame's independent preview.
        if (m_attached && !input.IsKeyDown(m_fireKey)) Detach();
        if (request == ManualShot::Transfer && m_attached && manualCandidate->colliderId != m_anchorColliderId) Detach();
        targetCandidate = *manualCandidate;
        m_hasTargetCandidate = targetCandidate.colliderId != InvalidColliderId;
        m_targetCandidatePoint = targetCandidate.collision.point;
    }
    else if (!m_attached)
    {
        // -----------------------------------------
        // 最初に画面中央付近の敵を探索
        // -----------------------------------------

        const bool foundEnemy = m_enemyTargetingEnabled &&
            m_enemyTargetSelector.FindBestTarget(
                camera,
                physicsWorld,
                ignoredColliderId,
                m_maximumDistance,
                targetCandidate);

        if (foundEnemy)
        {
            // 敵が選ばれている間はマーカー表示と敵への射出を有効にする
            m_hasTargetCandidate = true;
            m_targetCandidateIsEnemy = true;
        }
        else
        {
            // -----------------------------------------
            // 敵がいなければ地形を探索
            // -----------------------------------------

            m_hasTargetCandidate =
                FindBestAnchor(
                    camera,
                    playerPosition,
                    preferredDirection,
                    physicsWorld,
                    ignoredColliderId,
                    ToCollisionMask(
                        CollisionLayer::WireAnchor),
                    targetCandidate);

            m_targetCandidateIsEnemy = false;
        }

        if (m_hasTargetCandidate)
        {
            m_targetCandidatePoint =
                targetCandidate.collision.point;
        }
        else
        {
            m_targetCandidatePoint =
            {
                0.0f,
                0.0f,
                0.0f
            };
        }
    }

    // 射出キーを押している間未接続なら適切な候補へ自動接続する
    if ((manualCandidate ? (request != ManualShot::Preview || input.IsKeyPressed(m_fireKey)) : input.IsKeyDown(m_fireKey)) &&
        !m_attached &&
        m_hasTargetCandidate &&
        (manualCandidate || m_automaticReattachDelayRemaining <= 0.0f))
    {
        const PhysicsRaycastHit& bestHit =
            targetCandidate;

        {
            m_attached = true;
            ++m_attachmentRevision;

            // 離陸アシスト用の接続通知
            m_attachmentStarted = true;

            // 自動巻き取り開始までの待機時間
            m_reelState.delayRemaining =
                m_reelState.automaticDelay;

            // 待機終了後に巻き取る時間
            m_reelState.timeRemaining =
                m_reelState.automaticDuration;

            m_anchorPoint =
                bestHit.collision.point;

            m_anchorColliderId =
                bestHit.colliderId;

            // Collider中心から見た命中地点を保存
            DirectX::XMFLOAT3 colliderCenter{};
            DirectX::XMFLOAT4 colliderOrientation{};

            const bool foundCenter =
                physicsWorld.GetColliderCenter(
                    m_anchorColliderId,
                    colliderCenter);

            const bool foundOrientation =
                physicsWorld.GetColliderOrientation(
                    m_anchorColliderId,
                    colliderOrientation);

            if (foundCenter &&
                foundOrientation)
            {
                // ワールド座標上の中心から命中地点への差
                const DirectX::XMVECTOR worldOffset =
                    DirectX::XMVectorSubtract(
                        DirectX::XMLoadFloat3(&m_anchorPoint),
                        DirectX::XMLoadFloat3(&colliderCenter));

                const DirectX::XMVECTOR orientation =
                    DirectX::XMQuaternionNormalize(
                        DirectX::XMLoadFloat4(
                            &colliderOrientation));

                // 現在の回転を打ち消してColliderのローカル座標へ変換
                const DirectX::XMVECTOR inverseOrientation =
                    DirectX::XMQuaternionInverse(
                        orientation);

                const DirectX::XMVECTOR localOffset =
                    DirectX::XMVector3Rotate(
                        worldOffset,
                        inverseOrientation);

                DirectX::XMStoreFloat3(
                    &m_anchorOffset,
                    localOffset);
            }
            else
            {
                m_anchorOffset =
                {
                    0.0f,
                    0.0f,
                    0.0f
                };
            }

            const DirectX::XMVECTOR difference =
                DirectX::XMVectorSubtract(
                    DirectX::XMLoadFloat3(&m_anchorPoint),
                    DirectX::XMLoadFloat3(&playerPosition));

            // 接続時のプレイヤーとアンカーの距離をワイヤーの初期長にする
            // 元の加算順と丸めを維持するため、距離の二乗から平方根を求める
            m_reelState.length =
                DirectX::XMVectorGetX(
                    DirectX::XMVectorSqrt(
                        DirectX::XMVector3LengthSq(difference)));

            m_reelState.length =
                (std::max)(
                    m_reelState.length,
                    m_reelState.minimumLength);
        }
    }

    if (m_attached)
    {
        // Qキーで巻き取り
        m_reeling =
            input.IsKeyDown('Q');

        // Eキーで繰り出し
        m_extending =
            input.IsKeyDown('E');

    }
    else
    {
        m_reeling = false;
        m_extending = false;
    }

    // 射出キーを離したら解除
    if (!manualCandidate && input.IsKeyReleased(m_fireKey))
    {
        Detach();
    }
}

void WireActionController::FixedUpdate(
    Rigidbody&,
    Transform&,
    float fixedDeltaSeconds)
{
    UpdateConnectionTimers(fixedDeltaSeconds);
    if (fixedDeltaSeconds <= 0.0f) return;

    if (!m_attached)
    {
        return;
    }

    m_reelState.Update(fixedDeltaSeconds, m_reeling, m_extending, m_maximumDistance);
}

void WireActionController::SolveConstraint(
    Rigidbody& rigidbody,
    Transform& transform) const
{
    if (!m_attached)
    {
        return;
    }

    const DirectX::XMFLOAT3 playerPosition =
        transform.GetPosition();

    const DirectX::XMVECTOR difference =
        DirectX::XMVectorSubtract(
            DirectX::XMLoadFloat3(&m_anchorPoint),
            DirectX::XMLoadFloat3(&playerPosition));

    const float distanceSquared =
        DirectX::XMVectorGetX(
            DirectX::XMVector3LengthSq(difference));

    constexpr float epsilon =
        0.000001f;

    if (distanceSquared <= epsilon)
    {
        return;
    }

    const float distance =
        DirectX::XMVectorGetX(
            DirectX::XMVectorSqrt(
                DirectX::XMVectorReplicate(distanceSquared)));

    const float stretch =
        distance -
        m_reelState.length;

    // ワイヤー長を超えていなければ補正不要
    if (stretch <= 0.0f)
    {
        return;
    }

    const float inverseDistance =
        1.0f /
        distance;

    const DirectX::XMVECTOR direction =
        DirectX::XMVectorScale(
            difference,
            inverseDistance);

    DirectX::XMFLOAT3 translation{};

    DirectX::XMStoreFloat3(
        &translation,
        DirectX::XMVectorScale(
            direction,
            stretch));

    // 超過した長さだけアンカー方向へ戻す
    transform.Translate(
        translation.x,
        translation.y,
        translation.z);

    DirectX::XMFLOAT3 velocity =
        rigidbody.GetVelocity();

    const DirectX::XMVECTOR velocityVector =
        DirectX::XMLoadFloat3(&velocity);

    const float velocityAlongWire =
        DirectX::XMVectorGetX(
            DirectX::XMVector3Dot(
                velocityVector,
                direction));

    // アンカーから離れる速度成分を取り除く
    if (velocityAlongWire < 0.0f)
    {
        DirectX::XMStoreFloat3(
            &velocity,
            DirectX::XMVectorSubtract(
                velocityVector,
                DirectX::XMVectorScale(
                    direction,
                    velocityAlongWire)));

        rigidbody.SetVelocity(
            velocity);
    }
}

void WireActionController::SetAnchorHeightOffset(float offset)
{
    if (std::isfinite(offset) && offset >= 0.0f) m_anchorHeightOffset = offset;
}

void WireActionController::SetHeightBonusWeight(float weight)
{
    if (std::isfinite(weight) && weight >= 0.0f) m_heightBonusWeight = weight;
}

void WireActionController::Detach()
{
    // 接続していた場合だけ自動再接続までの待機を開始する
    if (m_attached)
    {
        m_automaticReattachDelayRemaining =
            m_automaticReattachDelay;

        // 次の自動射出で同じColliderをすぐ選び直さないよう保存する
        m_lastDetachedColliderId =
            m_anchorColliderId;

        m_sameAnchorCooldownRemaining =
            m_sameAnchorCooldown;
    }

    m_attached = false;
    m_reeling = false;
    m_extending = false;

    m_hasTargetCandidate = false;
    m_targetCandidateIsEnemy = false;

    m_attachmentStarted = false;

    // 自動巻き取り状態をリセット
    m_reelState.delayRemaining = 0.0f;

    m_reelState.timeRemaining = 0.0f;

    m_targetCandidatePoint =
    {
        0.0f,
        0.0f,
        0.0f
    };

    m_anchorColliderId =
        InvalidColliderId;

    m_anchorPoint =
    {
        0.0f,
        0.0f,
        0.0f
    };

    m_anchorOffset =
    {
        0.0f,
        0.0f,
        0.0f
    };

    m_reelState.length = 0.0f;
}

bool WireActionController::IsAttached() const
{
    return m_attached;
}

bool WireActionController::HasTargetCandidate() const
{
    return m_hasTargetCandidate;
}

bool WireActionController::IsTargetCandidateEnemy() const
{
    return m_targetCandidateIsEnemy;
}

bool WireActionController::ConsumeAttachmentStarted()
{
    const bool attachmentStarted =
        m_attachmentStarted;

    // 一度取得したら通知を消す
    m_attachmentStarted =
        false;

    return attachmentStarted;
}

const DirectX::XMFLOAT3&
WireActionController::GetTargetCandidatePoint() const
{
    return m_targetCandidatePoint;
}

const DirectX::XMFLOAT3&
WireActionController::GetAnchorPoint() const
{
    return m_anchorPoint;
}

float WireActionController::GetWireLength() const
{
    return m_reelState.length;
}

ColliderId
WireActionController::GetAnchorColliderId() const
{
    return m_anchorColliderId;
}

void WireActionController::SetFireKey(
    int keyCode)
{
    // Inputが扱える仮想キーコードの範囲
    if (keyCode < 0 ||
        keyCode >= 256)
    {
        return;
    }

    m_fireKey =
        keyCode;
}

void WireActionController::SetAutoAimSpread(
    float autoAimSpread)
{
    if (autoAimSpread < 0.0f)
    {
        return;
    }

    m_autoAimSpread =
        autoAimSpread;
}

void WireActionController::SetAutoAimHorizontalBias(
    float horizontalBias)
{
    // 極端に後方へ向かないよう範囲を制限
    m_autoAimHorizontalBias =
        std::clamp(
            horizontalBias,
            -1.0f,
            1.0f);
}

void WireActionController::SetPairedAnchorConstraint(
    bool active,
    const DirectX::XMFLOAT3& pairedAnchorPoint,
    float minimumSeparation)
{
    m_hasPairedAnchorConstraint = active && minimumSeparation > 0.0f;
    m_pairedAnchorPoint = pairedAnchorPoint;
    m_minimumPairedAnchorSeparation = (std::max)(minimumSeparation, 0.0f);
}

void WireActionController::SetMaximumDistance(
    float maximumDistance)
{
    if (maximumDistance > 0.0f)
    {
        m_maximumDistance =
            maximumDistance;
    }
}

void WireActionController::SetMinimumWireLength(
    float minimumWireLength)
{
    if (minimumWireLength > 0.0f)
    {
        m_reelState.minimumLength =
            minimumWireLength;
    }
}

void WireActionController::SetReelSpeed(
    float reelSpeed)
{
    if (reelSpeed >= 0.0f)
    {
        m_reelState.reelSpeed =
            reelSpeed;
    }
}

void WireActionController::SetExtendSpeed(
    float extendSpeed)
{
    if (extendSpeed >= 0.0f)
    {
        m_reelState.extendSpeed =
            extendSpeed;
    }
}

void WireActionController::SetSpringStrength(
    float springStrength)
{
    if (springStrength >= 0.0f)
    {
        m_springStrength =
            springStrength;
    }
}

void WireActionController::SetDamping(
    float damping)
{
    if (damping >= 0.0f)
    {
        m_damping =
            damping;
    }
}

void WireActionController::SetAutomaticReelSpeed(
    float speed)
{
    if (speed >= 0.0f)
    {
        m_reelState.automaticSpeed =
            speed;
    }
}

void WireActionController::SetAutomaticReelDuration(
    float duration)
{
    if (duration >= 0.0f)
    {
        m_reelState.automaticDuration =
            duration;
    }
}

void WireActionController::SetAutomaticReelDelay(
    float delay)
{
    if (delay >= 0.0f)
    {
        m_reelState.automaticDelay =
            delay;
    }
}

void WireActionController::SetMinimumAttachmentDistance(
    float minimumDistance)
{
    if (minimumDistance >= 0.0f)
    {
        m_minimumAttachmentDistance =
            minimumDistance;
    }
}

void WireActionController::SetAutomaticReattachDelay(
    float delay)
{
    if (delay >= 0.0f)
    {
        m_automaticReattachDelay =
            delay;
    }
}

void WireActionController::SetSameAnchorCooldown(
    float duration)
{
    if (duration >= 0.0f)
    {
        m_sameAnchorCooldown =
            duration;
    }
}

void WireActionController::UpdateConnectionTimers(float fixedDeltaSeconds)
{
    if (fixedDeltaSeconds <= 0.0f)
    {
        return;
    }

    // 未接続中も再接続待機時間を進める
    m_automaticReattachDelayRemaining =
        (std::max)(
            0.0f,
            m_automaticReattachDelayRemaining -
            fixedDeltaSeconds);

    m_sameAnchorCooldownRemaining =
        (std::max)(
            0.0f,
            m_sameAnchorCooldownRemaining -
            fixedDeltaSeconds);

}

// Refresh only after a visible, reachable replacement has been found. Missing
// scenery is a presentation gap, never a reason to cancel combat locomotion.
bool WireActionController::UpdateCombatVisual(const PhysicsWorld& world,
    const DirectX::XMFLOAT3& player, const DirectX::XMFLOAT3& heading, float side,
    bool held, float dt, float interval, bool allowRefresh, ColliderId ignored)
{
    using namespace DirectX;
    if (!held) { Detach(); m_combatVisualAge=0; return false; }
    m_combatVisualAge += (std::max)(0.f,dt);
    const float h=std::hypot(heading.x,heading.z);
    const XMFLOAT3 forward=h>.001f ? XMFLOAT3{heading.x/h,0,heading.z/h} : XMFLOAT3{0,0,1};
    const XMFLOAT3 right{forward.z,0,-forward.x};
    auto visible=[&](const XMFLOAT3& point, PhysicsRaycastHit& hit) {
        const auto v=XMVectorSubtract(XMLoadFloat3(&point),XMLoadFloat3(&player));
        const float length=XMVectorGetX(XMVector3Length(v));
        if(length<3 || length>m_maximumDistance) return false;
        XMFLOAT3 dir; XMStoreFloat3(&dir,XMVectorScale(v,1/length));
        return world.Raycast({player,dir},length+.05f,hit,ignored,AllCollisionLayers);
    };
    if(m_attached) {
        XMFLOAT3 center; XMFLOAT4 rotation;
        if(!world.GetColliderCenter(m_anchorColliderId,center) || !world.GetColliderOrientation(m_anchorColliderId,rotation)) Detach();
        else {
            XMStoreFloat3(&m_anchorPoint,XMVectorAdd(XMLoadFloat3(&center),XMVector3Rotate(XMLoadFloat3(&m_anchorOffset),XMLoadFloat4(&rotation))));
            PhysicsRaycastHit hit;
            if(!visible(m_anchorPoint,hit) || hit.colliderId!=m_anchorColliderId) Detach();
        }
    }
    // Passing an anchor during an orbit must not bypass the reconnect interval.
    // Invalid/occluded anchors above can still be replaced immediately.
    if(m_attached && (!allowRefresh || m_combatVisualAge<(std::max)(.4f,interval))) return false;
    PhysicsRaycastHit best{};
    bool found=false;
    const auto terrain=ToCollisionMask(CollisionLayer::WireAnchor);
    // Prefer walls on the corresponding side, ahead of the orbit tangent.
    for(float aheadDistance : {18.f,30.f,10.f}) {
        for(float rise : {5.f,0.f,12.f}) {
            XMFLOAT3 end{player.x+forward.x*aheadDistance+right.x*side*24,
                player.y+rise,player.z+forward.z*aheadDistance+right.z*side*24};
            PhysicsRaycastHit hit;
            if(visible(end,hit) && std::abs(hit.collision.normal.y)<.65f &&
                (world.GetCollisionLayers(hit.colliderId)&terrain)!=0) { best=hit;found=true;break; }
        }
        if(found)break;
    }
    // Real ground well ahead and to the side; never a fabricated air endpoint.
    if(!found) for(float aheadDistance : {42.f,52.f,34.f}) {
        XMFLOAT3 origin{player.x+forward.x*aheadDistance+right.x*side*24,
            player.y+8,player.z+forward.z*aheadDistance+right.z*side*24};
        PhysicsRaycastHit ground,first;
        if(world.Raycast({origin,{0,-1,0}},m_maximumDistance,ground,ignored,ToCollisionMask(CollisionLayer::World)) &&
            (world.GetCollisionLayers(ground.colliderId)&ToCollisionMask(CollisionLayer::Enemy))==0 &&
            ground.collision.normal.y>.65f && visible(ground.collision.point,first) &&
            first.colliderId==ground.colliderId &&
            XMVectorGetX(XMVector3Length(XMVectorSubtract(XMLoadFloat3(&first.collision.point),XMLoadFloat3(&ground.collision.point))))<.2f) {
            best=ground;found=true;break;
        }
    }
    if(!found) return false;
    if(m_hasPairedAnchorConstraint && XMVectorGetX(XMVector3Length(
        XMVectorSubtract(XMLoadFloat3(&best.collision.point),XMLoadFloat3(&m_pairedAnchorPoint))))<m_minimumPairedAnchorSeparation) return false;
    XMFLOAT3 center;XMFLOAT4 rotation;
    if(!world.GetColliderCenter(best.colliderId,center) || !world.GetColliderOrientation(best.colliderId,rotation))return false;
    m_anchorPoint=best.collision.point;m_anchorColliderId=best.colliderId;
    XMStoreFloat3(&m_anchorOffset,XMVector3Rotate(XMVectorSubtract(XMLoadFloat3(&m_anchorPoint),XMLoadFloat3(&center)),XMQuaternionInverse(XMLoadFloat4(&rotation))));
    m_reelState.length=XMVectorGetX(XMVector3Length(XMVectorSubtract(XMLoadFloat3(&m_anchorPoint),XMLoadFloat3(&player))));
    m_attached=true;m_attachmentStarted=true;++m_attachmentRevision;m_combatVisualAge=0;
    return true;
}
