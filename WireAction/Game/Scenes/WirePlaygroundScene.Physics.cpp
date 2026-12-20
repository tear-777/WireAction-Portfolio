#include "WirePlaygroundScene.h"
#include "../Enemies/Enemy.h"
#include "../Objects/PhysicsObject.h"
#include "../Player/WireTurnClearance.h"
#include "../Stage/PortIsland.h"
#include "../Stage/PortTraffic.h"
#include "../Stage/TrainingCityObject.h"
#include "../../Engine/Core/Logger.h"
#include "../../Engine/Input/Input.h"
#include "../../Engine/Physics/PhysicsMovementSolver.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace
{
// A tread has a vertical riser in the collision mesh. Only step up if the head
// clears it and the complete horizontal move finishes over an actual tread.
void TryClimbTread(const PhysicsWorld& world, ColliderId player, const AxisAlignedBoundingBox& bounds,
    const DirectX::XMFLOAT3& move, const DirectX::XMFLOAT3& velocity, PhysicsMovementResult& result)
{
    constexpr auto solid = ToCollisionMask(CollisionLayer::World);
    constexpr auto tread = ToCollisionMask(CollisionLayer::StairTread);
    AxisAlignedBoundingBox step;
    if (!(world.GetCollisionLayers(result.wallColliderId) & tread) ||
        !world.GetAxisAlignedBox(result.wallColliderId, step)) return;
    const float rise = step.maximum.y - bounds.minimum.y;
    if (rise < -.003f || rise > .66f) return;
    // At the lip the box may touch a tread's side and top simultaneously.
    // Keep a small separation above the landing for the next horizontal sweep.
    const float lift = (std::max)(0.f, rise) + .012f;
    PhysicsSweepHit hit;
    auto above = bounds;
    above.minimum.y += .002f;
    if (world.SweepAabb(above, {0,lift,0}, hit, player, solid)) return;
    above = bounds;
    above.minimum.y += lift;
    above.maximum.y += lift;
    if (world.SweepAabb(above, {move.x,0,move.z}, hit, player, solid)) return;
    above.minimum.x += move.x;
    above.maximum.x += move.x;
    above.minimum.z += move.z;
    above.maximum.z += move.z;
    if (!world.SweepAabb(above, {0,-lift-.005f,0}, hit, player, solid) ||
        hit.colliderId != result.wallColliderId || hit.collision.normal.y < .9f) return;
    result = {};
    result.displacement = {move.x, lift - hit.collision.distance + .001f, move.z};
    result.velocity = {velocity.x, 0.f, velocity.z};
    result.collided = result.grounded = true;
    result.colliderId = hit.colliderId;
}
}

