#pragma once

#include <algorithm>
#include <cmath>

// All flight cues share a single display pose. None changes the steering camera.
struct FlightCameraSettings
{
    struct Acceleration {
        float totalStart = 12.f, totalRange = 23.f;
        float horizontalStart = 5.f, horizontalRange = 12.f;
    } acceleration;
    struct SpeedFov {
        bool enabled = true;
        float reserveDegrees = 5.f, burstDegrees = 7.f;
        float riseTime = .08f, holdTime = .10f, returnTime = .55f;
    } speedFov;
    struct Surge {
        bool enabled = true;
        float pullback = .65f, delay = .06f;
        float riseTime = .12f, returnTime = .36f;
    } surge;
    struct Skim {
        bool enabled = true;
        float startSpeed = 16.f, speedRange = 18.f, height = 8.f;
        float approach = .65f, drop = .4f, levelDegrees = 5.f;
        float riseTime = .16f, returnTime = .36f;
    } skim;
    struct Takeoff {
        bool enabled = true;
        float approach = .24f, narrowDegrees = 3.f, braceTime = .24f;
        float burstDegrees = 5.f, openTime = .09f;
        float pullback = .85f, lagTime = .24f, returnTime = .42f;
    } takeoff;
    struct StreetExit {
        bool enabled = true;
        float startSpeed = 15.f, sideRange = 32.f;
        float entryTime = .25f, openTime = .12f;
        float approach = .45f, pullback = .95f;
        float riseTime = .19f, returnTime = .65f;
    } street;
    struct PrePull {
        bool enabled = true;
        float narrowDegrees = 1.5f, riseTime = .055f, returnTime = .06f, cooldown = .45f;
    } prePull;
    struct Cruise {
        bool enabled = true;
        float startSpeed = 20.f, speedRange = 24.f;
        float pullback = 1.15f, lookAhead = 2.0f;
        float riseTime = .35f, returnTime = .55f;
    } cruise;
    struct Altitude {
        bool enabled = true;
        float startHeight = 24.f, heightRange = 42.f;
        float pitchDegrees = 8.f;
        float delay = .14f, riseTime = .65f, returnTime = .45f;
    } altitude;
    struct Dive {
        bool enabled = true;
        float pitchDegrees = 58.f, distance = 2.3f, approachTime = .22f;
    } dive;
    struct Apex {
        bool enabled = true;
        float minimumRise = 8.f, leadSeconds = .26f;
        float lag = .35f, pitchDegrees = 6.f, returnTime = .45f;
    } apex;
    struct Release {
        bool enabled = true;
        float startSpeed = 12.f, pullback = .85f;
        float riseTime = .13f, returnTime = .42f;
        float jumpPullback = 1.35f, jumpFovDegrees = 6.f;
    } release;
};

namespace FlightCameraDetail
{
    // Times in the tuning UI are the time to cover 90% of a step.
    inline void Follow(float& value, float goal, float rise, float fall, float dt)
    {
        const float seconds = goal > value ? rise : fall;
        value += (goal - value) * -std::expm1(-2.302585f * dt / seconds);
        if (goal == 0.f && value < .0001f) value = 0.f;
    }

    // First sample after a change of camera is a baseline, never an impulse.
    struct SpeedChange
    {
        float previous = -1.f;
        float filtered = 0.f;

        float Sample(float speed, float start, float range, float smoothing, float dt)
        {
            if (previous >= 0.f) {
                const float acceleration = (speed - previous) / dt;
                filtered += (acceleration - filtered) * -std::expm1(-dt / smoothing);
            }
            previous = speed;
            return std::clamp((filtered - start) / (std::max)(1.f, range), 0.f, 1.f);
        }
    };

    // A single peak followed by a smooth return, including interrupted shots.
    inline float Pulse(float age, float rise, float fall)
    {
        if (age < 0.f || age >= rise + fall) return 0.f;
        const float t = age < rise ? age / rise : 1.f - (age - rise) / fall;
        return t * t * (3.f - 2.f * t);
    }
}

