#include "WirePlaygroundScene.h"
#include "WireTargetHud.h"
#include "../Settings/GameTuning.h"
#include "../Stage/TrainingCityObject.h"
#include "../Stage/PortTraffic.h"
#include "../Stage/PortIsland.h"
#include "../../Shaders/Harbor/PortSun.hlsli"

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>
#include <Windows.h>

#include "../../Engine/Core/Application.h"
#include "../../Engine/Core/Logger.h"
#include "../../Engine/Graphics/DebugRenderer.h"
#include "../../Engine/Graphics/Renderer.h"
#include "../../Engine/Input/Input.h"
#include "../Objects/PhysicsObject.h"
#include "../Enemies/Enemy.h"

WirePlaygroundScene::WirePlaygroundScene(GameAudio& audio,RunMode mode,int stage) : m_audio(audio),m_mode(mode),m_stageNumber(std::clamp(stage,1,3)) {}
WirePlaygroundScene::~WirePlaygroundScene() = default;
#ifdef _DEBUG
std::unique_ptr<WirePlaygroundScene> WirePlaygroundScene::CreateTraining(GameAudio& audio) {
    auto scene = std::make_unique<WirePlaygroundScene>(audio);
    scene->m_harbor = false;
    return scene;
}
#endif

bool WirePlaygroundScene::OnInitialize()
{
    m_playerOrientationController.Reset();
    m_combatController.Reset();
    m_dualWireController.SetEnemyTargetingEnabled(false);
    if(m_harbor){
        if (UsesPortIsland()) {
            if (!m_dayCycle.Initialize()) return false;
            m_spawnPosition=PortIsland::West.feet;
            m_spawnHeading=PortIsland::West.headingDegrees;
        } else {
            const auto course=HarborIsland::GetCourse(m_stageNumber);
            m_spawnPosition=course.start;
            m_spawnHeading=course.heading;
        }
        m_showStageGuides=false;
        m_respawnHeight=-4.5f;
    }else{
        auto trainingEnemy = std::make_unique<Enemy>(GetPhysicsWorld(),
            DirectX::XMFLOAT3(0, 9, 170), DirectX::XMFLOAT3(3, 9, 3));
        m_trainingEnemy = trainingEnemy.get();
        if (!AddGameObject(std::move(trainingEnemy))) return false;
        if (!CreateTrainingCourses()) return false;
    }

    // -----------------------------------------
    // カメラ
    // -----------------------------------------

    Camera& camera = GetCamera();

    const float heading = DirectX::XMConvertToRadians(m_spawnHeading);
    camera.SetPosition(m_spawnPosition.x - 6.f * std::sin(heading),
                       m_spawnPosition.y + 3.f,
                       m_spawnPosition.z - 6.f * std::cos(heading));
    camera.SetTarget(m_spawnPosition.x, m_spawnPosition.y + 1.5f, m_spawnPosition.z);

    const float aspectRatio =
        static_cast<float>(
            Application::GetWidth()) /
        static_cast<float>(
            Application::GetHeight());

    camera.SetPerspective(
        60.0f,
        aspectRatio,
        0.1f,
        m_harbor?2300.f:900.f);

    if (!CreateCityStage()) return false;

    auto player =
        std::make_unique<PhysicsObject>(m_spawnPosition);
    if (UsesPortIsland()) player->SetLightDirection(PortIsland::SunRay);

    m_player = player.get();

    if (!AddGameObject(std::move(player)))
    {
        m_player = nullptr;

        LOG_ERROR("Failed to create playground player.");

        return false;
    }

    m_playerColliderId = InvalidColliderId;

    ConfigurePlayerAndCamera();

    // -----------------------------------------
    // 物理状態
    // -----------------------------------------

    m_previousPhysicsPosition = m_spawnPosition;

    m_previousPhysicsBounds = {};

    m_hasPreviousPhysicsState = false;

    if (!m_combatPresentation.Initialize()) return false;
    if (!m_wireRenderer.Initialize()) return false;
    if (m_harbor && m_mode == RunMode::TimeAttack && (!CreateCourseLights() || !m_minimap.Initialize())) return false;
    if (!m_playerShadow.Initialize()) return false;
    if (!m_particleRenderer.Initialize())
    {
        LOG_ERROR("Failed to initialize gas particle shaders.");
        return false;
    }

    // スカイボックスの初期化
    const auto skyShader = UsesPortIsland() ? L"Shaders/Harbor/PortSkyPS.hlsl" : L"Shaders/Harbor/SkyPS.hlsl";
    const auto skyOrder = UsesPortIsland() ? SkyBoxRenderer::DrawOrder::AfterOpaque : SkyBoxRenderer::DrawOrder::Background;
    if (!(m_harbor ? m_skyBoxRenderer.InitializeProcedural(skyShader, skyOrder)
                   : m_skyBoxRenderer.Initialize(L"Assets/Textures/skyebox.jpg")))
    {
        LOG_WARNING("SkyBoxRenderer initialization failed.");
    }

    m_tuning = std::make_unique<GameTuning>(*this);
    return true;
}

