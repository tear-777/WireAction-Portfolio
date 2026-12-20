#include "WirePlaygroundScene.h"
#include "../Enemies/Enemy.h"
#include "../Objects/PhysicsObject.h"
#include "../../Engine/Input/Input.h"

void WirePlaygroundScene::UpdateCombatInput(const Input& input, const Camera& gameplayCamera)
{
    const bool held = input.IsKeyDown(VK_LBUTTON);
    if (!held) m_waitForWireRelease = false;
    const bool wasLocked = m_combatController.IsLocked();
    const bool wasAttached = m_combatController.IsAttached() || m_combatController.IsPositioning();
    m_combatController.Validate(GetPhysicsWorld(), m_player->GetPosition());
    if ((wasLocked && !m_combatController.IsLocked()) ||
        (wasAttached && !m_combatController.IsAttached() && !m_combatController.IsPositioning()))
    {
        m_waitForWireRelease = held;
        if (wasLocked && !m_combatController.IsLocked()) m_dualWireController.Detach();
    }
    if (input.IsKeyPressed(VK_TAB))
    {
        if (m_combatController.IsLocked())
        {
            m_combatController.Reset();
            m_dualWireController.Detach();
            m_waitForWireRelease = held;
        }
        else if (m_trainingEnemy)
        {
            CombatTargetPart part=m_trainingEnemy->GetTargetPart(0);
            DirectX::XMFLOAT3 target;
            if (part.Resolve(GetPhysicsWorld(), target))
            {
                using namespace DirectX;
                const auto delta = XMVectorSubtract(XMLoadFloat3(&target), XMLoadFloat3(&m_player->GetPosition()));
                const float distance = XMVectorGetX(XMVector3Length(delta));
                const auto forward = gameplayCamera.GetForwardDirection();
                const auto cameraPosition = gameplayCamera.GetPosition();
                const auto viewDelta = XMVectorSubtract(XMLoadFloat3(&target), XMLoadFloat3(&cameraPosition));
                const float facing = XMVectorGetX(XMVector3Dot(XMVector3Normalize(viewDelta), XMLoadFloat3(&forward)));
                XMFLOAT3 direction;
                XMStoreFloat3(&direction, XMVector3Normalize(delta));
                PhysicsRaycastHit hit;
                const bool clear = !GetPhysicsWorld().Raycast({m_player->GetPosition(), direction}, distance,
                    hit, part.enemy, ToCollisionMask(CollisionLayer::World));
                if (distance <= CombatController::MaximumRange && facing > .5f && clear)
                {
                    m_combatController.Lock(part, GetPhysicsWorld());
                    m_dualWireController.Detach();
                    m_dualWireController.ResetLaunchAssist();
                    m_wallEscapeAssistRemaining = 0;
                }
            }
        }
    }
    if (m_trainingEnemy && m_combatController.IsLocked() && !m_combatController.IsActionActive())
    {
        const int steps=input.GetMouseWheelSteps();
        const int count=static_cast<int>(Enemy::PartCount);
        const unsigned part=static_cast<unsigned>((static_cast<int>(m_combatController.GetSelectedPart())
            - steps % count + count) % count);
        if(steps != 0 && part != m_combatController.GetSelectedPart())
        {
            // A new selected socket must not reset orbit radius/height or camera mode.
            m_combatController.Lock(m_trainingEnemy->GetTargetPart(part),GetPhysicsWorld());
        }
    }
    if (!held && !m_combatController.IsActionActive()) m_combatController.Detach();
    m_combatController.SetInput(input.GetMoveX(),
        input.GetMoveY());
    m_combatController.SetDistanceInput(float(input.IsKeyDown('E')) - float(input.IsKeyDown('Q')));
    const bool requested = held && !m_waitForWireRelease && m_combatController.IsLocked() &&
        !m_combatController.IsActionActive();
    if (requested && !m_combatController.IsPositioning())
        m_combatController.Attach(GetPhysicsWorld(),m_player->GetPosition(),true);
    m_combatController.SetPositioningRequested(requested);
    m_combatController.SetAttackReturnRequested(held && !m_waitForWireRelease && m_combatController.IsLocked());
    if (input.IsKeyPressed('F') && m_combatController.StartAttackApproach(GetPhysicsWorld(),
        m_player->GetPosition(), m_player->GetRigidbody(), m_wallImpactController.BlocksWireInput()))
    {
        m_waitForWireRelease = false;
        m_dualWireController.Detach(); // Attack alone owns movement and the enemy wire.
        m_wallEscapeAssistRemaining = 0;
    }
}

bool WirePlaygroundScene::IsWireTraversalActive() const
{
    return m_dualWireController.IsAnyAttached() || m_combatController.IsAttached() ||
        m_combatController.IsPositioning() || m_combatController.IsActionActive();
}

