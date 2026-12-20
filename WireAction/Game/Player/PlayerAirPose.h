#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>
#include "WireLoadFrame.h"

// Continuous pose weights. Shooting a wire does not restart the fall animation.
class PlayerAirPose
{
public:
    static constexpr float surfaceRange = 3.f;
    static constexpr float jumpClearance = 2.f;
    static constexpr float descentThreshold = .10f;

    void OnWireRelease()
    {
        m_releasedFallTime = 0.f;
        m_groundCatchWindow = 0.f;
        m_lastFallNearGround = m_holdingGroundCatch = false;
    }

    bool Update(bool airborne, bool pulling, float planar, float vertical, float clearance, float dt,
        float bodyYaw, float orbitDirection, WirePullPhase normal, float interruptedRelease = 0.f, bool wireAttached = false,
        bool grounded = false)
    {
        const bool normalAirShot = normal != WirePullPhase::Inactive;
        if (!normalAirShot) m_normalCatch = Catch::None;
        if (normal == WirePullPhase::PullStarted) m_normalCatch = Catch::Pending;
        // Remember a quick reshot through slack. Its weight is only applied on load.
        if (!airborne || !normalAirShot) m_recastStrength = 0.f;
        else if (interruptedRelease > 0.f) m_recastStrength = interruptedRelease;
        if (dt <= 0.f) return false;
        const float speed = std::hypot(planar, vertical);
        const float descent = (std::max)(0.f, -vertical);
        TrackReleasedFall(airborne, wireAttached || pulling || normalAirShot, normalAirShot, descent, clearance, dt);
        // A brush with the floor just after a recast is part of the swing. Keep the
        // silhouette through contact, then let it unfold as the body actually lifts.
        if (!normalAirShot) m_groundCatchWindow = 0.f;
        m_holdingGroundCatch = grounded && normalAirShot && (m_holdingGroundCatch ||
            (m_groundCatchWindow > 0.f && (m_normalCatch == Catch::Played || pulling)));
        m_groundCatchWindow = m_holdingGroundCatch ? 0.f : (std::max)(0.f, m_groundCatchWindow - dt);
        const bool groundPoseChanged = m_groundCatch.Follow(m_holdingGroundCatch ? 1.f : 0.f, dt,
            m_holdingGroundCatch ? 27.f : 13.f);
        const float steepness = descent / (std::max)(speed, .01f);
        const float steepDive = Ramp(descent, 8.f, 30.f) * Ramp(steepness, .20f, .90f);
        // Over open air the body tips at the apex, even with substantial forward speed.
        // A loaded wire keeps its own swing/low-pass pose on a shallow descent.
        const float freeDive = pulling ? 0.f : Ramp(descent, descentThreshold, 2.6f) * Ramp(clearance, jumpClearance, surfaceRange);
        const float diveGoal = airborne ? (std::max)(freeDive, steepDive) : 0.f;
        // Give the chest time to unfold from head-first before the wind arches it.
        const float diveRate = airborne && diveGoal < m_dive.value ? 9.5f : 13.f;
        bool changed = m_dive.Follow(diveGoal, dt, diveRate);
        changed |= m_legs.Follow(diveGoal, dt, diveGoal < m_legs.value && airborne ? 7.f : 13.f);
        const float climb = vertical / (std::max)(speed, .01f);
        // Let the arms follow the arc rather than snapping to the new vertical speed at the bottom.
        const float swing = airborne && pulling ? std::clamp(2.f * climb,-1.f,1.f) * Ramp(speed,4.f,16.f) : 0.f;
        changed |= m_swing.Follow(swing, dt, 15.f);
        const float cruiseGoal = Ramp(planar, 3.f, 22.f) * (1.f - .62f * Ramp(climb, .10f, .65f));
        changed |= m_cruise.Follow(airborne ? cruiseGoal : 0.f, dt, 14.f);

        // Reserve the reclined silhouette for the bottom of a fast, loaded pass.
        // A steep incoming dive must unfold through horizontal first.
        const float skim = airborne && pulling ? (1.f - Ramp(clearance, .65f, surfaceRange))
            * Ramp(planar, 8.f, 18.f) * (1.f - Ramp(std::abs(vertical) / (std::max)(1.f, planar), .14f, .50f))
            * (1.f - Ramp(m_dive.value, .10f, .48f)) : 0.f;
        if (skim > .05f) m_lowPassAge += dt;
        else m_lowPassAge = 0;
        const float skimGoal = skim * (1.f - .65f * Ramp(m_lowPassAge, .36f, .78f));
        changed |= m_skim.Follow(skimGoal, dt, 23.f);

        const bool loaded = airborne && pulling;
        // Retain the load event through a zero-time update or a brief ground contact.
        if (loaded && m_normalCatch == Catch::Pending) {
            m_normalCatchAge = 0.f;
            m_normalCatch = Catch::Played;
        }
        if (!loaded || !normalAirShot) m_normalCatchAge = catchDuration;
        const float catchGoal = 1.f - Ramp(m_normalCatchAge + .5f * dt, .12f, catchDuration);
        const float previousLead = m_hipLead.value;
        changed |= m_hipLead.Follow(catchGoal, dt, 38.f);
        changed |= m_recastLead.Follow(catchGoal * m_recastStrength, dt, 38.f);
        // The belt takes the load before the existing dive recovery and knee fold unfold.
        const float beltGoal = m_fallCatchStrength * (1.f - Ramp(m_normalCatchAge + .5f * dt, .06f, .18f));
        changed |= m_fallCatchLead.Follow(beltGoal, dt, 45.f);
        const float kneeGoal = loaded && normalAirShot ? .5f * (previousLead + m_hipLead.value) : 0.f;
        changed |= m_kneeTuck.Follow(kneeGoal, dt, 17.f);
        m_normalCatchAge = (std::min)(catchDuration, m_normalCatchAge + dt);
        if (!m_wasAirborne) m_followVertical = vertical;
        if (loaded && !m_wasLoaded) m_catch = 1.f;
        // A climbing velocity relative to the recent descent is the bottom of the arc.
        const float lift = loaded ? Ramp(vertical - m_followVertical, 1.5f, 8.f) : 0.f;
        const float wind = airborne ? Ramp(planar, 3.f, 22.f) : 0.f;
        const float load = loaded ? .16f + .42f * (std::max)(m_catch, lift) : 0.f;
        changed |= m_arch.Follow(wind * (.60f + load), dt, 19.f);
        m_catch *= std::exp(-5.f * dt);
        m_followVertical += (vertical - m_followVertical) * (1.f - std::exp(-5.f * dt));

        // The legs remember the rendered heading. Camera pans and stick noise alone
        // cannot move them, and crossing +/- pi is still a small turn.
        if (!airborne || !m_wasAirborne || planar < 2.f) m_legHeading = bodyYaw;
        const float headingGap = std::remainder(bodyYaw - m_legHeading, 2.f * std::numbers::pi_v<float>);
        m_legHeading = bodyYaw - headingGap * std::exp(-6.f * dt);
        const float turn = std::clamp(headingGap / .36f, -1.f, 1.f);
        const float moving = airborne ? Ramp(planar, 2.f, 10.f) : 0.f;
        changed |= m_turn.Follow(turn * moving, dt, 20.f);
        // A wide orbit can have a small yaw rate despite sustained load on the inside hip.
        const float legGoal = pulling && orbitDirection != 0.f ? orbitDirection : turn;
        changed |= m_legTurn.Follow(legGoal * moving, dt, 15.f);
        m_wasAirborne = airborne;
        m_wasLoaded = loaded;
        return changed || groundPoseChanged;
    }