void WirePlaygroundScene::ConfigurePlayerAndCamera()
{
    // -----------------------------------------
    // 地上移動
    // -----------------------------------------

    m_playerController.SetMoveSpeed(
        5.0f);

    m_playerController.SetJumpSpeed(
        6.0f);

    // ジャンプ開始後0.25秒間は
    // ワイヤー離陸アシストを許可する
    m_playerController.SetJumpLaunchWindowDuration(
        0.25f);

    // 通常のPlayerControllerによる空中加速は無効
    // ワイヤー中はWireAirControlControllerが担当する
    m_playerController.SetAirAcceleration(
        0.0f);

    m_playerOrientationController.SetRotationSpeed(
        10.0f);

    m_playerOrientationController.SetMinimumSpeed(
        0.5f);

    // -----------------------------------------
    // 左右ワイヤー
    // -----------------------------------------

    // 左クリック1回で左右両方を射出する
    m_dualWireController.SetContinuousTraversal(true);
    m_dualWireController.SetLeftFireKey(
        VK_LBUTTON);

    m_dualWireController.SetRightFireKey(
        VK_LBUTTON);

    // 自動照準の探索範囲
    m_dualWireController.SetAutoAimSpread(
        0.3f);

    // 左右の射出位置を中央から少し離す
    m_dualWireController.SetAimSeparation(
        0.2f);

    m_dualWireController.SetMaximumDistance(
        80.0f);

    m_dualWireController.SetMinimumWireLength(
        1.0f);

    m_dualWireController.SetReelSpeed(
        10.0f);

    m_dualWireController.SetExtendSpeed(
        8.0f);

    m_dualWireController.SetSpringStrength(
        80.0f);

    m_dualWireController.SetDamping(
        10.0f);

    // 接続から0.15秒後に0.3秒間だけ自動巻き取り
    m_dualWireController.SetAutomaticReelSpeed(
        6.0f);

    m_dualWireController.SetAutomaticReelDuration(
        0.3f);

    m_dualWireController.SetAutomaticReelDelay(
        0.15f);

    // ワイヤー接続から0.06秒後に離陸
    m_dualWireController.SetLaunchDelay(
        0.06f);

    // 仮想アンカー方向へ引く強さ
    m_dualWireController.SetPullAcceleration(
        28.0f);

    // 離陸を優先してから引き始める
    m_dualWireController.SetPullDelay(
        0.06f);

    // アンカーへ近づく方向の最大速度
    m_dualWireController.SetMaximumPullSpeed(
        30.0f);

    // 仮想アンカー制約を柔らかくする
    m_dualWireController.SetConstraintPositionCorrection(
        0.35f);

    // アンカーから離れる速度を65%残す
    m_dualWireController.SetOutwardVelocityRetention(
        0.65f);

    // 壁際の近すぎる地点へ接続して固まることを防ぐ
    m_dualWireController.SetMinimumAttachmentDistance(
        3.0f);

    // 長押し中に解除された場合0.3秒後に次の候補へ自動接続する
    m_dualWireController.SetAutomaticReattachDelay(
        0.30f);

    // 自動切り替え後同じ建物へすぐ接続し直すことを防ぐ
    m_dualWireController.SetSameAnchorCooldown(
        0.35f);

    m_dualWireController.SetAutomaticAnchorSwitch(
        2.5f,   // アンカーから2.5m以内で解除
        -0.1f,  // アンカーが進行方向の後ろへ来たら解除
        4.0f);  // 速度4m/s以上のとき通過判定

    // -----------------------------------------
    // ワイヤー中の空中操舵
    // -----------------------------------------


    m_wireAirControlController.SetMinimumControlSpeed(
        2.0f);

    // 比較用の失速補助値。通常立体機動では初期OFF。
    m_wireAirControlController.SetMinimumAssistedSpeed(
        8.0f);

    // 1秒間に速度12の割合で失速を回復
    m_wireAirControlController.SetSpeedAssistAcceleration(
        12.0f);

    m_wireAirControlController.Reset();
    m_wallImpactController.Reset();

    // -----------------------------------------
    // ガスブースト
    // -----------------------------------------

    m_gasBoostController.SetBoostForce(
        35.0f);

    m_gasBoostController.SetMaximumSpeed(
        30.0f);

    m_gasBoostController.SetMaximumGas(
        100.0f);

    m_gasBoostController.SetGasConsumptionRate(
        18.0f);

    m_gasBoostController.SetGasRecoveryRate(
        15.0f);

    m_gasBoostController.Reset();

    // -----------------------------------------
    // 三人称カメラ
    // -----------------------------------------

    m_cameraController.SetMouseSensitivity(
        0.015f);

    // カメラを上下に回転できる範囲
    m_cameraController.SetPitchLimits(
        -40.0f,
        55.0f);

    // 壁へカメラがめり込むのを防ぐ余白
    m_cameraController.SetCollisionPadding(
        0.35f);

    // 壁際でもプレイヤーへ近づきすぎない距離
    m_cameraController.SetMinimumDistance(
        1.5f);

    // 壁から離れた後、基本距離へ戻る速さ
    m_cameraController.SetReturnSpeed(
        5.0f);

    // 上下方向の最大追従遅れ
    m_cameraController.SetMaximumVerticalLag(
        3.0f);

    // この速度で先読み距離が最大になる
    m_cameraController.SetLookAheadMaximumSpeed(
        28.0f);

    // この速度以上で自動旋回を開始する
    m_cameraController.SetAutoAlignmentMinimumSpeed(
        6.0f);

    // この速度で自動旋回速度が最大になる
    m_cameraController.SetAutoAlignmentMaximumSpeed(
        28.0f);

    // 5度以内の小さな進行方向のブレは無視する
    m_cameraController.SetAutoAlignmentDeadZoneDegrees(
        5.0f);

    // 半径0.45のカメラを包む小箱で経路を確認する
    m_cameraController.SetCollisionRadius(
        0.45f);

    // この速度で最大距離になる
    m_cameraController.SetDistanceMaximumSpeed(
        28.0f);

    // カメラ距離が変化する速さ
    m_cameraController.SetDistanceChangeSpeed(
        4.5f);

    // 注視点の高さが変化する速さ
    m_cameraController.SetTargetHeightChangeSpeed(
        5.0f);

    // 壁の角でカメラ距離が前後へ振動するのを防ぐ
    m_cameraController.SetCollisionReleaseDelay(
        0.18f);

    // 仮想アンカーを画面へ収める補正
    m_cameraController.SetWireFocusSettings(
        1.5f,  // 注視点を動かす最大距離
        0.2f,  // アンカー方向へ寄せる割合
        6.0f); // 接続・解除時の補間速度

    // 高速着地時だけ小さなカメラ衝撃を発生させる
    m_cameraController.SetLandingEffect(
        5.0f,   // 演出を開始する落下速度
        18.0f,  // 最大演出になる落下速度
        0.18f,  // 最大沈み込み
        1.5f,   // 最大Pitch変化
        12.0f); // 元へ戻る速さ

    m_cameraController.Reset(
        m_spawnHeading,
        -12.0f);
}