bool WirePlaygroundScene::ShouldReserveWallJump() const
{
    if (m_wallContactGraceRemaining > 0.f || m_wallEscapeAssistRemaining > 0.f) return true;
    // 壁に当たる直前の先行入力も、従来どおり壁蹴りに使う。
    const float dt = m_wallImpactController.inputBuffer;
    if (dt <= 0.f) return false;
    const auto v = m_player->GetRigidbody().GetVelocity();
    auto settings = m_wallSlideSettings;
    settings.minimumHardImpactSpeed = m_wallImpactController.minimumHardImpactSpeed;
    return PhysicsMovementSolver::MoveAndSlide(GetPhysicsWorld(), m_player->GetWorldBounds(),
        {v.x * dt, v.y * dt, v.z * dt}, v, m_playerColliderId,
        ToCollisionMask(CollisionLayer::World), 4, &settings).hardWallImpact;
}

void WirePlaygroundScene::UpdateTraversalInput(const Input& input, Camera gameplayCamera, float deltaSeconds)
{
    Rigidbody& rigidbody =
        m_player->GetRigidbody();
    bool jumpConsumed = false;

    const bool withinJumpLaunchWindow =
        m_playerController.
        IsWithinJumpLaunchWindow();

    // 地上またはジャンプ直後の通常離陸
    const bool launchAssistAllowed =
        rigidbody.IsGrounded() ||
        withinJumpLaunchWindow;

    // 地上でもジャンプ直後でもなく、壁接触中の場合だけ壁離脱を許可する
    const bool wallLaunchAssistAllowed =
        !rigidbody.IsGrounded() &&
        !withinJumpLaunchWindow &&
        m_wallContactGraceRemaining >
        0.0f;

    // 受付・キック中は現在の接続を維持し、解除直後の即再接続も短時間抑える。
    Camera wireControlCamera = gameplayCamera;
    if (m_combatController.IsLocked())
    {
        DirectX::XMFLOAT3 direction;
        if (m_combatController.GetPositioningDirection(GetPhysicsWorld(),m_player->GetPosition(),
            rigidbody.GetVelocity(),direction))
        {
            const auto p=m_player->GetPosition();
            wireControlCamera.SetPosition(p.x,p.y,p.z);
            wireControlCamera.SetTarget(p.x+direction.x,p.y,p.z+direction.z);
        }
    }
    const bool combatVisual = m_combatController.IsLocked();
    if (!input.IsKeyDown(VK_LBUTTON) || rigidbody.IsGrounded() || combatVisual ||
        m_combatController.IsActionActive() || m_wallImpactController.BlocksWireInput() || m_waitForWireRelease)
        m_dualWireController.CancelBridgeJump();
    if (combatVisual || m_combatController.IsActionActive()) m_wireAirControlController.CancelHighDive();
    m_dualWireController.SetCombatVisualMode(combatVisual);
    if (!m_dualWireController.IsSwingPrototype() || combatVisual) m_cameraController.ClearSwingAim();
    const bool lateralFlight = !combatVisual && !m_dualWireController.UsesSwingArc() &&
        !m_wallImpactController.BlocksWireInput() && !m_combatController.IsActionActive();
    const bool padHeading=m_cameraController.UsesNormalFlightFollow() && !input.IsKeyDown('A') && !input.IsKeyDown('D');
    m_dualWireController.SetStickTurnsHeading(padHeading);
    const auto flightForward = wireControlCamera.GetForwardDirection();
    const bool released = lateralFlight && m_wireAirControlController.CaptureReleasedHeading(
        input,flightForward,rigidbody.GetVelocity());
    if (!lateralFlight) m_wireAirControlController.ClearNeutralHeading();
    m_dualWireController.SetNeutralFlightHeading(m_wireAirControlController.NeutralYawOffset(),
        released,m_player->GetPosition(),flightForward);
    if (combatVisual)
    {
        const bool requested = input.IsKeyDown(VK_LBUTTON) && !m_waitForWireRelease &&
            !m_combatController.IsActionActive();
        DirectX::XMFLOAT3 heading=wireControlCamera.GetForwardDirection();
        if (m_combatController.UsesEnemyOrbitWire()) m_dualWireController.Detach();
        else m_dualWireController.UpdateCombatVisuals(GetPhysicsWorld(),m_player->GetPosition(),
            heading,requested && !m_wallImpactController.BlocksWireInput(),deltaSeconds,m_playerColliderId);
    }
    else if (!m_wallImpactController.BlocksWireInput() &&
        !m_combatController.IsActionActive() && !m_waitForWireRelease)
    {
        m_dualWireController.SetNextShotYawOffset(m_cameraController.GetSwingAimOffset());
        m_dualWireController.SetBridgeBodyBounds(m_player->GetWorldBounds(),m_player->GetPosition());
        WireInputResult wireInput{};
        const bool wantsJump = input.IsKeyPressed(VK_SPACE) || m_dualWireController.HasBufferedBridgeJump();
        if (wantsJump && input.IsKeyDown(VK_LBUTTON) && !rigidbody.IsGrounded() &&
            m_dualWireController.IsAnyAttached() && !m_dualWireController.IsPillarOrbit()) {
            if (ShouldReserveWallJump()) {
                m_dualWireController.CancelBridgeJump();
            } else {
                wireInput.release = m_dualWireController.TrySwingJump(input, rigidbody, m_player->GetPosition());
                jumpConsumed = wireInput.release.has_value() || m_dualWireController.HasBufferedBridgeJump();
            }
        }
        // 先行入力中は通常のスイングを続け、実際に離した時だけ再射出を止める。
        if (wireInput.release) {
            m_waitForWireRelease = true;
        } else {
            wireInput = m_dualWireController.UpdateInput(input,wireControlCamera,m_player->GetPosition(),
                GetPhysicsWorld(),m_playerColliderId,launchAssistAllowed,wallLaunchAssistAllowed,rigidbody.GetVelocity(),rigidbody.IsGrounded(),deltaSeconds);
        }
        if (wireInput.release)
        {
            const auto& release = *wireInput.release;
            m_traversalWireVisuals.BeginReel();
            m_cameraController.OnWireRelease(release.velocity, release.jumpStrength);
            if (release.jumpStrength > 0.f) {
                m_player->PlaySwingJumpPose(release.velocity, release.jumpStrength);
                m_audio.Play(GameAudio::Cue::SwingJump, m_swingJumpVolume * (.5f + .5f * release.jumpStrength));
            } else {
                m_player->PlayWireReleasePose(release.velocity);
            }
            m_wireAirControlController.BeginWireRelease(rigidbody, release);
            if (release.arc != WireRelease::Arc::None)
                m_wireAirControlController.CaptureSwingExitHeading(input,
                    wireControlCamera.GetForwardDirection(), release.velocity);
        }
        if (wireInput.shotStarted) {
            m_wireAirControlController.ClearNeutralHeading();
            if (m_dualWireController.IsBridgeSwing() || m_dualWireController.IsPillarOrbit() ||
                m_dualWireController.HasInputOrbitPreview()) {
                m_audio.Play(GameAudio::Cue::WireShot, m_wireShotVolume);
                m_traversalWireVisuals.BeginSwingCast(m_player->GetRenderWaist());
            } else {
                m_traversalWireVisuals.BeginNormalCast(m_player->GetRenderWaist(),
                    rigidbody.GetVelocity().y, m_dualWireController.IsSwingLaunchWaiting());
            }
            m_tensionCue = TensionCue::WaitingForLoad;
            m_speedEffects.BeginShot(rigidbody.GetVelocity().y);
            if (m_dualWireController.IsSwingPrototype()) {
                gameplayCamera = m_cameraController.CommitSwingAim(gameplayCamera);
                wireControlCamera = gameplayCamera;
            }
        }
    }
#ifdef _DEBUG
    RecordCornerFrame();
#endif

    // 接続通知は消費する。カメラの変化はモード補間にまとめる。
    m_dualWireController.ConsumeAttachmentStarted();

    const bool wireAttached = IsWireTraversalActive();

    // -----------------------------------------
    // ワイヤー中の空中操舵入力
    // -----------------------------------------

    m_wireAirControlController.UpdateState(rigidbody.IsGrounded(), wireAttached, m_wallImpactController.BlocksWireInput());

    m_wireAirControlController.UpdateInput(input, wireControlCamera.GetForwardDirection(),padHeading);

    // -----------------------------------------
    // ガス入力
    // -----------------------------------------

    m_gasBoostController.UpdateInput(input, gameplayCamera, m_wireAirControlController.CanControl(),
        m_combatController.IsAttached() || m_combatController.IsActionActive() || m_combatController.IsPositioning(),
        m_combatController.IsPositioning() || (m_combatController.IsAttached() && m_combatController.GetAction() == CombatAction::Orbit));


    // FOVはカメラ更新時にブースト状態から滑らかに変更する。
    m_gasBoostController.ConsumeBoostStarted();

    // -----------------------------------------
    // 地上移動入力
    // -----------------------------------------

    if (!jumpConsumed && input.IsKeyPressed(VK_SPACE) && !rigidbody.IsGrounded())
        m_wallImpactController.BufferJump();
    m_playerController.UpdateInput(input, gameplayCamera, !jumpConsumed);
}