void WirePlaygroundScene::OnPrePhysicsUpdate(float fixedDeltaSeconds)
{
    if(m_trainingEnemy)m_trainingEnemy->AdvanceAnimation(fixedDeltaSeconds);
    if (m_player == nullptr)
    {
        return;
    }


    // Include the approach, span and exit of the bridge at (220,140).
    const auto coursePosition = m_player->GetPosition();
    auto* traffic = m_city ? m_city->Traffic() : nullptr;
    // Update the mounts before wire selection, even on multi-step render frames.
    if (traffic) traffic->Update(fixedDeltaSeconds);
    if(m_harbor)m_dualWireController.SetBridgeCourseActive(UsesPortIsland() ?
        PortIsland::NearBridge(coursePosition) : HarborIsland::NearBridge(coursePosition));
    else if (std::abs(coursePosition.x-220.f) > 60.f || std::abs(coursePosition.z-140.f) > 80.f)
        m_dualWireController.SetBridgeCourseActive(false);

    m_wallContactGraceRemaining =
        (std::max)(
            0.0f,
            m_wallContactGraceRemaining -
            fixedDeltaSeconds);

    m_wallEscapeAssistRemaining =
        (std::max)(
            0.0f,
            m_wallEscapeAssistRemaining -
            fixedDeltaSeconds);

    if (m_wallEscapeAssistRemaining <=
        0.0f)
    {
        m_wallEscapeNormal =
        {
            0.0f,
            0.0f,
            0.0f
        };
    }

    if (m_wallContactGraceRemaining <=
        0.0f)
    {
        m_lastWallNormal =
        {
            0.0f,
            0.0f,
            0.0f
        };
    }

    m_player->CaptureRenderHistory();
    m_previousPhysicsPosition = m_player->GetPosition();

    m_previousPhysicsBounds = m_player->GetWorldBounds();

    m_hasPreviousPhysicsState = true;

    Rigidbody& rigidbody = m_player->GetRigidbody();

    const WallImpactAction wallAction = m_wallImpactController.Advance(
        fixedDeltaSeconds, rigidbody.IsGrounded(), m_dualWireController.IsAnyAttached() || m_combatController.IsAttached() || m_combatController.IsPositioning());
    if (wallAction == WallImpactAction::Failure || wallAction == WallImpactAction::Detach)
    {
        if (m_combatController.IsAttached()) m_waitForWireRelease = true;
        m_combatController.Detach();
        m_dualWireController.Detach();
        // 描画更新を挟まず複数回FixedUpdateしても、解除前の入力を使わない。
        m_gasBoostController.UpdateInput(Input{}, GetCamera(), false);
    }
    if (wallAction != WallImpactAction::None)
    {
        m_wallEscapeAssistRemaining = 0.0f;
    }

    // -----------------------------------------
    // ワイヤー状態と離陸待機時間の更新
    // -----------------------------------------

    m_dualWireController.UpdateAltitudeSupport(GetPhysicsWorld(), m_player->GetPosition(), fixedDeltaSeconds);
    const WireTurnClearance turnClearance{GetPhysicsWorld(), m_player->GetWorldBounds(), m_playerColliderId};
    const bool assistTurn = m_wireAirControlController.CornerAssistEnabled() && !rigidbody.IsGrounded() &&
        !m_combatController.IsLocked() && !m_combatController.IsActionActive() &&
        !m_wallImpactController.BlocksWireInput() && m_wallEscapeAssistRemaining <= 0.f;
    const auto velocityBeforeWire = rigidbody.GetVelocity();
    m_dualWireController.FixedUpdate(
        rigidbody,
        m_player->GetTransform(),
        fixedDeltaSeconds,
        m_wallImpactController.IsHoldingWire(), !m_combatController.IsLocked() && !m_combatController.IsActionActive(),
        assistTurn ? &turnClearance : nullptr);

    // -----------------------------------------
    // ワイヤー接続時の離陸アシスト
    // -----------------------------------------

    const auto launch = m_dualWireController.ConsumeLaunchEvent(rigidbody.IsGrounded());
    if (launch != WireLaunchEvent::None && !m_wallImpactController.IsHoldingWire())
    {
        if (launch == WireLaunchEvent::GroundTakeoff) {
            PresentWireTension(WirePullSource::Other);
            m_cameraController.OnGroundTakeoff();
            m_player->PlayGroundLaunchPose();
            m_playerOrientationController.OnGroundTakeoff();
        }
        // 地上離陸やジャンプ直後ではなく、
        // 壁接触によって許可された離陸か判定する
        const bool launchingFromWall =
            !rigidbody.IsGrounded() &&
            !m_playerController.
            IsWithinJumpLaunchWindow() &&
            m_wallContactGraceRemaining >
            0.0f;

        if (launchingFromWall)
        {
            m_wallEscapeAssistRemaining =
                m_wallEscapeAssistDuration;

            // 壁接触の猶予時間が終了しても使えるように離脱開始時の法線を別に保存する
            m_wallEscapeNormal =
                m_lastWallNormal;
        }

        const DirectX::XMFLOAT3 playerPosition =
            m_player->GetPosition();

        DirectX::XMFLOAT3 virtualAnchor{};

        const bool hasVirtualAnchor =
            m_dualWireController.
            TryGetVirtualAnchor(
                virtualAnchor);

        if (!launchingFromWall)
            m_dualWireController.TryGetDriveTarget(virtualAnchor);

        if (hasVirtualAnchor)
        {
            float directionX =
                virtualAnchor.x -
                playerPosition.x;

            float directionY =
                virtualAnchor.y -
                playerPosition.y;

            float directionZ =
                virtualAnchor.z -
                playerPosition.z;

            const float directionLength =
                std::sqrt(
                    directionX * directionX +
                    directionY * directionY +
                    directionZ * directionZ);

            constexpr float epsilon =
                0.000001f;

            if (directionLength > epsilon)
            {
                const float inverseLength =
                    1.0f /
                    directionLength;

                directionX *=
                    inverseLength;

                directionY *=
                    inverseLength;

                directionZ *=
                    inverseLength;
            }
            else
            {
                directionX = 0.0f;
                directionY = 0.0f;
                directionZ = 0.0f;
            }

            // 地上から下方向へ射出されないようにする
            directionY =
                (std::max)(
                    directionY,
                    0.0f);

            // 仮想アンカー方向へ飛び出す強さ
            constexpr float forwardImpulse =
                6.0f;

            // 壁際では短い上昇開始だけを補助する
            constexpr float wallUpwardImpulse =
                7.0f;

            // 壁へのめり込みを防ぐため、
            // 壁の外側へ加える小さな力
            constexpr float wallSeparationImpulse =
                1.5f;

            const float separationX =
                launchingFromWall
                ? m_lastWallNormal.x *
                wallSeparationImpulse
                : 0.0f;

            const float separationZ =
                launchingFromWall
                ? m_lastWallNormal.z *
                wallSeparationImpulse
                : 0.0f;

            if (!launchingFromWall)
            {
                m_wireAirControlController.ApplyLaunch(rigidbody, {directionX, directionY, directionZ},
                    m_dualWireController.IsSwingPrototype() && rigidbody.IsGrounded() ?
                    m_dualWireController.GetSwingLaunchForwardSpeed() : 0.f,
                    m_dualWireController.IsSwingPrototype() && rigidbody.IsGrounded() ?
                    m_dualWireController.GetSwingLaunchUpwardSpeed() : 0.f);
            }
            else rigidbody.AddImpulse(
                directionX *
                forwardImpulse +
                separationX,

                wallUpwardImpulse +
                directionY *
                forwardImpulse,

                directionZ *
                forwardImpulse +
                separationZ);
        }
        else
        {
            // 念のため仮想アンカーがなければ
            // 上方向だけに離陸する
            rigidbody.AddImpulse(
                0.0f,
                5.0f,
                0.0f);
        }

        rigidbody.SetGrounded(
            false);
    }

    // -----------------------------------------
    // 地上移動
    // -----------------------------------------

    m_dualWireController.UpdateGroundRelaunch(rigidbody, m_player->GetPosition(), fixedDeltaSeconds,
        m_wallImpactController.BlocksWireInput() || m_combatController.IsLocked() || m_combatController.IsActionActive() ||
        m_wallEscapeAssistRemaining>0.f || m_wallContactGraceRemaining>0.f,
        &GetPhysicsWorld(), m_player->GetPosition().y - m_player->GetWorldBounds().minimum.y, m_playerColliderId);
    // 操舵・ブースト・重力・衝突の速度変化をワイヤーの引きに含めない。
    if (m_tensionCue != TensionCue::Idle && m_dualWireController.IsNormalAirShot() &&
        (m_dualWireController.HasNormalTraversalArc() || m_dualWireController.IsPullingPlayer())) {
        m_speedEffects.CaptureNormalPull(velocityBeforeWire, rigidbody.GetVelocity(), fixedDeltaSeconds);
    }
    const bool jumped = m_playerController.FixedUpdate(
        rigidbody,
        fixedDeltaSeconds, !m_combatController.IsAttached() &&
        !m_combatController.IsPositioning() && !m_combatController.IsActionActive() &&
        !(m_dualWireController.UsesSwingArc() && m_dualWireController.IsAnyAttached()) && !m_dualWireController.IsSwingLaunchWaiting(),
        !m_dualWireController.IsAnyAttached() && !m_dualWireController.HasGroundRelaunchProgress());
    if (jumped) {
        m_player->PlayJumpPose();
        m_playerOrientationController.OnGroundTakeoff();
    }

    // -----------------------------------------
    // ワイヤー中の空中操舵
    // -----------------------------------------

    m_wireAirControlController.UpdateState(rigidbody.IsGrounded(), m_dualWireController.IsAnyAttached() || m_combatController.IsAttached() || m_combatController.IsPositioning(),
        m_wallImpactController.BlocksWireInput());
    if (!m_wireAirControlController.CanControl())
        m_gasBoostController.UpdateInput(Input{}, GetCamera(), false);
    const bool combatWasAttached = m_combatController.IsAttached();
    const bool wasPositioning = m_combatController.IsPositioning();
    m_combatController.FixedUpdate(GetPhysicsWorld(), m_player->GetPosition(), rigidbody,
        fixedDeltaSeconds, m_wallImpactController.BlocksWireInput());
    if (wasPositioning && !m_combatController.IsLocked())
    {
        m_dualWireController.Detach();
        m_waitForWireRelease = true;
    }
    if (combatWasAttached && !m_combatController.IsAttached() &&
        (m_combatController.GetAction() != CombatAction::Exit || !m_combatController.IsLocked()))
        m_waitForWireRelease = true;
    if (!m_dualWireController.UsesSwingArc() && !m_dualWireController.IsSwingLaunchWaiting() && !m_combatController.IsAttached() && !m_combatController.IsPositioning() && !m_combatController.IsActionActive())
    {
        m_wireAirControlController.FixedUpdate(rigidbody, fixedDeltaSeconds,
            m_dualWireController.GetUpwardPullAcceleration(), assistTurn ? &turnClearance : nullptr,
            m_cameraController.FlightSteeringDegreesPerSecond());
        if (traffic && traffic->RisingOnWind())
            m_wireAirControlController.CancelReleaseAscent();
        else
            m_wireAirControlController.ShapeReleaseAscent(rigidbody,m_player->GetPosition().y,fixedDeltaSeconds);
        m_wireAirControlController.ApplyDescentGravity(rigidbody, fixedDeltaSeconds,
            m_dualWireController.GetUpwardPullAcceleration(), m_dualWireController.GetRoofDescentWeight());
        if (!m_combatController.IsLocked()) {
            auto feet = m_player->GetPosition();
            feet.y = m_player->GetWorldBounds().minimum.y;
            m_wireAirControlController.UpdateHighDive(rigidbody,feet,GetPhysicsWorld(),m_playerColliderId,fixedDeltaSeconds);
        }
    }

    // -----------------------------------------
    // ガスブースト
    // -----------------------------------------

    m_gasBoostController.FixedUpdate(
        rigidbody,
        fixedDeltaSeconds);

    // -----------------------------------------
    // 壁射出直後の短時間離脱アシスト
    // -----------------------------------------

    if (m_wallEscapeAssistRemaining >
        0.0f)
    {
        // ワイヤーを解除したら、
        // 継続的な補助は終了する
        if (!m_dualWireController.
            IsAnyAttached())
        {
            m_wallEscapeAssistRemaining =
                0.0f;

            m_wallEscapeNormal =
            {
                0.0f,
                0.0f,
                0.0f
            };
        }
        else
        {
            DirectX::XMFLOAT3 assistedVelocity =
                rigidbody.GetVelocity();

            // 壁から上へ抜ける最低速度
            constexpr float minimumUpwardSpeed =
                6.0f;

            assistedVelocity.y =
                (std::max)(
                    assistedVelocity.y,
                    minimumUpwardSpeed);

            // 現在の壁外方向速度
            const float outwardSpeed =
                assistedVelocity.x *
                m_wallEscapeNormal.x +
                assistedVelocity.y *
                m_wallEscapeNormal.y +
                assistedVelocity.z *
                m_wallEscapeNormal.z;

            // 壁へ食い込ませず、
            // 少しだけ外側へ離れる速度を保証する
            constexpr float minimumOutwardSpeed =
                1.5f;

            if (outwardSpeed <
                minimumOutwardSpeed)
            {
                const float requiredSpeed =
                    minimumOutwardSpeed -
                    outwardSpeed;

                assistedVelocity.x +=
                    m_wallEscapeNormal.x *
                    requiredSpeed;

                assistedVelocity.y +=
                    m_wallEscapeNormal.y *
                    requiredSpeed;

                assistedVelocity.z +=
                    m_wallEscapeNormal.z *
                    requiredSpeed;
            }

            rigidbody.SetVelocity(
                assistedVelocity);
        }
    }
    // キックの追加移動も、この後の通常のSweepで床・天井・壁を検査する。
    DirectX::XMFLOAT3 wallVelocity = rigidbody.GetVelocity();
    if (m_harbor && wallAction == WallImpactAction::None && !rigidbody.IsGrounded() &&
        m_dualWireController.IsAnyAttached() && !m_dualWireController.IsPillarOrbit() &&
        !m_combatController.IsLocked() && !m_combatController.IsActionActive())
    {
        if (m_mode == RunMode::TimeAttack && m_stageNumber == 3)
            HarborIsland::EaseCanalSwingDescent(coursePosition, wallVelocity);
        if (!UsesPortIsland())
            HarborIsland::EaseEastBridgeDescent(coursePosition, wallVelocity, fixedDeltaSeconds);
    }
    m_wallImpactController.ApplyVelocity(wallVelocity, wallAction);
    rigidbody.SetVelocity(wallVelocity);
    m_dualWireController.ApplyLowSpeedAssist(rigidbody,m_player->GetPosition(),m_player->GetWorldBounds(),
        GetPhysicsWorld(),m_playerColliderId,fixedDeltaSeconds,
        m_combatController.IsLocked() || m_combatController.IsActionActive() ||
        m_wallImpactController.BlocksWireInput() || m_wallEscapeAssistRemaining>0.f || m_wallContactGraceRemaining>0.f);
    m_wireAirControlController.AssistClearance(rigidbody,m_player->GetWorldBounds(),
        GetPhysicsWorld(),m_playerColliderId,fixedDeltaSeconds,
        !m_dualWireController.UsesSwingArc() && !m_dualWireController.IsSwingLaunchWaiting() &&
        !m_combatController.IsLocked() && !m_combatController.IsActionActive() &&
        !m_wallImpactController.BlocksWireInput() && m_wallEscapeAssistRemaining <= 0.f,
        m_dualWireController.IsAnyAttached(),
        m_dualWireController.GetUpwardPullAcceleration(),m_dualWireController.GetRoofDescentWeight());

    // Keep the approach heading and let the usual movement sweep handle the lift.
    if (traffic && rigidbody.IsUsingGravity() && !m_dualWireController.UsesSwingArc() &&
        !m_dualWireController.IsSwingLaunchWaiting() && !m_combatController.IsLocked() &&
        !m_combatController.IsActionActive() && !m_wallImpactController.BlocksWireInput())
    {
        auto feet = coursePosition;
        feet.y = m_player->GetWorldBounds().minimum.y;
        auto velocity = rigidbody.GetVelocity();
        if (traffic->ApplyUpdraft(feet,velocity.y)) m_cameraController.TriggerUpdraft();
        if (velocity.y > rigidbody.GetVelocity().y) {
            rigidbody.SetVelocity(velocity);
            rigidbody.SetGrounded(false);
        }
    }
}

