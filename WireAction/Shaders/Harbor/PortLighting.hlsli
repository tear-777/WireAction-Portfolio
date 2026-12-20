#include "PortDaylight.hlsli"
#include "PortShadow.hlsli"

Texture2D<float2> lampMap : register(t12);
SamplerState lampFilter : register(s10);

float2 PortLampLight(float2 xz)
{
    return lampMap.SampleLevel(lampFilter,.5 + xz/float2(2880,4096),0);
}

float3 PortStreetGlow(float3 rgb, float3 p)
{
    [branch] if (PortLamps > 0 && p.y < 5 && p.y > -3.1)
    {
        float pool = PortLampLight(p.xz).r * (1-smoothstep(.6,5,p.y));
        rgb += PortLamps * pool * (rgb+.16) * float3(1.33,.792,.253) * (.51+.49*PortNight);
    }
    return rgb;
}

// Model colours are linear. Retain light from the sky on the shaded side,
// with a little warm bounce on the undersides of balconies and bridges.
float3 PortDiffuse(float3 n, float height, float shade)
{
    float sky = saturate(.64 + .36*n.y + .16*smoothstep(3,65,height));
    float3 fill = lerp(float3(.24,.19,.16),float3(.53,.745,1.04),sky);
    fill *= 1 - float3(.30,.22,.13)*shade;
    // Fade the noon shadow where the low sun grazes the opposite facades.
    float low = PortDusk * .72;
    float direct = lerp(saturate(dot(n,PortSun)),saturate(dot(n,PortSkySun)),low) * (1 - shade*(1-low));
    float3 sun = float3(1.24,.953,.61);
    sun = lerp(sun,float3(1.36,.779,.461),PortMorning);
    sun = lerp(sun,float3(1.64,.545,.155),PortDusk);
    fill *= 1 - PortMorning*float3(.036,.137,.109) - PortDusk*float3(.10,.53,.50);
    // Retain a cool skylight on shaded walls and the underside of the bridges.
    fill = lerp(fill,lerp(float3(.024,.045,.102),float3(.072,.148,.327),sky),PortNight);
    return fill + direct * sun * PortSunVisibility;
}

// The road, the promenade and the plaza are authored in display space.
// Compress only their brightest paint so that the paving joints remain legible.
float3 PortStone(float3 c, float3 n, float height, float shade)
{
    c *= sqrt(PortDiffuse(n,height,shade));
    float3 bright = max(0,c-.67);
    return min(c,.67) + bright/(1+2.12*bright);
}

// Keep the protected wire radius completely clear. The far layer continues
// beyond the first few blocks, where the old single ramp was already flat.
float4 PortAtmosphere(float3 rgb, float3 ray, float dist, float height)
{
    float beyond = max(0,dist-fogOriginAndStart.w);
    float nearCity = .55*smoothstep(0,265,beyond);
    float middle = 1.18*smoothstep(0,760,beyond);
    float distant = .93*smoothstep(410,1270,beyond);
    float weight = (nearCity+middle+distant) * (1-.23*smoothstep(30,210,height));
    float amount = saturate(weight * fogColorAndStrength.a * (1+.34*PortMorning-.19*PortNight));
    float light = saturate(dot(PortSkySun,ray));
    float3 air = lerp(float3(.55,.753,.92),float3(.847,.78,.831),PortMorning);
    air = lerp(air,float3(.725,.413,.477),PortDusk);
    air = lerp(air,float3(.057,.135,.262),PortNight);
    float3 haze = lerp(air,PortHorizon(light),.22+.62*smoothstep(260,1300,beyond));
    return float4(lerp(rgb,haze,amount),1);
}