bool WirePlaygroundScene::IsTrainingTargetDefeated() const
{
    return m_trainingEnemy && m_trainingEnemy->IsDefeated();
}

void WirePlaygroundScene::OnUpdate(float deltaSeconds, const Input& input)
{
    GetCamera().SetAspectRatio(float(Application::GetWidth()) / Application::GetHeight());
    if (m_player == nullptr)
    {
        return;
    }

#ifdef _DEBUG
    HandleDevelopmentShortcuts(input);
#endif

    if (UsesPortIsland()) {
        m_dayCycle.Advance(deltaSeconds);
        const auto* site = input.IsKeyPressed(VK_F6) ? &PortIsland::West :
                           input.IsKeyPressed(VK_F7) ? &PortIsland::Tower :
                           input.IsKeyPressed(VK_F8) ? &PortIsland::Street : nullptr;
        if (site) {
            m_spawnPosition = site->feet;
            m_spawnHeading = site->headingDegrees;
            RespawnPlayer();
        }
    }

    // -----------------------------------------
    // 落下時のリスポーン
    // -----------------------------------------

    if (m_player->GetPosition().y < m_respawnHeight)
    {
        if(m_harbor)RecoverFromWater();else RespawnPlayer();
    }

    // -----------------------------------------
    // プレイヤーの向き
    // -----------------------------------------

    const WireLoadFrame wire = m_dualWireController.SampleLoadFrame();
    const bool wireAttached = wire.attached ||
        m_combatController.IsAttached() || m_combatController.IsPositioning();
    const float groundMoveSpeed = (!wireAttached || wire.groundLaunch.IsActive()) ? m_playerController.GetMoveSpeed() : 0.f;
    float clearance = PlayerAirPose::surfaceRange;
    const auto& body = m_player->GetRigidbody();
    if (!body.IsGrounded() && (wire.pulling || body.GetVelocity().y < -PlayerAirPose::descentThreshold)) {
        auto origin = m_player->GetPosition(); // The player's origin is at foot level.
        origin.y += .05f;
        PhysicsRaycastHit floor{};
        if (GetPhysicsWorld().Raycast({origin, {0,-1,0}}, clearance + .05f, floor,
            m_playerColliderId, ToCollisionMask(CollisionLayer::World)) && floor.collision.normal.y > .6f)
            clearance = (std::max)(0.f, floor.collision.distance - .05f);
    }
    m_playerOrientationController.Update(
        m_player->GetTransform(),
        m_player->GetRigidbody(),
        deltaSeconds);
    m_player->PrepareRender(GetRenderAlpha());
    m_player->UpdatePlayerPose(deltaSeconds, groundMoveSpeed, clearance, {
        .attached = wireAttached,
        .pulling = wire.pulling,
        .normalAirPhase = wire.shot.NormalAirPhase(),
        .orbitDirection = wire.orbit.poseDirection,
        .groundLaunch = wire.groundLaunch
    });
    UpdateWireTension(wire, deltaSeconds);
    if (m_combatController.IsLocked() || m_combatController.IsActionActive() ||
        m_wallImpactController.BlocksWireInput())
        m_speedEffects = {};
    else
        m_speedEffects.Update(m_speedSettings, wire, body.GetVelocity(), body.IsGrounded(), deltaSeconds);

    const Camera gameplayCamera = UpdateTraversalCamera(input, deltaSeconds, wire);
    UpdateCombatInput(input, gameplayCamera);
    // Wall avoidance and framing affect the displayed view after the control camera is captured.
    m_cameraController.FinalizeView(GetCamera(), m_player->GetRenderBounds(),
        GetPhysicsWorld(), m_playerColliderId, deltaSeconds, PlayerViewScale(wire), m_speedEffects.FovDegrees());
    m_traversalWireVisuals.AdvanceCast(deltaSeconds);
    UpdateTraversalInput(input, gameplayCamera, deltaSeconds);
    m_traversalWireVisuals.UpdateTurn(body.GetVelocity(),deltaSeconds);
    const float airspeed = body.IsGrounded() ? 0.f : GetPlayerSpeed();
    const FlightWindProximity::Surroundings surroundings{
        GetPhysicsWorld(), m_playerColliderId, m_city ? m_city->BridgeDecks() : std::span<const ColliderId>{},
        m_harbor ? std::optional{HarborIsland::WaterSurfaceY} : std::nullopt
    };
    m_windProximity.Update(m_windProximitySettings, surroundings, m_player->GetRenderPosition(),
        GetCamera().GetRightDirection(), airspeed, deltaSeconds);
    UpdateFlightWindAudio(airspeed, deltaSeconds);
    UpdateGasParticles(deltaSeconds);
    AddDebugGeometry();
}