enum class WireCameraPreparation { None, LastStep, Braced, AirCast };

// Ground takeoff comes from the fixed step. AirCast ends on the same displayed
// pull pose as the reel sound. Neither cue can start a shot or delay a pull.
class WireCameraMotion
{
public:
    void OnGroundTakeoff() { m_takeoffPending = true; }

    void Update(const FlightCameraSettings& settings, WireCameraPreparation phase,
                bool clear, bool ordinary, float dt)
    {
        if (dt <= 0.f) return;
        if (dt > .25f) { *this = {}; return; }
        const auto& launch = settings.takeoff;
        const auto& air = settings.prePull;
        const bool ground = clear && launch.enabled;
        m_holding = ground && (phase == WireCameraPreparation::LastStep || phase == WireCameraPreparation::Braced);
        const bool takeoff = ground && m_takeoffPending;
        m_takeoffPending = false;
        if (takeoff) {
            m_takeoffAge = 0.f;
            m_launchRadius = 0.f;
        }
        if (!ground || m_holding) m_takeoffAge = -1.f;
        if (m_takeoffAge >= 0.f) {
            m_takeoffAge += dt;
            if (m_takeoffAge >= (std::max)(launch.openTime, launch.lagTime) + launch.returnTime)
                m_takeoffAge = -1.f;
        }
        const bool braced = m_holding && phase == WireCameraPreparation::Braced;
        FlightCameraDetail::Follow(m_brace, braced ? 1.f : 0.f, launch.braceTime,
            m_takeoffAge >= 0.f ? launch.openTime : .14f, dt);
        burst = launch.burstDegrees * FlightCameraDetail::Pulse(m_takeoffAge, launch.openTime, launch.returnTime);
        lag = launch.pullback * FlightCameraDetail::Pulse(m_takeoffAge, launch.lagTime, launch.returnTime);

        // Only the rising edge can arm a cast. Repeated shots extend the quiet
        // period, and prolonged slack cannot hold the lens closed indefinitely.
        const bool casting = phase == WireCameraPreparation::AirCast;
        if (casting && !m_casting) {
            m_castAge = ordinary && air.enabled && m_quiet <= 0.f ? 0.f : -1.f;
            m_quiet = air.cooldown;
        }
        m_casting = casting;
        m_quiet = (std::max)(0.f, m_quiet - dt);
        // Preserve the original lens handoff even when the distance pullback lasts longer.
        constexpr float takeoffLensGuard = .16f;
        const float guardEnd = (std::max)(launch.openTime, takeoffLensGuard) + launch.returnTime;
        const bool guardingLens = m_takeoffAge >= 0.f && m_takeoffAge < guardEnd;
        if (!casting || !ordinary || !air.enabled || guardingLens) m_castAge = -1.f;
        const bool prepare = m_castAge >= 0.f && m_castAge < air.riseTime + .08f;
        if (prepare) m_castAge += dt;
        FlightCameraDetail::Follow(m_air, prepare ? 1.f : 0.f, air.riseTime, air.returnTime, dt);
        narrow = (std::max)(launch.narrowDegrees * m_brace, air.narrowDegrees * m_air);
        if (!clear) {
            m_holdRadius = 0.f;
            m_approach = 0.f;
        }
    }

    // Hold the pre-shot distance while the base controller blends to wire mode.
    float Approach(const FlightCameraSettings::Takeoff& settings, float radius, float lastRadius, float dt)
    {
        if (m_holding) {
            if (m_holdRadius <= 0.f) m_holdRadius = lastRadius > 0.f ? lastRadius : radius;
            m_approach = (std::max)(0.f, radius - m_holdRadius) + m_brace * settings.approach;
        } else if (m_takeoffAge >= 0.f) {
            // The base acceleration and the change from ground to air framing
            // both increase distance. Ease out of the actual last stance once.
            if (m_launchRadius <= 0.f) m_launchRadius = lastRadius;
            const float t = (std::min)(1.f, m_takeoffAge / settings.lagTime);
            m_approach = (std::max)(0.f, radius - m_launchRadius) * (1.f - t*t*(3.f-2.f*t));
            m_holdRadius = 0.f;
        } else {
            m_holdRadius = 0.f;
            FlightCameraDetail::Follow(m_approach, 0.f, .14f, .14f, dt);
        }
        return m_approach;
    }