void WirePlaygroundScene::OnPostPhysicsUpdate(
    float fixedDeltaSeconds)
{

    if (m_player == nullptr ||
        !m_hasPreviousPhysicsState)
    {
        m_hasPreviousPhysicsState =
            false;

        return;
    }

    Rigidbody& rigidbody =
        m_player->GetRigidbody();

    // 衝突解決前の接地状態と落下速度を保存する
    const bool wasGrounded =
        rigidbody.IsGrounded();

    const float downwardSpeedBeforeCollision =
        (std::max)(
            -rigidbody.GetVelocity().y,
            0.0f);

    Transform& playerTransform =
        m_player->GetTransform();

    // -----------------------------------------
    // 仮想アンカーによる柔らかい位置制約
    // -----------------------------------------

    if (!m_combatController.IsLocked() && !m_combatController.IsActionActive()) m_dualWireController.
        SolveVirtualConstraint(
            rigidbody,
            playerTransform,
            fixedDeltaSeconds);


    const DirectX::XMFLOAT3 currentPosition =
        m_player->GetPosition();

    const DirectX::XMFLOAT3 displacement
    {
        currentPosition.x -
            m_previousPhysicsPosition.x,

        currentPosition.y -
            m_previousPhysicsPosition.y,

        currentPosition.z -
            m_previousPhysicsPosition.z
    };

    const DirectX::XMFLOAT3 velocity =
        rigidbody.GetVelocity();

    // -----------------------------------------
    // 床・建物との衝突解決
    // -----------------------------------------

    WallSlideSettings wallSlideSettings = m_wallSlideSettings;
    wallSlideSettings.applyImpactRetention = m_wallContactGraceRemaining <= 0.0f;
   wallSlideSettings.minimumHardImpactSpeed = m_wallImpactController.minimumHardImpactSpeed;
    const bool wireWallSlideEnabled =
        (m_dualWireController.IsAnyAttached() || m_combatController.IsAttached() || m_combatController.IsPositioning()) && !wasGrounded;

    // 牽引・物理積分・仮想アンカー制約の後に、移動量と速度をまとめて解決する。
    PhysicsMovementResult movementResult = PhysicsMovementSolver::MoveAndSlide(
        GetPhysicsWorld(),
        m_previousPhysicsBounds,
        displacement,
        velocity,
        m_playerColliderId,
        ToCollisionMask(
            CollisionLayer::World),
        4,
        wireWallSlideEnabled ? &wallSlideSettings : nullptr);
    if (m_harbor && wasGrounded && movementResult.hitWall && velocity.y <= 0.f &&
        !m_dualWireController.IsAnyAttached() && !m_combatController.IsActionActive())
        TryClimbTread(GetPhysicsWorld(), m_playerColliderId, m_previousPhysicsBounds,
            displacement, velocity, movementResult);

    // -----------------------------------------
    // 停止中を含む壁接触の確認
    // -----------------------------------------

   bool touchingWall =
       movementResult.hitWall;
#ifdef _DEBUG
   if (movementResult.hitWall) m_debugLastImpactDot = movementResult.wallImpactDot;
#endif

    DirectX::XMFLOAT3 detectedWallNormal =
        movementResult.hitWall
        ? movementResult.wallNormal
        : DirectX::XMFLOAT3(
            0.0f,
            0.0f,
            0.0f);

    // 衝突解決後のプレイヤーAABB
    AxisAlignedBoundingBox resolvedPlayerBounds =
        m_previousPhysicsBounds;

    resolvedPlayerBounds.minimum.x +=
        movementResult.displacement.x;

    resolvedPlayerBounds.minimum.y +=
        movementResult.displacement.y;

    resolvedPlayerBounds.minimum.z +=
        movementResult.displacement.z;

    resolvedPlayerBounds.maximum.x +=
        movementResult.displacement.x;

    resolvedPlayerBounds.maximum.y +=
        movementResult.displacement.y;

    resolvedPlayerBounds.maximum.z +=
        movementResult.displacement.z;

    // MoveAndSlideで壁衝突を検出しなかった場合、
    // プレイヤー中心から4方向へ短いレイを飛ばす
    if (!touchingWall)
    {
        const DirectX::XMFLOAT3 probeOrigin
        {
            (
                resolvedPlayerBounds.minimum.x +
                resolvedPlayerBounds.maximum.x
            ) * 0.5f,

            (
                resolvedPlayerBounds.minimum.y +
                resolvedPlayerBounds.maximum.y
            ) * 0.5f,

            (
                resolvedPlayerBounds.minimum.z +
                resolvedPlayerBounds.maximum.z
            ) * 0.5f
        };

        const float playerHalfExtentX =
            (
                resolvedPlayerBounds.maximum.x -
                resolvedPlayerBounds.minimum.x
                ) * 0.5f;

        const float playerHalfExtentZ =
            (
                resolvedPlayerBounds.maximum.z -
                resolvedPlayerBounds.minimum.z
                ) * 0.5f;

        constexpr float wallProbePadding =
            0.08f;

        struct WallProbe
        {
            DirectX::XMFLOAT3 direction;
            float distance;
        };

        const std::array<WallProbe, 4>
            wallProbes
        {
            WallProbe
            {
                DirectX::XMFLOAT3(
                    1.0f,
                    0.0f,
                    0.0f),

                playerHalfExtentX +
                    wallProbePadding
            },

            WallProbe
            {
                DirectX::XMFLOAT3(
                    -1.0f,
                    0.0f,
                    0.0f),

                playerHalfExtentX +
                    wallProbePadding
            },

            WallProbe
            {
                DirectX::XMFLOAT3(
                    0.0f,
                    0.0f,
                    1.0f),

                playerHalfExtentZ +
                    wallProbePadding
            },

            WallProbe
            {
                DirectX::XMFLOAT3(
                    0.0f,
                    0.0f,
                    -1.0f),

                playerHalfExtentZ +
                    wallProbePadding
            }
        };

        for (const WallProbe& wallProbe :
            wallProbes)
        {
            const Ray probeRay
            {
                probeOrigin,
                wallProbe.direction
            };

            PhysicsRaycastHit probeHit{};

            if (!GetPhysicsWorld().Raycast(
                probeRay,
                wallProbe.distance,
                probeHit,
                m_playerColliderId,
                ToCollisionMask(
                    CollisionLayer::World)))
            {
                continue;
            }

            // 床や天井ではなく、
            // 法線が水平に近い面だけを壁にする
            const bool hitWall =
                std::abs(
                    probeHit.collision.normal.y) <
                0.5f;

            if (!hitWall)
            {
                continue;
            }

            touchingWall =
                true;

            detectedWallNormal =
                probeHit.collision.normal;

            break;
        }
    }

    // 壁に接触している間は毎回時間を戻すため、
    // 停止していても接触状態が維持される
    if (touchingWall)
    {
        m_wireAirControlController.CancelHighDive();
        m_wallContactGraceRemaining =
            m_wallContactGraceDuration;

        m_lastWallNormal =
            detectedWallNormal;
    }

    m_player->SetPosition(
        m_previousPhysicsPosition.x +
        movementResult.displacement.x,

        m_previousPhysicsPosition.y +
        movementResult.displacement.y,

        m_previousPhysicsPosition.z +
        movementResult.displacement.z);

    rigidbody.SetVelocity(
        movementResult.velocity);

    rigidbody.SetGrounded(
        movementResult.grounded);
    if (!wasGrounded && movementResult.grounded && !m_dualWireController.IsAnyAttached() && !m_combatController.IsPositioning())
    {
        m_playerController.OnLanded(rigidbody);
        if (!m_combatController.IsAttached()) m_player->PlayLandingPose(downwardSpeedBeforeCollision);
    }
    const bool attackWasActive = m_combatController.IsActionActive();
    const CombatHit combatHit = m_combatController.PostPhysics(GetPhysicsWorld(), m_previousPhysicsPosition,
        m_player->GetPosition(), movementResult.grounded, movementResult.hitWall);
    if (combatHit.enemy != InvalidColliderId && m_trainingEnemy &&
        combatHit.enemy == m_trainingEnemy->GetColliderId())
    {
        m_lastAppliedDamage = m_trainingEnemy->ApplyDamage(combatHit.damage);
        m_combatController.Validate(GetPhysicsWorld(), m_player->GetPosition());
    }
    if (attackWasActive && (!m_combatController.IsLocked() || movementResult.grounded ||
        movementResult.hitWall || m_combatController.GetLastResult() == CombatAttackResult::Interrupted))
        m_waitForWireRelease = true;
    if (movementResult.grounded && m_combatController.IsAttached())
    {
        m_combatController.Detach();
        m_waitForWireRelease = true;
    }
    if (movementResult.hardWallImpact && !movementResult.grounded)
    {
        m_wallImpactController.BeginImpact(movementResult.hardWallNormal);
        m_wallEscapeAssistRemaining = 0.0f;
    }

    m_wireAirControlController.UpdateState(rigidbody.IsGrounded(), m_dualWireController.IsAnyAttached() || m_combatController.IsAttached() || m_combatController.IsPositioning(),
        m_wallImpactController.BlocksWireInput());
    if (!m_wireAirControlController.CanControl())
        m_gasBoostController.UpdateInput(Input{}, GetCamera(), false);


    // 空中から地面へ接地した瞬間だけ着地カメラ演出を開始する
    if (!wasGrounded &&
        movementResult.grounded)
    {
        m_cameraController.
            PlayLandingEffect(
                downwardSpeedBeforeCollision);
    }

    if(m_harbor && m_mode==RunMode::TimeAttack && !m_reachedGoal){
        const auto gates=HarborIsland::GetCourse(m_stageNumber).gates;
        if(m_nextCheckpoint<gates.size()&&HarborIsland::Crosses(gates[m_nextCheckpoint],m_previousPhysicsPosition,m_player->GetPosition()))
            m_reachedGoal=++m_nextCheckpoint==gates.size();
    }else if(!m_harbor && m_mode==RunMode::TimeAttack && !m_reachedGoal) {
        const auto& a=m_previousPhysicsPosition;
        const auto& b=m_player->GetPosition();
        if(a.z<goalZ && b.z>=goalZ) {
            const float t=(goalZ-a.z)/(b.z-a.z);
            const float y=std::lerp(a.y,b.y,t);
            m_reachedGoal=std::abs(std::lerp(a.x,b.x,t))<=goalHalfWidth && y>=-.05f && y<=goalHeight;
        }
    }
    // 着地したら次の離陸アシストを使用可能にする
    if (movementResult.grounded)
    {
        m_dualWireController.
            ResetLaunchAssist();
    }

    m_hasPreviousPhysicsState =
        false;

    // -----------------------------------------
    // プレイヤーColliderを同期
    // -----------------------------------------

    const OrientedBoundingBox playerBounds =
        m_player->GetOrientedBounds();

    if (m_playerColliderId ==
        InvalidColliderId)
    {
        m_playerColliderId =
            GetPhysicsWorld().
            AddOrientedBox(
                playerBounds,
                ToCollisionMask(
                    CollisionLayer::Player));

        if (m_playerColliderId ==
            InvalidColliderId)
        {
            LOG_ERROR(
                "Failed to create playground player collider.");
        }
    }
    else
    {
        if (!GetPhysicsWorld().
            UpdateOrientedBox(
                m_playerColliderId,
                playerBounds))
        {
            LOG_ERROR(
                "Failed to update playground player collider.");
        }
    }
}