void WirePlaygroundScene::UpdateWireTension(const WireLoadFrame& wire, float dt)
{
    if (!wire.attached || m_combatController.IsLocked()) {
        m_tensionCue = TensionCue::Idle;
        return;
    }
    if (m_tensionCue == TensionCue::Idle) return;
    if (wire.shot.phase == WirePullPhase::PullStarted)
        m_tensionCue = TensionCue::WaitingForPose;
    // The first load arms the reel; playback still waits for the displayed pull pose.
    if (wire.shot.phase != WirePullPhase::Inactive && m_tensionCue != TensionCue::WaitingForPose) return;
    if (wire.pulling && dt > 0.f && m_player->IsInWirePullPose())
        PresentWireTension(wire.shot.source);
}

void WirePlaygroundScene::PresentWireTension(WirePullSource source)
{
    float strength = .75f; // The ground takeoff is announced before the launch impulse.
    if (m_tensionCue != TensionCue::Idle) {
        m_tensionCue = TensionCue::Idle;
        m_speedEffects.OnTension(m_speedSettings, source);
        if (source == WirePullSource::NormalAir) {
            strength = m_speedEffects.LastTensionStrength();
        } else if (source == WirePullSource::Bridge || source == WirePullSource::PillarOrbit) {
            const auto velocity = m_player->GetRigidbody().GetVelocity();
            const float speed = source == WirePullSource::Bridge ? GetPlayerSpeed() : std::hypot(velocity.x, velocity.z);
            strength = std::lerp(.45f, 1.f, std::clamp(speed / 32.f, 0.f, 1.f));
        }
        m_audio.Play(GameAudio::Cue::WireTension, m_wireTensionVolume);
    }
    m_traversalWireVisuals.PullTaut(strength);
}

void WirePlaygroundScene::UpdateFlightWindAudio(float airspeed, float dt)
{
    const float target = std::clamp((airspeed - m_windStartSpeed) / 32.f, 0.f, 1.f);
    const float response = target > m_flightWindStrength ? .15f : m_windFadeSeconds;
    m_flightWindStrength += (target - m_flightWindStrength) * (1.f - std::exp(-dt / response));

    // Bridge and fan accents share the fast loop and its volume control.
    const float fast = std::clamp(2.f * m_flightWindStrength - 1.f, 0.f, 1.f);
    const auto* traffic = m_city ? m_city->Traffic() : nullptr;
    const float pass = (std::max)(m_windProximity.BridgeGust() * m_flightWindStrength,
                                  traffic ? .38f * traffic->GustStrength() : 0.f);
    m_audio.StartLoop(GameAudio::Cue::FlightWind, m_flightWindVolume * m_flightWindStrength);
    m_audio.StartLoop(GameAudio::Cue::FastFlightWind, m_fastWindVolume * (fast * fast * (3.f - 2.f * fast) + pass));
}

void WirePlaygroundScene::UpdateGasParticles(float deltaSeconds)
{
    const auto& rigidbody = m_player->GetRigidbody();
    const auto gasVelocity=rigidbody.GetVelocity();
    const bool gasAttached=m_dualWireController.IsAnyAttached() || m_combatController.IsAttached() || m_combatController.IsPositioning();
    const bool gasMoving=gasAttached && !rigidbody.IsGrounded() && !m_wallImpactController.BlocksWireInput();
    if(gasMoving && gasVelocity.y>1.f && m_previousGasVerticalSpeed<=1.f) m_gasPulseRemaining=.14f;
    m_previousGasVerticalSpeed=gasVelocity.y;
    m_gasPulseRemaining=(std::max)(0.f,m_gasPulseRemaining-deltaSeconds);
    float gasIntensity=gasMoving ? .65f : 0.f;
    if(gasMoving && m_gasPulseRemaining>0.f) gasIntensity=1.6f;
    if(m_combatController.GetAction()==CombatAction::AttackApproach) gasIntensity=1.1f;
    if(m_gasBoostController.IsBoosting()) gasIntensity=2.2f;
    const auto rotation=m_player->GetTransform().GetRotation();
    const auto orientation=DirectX::XMMatrixRotationRollPitchYaw(rotation.x,rotation.y,rotation.z);
    DirectX::XMFLOAT3 gasForward,gasRight;
    DirectX::XMStoreFloat3(&gasForward,DirectX::XMVector3TransformNormal(DirectX::XMVectorSet(0,0,1,0),orientation));
    DirectX::XMStoreFloat3(&gasRight,DirectX::XMVector3TransformNormal(DirectX::XMVectorSet(1,0,0,0),orientation));
    const auto gasWaist=m_player->GetRenderWaist();
    m_gasParticles.Update(deltaSeconds,gasWaist,gasForward,gasRight,gasVelocity,gasIntensity);
}

float WirePlaygroundScene::GetFogProtectedRadius() const
{
    return (std::max)(m_dualWireController.GetLeftWire().GetMaximumDistance(),
                      m_dualWireController.GetRightWire().GetMaximumDistance());
}

void WirePlaygroundScene::OnDrawBackground()
{
    auto& camera = GetCamera();
    const auto origin = m_player ? m_player->GetRenderPosition() : camera.GetPosition();
    DistanceFog fog;
    fog.originAndStart = {origin.x, origin.y, origin.z, (std::max)(m_cityFogStart, GetFogProtectedRadius())};
    fog.colorAndStrength = {0.62f, 0.64f, 0.69f, m_cityFogEnabled ? m_cityFogStrength : 0.f};
    camera.SetDistanceFog(fog);
    if (UsesPortIsland()) {
        m_dayCycle.Bind();
        if (m_player) m_player->SetLightColors(m_dayCycle.PlayerKey(), m_dayCycle.PlayerFill());
    } else {
        m_skyBoxRenderer.Draw(camera);
    }
}

