#include "Evening.hlsli"
#include "PortDaylight.hlsli"

// Stereographic projection keeps the star field fixed when rotating the camera.
// Only the sky draws stars, not the water shader's much rougher reflection.
float Stars(float3 d)
{
    float2 pos = d.xz * (158 / (1 + max(0,d.y)));
    float2 cell = floor(pos);
    float seed = Hash(cell);
    float2 local = frac(pos) - .16 - .68*float2(Hash(cell+17),Hash(cell+67));
    float px = clamp(length(fwidth(pos)),.045,.55);
    float radius = .049 + .079*smoothstep(.982,1,seed);
    float brightness = 1-smoothstep(radius-.41*px,radius+.51*px,length(local));
    return brightness * saturate(radius/px) * smoothstep(.921,.99,seed) * smoothstep(.02,.20,d.y);
}

float4 main(float4 pos : SV_POSITION, float3 dir : TEXCOORD0) : SV_TARGET
{
    float3 d = normalize(dir);
    float3 sky = PortSky(d);
    if (PortNight > .28) sky += float3(.76,.89,1) * Stars(d) * smoothstep(.28,1,PortNight);
    return float4(sky, 1);
}
