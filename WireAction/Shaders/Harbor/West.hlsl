#include "../WorldMaterial.hlsli"
#include "Evening.hlsli"
#include "PortLighting.hlsli"
#include "PortGlass.hlsli"

cbuffer Surface : register(b2)
{
    float4 baseColor;
    float3 emission;
    float roughness;
    uint3 hasMap;
    uint glass;
};
Texture2D albedoMap : register(t8);
Texture2D normalMap : register(t9);
Texture2D emissiveMap : register(t10);
SamplerState tiles : register(s8);

struct Vertex
{
    float3 pos : POSITION;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
    float4 tint : COLOR;
    float3 origin : ORIGIN;
    float3 scale : SCALE;
    float3 rotationAndShear : ROTATION;
};
struct Pixel
{
    float4 pos : SV_POSITION;
    float3 p : TEXCOORD1;
    float3 n : NORMAL;
    float2 uv : TEXCOORD0;
    float3 tint : COLOR;
    nointerpolation float variation : TEXCOORD2;
    nointerpolation uint lightClass : TEXCOORD3;
    float2 facade : TEXCOORD4;
};
float3 RotateY(float3 v, float2 cs)
{
    return float3(v.x * cs.x + v.z * cs.y, v.y, v.z * cs.x - v.x * cs.y);
}
float3 PortPosition(Vertex v)
{
    float3 local = v.pos;
    local.z += local.x * v.rotationAndShear.z;
    return v.origin + RotateY(local * v.scale, v.rotationAndShear.xy);
}
float4 ShadowVS(Vertex v) : SV_POSITION
{
    return float4(SunProjection(PortPosition(v)), 1);
}
Pixel VS(Vertex v)
{
    Pixel o;
    o.p = PortPosition(v);
    float3 normal = v.normal;
    normal.x -= normal.z * v.rotationAndShear.z;
    o.n = normalize(RotateY(normal / v.scale, v.rotationAndShear.xy));
    o.uv = v.uv;
    o.tint = v.tint.rgb;
    o.variation = frac(dot(v.origin.xz, float2(.0731, .0239)));
    // PortModelKit stores the lighting class in the unused tint alpha.
    o.lightClass = (uint)round(v.tint.a * 255);
    o.facade = float2(abs(v.normal.x) > abs(v.normal.z) ? v.pos.z : v.pos.x,v.pos.y);
    o.pos = mul(float4(o.p, 1), worldViewProjection);
    return o;
}

// Derive the tangent frame from UV0, including mirrored and nonuniformly scaled lots.
float3 DetailNormal(Pixel i, float3 n)
{
    float3 du = cross(ddy(i.p), n), dv = cross(n, ddx(i.p));
    float3 t = du * ddx(i.uv.x) + dv * ddy(i.uv.x);
    float3 b = du * ddx(i.uv.y) + dv * ddy(i.uv.y);
    float inv = rsqrt(max(1e-15, max(dot(t,t), dot(b,b))));
    float3 bump = normalMap.Sample(tiles, i.uv).xyz * 2 - 1;
    return normalize(n * max(.1, bump.z) + inv * (t * bump.x - b * bump.y));
}

// The tower mesh already divides the facade into panes. Anchor the blinds
// to the atlas cells and move only the reflection as the player passes.
float3 TowerGlass(Pixel i, float3 color, float3 ray, float3 reflection, float dist, float shade)
{
    bool alongZ = abs(i.n.x) > abs(i.n.z);
    float2 wall = float2(alongZ ? i.p.z : i.p.x, i.p.y);
    float2 direction = float2(alongZ ? reflection.z : reflection.x, reflection.y);
    float2 projected = wall + direction * (53 + 27*i.variation);
    float3 city = SkylineReflection(projected,reflection.y+i.p.y*.0025);
    float edge = 1 - saturate(abs(dot(normalize(i.n),ray)));
    float close = (1-smoothstep(90,155,dist))*smoothstep(10,25,i.p.y);
    float3 tint = lerp(float3(.78,1.08,.99),float3(1.10,.97,1.08),i.variation);
    color *= tint;
    if (glass == 2)
    {
        // Only the individually mapped panes use the four by four atlas.
        float2 tile = i.uv * 4;
        float seed = Hash(floor(tile) + floor(i.variation*29));
        float2 uv = frac(tile);
        float blind = 1 - smoothstep(.26,.32,uv.y + .09*ray.y);
        float strip = 1 - smoothstep(.009,.035,abs(uv.y-.147+.09*ray.y));
        float lamp = strip * (1 - smoothstep(.24,.35,abs(uv.x-.5)));
        color = lerp(color,float3(.41,.40,.34),blind*step(.77,seed)*.73);
        color += float3(.70,.425,.17)*lamp*step(seed,.21);
        color *= .68 + .32*smoothstep(.02,.23,uv.y);
    }
    float level = saturate(dot(reflection, PortSkySun));
    city += float3(.48,.29,.13) * pow(level,14) * (1-shade)*PortSunVisibility;
    return lerp(color,PortGlassLight(city,reflection),.40 + .29*edge*edge + .08*close);
}