void WirePlaygroundScene::OnDrawEffects()
{
    // Opaque geometry has filled the depth buffer. Draw the exposed sky
    // before the wire, wind, and other blended effects.
    if (UsesPortIsland()) {
        m_skyBoxRenderer.Draw(GetCamera());
        if (m_city) m_city->DrawEffects(GetCamera(),m_dayCycle.LampsOn());
        PortDayCycle::Unbind();
    }
    DrawPlayerShadow();
    DrawCourseLights();
    if (m_trainingEnemy && m_combatController.IsLocked())
        m_trainingEnemy->DrawLockOutline(m_combatPresentation,GetCamera());
    if(m_player) {
        const auto waist=m_player->GetRenderWaist();
        const auto rotation=m_player->GetTransform().GetRotation();
        const auto orientation=DirectX::XMMatrixRotationRollPitchYaw(rotation.x,rotation.y,rotation.z);
        DirectX::XMFLOAT3 right;
        DirectX::XMStoreFloat3(&right,DirectX::XMVector3TransformNormal(DirectX::XMVectorSet(1,0,0,0),orientation));
        TraversalWireVisuals::View view{{}, GetCamera().GetPosition(), GetCamera().GetForwardDirection()};
        DirectX::XMStoreFloat4x4(&view.viewProjection, GetCamera().GetViewMatrix() * GetCamera().GetProjectionMatrix());
        if (!m_player->TryGetRenderWireNozzles(view.nozzles)) {
            using namespace DirectX;
            const auto center=XMLoadFloat3(&waist);
            const auto offset=XMLoadFloat3(&right)*.14f;
            XMStoreFloat3(&view.nozzles[0],center-offset);
            XMStoreFloat3(&view.nozzles[1],center+offset);
        }
        std::vector<WireSegment> wires;
        const auto& left=m_dualWireController.GetLeftWire();
        const auto& rightWire=m_dualWireController.GetRightWire();
        DirectX::XMFLOAT3 attackAnchor;
        const bool showColors=m_showSwingColors && m_dualWireController.IsSwingPrototype() && !m_combatController.IsAttached();
        const bool combatAnchor=m_combatController.GetAnchor(GetPhysicsWorld(),attackAnchor);
        if (!combatAnchor && !m_combatController.IsLocked()) {
            DirectX::XMFLOAT3 forward;
            DirectX::XMStoreFloat3(&forward,DirectX::XMVector3TransformNormal(DirectX::XMVectorSet(0,0,1,0),orientation));
            m_traversalWireVisuals.Append(wires,m_dualWireController,GetPhysicsWorld(),m_playerColliderId,
                waist,right,forward,showColors,view);
        } else {
            m_traversalWireVisuals={};
            if(combatAnchor) {
                wires.push_back({view.nozzles[0],attackAnchor});
                wires.push_back({view.nozzles[1],attackAnchor});
                wires.back().showTip=false;
            } else {
                if(left.IsAttached())wires.push_back({view.nozzles[0],left.GetAnchorPoint()});
                if(rightWire.IsAttached())wires.push_back({view.nozzles[1],rightWire.GetAnchorPoint()});
            }
            if(showColors) {
                size_t index=0;
                if(left.IsAttached())wires[index++].tint=m_dualWireController.GetSwingSide()==1 ? DirectX::XMFLOAT3(1,.65f,.08f) : DirectX::XMFLOAT3(.2f,.65f,1);
                if(rightWire.IsAttached())wires[index].tint=m_dualWireController.GetSwingSide()==2 ? DirectX::XMFLOAT3(1,.65f,.08f) : DirectX::XMFLOAT3(.2f,.65f,1);
            }
        }
        m_wireRenderer.Draw(GetCamera(),wires);
    }
    m_particleRenderer.Draw(GetCamera(),m_gasParticles.GetParticles());
}

