#pragma once
#include "../../Engine/Assets/SkeletalAnimation.h"
#include <DirectXMath.h>
#include <array>
#include <optional>
#include <string>
#include <vector>

struct GroundJointPose
{
    DirectX::XMFLOAT3 jump{}, landing{};
    float stridePitch = 0;    // Full running stride. Walking uses a shorter arc.
    float recoveryPitch = 0;  // Bend the limb as the foot swings forward.
    float side = 0;           // Opposite legs are half a cycle apart.
    float runStrideScale = 1; // Amplitude of this joint's stride and recovery at a full run.
    DirectX::XMFLOAT3 runningOffset{};
    float landingDrop = 0;    // Fraction of standing height.
    float strideDrop = 0;     // Lower the pelvis as the planted leg reaches away.
    DirectX::XMFLOAT3 bracedRotation{}; // Added after the shot opens and the feet plant.
    float bracedDrop = 0; // Additional crouch as a fraction of standing height.
    // Open the knees with the feet during the last step. Once planted,
    // bracedRotation adds the remaining roll for the settled stance.
    float plantRoll = 0;
    DirectX::XMFLOAT3 otherJumpOffset{}; // Offset when jumping from the other foot.
};

struct TurnLegPose
{
    float side = 0; // -1 for the left leg, +1 for the right.
    float tuckedPitch = 0, trailingPitch = 0, spread = 0;
};

struct AirJointPose
{
    // Offsets from the ordinary flight pose, in this rig's bind axes.
    DirectX::XMFLOAT3 cruise{}, dive{}, skim{};
    float legLagPitch = 0;
    float windPitch = 0;
    DirectX::XMFLOAT3 turnTrail{}; // Signed offsets at full right turn. Left turns mirror the response.
    TurnLegPose turnLeg{};
    DirectX::XMFLOAT3 catchTuck{}; // Local offsets for the brief normal-wire catch.
    float catchBracePitch = 0; // Counter the initial forward movement of the pelvis.
    float recastBracePitch = 0; // Let the shoulders trail the belt on a rapid second catch.
    float fallCatchSpineStretch = 0; // Fraction of height the inverted chest trails the lifted belt.
    DirectX::XMFLOAT3 bank{}, swingSlope{};
};

enum class ReleaseLimb { None, Arm, Leg };

struct ReleaseJointPose
{
    ReleaseLimb limb = ReleaseLimb::None;
    DirectX::XMFLOAT3 extended{}; // Local joint angles as the character flies out of the swing.
    bool carriesGroundTuck = false; // The release starts from this knee's displayed low-pass bend.
};

struct PlayerJointPose
{
    std::string bone;
    DirectX::XMFLOAT3 standing, anticipation, launch, flight;
    float anticipationDrop = 0; // Fraction of the model's standing height.
    GroundJointPose ground{};
    bool followsGroundStride = false; // Pelvis and legs may keep running while the arms aim.
    float alternateLaunchPitchOffset = 0; // Swap the leading leg at toe-off.
    float plantPitchSpread = 0; // Keep the feet staggered in the running-start crouch.
    AirJointPose air{};
    ReleaseJointPose release{};
};

struct PlayerVisualProfile
{
    std::wstring asset;
    float facingYawDegrees;
    std::vector<PlayerJointPose> joints;
    std::vector<TwoBoneContact> plantedFeet;
    // Bind-axis pose tracks for a staged shot. Unmapped models use their normal movement poses.
    struct StagingRig {
        enum Joint { Belt, Chest, Neck, ArmL, ArmR, ElbowL, ElbowR, ThighL, ThighR,
            KneeL, KneeR, AnkleL, AnkleR, WristL, WristR, Count };
        std::array<std::string, Count> bones{};
    } staging;
    // Left and right cable exits in the model's bind pose, both attached to the belt.
    std::optional<std::array<DirectX::XMFLOAT3, 2>> wireNozzleBindPoints;
};

