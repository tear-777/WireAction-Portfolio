#pragma once

#include "WireLoadFrame.h"
#include <algorithm>
#include <cmath>
#include <optional>

struct FlightSpeedCue
{
    bool enabled;
    float fovDegrees;
    float windBoost;
    float riseSeconds;
    float fadeSeconds;
};

struct WireTensionResponse
{
    bool enabled = true;
    float minimum = .45f;
    float fullAcceleration = 24.f; // m/s²
    float fullTurnRate = 80.f;     // degrees/s
    float fullDescent = 22.f;      // m/s
};

struct FlightSpeedSettings
{
    FlightSpeedCue tension{true, 3.f, .38f, .075f, .32f};
    FlightSpeedCue bottom{true, 4.f, .55f, .05f, .42f};
    float descentSeconds = .30f;
    WireTensionResponse response;
};

// 描画フレームごとに画角と風の共通の強弱を決める。物理速度は変更しない。
class FlightSpeedEffects
{
public:
    void BeginShot(float verticalSpeed)
    {
        // 高速で射出直後に上昇へ転じた場合も、接続直前の下降を拾う。
        m_fallSpeed = (std::max)(0.f, -verticalSpeed);
        m_descentTime = 0.f;
        m_passedBottom = false;
        m_firstPull.reset();
    }

    // 描画の間に物理更新が複数回あっても、最初に張った一歩だけを記録する。
    void CaptureNormalPull(const DirectX::XMFLOAT3& before, const DirectX::XMFLOAT3& after, float dt)
    {
        if (m_firstPull || dt <= 0.f) return;
        using namespace DirectX;
        const auto incoming = XMLoadFloat3(&before);
        const auto outgoing = XMLoadFloat3(&after);
        const float speed = XMVectorGetX(XMVector3Length(incoming));
        const float nextSpeed = XMVectorGetX(XMVector3Length(outgoing));
        // ほぼ静止した状態では微小な速度の向きが大きく変わっても旋回に数えない。
        float turn = 0.f;
        if ((std::min)(speed, nextSpeed) >= 4.f) {
            const float cross = XMVectorGetX(XMVector3Length(XMVector3Cross(incoming, outgoing)));
            const float dot = XMVectorGetX(XMVector3Dot(incoming, outgoing));
            turn = XMConvertToDegrees(std::atan2(cross, dot)) / dt;
        }
        m_firstPull = Pull{(nextSpeed - speed) / dt, turn, -before.y};
    }

    // 開始は従来どおり腰の引きと巻き取り音の通知だけ。物理更新からは発火しない。
    void OnTension(const FlightSpeedSettings& settings, WirePullSource source)
    {
        const auto& response = settings.response;
        m_lastStrength = 1.f;
        if (response.enabled && source == WirePullSource::NormalAir && m_firstPull) {
            const float weight = (std::max)({m_firstPull->acceleration / response.fullAcceleration,
                m_firstPull->turnRate / response.fullTurnRate, m_firstPull->descent / response.fullDescent});
            m_lastStrength = std::lerp(response.minimum, 1.f, Smooth(weight));
            // 弱い張り直しで直前の強い山を途中で切ったり、余韻を引き延ばしたりしない。
            if (m_lastStrength < m_tension.peak &&
                (m_tension.age < settings.tension.riseSeconds || m_lastStrength <= m_tension.value)) return;
        }
        m_tension.Start(m_lastStrength);
    }

    void Update(const FlightSpeedSettings& settings, const WireLoadFrame& wire,
        const DirectX::XMFLOAT3& velocity, bool grounded, float dt)
    {
        if (dt <= 0.f) return;
        if (!wire.attached || grounded || wire.groundLaunch.IsActive() ||
            wire.shot.source == WirePullSource::PillarOrbit) {
            m_fallSpeed = m_descentTime = 0.f;
        } else if (!m_passedBottom) {
            const float planar = std::hypot(velocity.x, velocity.z);
            m_fallSpeed = (std::max)(m_fallSpeed, -velocity.y);
            // 低い橋への進入では、張り切る前に低空復帰が弧を作ることもある。
            // 張りの通知に依存せず、接続中の実際の切り返しに合わせる。
            const bool onArc = wire.pulling || wire.normalArc || wire.shot.source == WirePullSource::Bridge;
            if (onArc && m_fallSpeed >= 2.f && planar >= 8.f) {
                const float strength = Smooth((planar - 8.f) / 16.f) * (.5f + .5f * Smooth(m_fallSpeed / 12.f));
                if (velocity.y < 0.f) {
                    // 長い下降中は控えめにして、上向きに切り返す直前に強くする。
                    m_descentTime += dt;
                    const float approach = Smooth(1.f + velocity.y / m_fallSpeed);
                    const float lead = Smooth(m_descentTime / settings.descentSeconds);
                    m_bottom.Hold(strength * lead * (.45f + .55f * approach));
                } else {
                    m_passedBottom = true;
                    m_bottom.Start(strength);
                }
            } else if (velocity.y >= 0.f) {
                // 低速や張る前に通過した底を、後の加速で発火させない。
                m_fallSpeed = m_descentTime = 0.f;
            }
        }

        const float pull = m_tension.Advance(settings.tension, dt);
        // 下降中に十分立ち上がっていれば、底でそのまま余韻へ移る。
        const float bottom = m_bottom.Advance(settings.bottom, dt);
        // 落下から一気に張ったときも、二つを足して過剰に広げない。
        m_fov = (std::max)(pull * settings.tension.fovDegrees, bottom * settings.bottom.fovDegrees);
        m_wind = (std::max)(pull * settings.tension.windBoost, bottom * settings.bottom.windBoost);
    }

    float FovDegrees() const { return m_fov; }
    float WindBoost() const { return m_wind; }
    float LastTensionStrength() const { return m_lastStrength; }

private:
    static float Smooth(float value)
    {
        const float t = std::clamp(value, 0.f, 1.f);
        return t * t * (3.f - 2.f * t);
    }

    struct Envelope
    {
        float value = 0.f, peak = 0.f, from = 0.f, age = 0.f;
        void Start(float strength = 1.f)
        {
            from = value;
            peak = (std::max)(value, strength);
            age = 0.f;
        }
        void Hold(float strength)
        {
            if (strength >= value) {
                value = strength;
                Start(strength);
            }
        }
        float Advance(const FlightSpeedCue& cue, float dt)
        {
            if (!cue.enabled) *this = {};
            if (peak <= 0.f) return 0.f;
            age += dt;
            const float rise = cue.riseSeconds;
            value = age < rise ? std::lerp(from, peak, Smooth(age / rise)) :
                peak * (1.f - Smooth((age - rise) / cue.fadeSeconds));
            if (age >= rise + cue.fadeSeconds) *this = {};
            return value;
        }
    };

    struct Pull { float acceleration, turnRate, descent; };
    std::optional<Pull> m_firstPull;
    float m_lastStrength = 0.f;
    Envelope m_tension, m_bottom;
    float m_fallSpeed = 0.f, m_descentTime = 0.f;
    bool m_passedBottom = false;
    float m_fov = 0.f, m_wind = 0.f;
};