void WirePlaygroundScene::DrawTargetMarkers()
{
    if (m_player) {
        const auto& left = m_dualWireController.GetLeftWire();
        const auto& rightWire = m_dualWireController.GetRightWire();
        if (m_dualWireController.IsSwingPrototype() && !m_waitForWireRelease &&
            !(m_combatController.IsLocked() && m_combatController.UsesEnemyOrbitWire()) &&
            !m_wallImpactController.BlocksWireInput() && (left.HasTargetCandidate() || rightWire.HasTargetCandidate())) {
            using WireTargetHud::Mark;
            const bool next = m_dualWireController.IsAnyAttached();
            const auto& camera = GetCamera();
            if(m_dualWireController.HasInputOrbitPreview()) {
                const auto& support=m_dualWireController.OrbitPreviewWire();
                if (support.HasTargetCandidate())
                    WireTargetHud::Draw(camera, m_dualWireController.OrbitPreviewPoint(), Mark::Pillar, next);
            } else if (m_dualWireController.HasSharedPreview() && left.HasTargetCandidate() && rightWire.HasTargetCandidate()) {
                const auto a=left.GetTargetCandidatePoint(), b=rightWire.GetTargetCandidatePoint();
                const DirectX::XMFLOAT3 center{(a.x+b.x)*.5f,(a.y+b.y)*.5f,(a.z+b.z)*.5f};
                const auto mark = m_dualWireController.HasPillarPreview() ? Mark::Pillar : Mark::Swing;
                WireTargetHud::Draw(camera, center, mark, next);
            } else {
                if (left.HasTargetCandidate())
                    WireTargetHud::Draw(camera, left.GetTargetCandidatePoint(), Mark::Left, next);
                if (rightWire.HasTargetCandidate())
                    WireTargetHud::Draw(camera, rightWire.GetTargetCandidatePoint(), Mark::Right, next);
            }
        }
    }
    if (m_trainingEnemy && m_combatController.IsLocked() && !m_trainingEnemy->IsDefeated())
    {
        m_combatPresentation.BeginMarkers(GetCamera());
        for (unsigned part=0;part<Enemy::PartCount;++part)
        {
            DirectX::XMFLOAT3 point;
            if(!m_trainingEnemy->GetTargetPart(part).Resolve(GetPhysicsWorld(),point))continue;
            const auto origin=GetCamera().GetPosition();
            const auto difference=DirectX::XMVectorSubtract(DirectX::XMLoadFloat3(&point),DirectX::XMLoadFloat3(&origin));
            const float distance=DirectX::XMVectorGetX(DirectX::XMVector3Length(difference));
            DirectX::XMFLOAT3 direction;
            DirectX::XMStoreFloat3(&direction,DirectX::XMVector3Normalize(difference));
            PhysicsRaycastHit hit;
            const bool occluded=distance>.001f && GetPhysicsWorld().Raycast({origin,direction},distance,hit,
                m_trainingEnemy->GetColliderId(),ToCollisionMask(CollisionLayer::World));
            m_combatPresentation.AddMarker(point,part==m_combatController.GetSelectedPart(),
                m_combatController.GetAction()==CombatAction::AttackApproach,occluded);
        }
        m_combatPresentation.EndMarkers();
    }
}

void WirePlaygroundScene::DrawPlayerShadow()
{
    if (!m_player) return;
    const auto waist = m_player->GetRenderWaist();
    DirectX::XMFLOAT3 ray;
    DirectX::XMStoreFloat3(&ray, DirectX::XMVector3Normalize(DirectX::XMLoadFloat3(&m_player->GetLightDirection())));
    PhysicsRaycastHit surface{};
    if (GetPhysicsWorld().Raycast({waist,ray}, PlayerShadowRenderer::range, surface, m_playerColliderId,
        ToCollisionMask(CollisionLayer::World))) {
        m_playerShadow.Draw(m_player->GetRenderModel(), m_player->GetRenderModelWorld(), GetCamera(),
            waist, ray, surface.collision, Renderer::GetSceneDepth(),
            UsesPortIsland() ? m_dayCycle.ShadowOpacity() : 1.f);
    }
}

void WirePlaygroundScene::
AddStageGuideGeometry()
{
    DebugRenderer& debugRenderer =
        GetDebugRenderer();
    if (m_wireAirControlController.HasClearanceDebug()) {
        debugRenderer.AddLine(m_wireAirControlController.ClearanceStart(),
            m_wireAirControlController.ClearanceHit(),{1,.2f,.2f,1});
        debugRenderer.AddLine(m_wireAirControlController.ClearanceStart(),
            m_wireAirControlController.ClearanceGoal(),{.2f,1,.3f,1});
    }


    constexpr float gridMinimum =
        -100.0f;

    constexpr float gridMaximum =
        100.0f;

    constexpr int gridStep =
        10;

    // 床より少し上へ表示して、
    // Z-fightingを防ぐ
    constexpr float gridHeight =
        0.02f;

    // -----------------------------------------
    // 10m間隔のグリッド
    // -----------------------------------------

    for (int coordinate = -100;
        coordinate <= 100;
        coordinate += gridStep)
    {
        const bool isCenterLine =
            coordinate == 0;

        DirectX::XMFLOAT4 gridColor
        {
            0.16f,
            0.16f,
            0.2f,
            1.0f
        };

        if (isCenterLine)
        {
            gridColor =
            {
                0.35f,
                0.35f,
                0.4f,
                1.0f
            };
        }

        // Z方向の線
        debugRenderer.AddLine(
            DirectX::XMFLOAT3(
                static_cast<float>(
                    coordinate),
                gridHeight,
                gridMinimum),

            DirectX::XMFLOAT3(
                static_cast<float>(
                    coordinate),
                gridHeight,
                gridMaximum),

            gridColor);

        // X方向の線
        debugRenderer.AddLine(
            DirectX::XMFLOAT3(
                gridMinimum,
                gridHeight,
                static_cast<float>(
                    coordinate)),

            DirectX::XMFLOAT3(
                gridMaximum,
                gridHeight,
                static_cast<float>(
                    coordinate)),

            gridColor);
    }

    // -----------------------------------------
    // ワールド軸
    // -----------------------------------------

    // X軸は赤
    debugRenderer.AddLine(
        DirectX::XMFLOAT3(
            gridMinimum,
            gridHeight + 0.01f,
            0.0f),

        DirectX::XMFLOAT3(
            gridMaximum,
            gridHeight + 0.01f,
            0.0f),

        DirectX::XMFLOAT4(
            0.65f,
            0.1f,
            0.1f,
            1.0f));

    // Z軸は青
    debugRenderer.AddLine(
        DirectX::XMFLOAT3(
            0.0f,
            gridHeight + 0.01f,
            gridMinimum),

        DirectX::XMFLOAT3(
            0.0f,
            gridHeight + 0.01f,
            gridMaximum),

        DirectX::XMFLOAT4(
            0.1f,
            0.35f,
            0.8f,
            1.0f));

    // -----------------------------------------
    // 中央道路の境界
    // -----------------------------------------

    constexpr float centralRoadHalfWidth =
        8.0f;

    const DirectX::XMFLOAT4 roadColor
    {
        0.7f,
        0.65f,
        0.15f,
        1.0f
    };

    debugRenderer.AddLine(
        DirectX::XMFLOAT3(
            -centralRoadHalfWidth,
            gridHeight + 0.02f,
            gridMinimum),

        DirectX::XMFLOAT3(
            -centralRoadHalfWidth,
            gridHeight + 0.02f,
            gridMaximum),

        roadColor);

    debugRenderer.AddLine(
        DirectX::XMFLOAT3(
            centralRoadHalfWidth,
            gridHeight + 0.02f,
            gridMinimum),

        DirectX::XMFLOAT3(
            centralRoadHalfWidth,
            gridHeight + 0.02f,
            gridMaximum),

        roadColor);

    // -----------------------------------------
    // スタート地点
    // -----------------------------------------

    constexpr float spawnMarkerSize =
        2.0f;

    const DirectX::XMFLOAT4 spawnColor
    {
        0.1f,
        1.0f,
        0.2f,
        1.0f
    };

    debugRenderer.AddLine(
        DirectX::XMFLOAT3(
            m_spawnPosition.x -
            spawnMarkerSize,
            gridHeight + 0.03f,
            m_spawnPosition.z),

        DirectX::XMFLOAT3(
            m_spawnPosition.x +
            spawnMarkerSize,
            gridHeight + 0.03f,
            m_spawnPosition.z),

        spawnColor);

    debugRenderer.AddLine(
        DirectX::XMFLOAT3(
            m_spawnPosition.x,
            gridHeight + 0.03f,
            m_spawnPosition.z -
            spawnMarkerSize),

        DirectX::XMFLOAT3(
            m_spawnPosition.x,
            gridHeight + 0.03f,
            m_spawnPosition.z +
            spawnMarkerSize),

        spawnColor);
}