    float narrow = 0.f, burst = 0.f, lag = 0.f;
private:
    bool m_holding = false, m_takeoffPending = false, m_casting = false;
    float m_takeoffAge = -1.f, m_castAge = -1.f, m_quiet = 0.f;
    float m_brace = 0.f, m_air = 0.f, m_holdRadius = 0.f, m_launchRadius = 0.f, m_approach = 0.f;
};

struct StreetExitMotion
{
    // A short opening between adjacent buildings must not repeatedly pull the camera back.
    float entryAge = 0.f, openAge = 0.f, exitAge = -1.f;
    float sampleIn = 0.f, approach = 0.f, pullback = 0.f;
    bool enclosed = false, armed = false;

    void Update(const FlightCameraSettings::StreetExit& s, bool allowed, float dt)
    {
        if (!allowed) {
            entryAge = openAge = sampleIn = 0.f;
            armed = enclosed = false;
            exitAge = -1.f;
        } else if (exitAge >= 0.f) {
            exitAge += dt;
            if (exitAge >= s.riseTime + s.returnTime) exitAge = -1.f;
        } else if (enclosed) {
            openAge = 0.f;
            entryAge += dt;
            if (entryAge >= s.entryTime) armed = true;
        } else {
            entryAge = 0.f;
            if (armed) {
                openAge += dt;
                if (openAge >= s.openTime) {
                    armed = false;
                    exitAge = 0.f;
                }
            }
        }
        FlightCameraDetail::Follow(approach, armed ? s.approach : 0.f, s.entryTime, allowed ? s.riseTime : .14f, dt);
        if (exitAge >= 0.f) pullback = s.pullback * FlightCameraDetail::Pulse(exitAge, s.riseTime, s.returnTime);
        else FlightCameraDetail::Follow(pullback, 0.f, .14f, .14f, dt);
    }
};

// Normal flight owns both speed histories. A bridge, pillar or manual view can
// still use the base distance response without arming the next flight cue.
struct FlightAcceleration
{
    FlightCameraDetail::SpeedChange total, horizontal;
    float earlyOpen = 0.f;
    float strength = 0.f;

    bool Active() const { return total.previous >= 0.f; }

    void Update(const FlightCameraSettings::Acceleration& settings, float speed, float planar,
                float levelWeight, float planarWeight, float dt)
    {
        if (dt <= 0.f) return;
        if (dt > .25f) { *this = {}; return; }
        const float gain = total.Sample(speed, settings.totalStart, settings.totalRange, .08f, dt);
        const float forward = horizontal.Sample(planar, settings.horizontalStart, settings.horizontalRange, .06f, dt);
        // The bottom of an arc can gain forward speed at constant total speed.
        strength = (std::max)(forward * planarWeight, gain * levelWeight);
        // Preserve the original early opening of the tracking lens independently
        // of how far (or how fast) the camera is allowed to move back.
        const float rate = gain > earlyOpen ? 2.302585f / .12f : 2.995732f / .65f;
        earlyOpen += (gain - earlyOpen) * -std::expm1(-dt * rate);
    }
};

// Only offsets from the normal lens. Keep them out of the next tracking sample.
struct FlightFovMotion
{
    struct Frame {
        bool ordinary;
        float cruiseWeight;
        float accelerationWeight;
    };

    float reserve = 0.f, burst = 0.f;

