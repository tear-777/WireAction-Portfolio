#include "WirePlaygroundScene.h"
#include "../Objects/PhysicsObject.h"
#include "../../Engine/Input/Input.h"

float WirePlaygroundScene::PlayerViewScale(const WireLoadFrame& load) const
{
    if (load.groundLaunch.IsActive()) return m_playerViewScale.ground;
    if (load.shot.IsLoadedBridge()) return m_playerViewScale.bridge;
    if (load.shot.source == WirePullSource::PillarOrbit) return m_playerViewScale.pillar;
    // 接続中の地面すれすれの移動では、一瞬の接地で地上の構図に戻さない。
    if (!load.attached && m_player->GetRigidbody().IsGrounded()) return m_playerViewScale.ground;
    return m_playerViewScale.flight;
}

Camera WirePlaygroundScene::UpdateTraversalCamera(const Input& input, float deltaSeconds, const WireLoadFrame& load)
{
    const bool cameraWireAttached = IsWireTraversalActive();

    // The planted stance and the displayed pull are already synchronized with the animation.
    auto preparation = WireCameraPreparation::None;
    if (load.groundLaunch.IsActive()) {
        preparation = load.groundLaunch.phase == GroundLaunchPreparation::Phase::Braced
            ? WireCameraPreparation::Braced : WireCameraPreparation::LastStep;
    } else if (load.shot.source == WirePullSource::NormalAir && m_tensionCue != TensionCue::Idle) {
        preparation = WireCameraPreparation::AirCast;
    }
    m_cameraController.SetWirePreparation(preparation);

    DirectX::XMFLOAT3 cameraWireAnchor{};

    if (!m_combatController.IsLocked() && m_dualWireController.
        TryGetVirtualAnchor(
            cameraWireAnchor))
    {
        m_cameraController.
            SetWireFocusTarget(
                cameraWireAnchor);
    }
    else
    {
        m_cameraController.
            ClearWireFocusTarget();
    }

    m_cameraController.SetMode(
        cameraWireAttached ? CameraMode::Wire : CameraMode::Normal);
    DirectX::XMFLOAT3 combatFocus;
    const bool trackEnemy = m_combatController.GetSelectedPosition(GetPhysicsWorld(), combatFocus);
    m_cameraController.SetCombatFocus(trackEnemy, trackEnemy ? combatFocus : DirectX::XMFLOAT3{});
    // Keep the surviving target visible through exit and the following unlocked-wire phase.
    m_cameraController.SetCombatExitTracking(trackEnemy && !m_combatController.IsAttached() && !m_combatController.IsPositioning());
    m_cameraController.SetOrbitComposition(trackEnemy && (m_combatController.IsAttached() || m_combatController.IsPositioning()) &&
        m_combatController.GetAction() == CombatAction::Orbit);

    m_wireAirControlController.UpdateState(m_player->GetRigidbody().IsGrounded(), cameraWireAttached,
        m_wallImpactController.BlocksWireInput());
    const bool airborne = !m_player->GetRigidbody().IsGrounded();
    const bool gamepadFlightLook = airborne && input.IsGamepadConnected() && !input.IsMouseCaptured() &&
        !m_combatController.IsLocked() && !m_combatController.IsActionActive();
    m_cameraController.SetGamepadFlightLook(gamepadFlightLook);
    m_cameraController.SetTraversalSteeringActive(m_wireAirControlController.IsTraversalActive());
    m_cameraController.SetSwingFraming(load.swingLoaded, load.canFrameSwingAscent,
        m_dualWireController.SwingEntryHeading(), load.orbit.turnRate);
    m_cameraController.SetBridgeArcView(load.shot.IsLoadedBridge());
    m_cameraController.SetNormalArcView(load.normalArc);
    const bool inputOrbit = load.orbit.inputSupport.has_value();
    const auto orbitSupport = load.orbit.inputSupport.value_or(DirectX::XMFLOAT3{});
    m_cameraController.SetInputOrbitView(inputOrbit);
    m_cameraController.SetFlightComposition(!m_player->GetRigidbody().IsGrounded() &&
        !m_dualWireController.UsesSwingArc() && !m_combatController.IsLocked() &&
        !m_combatController.IsActionActive() && !m_wallImpactController.BlocksWireInput(),
        cameraWireAttached ? m_dualWireController.HighDiveReleaseCredit() : 0.f,
        m_harbor ? std::optional{HarborIsland::WaterSurfaceY} : std::nullopt);
    m_cameraController.SetNormalFlightFollow(gamepadFlightLook && m_wireAirControlController.CanControl() &&
        !m_dualWireController.UsesSwingArc() && !inputOrbit && !m_wallImpactController.BlocksWireInput());
    // Rendered attachment directions inform the visual bank, never the controls.
    DirectX::XMFLOAT3 rollSupport=orbitSupport;
    int rollSupportCount=inputOrbit ? 1 : 0;
    if(!inputOrbit) {
        for(const auto* wire : {&m_dualWireController.GetLeftWire(),&m_dualWireController.GetRightWire()}) {
            if(!wire->IsAttached()) continue;
            const auto anchor=wire->GetAnchorPoint();
            rollSupport.x+=anchor.x;rollSupport.y+=anchor.y;rollSupport.z+=anchor.z;
            ++rollSupportCount;
        }
        if(rollSupportCount>0) {
            rollSupport.x/=rollSupportCount;rollSupport.y/=rollSupportCount;rollSupport.z/=rollSupportCount;
        }
    }
    m_cameraController.SetRollSupport(rollSupportCount>0,rollSupport);
    const auto fallBounds=m_player->GetWorldBounds();
    DiveWireState diveWire = DiveWireState::None;
    if (airborne && load.attached &&
        !m_combatController.IsLocked() && !m_combatController.IsActionActive()) {
        diveWire = load.pulling ? DiveWireState::Pulling : DiveWireState::Slack;
    }
    m_cameraController.SetFreeFallView(airborne && !cameraWireAttached,
        {(fallBounds.minimum.x+fallBounds.maximum.x)*.5f,fallBounds.minimum.y,
         (fallBounds.minimum.z+fallBounds.maximum.z)*.5f}, diveWire);
    m_cameraController.SetWallKickActive(m_wallImpactController.IsKickActive());
    m_cameraController.Update(
        GetCamera(),
        input,
        m_player->GetRenderPosition(),
        m_player->GetRigidbody().
        GetVelocity(),
        m_gasBoostController.IsBoosting(),
        GetPhysicsWorld(),
        m_playerColliderId,
        deltaSeconds,
        gamepadFlightLook && input.IsKeyDown(VK_LBUTTON) && !input.IsKeyDown(VK_GAMEPAD_LEFT_TRIGGER) &&
            !input.IsKeyDown('A') && !input.IsKeyDown('D')
            ? m_dualWireController.AttachedTurnHeadingLimit(m_player->GetPosition(),input.GetStickMoveX())
            : std::nullopt);

    if (!m_dualWireController.UsesSwingArc() && !m_combatController.IsLocked() &&
        !m_combatController.IsActionActive())
    {
        const float yawDelta=m_cameraController.SynchronizeSwingSteering();
        m_wireAirControlController.RebaseSteering(yawDelta);
    }
    if (gamepadFlightLook) {
        // The shot ray also needs a stable origin when the display orbits the player.
        const auto& p = m_player->GetPosition();
        return m_cameraController.BuildControlCamera(GetCamera(),
            {p.x, (fallBounds.minimum.y + fallBounds.maximum.y) * .5f, p.z});
    }
    return m_cameraController.BuildControlCamera(GetCamera());
}
