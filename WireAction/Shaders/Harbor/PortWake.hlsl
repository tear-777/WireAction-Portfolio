#include "Evening.hlsli"
#include "PortDaylight.hlsli"
#include "PortVesselFrame.hlsli"

struct FoamPixel
{
    float4 position : SV_POSITION;
    float2 local : TEXCOORD0;
    float2 water : TEXCOORD1;
    float visibility : TEXCOORD2;
    nointerpolation uint spray : TEXCOORD3;
};

// A strip between successive stern positions stays behind the ship in a bend.
// Side and propeller foam are evaluated in moving and world space respectively.
FoamPixel Wash(uint ship, uint station, float2 uv, float4 origin, float4 bow)
{
    FoamPixel o;
    uint k = station + (uint)uv.y;
    float4 samplePose = wakes[ship].stern[k];
    float age = k / 16.0;
    float halfWidth = bow.z + 8 + age * (11 + origin.w);
    float width = (uv.x*2-1) * halfWidth;
    float2 p = samplePose.xy + samplePose.zw * width;
    o.position = mul(float4(p.x,origin.y+.045,p.y,1),viewProjection);
    o.local = float2(width / halfWidth, age);
    o.water = p;
    o.visibility = smoothstep(.35,3.2,origin.w);
    o.spray = 0;
    return o;
}

// Spray leaves both shoulders of the flared bow. The expanding mist falls
// back to the water while the vessel moves forwards underneath it.
FoamPixel Spray(uint id, float2 uv, float4 origin, float4 bow)
{
    FoamPixel o;
    float4 seed = frac((id + .5) * float4(.75487767,.56984029,.3820034,.4382831));
    float signX = id%2 == 0 ? 1 : -1;
    float thrust = smoothstep(.25,4.5,origin.w);
    float lifetime = (.72 + .86*seed.x) * (.62 + .46*thrust);
    float age = frac(eyeAndTime.w/lifetime + seed.y);
    float elapsed = age*lifetime;
    float shoulder = seed.z * seed.z;
    float along = bow.w * (.943 - .19*shoulder) - elapsed * (.8*origin.w + seed.w);
    float across = bow.z * (.27 + .59*shoulder) + elapsed*(3 + 5*seed.w);
    float2 water = origin.xz + bow.xy*along + float2(bow.y,-bow.x)*(signX*across);
    float height = .1 + 4.905*elapsed*(lifetime-elapsed);
    float3 p = float3(water.x, origin.y+height, water.y);
    o.local = uv*2-1;
    o.water = water;
    o.position = mul(float4(p,1),viewProjection);
    float2 scale = float2(length(viewProjection._11_21_31),length(viewProjection._12_22_32));
    bool droplet = id%5 < 2;
    float radius = droplet ? .10+.18*seed.y : .64+.51*seed.y+age*.55;
    radius += .0017 * clamp(o.position.w,0,340);
    o.position.xy += o.local * scale * radius;
    o.visibility = thrust * smoothstep(.0,.13,age) * (1-smoothstep(.55,1,age)) * (droplet ? .98 : .58);
    o.spray = 1;
    return o;
}

FoamPixel WakeVS(uint id : SV_VertexID, uint ship : SV_InstanceID)
{
    static const float2 corners[6] = {
        float2(0,0),float2(1,0),float2(0,1),float2(0,1),float2(1,0),float2(1,1)
    };
    float2 uv = corners[id%6];
    uint quad = id/6;
    float4 origin = wakes[ship].originAndSpeed, bow = wakes[ship].bowAndExtents;
    FoamPixel o;
    [branch] if (quad < 16) o = Wash(ship,quad,uv,origin,bow);
    else o = Spray(quad-16,uv,origin,bow);
    o.visibility *= smoothstep(2,8,o.position.w) * (1-smoothstep(320,560,o.position.w));
    return o;
}

float4 WakePS(FoamPixel i) : SV_TARGET
{
    float density;
    [branch] if (i.spray)
    {
        float r2 = dot(i.local,i.local);
        density = saturate(1-r2);
        density *= density;
    }
    else
    {
        float age = i.local.y;
        float swirl = Noise(i.water*.18) - .5;
        float fine = Noise(i.water*.71 + swirl*1.6);
        float across = abs(i.local.x + swirl*(.12+.16*age) + (fine-.5)*.08);
        float limbs = 1-smoothstep(.025,.17,abs(across-.55-age*.23));
        float churn = 1-smoothstep(.09,.44,across);
        float foam = .10+.69*fine+.40*swirl;
        float filaments = smoothstep(.11,.58,foam);
        density = (limbs*(.35+.58*filaments) + churn*(.24+.59*filaments));
        density *= smoothstep(0,.095,age)*(1-smoothstep(.18,1,age));
    }
    float3 color = lerp(float3(.84,.985,1), float3(1,.88,.83), PortDusk*.78);
    color = lerp(color,float3(.41,.63,.89),PortNight);
    float opacity = saturate(density*i.visibility);
    return float4(color*opacity,opacity);
}