// Both skins share this exact bind pose, including the foot contacts in centimeters.
inline PlayerVisualProfile MakeRunnerRigProfile(const wchar_t* asset)
{
    PlayerVisualProfile profile{asset, 180.f, {
        {"mixamorig:Hips", {}, {}, {}, {}, .054f, {.landingDrop=.084f, .strideDrop=.073f, .bracedDrop=.092f}, true, 0,0, {{-4,0,0}, {-157,0,0}, {63,0,0}, 0, 9, {0,0,5}}},
        {"mixamorig:Spine", {}, {-5,0,0}, {}, {-20,0,0}, 0, {.jump={-5,0,0}, .landing={-22,0,0}, .runningOffset={-10,0,0}, .bracedRotation={15,0,0}}, false,0,0, {{5,0,0}, {12,0,0}, {31,0,0}, 0, 23, {0,0,2}, {}, {}, 10, 18, .025f}},
        {"mixamorig:Neck", {}, {3,0,0}, {}, {13,0,0}, 0, {.jump={4,0,0}, .landing={14,0,0}, .bracedRotation={-10,0,0}}, false,0,0, {{4,0,0}, {-4,0,0}, {-19,0,0}, 0, -12}},
        {"mixamorig:LeftArm", {0,10,-72}, {0,32,19}, {0,48,-38}, {0,-15,-46}, 0, {.jump={-12,11,-52}, .landing={12,26,-55}, .stridePitch=-26, .side=1, .runStrideScale=1.45f, .bracedRotation={0,5,-22}}, false,0,0, {{-7,-10,9}, {-10,-6,-9}, {0,22,21}}, {ReleaseLimb::Arm, {-8,-24,-14}}},
        {"mixamorig:RightArm", {0,-10,72}, {0,-32,-19}, {0,-48,38}, {0,15,46}, 0, {.jump={38,-23,48}, .landing={12,-26,55}, .stridePitch=-26, .side=-1, .runStrideScale=1.45f, .bracedRotation={0,-5,22}}, false,0,0, {{10,3,-1}, {-10,6,9}, {0,-22,-21}}, {ReleaseLimb::Arm, {-5,20,22}}},
        {"mixamorig:LeftForeArm", {12,0,0}, {6,26,19}, {8,14,0}, {25,0,0}, 0, {.jump={9,28,0}, .landing={12,32,0}, .runningOffset={0,44,0}, .bracedRotation={0,0,11}}, false,0,0, {{-8,18,0}, {-18,0,0}, {-12,21,0}}, {ReleaseLimb::Arm, {6,3,0}}},
        {"mixamorig:RightForeArm", {12,0,0}, {6,-26,-19}, {8,-14,0}, {25,0,0}, 0, {.jump={6,-52,0}, .landing={12,-32,0}, .runningOffset={0,-44,0}, .bracedRotation={0,0,-11}}, false,0,0, {{-8,-18,0}, {-18,0,0}, {-12,-21,0}}, {ReleaseLimb::Arm, {8,-3,0}}},
        {"mixamorig:LeftUpLeg", {}, {32,0,0}, {41,0,0}, {18,0,0}, 0, {.jump={30,0,0}, .landing={36,0,0}, .stridePitch=35, .recoveryPitch=6, .side=1, .bracedRotation={11,0,-6}, .plantRoll=25}, true,-60,13, {{13,0,0}, {-14,0,0}, {16,0,0}, -110, -13, {-3,-9,15}, {-1, 80,-31,12}, {43,0,8}, -9}, {ReleaseLimb::Leg, {-16,0,7}}},
        {"mixamorig:RightUpLeg", {}, {32,0,0}, {-19,0,0}, {-9,0,0}, 0, {.jump={-10,0,0}, .landing={36,0,0}, .stridePitch=35, .recoveryPitch=6, .side=-1, .bracedRotation={11,0,6}, .plantRoll=-25}, true,60,13, {{-8,0,0}, {14,0,0}, {33,0,0}, -110, -16, {3,-9,15}, {1, 80,-31,12}, {-5,0,-3}, -9}, {ReleaseLimb::Leg, {-25,0,-6}}},
        {"mixamorig:LeftLeg", {}, {-61,0,0}, {-66,0,0}, {-43,0,0}, 0, {.jump={-42,0,0}, .landing={-72,0,0}, .recoveryPitch=-52, .side=1, .runStrideScale=1.35f, .bracedRotation={-22,0,19}, .plantRoll=-8}, true,57, 0, {{-12,0,0}, {33,0,0}, {17,0,0}, 0, -10, {5,0,0}, {-1,-105,-16,0}, {-46,0,0}}, {ReleaseLimb::Leg, {-16,0,0}, true}},
        {"mixamorig:RightLeg", {}, {-61,0,0}, {-9,0,0}, {-30,0,0}, 0, {.jump={-6,0,0}, .landing={-72,0,0}, .recoveryPitch=-52, .side=-1, .runStrideScale=1.35f, .bracedRotation={-22,0,-19}, .plantRoll=8}, true,-57, 0, {{18,0,0}, {17,0,0}, {-9,0,0}, 0, -5, {-5,0,0}, {1,-105,-16,0}, {6,0,0}}, {ReleaseLimb::Leg, {-12,0,0}}},
        {"mixamorig:LeftFoot", {}, {29,0,0}, {16,0,0}, {}, 0, {.jump={9,0,0}, .landing={36,0,0}, .stridePitch=-12, .recoveryPitch=15, .side=1, .bracedRotation={11,0,-13}, .plantRoll=-17}, true,-23,-13, {{}, {-9,0,0}, {7,0,0}, 0, 0, {}, {-1, 16, -6,0}, {9,0,0}}, {ReleaseLimb::Leg, {-8,0,0}}},
        {"mixamorig:RightFoot", {}, {29,0,0}, {-7,0,0}, {}, 0, {.jump={-18,0,0}, .landing={36,0,0}, .stridePitch=-12, .recoveryPitch=15, .side=-1, .bracedRotation={11,0,13}, .plantRoll=17}, true,23,-13, {{}, {-9,0,0}, {10,0,0}, 0, 0, {}, {1, 16, -6,0}}, {ReleaseLimb::Leg, {-6,0,0}}},
        {"mixamorig:LeftHand", {}, {}, {}, {}},
        {"mixamorig:RightHand", {}, {}, {}, {}}
    }, {
        {"mixamorig:LeftUpLeg", "mixamorig:LeftLeg", "mixamorig:LeftFoot", {12.377f,0,-12.016f}, {0,0,-1}},
        {"mixamorig:RightUpLeg", "mixamorig:RightLeg", "mixamorig:RightFoot", {-12.377f,0,-12.016f}, {0,0,-1}}
    }, {{
        "mixamorig:Hips", "mixamorig:Spine", "mixamorig:Neck",
        "mixamorig:LeftArm", "mixamorig:RightArm", "mixamorig:LeftForeArm", "mixamorig:RightForeArm",
        "mixamorig:LeftUpLeg", "mixamorig:RightUpLeg", "mixamorig:LeftLeg", "mixamorig:RightLeg",
        "mixamorig:LeftFoot", "mixamorig:RightFoot", "mixamorig:LeftHand", "mixamorig:RightHand"
    }
    }
    };

    // The declarations above and staging slots share the same bind order.
    // Use the same lead leg for a normal jump and its opposing arm.
    using Rig = PlayerVisualProfile::StagingRig;
    auto& joints = profile.joints;
    for (auto left : {Rig::ArmL, Rig::ElbowL, Rig::ThighL, Rig::KneeL, Rig::AnkleL}) {
        auto& l = joints[left].ground;
        auto& r = joints[left + 1].ground;
        l.otherJumpOffset = {r.jump.x - l.jump.x, -r.jump.y - l.jump.y, -r.jump.z - l.jump.z};
        r.otherJumpOffset = {-l.otherJumpOffset.x, l.otherJumpOffset.y, l.otherJumpOffset.z};
    }

    // Bank toward the exit, lowering the inside elbow and opening the outside
    // arm. Drive this from the actual turn, including wide pillar orbits.
    joints[Rig::Chest].air.bank = {0,5,5};
    joints[Rig::Neck].air.bank = {0,10,-3};
    joints[Rig::ArmL].air.bank = {-9,-6,12};
    joints[Rig::ArmR].air.bank = { 9,-6,12};
    joints[Rig::ElbowL].air.bank = {0,-13,3};
    joints[Rig::ElbowR].air.bank = {0,-13,3};

    // Positive slope is the exit from a swing. Let the hands trail behind
    // the belt, then open up again on the way down.
    joints[Rig::Neck].air.swingSlope = {5,0,0};
    joints[Rig::ArmL].air.swingSlope = {-13,-4,-8};
    joints[Rig::ArmR].air.swingSlope = {-10, 4, 7};
    joints[Rig::ElbowL].air.swingSlope = {0,-7,0};
    joints[Rig::ElbowR].air.swingSlope = {0, 7,0};
    for (const bool left : {true,false}) {
        const float side = left ? 1.f : -1.f;
        auto& wrist = joints[left ? Rig::WristL : Rig::WristR];
        wrist.anticipation = {0,-6.f*side,-5.f*side};
        wrist.launch = {0,-4.f*side,-9.f*side};
        wrist.flight = {0,-3.f*side,-6.f*side};
        wrist.air.swingSlope = {0,-4.f*side,-5.f*side};
        wrist.air.dive = {0,6.f*side,9.f*side};
        wrist.release = {ReleaseLimb::Arm,{0,0,-2.f*side}};
        joints[left ? Rig::ArmL : Rig::ArmR].air.catchTuck = {-9.f,0,-7.f*side};
        joints[left ? Rig::ElbowL : Rig::ElbowR].air.catchTuck.y = 12.f * side;
    }
    return profile;
}

inline const auto TrainingManPlayer = MakeRunnerRigProfile(L"Assets/Models/TrainingMan/man.fbx");
inline const auto WireRunnerPlayer = [] {
    auto profile = MakeRunnerRigProfile(L"Assets/Models/WireRunner/WireRunner.fbx");
    // Spool face centers in cm. The model's 180-degree yaw puts positive X on the player's left.
    profile.wireNozzleBindPoints = std::array<DirectX::XMFLOAT3, 2>{{
        { 20.45f, 101.03f, -6.71f},
        {-20.45f, 101.03f, -6.71f}
    }};
    return profile;
}();