void WirePlaygroundScene::RespawnPlayer()
{
    if (m_city && m_city->Traffic()) m_city->Traffic()->ResetUpdraft();
    m_traversalWireVisuals={};
    m_tensionCue = TensionCue::Idle;
    m_speedEffects = {};
    m_windProximity = {};
    m_playerOrientationController.Reset();
    m_dualWireController.SetBridgeCourseActive(false);
#ifdef _DEBUG
    m_cornerMode = -1;
#endif
    m_gasParticles.Clear();
    m_gasPulseRemaining=m_previousGasVerticalSpeed=0;
    m_combatController.Reset();
    m_waitForWireRelease = true;
    if (m_player == nullptr)
    {
        return;
    }

    m_dualWireController.Detach();

    m_dualWireController.ResetLaunchAssist();

    m_player->SetPosition(
        m_spawnPosition.x,
        m_spawnPosition.y,
        m_spawnPosition.z);
    m_player->ResetRenderHistory();
    m_player->RestartPlayerPose();
    m_dualWireController.ResetGroundRelaunch();

    m_wallContactGraceRemaining =
        0.0f;

    m_lastWallNormal =
    {
        0.0f,
        0.0f,
        0.0f
    };

    m_wallEscapeAssistRemaining =
        0.0f;

    m_wallEscapeNormal =
    {
        0.0f,
        0.0f,
        0.0f
    };

    Rigidbody& rigidbody =
        m_player->GetRigidbody();

    rigidbody.SetVelocity(
        0.0f,
        0.0f,
        0.0f);

    rigidbody.ClearForces();

    rigidbody.SetGrounded(
        false);

    // カメラを初期状態へ戻す
    m_cameraController.Reset(
        m_spawnHeading,
        -12.0f);

    m_wireAirControlController.Reset();
    m_wallImpactController.Reset();

    m_gasBoostController.Reset();

    m_previousPhysicsPosition =
        m_spawnPosition;

    m_previousPhysicsBounds =
        m_player->GetWorldBounds();

    m_hasPreviousPhysicsState =
        false;


    if (m_playerColliderId !=
        InvalidColliderId)
    {
        GetPhysicsWorld().
            UpdateOrientedBox(
                m_playerColliderId,
                m_player->GetOrientedBounds());
    }
}