    float Dive() const { return m_dive.value; }
    float Skim() const { return m_skim.value; }
    float Cruise() const { return m_cruise.value * (1.f - Dive()) * (1.f - Skim()); }
    float LegLag() const { return (std::max)(0.f, m_legs.value - Dive()); }
    float WindArch() const { return m_arch.value * (1.f - Dive()) * (1.f - Skim()); }
    float TurnTrail() const { return m_turn.value * (1.f - Dive()) * (1.f - Skim()); }
    float LegTurn() const { return m_legTurn.value * (1.f - Dive()) * (1.f - Skim()); }
    float SwingSlope() const { return m_swing.value * (1.f - Dive()) * (1.f - Skim()); }
    float HipLead() const { return m_hipLead.value * (1.f - Skim()); }
    float RecastLead() const { return m_recastLead.value * (1.f - Skim()) * (1.f - Dive()); }
    float FallCatchLead() const { return m_fallCatchLead.value * (1.f - Skim()); }
    float KneeTuck() const { return m_kneeTuck.value * (1.f - .55f * Dive()) * (1.f - Skim()); }
    float GroundCatch() const { return m_groundCatch.value; }

private:
    void TrackReleasedFall(bool airborne, bool attached, bool normalAirShot, float descent, float clearance, float dt)
    {
        if (!airborne || !normalAirShot) m_fallCatchStrength = 0.f;
        if (m_releasedFallTime < 0.f) return;
        if (airborne && !attached) {
            m_lastFallNearGround = descent > 3.f && clearance < surfaceRange;
            m_releasedFallTime = descent > 3.f && clearance > jumpClearance
                ? (std::min)(.90f, m_releasedFallTime + dt) : 0.f;
            return;
        }
        // A fast incoming wire may cover the last few metres between updates.
        // An unconnected landing consumes the release without arming a ground catch.
        if (normalAirShot && (m_lastFallNearGround || (airborne && descent > 3.f)))
            m_groundCatchWindow = m_lastFallNearGround || clearance < surfaceRange ? .25f : .12f;
        m_lastFallNearGround = false;
        // Sample the outgoing head-first pose once on attachment. Slack cannot earn more fall time.
        if (airborne && normalAirShot && clearance > jumpClearance)
            m_fallCatchStrength = Ramp(m_releasedFallTime, .60f, .90f) * Ramp(Dive(), .70f, .95f) * Ramp(descent, 8.f, 18.f);
        m_releasedFallTime = -1.f;
    }