    void Update(const FlightCameraSettings::SpeedFov& settings, const Frame& frame, float dt)
    {
        if (dt <= 0.f) return;
        if (dt > .25f) { *this = {}; return; }
        const bool active = frame.ordinary && settings.enabled;
        const float settle = active ? settings.returnTime : .14f;
        FlightCameraDetail::Follow(reserve, active ? frame.cruiseWeight * settings.reserveDegrees : 0.f,
                                   settle, settle, dt);
        if (!active) {
            // Fade the visible angle, but do not hold the peak across cameras.
            m_peak = m_hold = 0.f;
            FlightCameraDetail::Follow(burst, 0.f, settings.riseTime, settle, dt);
            return;
        }

        const float goal = frame.accelerationWeight * settings.burstDegrees;

        // A short impulse still gets a full rise, then a brief hold near its peak.
        if (goal >= m_peak || settings.holdTime <= 0.f || settings.burstDegrees <= 0.f) {
            m_peak = goal;
            m_hold = settings.holdTime;
        } else if (burst >= .9f * m_peak) {
            m_hold -= dt;
            if (m_hold <= 0.f) m_peak = goal;
        }
        FlightCameraDetail::Follow(burst, m_peak, settings.riseTime, settle, dt);
    }

    // Recover the angle set aside for acceleration before soft-limiting
    // the part that goes beyond the base tracking lens.
    float Widening(float room, float reserved, float weight) const
    {
        const float requested = burst * weight;
        const float restored = (std::min)({requested, reserved, room});
        const float remaining = room - restored;
        return remaining > 0.f ? restored - remaining * std::expm1(-(requested - restored) / remaining) : restored;
    }

private:
    float m_peak = 0.f, m_hold = 0.f;
};

// Track a real upswing across the input/render boundary. A jump or a flat
// wire release alone can never arm the crest.
class SwingCameraMotion
{
public:
    struct Frame {
        bool freeFlight;
        bool diving;
        bool pulling;
        bool swinging;
        bool hasDescended;
        float horizontalSpeed;
        float verticalSpeed;
    };

    void Release(const FlightCameraSettings& settings, float speed, float jumpStrength = 0.f)
    {
        m_released = true;
        if (!settings.release.enabled) return;
        m_releaseStart = m_release;
        m_releasePeak = Smooth((speed - settings.release.startSpeed) / 20.f);
        m_jumpStart = m_jump;
        m_jumpPeak = std::clamp(jumpStrength, 0.f, 1.f);
        m_releaseAge = 0.f;
    }

    void Update(const FlightCameraSettings& settings, const Frame& frame, float dt)
    {
        if (dt <= 0.f) return;
        const bool reattached = m_released && !frame.freeFlight;
        if (reattached) {
            m_released = false;
            m_releaseAge = -1.f;
            ClearArc();
        }
        // A dive takes over pitch immediately, but the visible release distance
        // still needs its return curve. Never start or extend a pullback here.
        if (frame.diving && m_releaseAge >= 0.f && m_releaseAge < settings.release.riseTime) {
            m_releasePeak = m_release;
            m_jumpPeak = m_jump;
            m_releaseAge = settings.release.riseTime;
        }
        UpdateRelease(settings.release, dt);
        if (frame.diving) {
            ClearArc();
            m_pitch = m_lag = 0.f;
            return;
        }
        const auto& apex = settings.apex;
        float pitch = 0.f, lag = 0.f;
        const bool following = frame.freeFlight ? m_released : frame.swinging;
        if (!apex.enabled || !following || frame.horizontalSpeed < 5.f) {
            ClearArc();
        } else {
            const float vy = frame.verticalSpeed;
            if (!frame.freeFlight) {
                if (vy < -2.f || frame.hasDescended) m_descended = true;
                if (m_descended && frame.pulling && vy >= apex.minimumRise)
                    m_peakRise = (std::max)(m_peakRise, vy);
            }
            if (m_peakRise > 0.f) {
                // Estimate time left from measured vertical deceleration. Limit
                // the estimate so a one-frame impulse cannot start a long tilt.
                const float brake = std::clamp((m_previousY - vy) / dt, 0.f, 50.f);
                m_brake += (brake - m_brake) * -std::expm1(-dt / .06f);
                const float window = (std::min)(m_peakRise * .9f, (std::max)(8.f, m_brake) * apex.leadSeconds);
                const float phase = std::clamp(1.f - vy / window, 0.f, 1.f);
                if (phase > 0.f) m_approachTime += dt;
                // Let the body rise first, then turn the view over the horizon.
                lag = 4.f * phase * (1.f - phase);
                pitch = Smooth((phase - .25f) / .75f);
                if (vy <= 0.f || m_approachTime > apex.leadSeconds + .25f) ClearArc();
            }
            m_previousY = vy;
        }
        const float decay = following && !reattached ? apex.returnTime : .12f;
        FlightCameraDetail::Follow(m_lag, lag, .065f, .12f, dt);
        FlightCameraDetail::Follow(m_pitch, pitch, .075f, decay, dt);
    }

