#include "Evening.hlsli"
#include "PortDaylight.hlsli"

cbuffer LampCamera : register(b0)
{
    float4x4 viewProjection;
};

struct Sprite
{
    float4 position : SV_POSITION;
    float2 corner : TEXCOORD0;
    float intensity : TEXCOORD1;
};

Sprite LampVS(float4 lamp : POSITION, uint id : SV_VertexID)
{
    Sprite o;
    o.corner = float2(id & 1, id >> 1)*2-1;
    float4 clip = mul(float4(lamp.xyz,1),viewProjection);
    float z = max(.1,clip.w);
    float range = lamp.w < .5 ? 275 : 800;
    o.intensity = smoothstep(2,8,z) * (1-smoothstep(range*.7,range,z));
    // The frame's projection scale keeps the spot circular on any display.
    // Offset depth towards the front of the fixture but not through walls.
    float2 scale = float2(length(viewProjection._11_21_31),length(viewProjection._12_22_32));
    clip.xy += scale * o.corner * (min(2.6,lamp.w*3.3) + .006*z);
    clip.z -= .1 * lamp.w * 1.2 / max(1,z-1.2*lamp.w);
    o.position = o.intensity > 0 ? clip : float4(-2,-2,0,1);
    return o;
}

float4 LampPS(Sprite i) : SV_TARGET
{
    float d2 = dot(i.corner,i.corner);
    float glare = .37 * exp2(-7*d2) + .89 * exp2(-73*d2);
    return float4(float3(1,.62,.22) * glare * i.intensity * PortLamps,0);
}
