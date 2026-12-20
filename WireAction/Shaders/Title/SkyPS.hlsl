#include "Daylight.hlsli"

uint Hash(uint x)
{
    x ^= x >> 16;
    x *= 0x21f0aaadU;
    x ^= x >> 15;
    return x * 0x735a2d97U;
}

float SkyNoise(float2 p)
{
    int2 cell = (int2)floor(p);
    uint seed = asuint(cell.x + 7919*cell.y);
    float2 t = smoothstep(0,1,frac(p));
    float4 corners = float4(Hash(seed),Hash(seed+1),Hash(seed+7919),Hash(seed+7920));
    return lerp(lerp(corners.x,corners.y,t.x),lerp(corners.z,corners.w,t.x),t.y)/4294967296.0;
}

float StarField(float3 ray)
{
    // A fixed sky grid follows viewing direction, including across the panorama seam.
    const float pi = 3.14159265;
    float2 grid = float2(frac(atan2(ray.x,ray.z)/(2*pi)+.5)*800,
                         (asin(clamp(ray.y,-1,1))/pi+.5)*400);
    uint2 cell = (uint2)floor(grid);
    uint seed = Hash(cell.x+800*cell.y);
    float magnitude = (seed & 255u)/255.0;
    float2 center = .23 + .54*float2((seed >> 8) & 255u, (seed >> 16) & 255u)/255.0;
    float radius = lerp(.075,.16,magnitude*magnitude);
    float aa = clamp(130*max(length(ddx(ray)),length(ddy(ray))), .025,.14);
    float disc = 1-smoothstep(radius-aa,radius+aa,length(frac(grid)-center));
    return disc * smoothstep(.70,.88,magnitude) * smoothstep(.012,.19,ray.y)
        * smoothstep(1.0-stars,1.07-stars,magnitude);
}

float4 main(float4 position : SV_POSITION, float3 direction : TEXCOORD0) : SV_TARGET
{
    float3 ray = normalize(direction);
    float alignment = saturate(dot(ray,normalize(towardLight.xyz)));
    float3 sky = lerp(horizon.rgb,zenith.rgb,smoothstep(0,.52,ray.y));
    // Match the blue atmospheric perspective behind the street in daylight.
    float clearDay = sun*smoothstep(.70,.83,horizon.g);
    float3 daylight = lerp(float3(.92,.96,1),float3(.31,.68,.96),smoothstep(0,.31,ray.y));
    sky = lerp(sky,daylight,clearDay*.94);
    // Thin cloud streaks follow a horizontal plane behind the tower during the day.
    if (clearDay>0 && ray.y>.055) {
        float2 q = ray.xz/ray.y;
        q = float2(3.4*q.x,3.7*q.y+2.2*q.x);
        float density = .60*SkyNoise(q)+.28*SkyNoise(3*q)+.12*SkyNoise(8*q);
        float wisps = smoothstep(.62,.86,density)*smoothstep(.06,.15,ray.y);
        sky = lerp(sky,float3(.99,.99,1),clearDay*wisps*.56);
    }
    sky += direct.rgb * sun * (.072*pow(alignment,6) + .16*pow(alignment,90));
    sky = lerp(sky,float3(1,.96,.80),sun*smoothstep(.99978,.99991,alignment));
    if (stars > 0)
        sky += float3(.78,.85,.98) * stars * StarField(ray);
    return float4(sky,1);
}