// Four-by-four atlases assign a UV tile and a tint to each individual pane.
// The continuous office walls use eight bays (six on the avenue towers).
float3 WindowLights(Pixel i, float dist)
{
    bool panes = hasMap.y != 0;
    float2 tile = i.uv * (panes ? 4 : hasMap.z ? 8 : 6);
    float2 id = floor(tile) + round(i.tint.rb*255) + floor(i.variation*67);
    float2 pane = frac(tile);
    float2 edge = min(pane,1-pane);
    float aperture = smoothstep(.02,.09,edge.x)*smoothstep(.08,.22,edge.y);
    float strength = (.72 + .22*pane.y) * (1-smoothstep(295,640,dist));
    return PortRoomLight(Hash(id)) * (strength*aperture);
}

// Switch to local room coordinates before the first LOD change at 155 m.
// This keeps the same groups of lights on when individual panes give way
// to a baked facade. The baked texture combines windows and masonry.
float3 DistantWindows(Pixel i, float dist)
{
    float2 grid = i.facade / float2(2.6,4);
    float2 edge = abs(frac(grid)-.5);
    float aperture = 1-smoothstep(.23,.49,max(edge.x,edge.y*1.25));
    float2 room = floor(grid) + floor(i.variation*67);
    return PortRoomLight(Hash(room)) * (.83*aperture*(1-smoothstep(520,1140,dist)));
}

// Trace the gold trim already modelled on each arch and on the bay cables.
// Broad little pools of light keep their spacing readable from the promenade.
float3 BridgeLighting(Pixel i)
{
    float gold = step(.98,i.tint.r) * step(.47,i.tint.g) * step(i.tint.g,.64);
    gold += .45*step(.89,i.tint.r)*step(.82,i.tint.g)*step(i.tint.g,.86);
    float strength = .73;
    if (i.lightClass == 2)
    {
        float d = abs(frac(i.p.x/16+.5)-.5);
        strength = .65 + 1.7*(1-smoothstep(.04,.14,d));
    }
    return float3(1,.49,.105) * (gold*strength*PortLamps);
}

float4 PS(Pixel i) : SV_TARGET
{
    float3 delta = i.p - fogOriginAndStart.xyz;
    float dist = max(.01, length(delta));
    float3 ray = delta / dist;
    float3 n = normalize(i.n);
    if (hasMap.y) n = DetailNormal(i, n);
    // The existing texture loader returns UNORM. Only colour maps use sRGB.
    float3 albedo = baseColor.rgb * i.tint;
    if (hasMap.x) albedo *= pow(saturate(albedoMap.Sample(tiles, i.uv).rgb), 2.2);
    float3 glow = emission;
    if (hasMap.z) glow *= pow(saturate(emissiveMap.Sample(tiles, i.uv).rgb), 2.2);

    float shade = Shade(i.p, normalize(i.n), dist);
    float3 color = albedo * PortDiffuse(n, i.p.y, shade);
    float3 r = reflect(ray, n);
    if (glass >= 2)
    {
        color = TowerGlass(i,color,ray,reflect(ray,normalize(i.n)),dist,shade);
    }
    else if (glass)
    {
        float grazing = pow(1 - saturate(abs(dot(n, ray))), 3);
        float level = smoothstep(-.24,.52,r.y + i.p.y * .0025);
        float3 reflected = lerp(float3(.018,.053,.085), float3(.34,.58,.82), level);
        float2 panel = i.p.xz + r.xz * 44;
        float band = Noise(panel * .067);
        reflected *= .58 + .42 * smoothstep(.22, .66, band + .36 * r.y);
        color = lerp(color, PortGlassLight(reflected,r), .23 + .45 * grazing);
    }
    color += .35 * (1 - shade) * (1 - roughness) * pow(saturate(dot(r,PortSkySun)), 55) * (1-PortNight);
    if (i.lightClass == 3)
    {
        float glazing = smoothstep(-.002,.066,albedo.b-albedo.r) * (1-smoothstep(.33,.7,abs(i.n.y)));
        float lowSun = pow(saturate(dot(r,PortSkySun)),10) * PortSunVisibility;
        color += glazing * lowSun * (PortDusk + .38*PortMorning) * float3(.54,.174,.04)
                 * (.4 + .72*saturate(2.3*albedo.b));
        if (PortLamps > 0) color += DistantWindows(i,dist) * glazing;
    }
    else if (PortLamps > 0)
    {
        if (glass && hasMap.x)
        {
            float3 rooms = WindowLights(i,dist);
            if (hasMap.y && dist > 99)
                rooms = lerp(rooms,DistantWindows(i,dist),smoothstep(99,155,dist));
            color += rooms;
        }
        else if (i.lightClass == 4)
        {
            // Pale glass used on the banner lanterns and the floating docks.
            float bulb = step(.996,i.tint.r)*step(.875,i.tint.g)*step(i.tint.b,.68);
            color += float3(1.55,.91,.30)*bulb*PortLamps;
        }
        else if (i.lightClass && !hasMap.x) color += BridgeLighting(i);
    }
    color += glow * (1 + PortLamps*(hasMap.z ? .72 : .23));
    // Roll off bright stone and sunlit window frames without clipping the tint.
    color = min(color,.72) + .28*(1-exp(-max(0,color-.72)/.28));
    float3 rgb = pow(saturate(color), 1.0 / 2.2);
    return PortAtmosphere(PortStreetGlow(rgb,i.p),ray,dist,i.p.y);
}
