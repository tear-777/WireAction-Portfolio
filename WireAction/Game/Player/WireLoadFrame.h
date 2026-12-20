#pragma once

#include <DirectXMath.h>
#include <optional>

enum class WirePullPhase { Inactive, Slack, PullStarted, Pulling };
enum class WirePullSource { Other, NormalAir, Bridge, PillarOrbit };

struct WirePullSample
{
    WirePullSource source = WirePullSource::Other;
    WirePullPhase phase = WirePullPhase::Inactive;

    WirePullPhase NormalAirPhase() const {
        return source == WirePullSource::NormalAir ? phase : WirePullPhase::Inactive;
    }
    bool IsLoaded() const {
        return phase == WirePullPhase::PullStarted || phase == WirePullPhase::Pulling;
    }
    bool IsLoadedBridge() const {
        return source == WirePullSource::Bridge && IsLoaded();
    }
};

struct GroundLaunchPreparation
{
    enum class Phase { Inactive, LastStep, Braced };
    Phase phase = Phase::Inactive;
    float lastStepRemaining = 0.f;

    bool IsActive() const { return phase != Phase::Inactive; }
};

// Consumed in the fixed step that applies the impulse, even between rendered frames.
enum class WireLaunchEvent { None, GroundTakeoff, Assist };

// Captured before input clears the wire's support and swing state.
struct WireRelease
{
    enum class Arc { None, Swing, Bridge };
    DirectX::XMFLOAT3 velocity;
    float height;
    Arc arc = Arc::None;
    float highDiveCredit = 0.f;
    float jumpExtraRise = 0.f; // 解除後に前進へ変換せず残せる追加の高さ (m)
    float jumpStrength = 0.f;  // 通常解除は0。跳躍時だけ姿勢・カメラ・音に共通の強さを渡す。
};

struct WireInputResult
{
    bool shotStarted;
    std::optional<WireRelease> release;
};

// Announce the first load once per shot. A support changing within the shot does not rearm it.
class WirePullTracker
{
public:
    WirePullSample Sample(WirePullSource source, bool loaded)
    {
        if (m_source != source) {
            // Steering an already taut normal shot around its support keeps the same pull.
            const bool samePull = m_source == WirePullSource::NormalAir && source == WirePullSource::PillarOrbit;
            if (!samePull) m_hasPulled = false;
            m_source = source;
        }
        if (source == WirePullSource::Other) return {};
        if (!loaded) return {source, WirePullPhase::Slack};
        if (m_hasPulled) return {source, WirePullPhase::Pulling};
        m_hasPulled = true;
        return {source, WirePullPhase::PullStarted};
    }
    WirePullPhase SampleNormal(bool active, bool pulling) {
        return Sample(active ? WirePullSource::NormalAir : WirePullSource::Other, pulling).phase;
    }
private:
    WirePullSource m_source = WirePullSource::Other;
    bool m_hasPulled = false;
};

struct PillarOrbitFrame
{
    float poseDirection = 0.f;
    float turnRate = 0.f;
    std::optional<DirectX::XMFLOAT3> inputSupport;
};

// Sampled once after physics, before the next traversal input.
struct WireLoadFrame
{
    bool attached;
    bool pulling;
    bool normalArc;
    WirePullSample shot;
    GroundLaunchPreparation groundLaunch;
    bool swingLoaded;
    bool canFrameSwingAscent;
    PillarOrbitFrame orbit;
};
