#include "PortSun.hlsli"

// PortDayCycle::Frame. The noon profile has zero weights in all four channels.
cbuffer PortTime : register(b6)
{
    float PortMorning;
    float PortDusk;
    float PortNight;
    float PortLamps;
    float3 PortSkySun;
    float PortSunVisibility;
    float4 PortDrift;
};

// Display-space sky shared by the background and the water reflection.
float3 PortHorizon(float sunward)
{
    float glow = sunward * sunward;
    float3 horizon = lerp(float3(.78,.90,.97), float3(1,.855,.67), glow);
    horizon = lerp(horizon, float3(1,.797,.755) + glow*float3(.05,.055,-.06), PortMorning);
    horizon = lerp(horizon, lerp(float3(.94,.56,.55),float3(1,.444,.126),glow), PortDusk);
    return lerp(horizon, float3(.106,.258,.50), PortNight);
}

float3 PortSky(float3 d)
{
    float h = saturate(d.y);
    float light = saturate(dot(d, PortSkySun));
    float3 horizon = PortHorizon(light);
    float3 blue = lerp(float3(.36,.72,.95),float3(.11,.405,.77),smoothstep(.11,.88,h));
    blue = lerp(blue, float3(.48,.68,.936), PortMorning*.64);
    float3 dusk = lerp(float3(.717,.45,.612),float3(.215,.209,.48),smoothstep(.03,.55,h));
    blue = lerp(blue, dusk, PortDusk);
    blue = lerp(blue, lerp(float3(.026,.15,.404),float3(.006,.019,.12),smoothstep(.025,.50,h)), PortNight);
    float3 sky = lerp(horizon,blue,1-exp2(-6.5*h));

    float2 p = d.xz / max(.1,h+.12) * float2(3.5,4.4) + float2(8,17);
    p += PortDrift.xy;
    float bank = .58*Noise(p) + .27*Noise(p*2.1) + .15*Noise(p*4.3);
    float cover = smoothstep(.51,.695,bank) * smoothstep(.018,.16,h);
    float3 cloud = lerp(float3(.73,.832,.937),float3(1,.981,.914),smoothstep(.53,.77,bank));
    cloud = lerp(cloud, float3(1,.832,.79),PortMorning*.69);
    cloud = lerp(cloud, lerp(float3(1,.566,.319),float3(.529,.314,.51),smoothstep(.49,.71,bank)), PortDusk);
    cloud = lerp(cloud, sky + float3(.018,.027,.044), PortNight);
    sky = lerp(sky,cloud,cover*.90);
    // Keep the last strip of afterglow below the blue hour sky.
    float twilight = 4*PortNight*PortDusk;
    float3 afterglow = lerp(float3(.93,.385,.275),float3(.171,.147,.405),smoothstep(.001,.24,h));
    sky = lerp(sky,afterglow,twilight*(.38+.36*light)*(1-.42*cover));
    sky += PortSunVisibility * (float3(.33,.18,.055)*pow(light,13) + float3(.33,.26,.17)*pow(light,115));
    float disc = smoothstep(.99955 - PortDusk*.00036,.99992 - PortDusk*.00013,light);
    return lerp(saturate(sky),float3(1,1,.945), PortSunVisibility*disc);
}