    static float Ramp(float value, float start, float end)
    {
        const float t = std::clamp((value - start) / (end - start), 0.f, 1.f);
        return t*t*(3.f - 2.f*t);
    }
    struct Weight {
        float value = 0, velocity = 0;
        // Critically damped response, preserving pose and angular velocity on interruption.
        bool Follow(float goal, float dt, float rate)
        {
            if (dt <= 0 || (value == goal && velocity == 0)) return false;
            const float delta = value - goal;
            const float tangent = velocity + rate * delta;
            const float decay = std::exp(-rate * dt);
            value = goal + (delta + tangent * dt) * decay;
            velocity = (velocity - rate * tangent * dt) * decay;
            if (std::abs(value - goal) < .0002f && std::abs(velocity) < .002f) {
                value = goal;
                velocity = 0;
            }
            return true;
        }
    };
    Weight m_cruise, m_dive, m_legs, m_skim;
    Weight m_arch, m_turn, m_legTurn, m_swing;
    Weight m_hipLead, m_kneeTuck, m_recastLead;
    Weight m_fallCatchLead;
    Weight m_groundCatch;
    float m_groundCatchWindow = 0.f;
    bool m_lastFallNearGround = false, m_holdingGroundCatch = false;
    float m_releasedFallTime = -1.f, m_fallCatchStrength = 0.f;
    float m_recastStrength = 0.f;
    static constexpr float catchDuration = .34f;
    float m_normalCatchAge = catchDuration;
    enum class Catch { None, Pending, Played };
    Catch m_normalCatch = Catch::None;
    float m_legHeading = 0, m_followVertical = 0, m_catch = 0;
    bool m_wasAirborne = false, m_wasLoaded = false;
    float m_lowPassAge = 0;
};
