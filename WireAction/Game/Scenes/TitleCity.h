#pragma once
#include "../../Engine/Graphics/Mesh.h"
#include <DirectXMath.h>
#include <array>

// Staging landmarks shared by the set, wire endpoints and camera sequence.
namespace TitleCity
{
    inline constexpr DirectX::XMFLOAT3 roofEdge{4.8f, 14.f, -.35f};
    inline constexpr float bridgeZ = 18.f;
    inline constexpr std::array<DirectX::XMFLOAT3,2> bridgeAnchors{{{-12,12,bridgeZ-1.55f},{12,12,bridgeZ-1.55f}}};
    inline constexpr DirectX::XMFLOAT3 roofBeam{4.32f,15.74f,-2.18f};
    inline constexpr float eyeRadius=.038f;
    inline constexpr float eyeTube=.0105f;
    inline constexpr std::array<DirectX::XMFLOAT3,2> launchAnchors{{
        {roofBeam.x+.76f,roofBeam.y-.09f,roofBeam.z+.07f},
        {roofBeam.x-.76f,roofBeam.y-.09f,roofBeam.z+.07f}}};
    // Land on the lower rim of the eye, clear of the mounting plate.
    constexpr DirectX::XMFLOAT3 LaunchContact(size_t side) {
        auto p=launchAnchors[side];
        p.y-=2.f*eyeRadius+eyeTube;
        return p;
    }
    bool Build(Mesh& mesh);
}
