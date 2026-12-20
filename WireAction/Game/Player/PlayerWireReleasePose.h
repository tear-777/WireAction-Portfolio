#pragma once

#include "PlayerVisualProfile.h"
#include "../../Engine/Assets/SkeletalAnimation.h"
#include <algorithm>
#include <span>

// Add a short follow-through to the procedural limbs. The torso and heading
// keep following the actual trajectory throughout the release.
class PlayerWireReleasePose
{
public:
    void Bind(size_t jointCount) { m_source.resize(jointCount); Reset(); }
    void Reset()
    {
        m_age = duration;
        m_jumpStrength = m_jumpReach = m_jumpTuck = 0.f;
        m_interruptAge = m_kneeHandoffAge = -1.f;
        m_fromLowExit = false;
        m_arms = m_legs = m_lowKnee = {};
    }

    void Begin(std::span<const BonePoseOffset> displayed, float speed, bool fromLowExit = false, float jumpStrength = 0.f)
    {
        for (size_t i = 0; i < displayed.size(); ++i) m_source[i] = displayed[i].degrees;
        m_age = 0.f;
        m_interruptAge = m_kneeHandoffAge = -1.f;
        m_fromLowExit = fromLowExit;
        m_strength = std::clamp(speed / 22.f, 0.f, 1.f);
        m_jumpStrength = jumpStrength;
        m_jumpReach = m_jumpTuck = 0.f;
        m_arms = m_legs = {1.f, 0.f};
    }

    // Only the first interruption can hand the remaining follow-through to a new line.
    float Interrupt(bool normalAirShot = false)
    {
        if (m_age >= duration || m_interruptAge >= 0.f) return 0.f;
        m_interruptAge = 0.f;
        if (m_fromLowExit && normalAirShot && m_age < legsExtendedAt)
            m_kneeHandoffAge = 0.f;
        return m_strength * (1.f - Ease((m_age - legsExtendedAt) / (duration - legsExtendedAt)));
    }

    // A quick release during this handoff can start the next one from the displayed
    // knee, even after the player has climbed clear of the original low pass.
    bool CarryingLowExitKnee() const { return m_fromLowExit && m_kneeHandoffAge >= 0.f; }
    float JumpReach() const { return m_jumpReach; }
    float JumpTuck() const { return m_jumpTuck; }

    bool Advance(float dt, float dive, bool normalRecast = false, bool pulling = false)
    {
        if (m_age >= duration && m_kneeHandoffAge < 0.f) return false;
        m_age = (std::min)(duration, m_age + dt);
        float influence = 1.f;
        if (m_interruptAge >= 0.f) {
            if (!normalRecast) m_fromLowExit = false;
            m_interruptAge += dt;
            influence -= Ease(m_interruptAge / .12f);
        }
        const float reach = m_strength * (1.f - .65f * dive);
        if (m_kneeHandoffAge >= 0.f) {
            // A slack recast leaves the release curve in control of the folded knee.
            // Once the belt takes the load, ease into the live catch without rewinding on slack.
            if (pulling || !normalRecast || m_kneeHandoffAge > 0.f) m_kneeHandoffAge += dt;
            constexpr float beltLead = .025f, handoffDuration = .22f;
            const float remaining = 1.f - Ease((m_kneeHandoffAge - beltLead) / handoffDuration);
            const float kneeAge = (std::min)(m_age, legsExtendedAt);
            m_lowKnee = LegWeights(kneeAge, remaining, reach);
            if (remaining <= 0.f) m_kneeHandoffAge = -1.f;
        }
        if ((m_age >= duration || influence <= 0.f) && m_kneeHandoffAge < 0.f) {
            Reset();
            return true; // Draw the live pose once even if all other weights have settled.
        }
        m_arms = Weights(m_age, .025f, .19f, .24f, .51f, influence, reach);
        m_legs = LegWeights(m_age, influence, reach);
        if (m_jumpStrength > 0.f) {
            // On interruption fade the gesture already visible, never start a new knee lift.
            const float age = m_age - (std::max)(0.f, m_interruptAge);
            const float strength = m_jumpStrength * (1.f - dive);
            m_jumpReach = Weights(age, 0.f, .16f, .21f, .44f, influence, strength).extend;
            m_jumpTuck = Weights(age, .045f, .19f, .23f, .42f, influence, strength).extend;
        }
        return true;
    }

    void Apply(size_t index, const ReleaseJointPose& joint, DirectX::XMFLOAT3& degrees) const
    {
        if ((m_age >= duration && m_kneeHandoffAge < 0.f) || joint.limb == ReleaseLimb::None) return;
        using namespace DirectX;
        const auto blend = joint.carriesGroundTuck && m_kneeHandoffAge >= 0.f ? m_lowKnee
            : (joint.limb == ReleaseLimb::Arm ? m_arms : m_legs);
        const auto live = XMLoadFloat3(&degrees);
        const auto carried = XMLoadFloat3(&m_source[index]);
        const auto extended = XMLoadFloat3(&joint.extended);
        XMStoreFloat3(&degrees, live + (carried - live) * blend.carry + (extended - live) * blend.extend);
    }

private:
    struct Blend { float carry = 0.f, extend = 0.f; };
    static constexpr float duration = .59f;
    static constexpr float legsExtendedAt = .25f;
    static float Ease(float t)
    {
        t = std::clamp(t, 0.f, 1.f);
        return t*t*(3.f - 2.f*t);
    }
    static Blend Weights(float age, float start, float open, float settle, float end, float influence, float reach)
    {
        const float t = Ease((age - start) / (open - start));
        return {influence * (1.f - t), influence * t * reach * (1.f - Ease((age - settle) / (end - settle)))};
    }
    static Blend LegWeights(float age, float influence, float reach)
    {
        return Weights(age, .055f, legsExtendedAt, .31f, duration, influence, reach);
    }
    std::vector<DirectX::XMFLOAT3> m_source;
    Blend m_arms, m_legs, m_lowKnee;
    bool m_fromLowExit = false;
    float m_kneeHandoffAge = -1.f;
    float m_age = duration, m_interruptAge = -1.f, m_strength = 0.f;
    float m_jumpStrength = 0.f, m_jumpReach = 0.f, m_jumpTuck = 0.f;
};