    float Lag() const { return m_lag; }
    float Pitch() const { return m_pitch; }
    float Pullback() const { return m_release; }
    float Jump() const { return m_jump; }

private:
    static float Smooth(float t) {
        t = std::clamp(t, 0.f, 1.f);
        return t*t*(3.f - 2.f*t);
    }
    void UpdateRelease(const FlightCameraSettings::Release& cue, float dt)
    {
        if (!cue.enabled || m_releaseAge < 0.f) {
            m_releaseAge = -1.f;
            FlightCameraDetail::Follow(m_release, 0.f, .12f, .12f, dt);
            FlightCameraDetail::Follow(m_jump, 0.f, .12f, .12f, dt);
            return;
        }
        // 同じ解除の時間軸で引きと画角を動かし、再接続時は両方を一緒に戻す。
        m_releaseAge += dt;
        if (m_releaseAge < cue.riseTime) {
            const float t = Smooth(m_releaseAge / cue.riseTime);
            m_release = std::lerp(m_releaseStart, m_releasePeak, t);
            m_jump = std::lerp(m_jumpStart, m_jumpPeak, t);
        } else {
            const float weight = 1.f - Smooth((m_releaseAge - cue.riseTime) / cue.returnTime);
            m_release = m_releasePeak * weight;
            m_jump = m_jumpPeak * weight;
            if (m_releaseAge >= cue.riseTime + cue.returnTime) m_releaseAge = -1.f;
        }
    }
    void ClearArc() {
        m_descended = false;
        m_peakRise = m_previousY = m_brake = m_approachTime = 0.f;
    }
    bool m_released = false, m_descended = false;
    float m_peakRise = 0.f, m_previousY = 0.f, m_brake = 0.f, m_approachTime = 0.f;
    float m_pitch = 0.f, m_lag = 0.f;
    float m_release = 0.f, m_releaseStart = 0.f, m_releasePeak = 0.f, m_releaseAge = -1.f;
    float m_jump = 0.f, m_jumpStart = 0.f, m_jumpPeak = 0.f;
};

struct SurgePullback
{
    float distance = 0.f;

    void Update(const FlightCameraSettings::Surge& settings, float strength, bool allowed, float dt)
    {
        if (dt <= 0.f) return;
        if (dt > .25f) { *this = {}; return; }
        if (strength <= 0.f) m_blocked = false;
        float goal = 0.f;
        const float end = settings.delay + settings.riseTime;
        const bool rising = m_age >= 0.f && m_age < end;
        if (allowed && settings.enabled && !m_blocked && (strength > 0.f || rising)) {
            // Start on the same acceleration sample as the lens, even if the
            // lens is disabled. Let a short impulse finish its own delayed rise.
            m_age = m_age < 0.f ? 0.f : (std::min)(m_age + dt, end);
            m_peak = rising ? (std::max)(m_peak, strength) : strength;
            const float t = std::clamp((m_age - settings.delay) / settings.riseTime, 0.f, 1.f);
            goal = settings.pullback * m_peak * t*t*(3.f-2.f*t);
        } else {
            m_age = -1.f;
        }
        if (goal > distance) distance = goal;
        else FlightCameraDetail::Follow(distance, goal, settings.riseTime, allowed ? settings.returnTime : .14f, dt);
    }