void WirePlaygroundScene::AddDebugGeometry()
{
    if (m_player == nullptr)
    {
        return;
    }

    DebugRenderer& debugRenderer =
        GetDebugRenderer();

    if (m_trainingEnemy && m_trainingEnemy->GetColliderId() != InvalidColliderId)
    {
        auto target = m_trainingEnemy->GetPosition();
        target.y += 9;
        const float healthRatio = m_trainingEnemy->GetHealth() / m_trainingEnemy->GetMaximumHealth();
        debugRenderer.AddLine({target.x-4,target.y+3,target.z}, {target.x+4,target.y+3,target.z}, {.5f,.1f,.1f,1});
        debugRenderer.AddLine({target.x-4,target.y+3,target.z}, {target.x-4+8*healthRatio,target.y+3,target.z}, {.2f,1,.3f,1});
#ifdef _DEBUG
        DirectX::XMFLOAT3 passPoint;
        if (m_combatController.GetRushPoint(GetPhysicsWorld(), passPoint))
        {
            debugRenderer.AddBox({passPoint.x-.4f,passPoint.y-.4f,passPoint.z-.4f},
                {passPoint.x+.4f,passPoint.y+.4f,passPoint.z+.4f}, {1,.2f,.7f,1});
        }
#endif
    }

    // -----------------------------------------
    // ステージ案内表示
    // -----------------------------------------

    const DirectX::XMFLOAT3 playerPosition =
        m_player->GetRenderPosition();
#ifdef _DEBUG
    if (m_showStageGuides)
    {
        // ステージ外周
        debugRenderer.AddBox(
            m_floorBounds.minimum,
            m_floorBounds.maximum,
            DirectX::XMFLOAT4(
                0.25f,
                0.25f,
                0.3f,
                1.0f));

        // グリッド・道路・スタート地点
        AddStageGuideGeometry();

        // 建物Collider
        for (const Building& building :
            m_buildings)
        {
            debugRenderer.AddBox(
                building.bounds.minimum,
                building.bounds.maximum,
                DirectX::XMFLOAT4(
                    0.1f,
                    0.8f,
                    0.9f,
                    1.0f));
        }
    }

    // -----------------------------------------
    // プレイヤー
    // -----------------------------------------

    debugRenderer.AddBox(
        m_player->GetOrientedBounds(),
        DirectX::XMFLOAT4(
            0.0f,
            1.0f,
            0.0f,
            1.0f));

    // -----------------------------------------
    // 仮想アンカー（ステージガイド有効時のみ）
    // -----------------------------------------

    DirectX::XMFLOAT3 virtualAnchor{};

    if (m_showStageGuides && m_dualWireController.
        TryGetVirtualAnchor(
            virtualAnchor))
    {
        // 仮想アンカーは確認用に黄色で表示
        debugRenderer.AddLine(
            playerPosition,
            virtualAnchor,
            DirectX::XMFLOAT4(
                1.0f,
                1.0f,
                0.0f,
                1.0f));
    }

#endif

    // -----------------------------------------
    // ガス残量
    // -----------------------------------------

    constexpr float gasBarWidth =
        2.0f;

    const float gasRatio =
        m_gasBoostController.
        GetGasRatio();

    const DirectX::XMFLOAT3 gasBarStart
    {
        playerPosition.x -
            gasBarWidth * 0.5f,

        playerPosition.y +
            2.5f,

        playerPosition.z
    };

    const DirectX::XMFLOAT3 gasBarMaximumEnd
    {
        playerPosition.x +
            gasBarWidth * 0.5f,

        playerPosition.y +
            2.5f,

        playerPosition.z
    };

    const DirectX::XMFLOAT3 gasBarCurrentEnd
    {
        gasBarStart.x +
            gasBarWidth * gasRatio,

        gasBarStart.y,
        gasBarStart.z
    };

    // 最大量
    debugRenderer.AddLine(
        gasBarStart,
        gasBarMaximumEnd,
        DirectX::XMFLOAT4(
            0.5f,
            0.0f,
            0.0f,
            1.0f));

    // 現在量
    debugRenderer.AddLine(
        gasBarStart,
        gasBarCurrentEnd,
        DirectX::XMFLOAT4(
            0.0f,
            1.0f,
            0.0f,
            1.0f));
}

void WirePlaygroundScene::OnShutdown()
{
    m_tuning.reset();

    m_skyBoxRenderer.Shutdown();
    m_dayCycle = {};

    m_city=nullptr;

    m_gasParticles.Clear();
    m_wireRenderer.Shutdown();
    m_bridgeLights.Shutdown();
    m_pairedPierLights.Shutdown();
    m_airArcLights.Shutdown();
    m_terraceLights.Shutdown();
    m_ascentRoofTrim.Shutdown();
    m_minimap.Shutdown();
    m_courseLightShader.Reset();
    m_particleRenderer.Shutdown();
    m_combatPresentation.Shutdown();
    m_combatController.Reset();
    m_trainingEnemy = nullptr;
    m_dualWireController.Detach();
    m_wireAirControlController.Reset();
    m_wallImpactController.Reset();

    if (m_playerColliderId !=
        InvalidColliderId)
    {
        GetPhysicsWorld().RemoveCollider(
            m_playerColliderId);

        m_playerColliderId =
            InvalidColliderId;
    }

    for (Building& building :
        m_buildings)
    {
        if (building.colliderId ==
            InvalidColliderId)
        {
            continue;
        }

        GetPhysicsWorld().RemoveCollider(
            building.colliderId);

        building.colliderId =
            InvalidColliderId;
    }

    m_buildings.clear();

    if (m_floorColliderId !=
        InvalidColliderId)
    {
        GetPhysicsWorld().RemoveCollider(
            m_floorColliderId);

        m_floorColliderId =
            InvalidColliderId;
    }

    m_player =
        nullptr;

    m_previousPhysicsPosition =
    {
        0.0f,
        0.0f,
        0.0f
    };

    m_previousPhysicsBounds = {};

    m_hasPreviousPhysicsState =
        false;
}

DirectX::XMFLOAT3 WirePlaygroundScene::GetFlightVelocityInView() const
{
    if (!m_player || m_player->GetRigidbody().IsGrounded()) return {};
    const auto velocity = m_player->GetRigidbody().GetVelocity();
    DirectX::XMFLOAT3 result;
    DirectX::XMStoreFloat3(&result, DirectX::XMVector3TransformNormal(
        DirectX::XMLoadFloat3(&velocity), GetCamera().GetViewMatrix()));
    return result;
}

float WirePlaygroundScene::GetPlayerSpeed() const
{
    if (!m_player)
    {
        return 0.0f;
    }

    const auto velocity =
        m_player->GetRigidbody().GetVelocity();

    return std::sqrt(
        velocity.x * velocity.x +
        velocity.y * velocity.y +
        velocity.z * velocity.z
    );
}
