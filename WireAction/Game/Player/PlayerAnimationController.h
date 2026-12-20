#pragma once

#include "PlayerVisualProfile.h"
#include "PlayerAirPose.h"
#include "PlayerFootPlant.h"
#include "PlayerWireReleasePose.h"
#include <array>
#include <optional>
#include <span>
#include <vector>

class Model;

class PlayerAnimationController
{
public:
    enum class Motion { Grounded, Airborne, WirePull, Anticipation, Launch, Walk, Run, Jump, Land, Perch, Count };
    void SetPerched(bool perched) { m_perched = perched; }
    struct Clip {
        unsigned index;
        bool loop = true;
        double speed = 1.0;
    };

    bool AssignClip(Motion motion, Clip clip, const Model& model);

    // PhysicsObject owns the profile for the lifetime of this binding.
    void Bind(std::span<const PlayerJointPose> joints, float modelHeight, std::span<const TwoBoneContact> feet = {},
        const PlayerVisualProfile::StagingRig* rig = nullptr);

    void Restart();

    void OnWireRelease(float speed, bool rising = false, float jumpStrength = 0.f);
    void OnGroundLaunch();
    void OnJump();
    void OnLanding(float downwardSpeed);

    struct WireInput {
        bool attached = false;
        bool pulling = false;
        WirePullPhase normalAirPhase = WirePullPhase::Inactive;
        float orbitDirection = 0.f;
        GroundLaunchPreparation groundLaunch{};
    };

    struct PoseInput {
        bool grounded = false;
        float groundSpeedRatio = 0.f;
        float verticalSpeed = 0.f;
        float planarSpeed = 0.f;
        float surfaceClearance = PlayerAirPose::surfaceRange;
        float bodyYaw = 0.f;
        WireInput wire{};
        const PlayerFootPlant::Ground* footPlantGround = nullptr; // Borrowed for this update.
        float bodyHeight = 0.f; // World units, for matching stance to travel.
    };

    void Update(Model& model, float dt, const PoseInput& input);

    float HipLead() const;
    float RecastLead() const;
    float FallCatchLead() const;

    bool IsInWirePullPose() const { return m_motion == Motion::WirePull; }
    const char* MotionName() const;

private:
    static constexpr float frontFootPhase = .14f;
    Motion GroundGait(float speedRatio) const;

    Motion SelectMotion(bool grounded, bool anticipating, bool pulled, float groundSpeedRatio) const;

    struct PoseWeight
    {
        static constexpr float duration = .18f;
        float value = 0, velocity = 0, acceleration = 0;
        float target = 0, elapsed = duration;
        std::array<float, 6> coefficients{};

        // Quintic with continuous position, velocity and acceleration, even on interruption.
        // Coefficients and derivatives use time normalized to [0,1].
        bool Advance(float next, float dt);
    };
    void AdvanceStride(float dt, float speedRatio, bool anticipating, float plantRemaining);
    bool AdvanceIdle(bool resting, bool starting, float dt);
    void ApplyIdle(float weight);
    void ApplyStride(const PlayerStridePose& stride);
    void ApplySwingJump(float reach, float tuck);

    void UpdatePose(Model& model, Motion motion, float dt, float speedRatio, float verticalSpeed, float plantRemaining,
        bool dirty, const PlayerFootPlant::Ground* ground);

    std::span<const PlayerJointPose> m_joints;
    std::vector<BonePoseOffset> m_pose;
    std::array<PoseWeight, 3> m_weights{};
    PlayerAirPose m_air;
    PlayerWireReleasePose m_wireRelease;
    PlayerFootPlant m_footPlant;
    std::array<size_t, PlayerVisualProfile::StagingRig::Count> m_rigJoints{};
    PoseWeight m_idleWeight;
    bool m_hasBodyRig = false;
    float m_cycleTravel = 0.f;
    float m_idleTime = 0, m_idleSample = 0;
    PoseWeight m_jumpWeight, m_landWeight, m_walkWeight, m_runWeight, m_braceWeight;
    float m_landingTime = 0, m_landStrength = 0, m_stridePhase = 0;
    bool m_jumping = false;
    bool m_alternateJump = false;
    bool m_alternateLaunch = false;
    int m_plantLead = 0;
    bool m_plantDuringGaitChange = false;
    float m_modelHeight = 0;
    float m_launchTime = 0;
    std::array<std::optional<Clip>, static_cast<size_t>(Motion::Count)> m_clips{};
    Motion m_motion = Motion::Grounded;
    PoseWeight m_perchWeight{};
    bool m_perched = false;
    double m_time = 0;
    bool m_restart = true;
    bool m_showingClip = false;
};