    void Block(float visible = 0.f)
    {
        // Ease out only the part the sweep allowed. Do not replay a blocked
        // impulse when the player clears the wall.
        distance *= visible;
        m_age = -1.f;
        m_blocked = true;
    }

private:
    float m_age = -1.f, m_peak = 0.f;
    bool m_blocked = false;
};

struct FlightCameraMotion
{
    SwingCameraMotion swing;
    StreetExitMotion street;
    SurgePullback surge;
    float cruise = 0.f;
    float skim = 0.f;
    float altitude = 0.f;
    float heightAge = 0.f;
    float dive = 0.f;

    // Entry uses the existing height/speed gate. Hand off at the same instant
    // and rate as the wire catch, including a partial frame at the end of its delay.
    void UpdateDive(const FlightCameraSettings::Dive& settings, float intensity,
                    float dt, float heldTime, float catchTime80)
    {
        if (dt <= 0.f) return;
        const float target = settings.enabled ? intensity * intensity * (3.f - 2.f * intensity) : 0.f;
        if (target > dive) {
            const float approach = settings.approachTime * (2.f - intensity);
            FlightCameraDetail::Follow(dive, target, approach, approach, dt);
        } else if (dive > 0.f) {
            dive += (target - dive) * -std::expm1(-1.609438f * (dt - heldTime) / catchTime80);
            if (dive < .0001f) dive = 0.f;
        }
    }

    void Update(const FlightCameraSettings& settings, float horizontalSpeed, float verticalSpeed,
        float clearance, bool ordinary, float dt)
    {
        if (dt <= 0.f) return;
        const auto& speed = settings.cruise;
        const auto& height = settings.altitude;
        const auto& low = settings.skim;
        // Fade before the dedicated climb or free-dive angle takes over.
        const float level = ordinary ? 1.f - Ramp(std::abs(verticalSpeed), 3.f, 9.f) : 0.f;
        const float speedGoal = speed.enabled ? level * Ramp(horizontalSpeed, speed.startSpeed, speed.speedRange) : 0.f;
        // A brief gap between roofs is not a sustained view over the city.
        const bool above = height.enabled && level > 0.f && clearance > height.startHeight;
        heightAge = above ? (std::min)(heightAge + dt, 2.f) : 0.f;
        const float heightGoal = above && heightAge >= height.delay ?
            level * Ramp(clearance, height.startHeight, height.heightRange) : 0.f;
        FlightCameraDetail::Follow(cruise, speedGoal, speed.riseTime, level > 0.f ? speed.returnTime : .14f, dt);
        FlightCameraDetail::Follow(altitude, heightGoal, height.riseTime, level > 0.f ? height.returnTime : .14f, dt);

        // Read from the same surface as the high view. Start recovering on the
        // upswing, so the camera stays low briefly while the player rises.
        const float nearSurface = 1.f - Ramp(clearance, .25f * low.height, .75f * low.height);
        const float skimGoal = ordinary && low.enabled ?
            nearSurface * Ramp(horizontalSpeed, low.startSpeed, low.speedRange) *
            (1.f - Ramp(verticalSpeed, 0.f, 8.f)) * (1.f - Ramp(-verticalSpeed, 16.f, 14.f)) : 0.f;
        FlightCameraDetail::Follow(skim, skimGoal, low.riseTime, ordinary ? low.returnTime : .14f, dt);
    }

private:
    static float Ramp(float value, float start, float range)
    {
        const float t = std::clamp((value - start) / range, 0.f, 1.f);
        return t * t * (3.f - 2.f * t);
    }
};
