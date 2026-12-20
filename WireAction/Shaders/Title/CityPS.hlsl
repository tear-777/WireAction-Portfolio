#include "../WorldMaterial.hlsli"
#include "Daylight.hlsli"
#include "Buildings.hlsli"

float ContactShadow(float3 surfacePosition, float4 foot)
{
    float height = abs(foot.y-surfacePosition.y);
    float2 offset = surfacePosition.xz-foot.xz;
    const float radius = .17;
    float falloff = saturate(1-dot(offset,offset)/(radius*radius));
    return foot.w * falloff*falloff * (1-smoothstep(.025,.18,height));
}

float EquipmentShadow(float3 p, float3 light)
{
    // The projection of a box is its footprint swept along the sun ray.
    // Test its X, Z and diagonal edges, without a separate shadow map.
    // Limit the length at low sun angles so the prop doesn't darken the landing pose.
    float2 slope = light.xz / max(.63, light.y);
    float2 extent = condenserHalfSize.xz;
    float2 q = p.xz - condenserCenter.xz;
    float2 center = q + slope * (condenserCenter.y - p.y);
    float2 edges = abs(center) - extent - abs(slope) * condenserHalfSize.y;
    float2 side = float2(-slope.y,slope.x);
    float diagonal = (abs(dot(center,side)) - dot(extent,abs(side))) / max(.001,length(side));
    float outline = max(max(edges.x,edges.y),diagonal);
    float contact = 1-smoothstep(0,.10,length(max(abs(q)-extent,0)));
    return max(.76*contact, sun*(1-smoothstep(-.012,.012,outline)));
}

float3 DeckColor(float3 p, float3 light, float3 paint)
{
    // World-space joints keep the landing plane continuous and the bevels pixel filtered.
    float2 tile = (p.xz - float2(.18,-.09)) / float2(1.02,.89);
    float2 width = max(fwidth(tile),.0001);
    float2 dist = abs(frac(tile+.5)-.5);
    float2 seam = saturate(1.05 - dist / width) * saturate(.008 / width);
    float2 bevel = saturate(1 - abs(dist-.008) / width) * saturate(.009 / width);
    float3 tint = ambient.rgb*(1.05-.46*sun) + direct.rgb*(.08+.65*sun);
    float edgeShade = 1-.13*(1-smoothstep(.08,.19,-p.z));
    float3 surface = paint*tint*(edgeShade-.51*max(seam.x,seam.y)+.13*max(bevel.x,bevel.y));
    surface *= lerp(1,float3(.49,.64,.86),EquipmentShadow(p,light));
    float feet = max(ContactShadow(p,footContacts[0]),ContactShadow(p,footContacts[1]));
    return surface*(1-.40*feet);
}

float3 HardwareColor(float4 color, float3 normal, float3 light)
{
    // Broad bands keep curved pipes and anchor rings readable against the city.
    float diffuse = dot(normal,light);
    float band = .42*smoothstep(.04,.11,diffuse) + .16*smoothstep(.60,.69,diffuse);
    float3 lit = color.rgb*(ambient.rgb*1.21 + direct.rgb*(.11+band)*sun);
    if (color.a > 4.5)
        return color.rgb*(.72+.56*sun);
    if (color.a > 3.5) {
        float stripe = dot(normal,normalize(float3(.32,.83,-.45)));
        float shine = smoothstep(.78,.87,stripe);
        float value = .38 + .32*smoothstep(-.2,.06,normal.y) + .17*band;
        lit = color.rgb*value*(ambient.rgb*1.38 + direct.rgb*.22*sun);
        lit += color.rgb * float3(.10,.15,.20) * stars;
        lit += (.15+.27*sun)*shine*lerp(ambient.rgb,direct.rgb,sun);
    }
    return lit;
}

float4 main(float4 position : SV_POSITION, float3 worldPosition : TEXCOORD1,
            float4 color : COLOR) : SV_TARGET
{
    float3 face = cross(ddx(worldPosition),ddy(worldPosition));
    float3 normal = face * rsqrt(max(dot(face,face),1e-16));
    float3 light = normalize(towardLight.xyz);
    if (color.a > 5.5)
        return float4(ShadeBuilding(worldPosition,normal,color,light),1);
    // Low sunlight reaches upper floors before the street at the bottom of the canyon.
    float streetLight = smoothstep(.25,.80,light.y);
    float exposure = lerp(.22+.78*smoothstep(3,27,worldPosition.y),1,streetLight);
    float incidence = saturate(dot(normal,light));
    float3 surface = color.rgb * (ambient.rgb + direct.rgb * exposure * (.14+.68*incidence));
    if (color.a > 2.5) {
        surface = HardwareColor(color,normal,light);
    } else if (color.a > 1.5 && normal.y > .9) {
        surface = DeckColor(worldPosition,light,color.rgb);
    }
    return ApplyDistanceFog(float4(surface,1), worldPosition);
}
