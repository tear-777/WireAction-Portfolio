#include "PortVesselFrame.hlsli"

struct WindPixel
{
    float4 position : SV_POSITION;
    float2 local : TEXCOORD0;
    float brightness : TEXCOORD1;
    float glow : TEXCOORD2;
    float taper : TEXCOORD3;
};

// Three helices each carry four tapered, rising streaks. The other twenty
// streams have different pitch and speed so their tips drift past the helices.
WindPixel Ribbon(Fan fan, float t, uint strand, float2 uv)
{
    bool main = strand < 12;
    float seed = strand * .618034;
    float life = main ? frac(t*.43 + (strand/3)*.25) :
                        frac(seed + t*(.26 + .012*(strand%6)));
    float span = main ? .235 : .10 + .08*frac(seed);
    float q = saturate(life*(1+span) - (1-uv.y)*span);
    float fade = sin(3.141593*uv.y)*smoothstep(0,.09,q)*(1-smoothstep(.66,1,q));

    float twist = main ? 7 : 3.95;
    float angle = twist*q + (main ? (strand%3)*2.094395 - t*.43 : strand*1.735 + t*.34);
    float2 radial = float2(cos(angle),sin(angle));
    float start = fan.outletAndScale.w * (main ? 1.56 : 1.22 + .20*(strand%4));
    float spread = fan.motion.z * (main ? 1 : .52 + .45*frac(seed)) - start;
    float radius = start + spread*q*(1.8-.8*q);
    float3 p = fan.outletAndScale.xyz + float3(radial.x*radius, q*fan.motion.w, radial.y*radius);

    // Face each cross-section towards the eye using the tangent of the same
    // curve. A strand seen end on narrows to zero instead of flipping over.
    float2 slope = radial*(spread*(1.8-1.6*q)) + float2(-radial.y,radial.x)*(radius*twist);
    float3 toEye = eyeAndTime.xyz-p;
    float3 side = cross(float3(slope.x,fan.motion.w,slope.y), toEye);
    side *= rsqrt(max(.01,dot(side,side)));
    float distance = length(toEye);
    float pulse = fan.motion.x;
    float width = .13 + .75*smoothstep(4,40,distance) + .0038*distance;
    width *= (main ? 1 : .34 + .10*(strand%3)) * (1+.46*pulse);
    WindPixel o;
    // Interpolate lateral distance and width separately. Otherwise each quad's
    // diagonal bends the narrow core when its two ends have different widths.
    o.taper = .25+.75*fade;
    o.local = float2((uv.x*2-1)*o.taper, 0);
    o.position = mul(float4(p + side*width*o.local.x,1),viewProjection);
    o.brightness = fade * (main ? 1 : .62) * (1+.53*pulse);
    o.glow = 0;
    return o;
}

WindPixel Spark(Fan fan, float t, uint index, float2 uv)
{
    float pulse = fan.motion.x;
    float3 p = fan.outletAndScale.xyz;
    float2 size;
    WindPixel o;
    o.local = uv*2-1;
    o.taper = 1;
    if (index == 0)
    {
        // A soft halo on the outlet, with the real spinning blades below.
        size = (4.9 + 1.8*pulse)*fan.outletAndScale.w;
        o.brightness = .22 + .39*pulse;
        o.glow = 1;
    }
    else
    {
        float q = frac(index*.382 + t*(.42+.047*(index%5)));
        float angle = index*1.51 + t*.95 + q*2;
        float radius = fan.outletAndScale.w*(.7+.39*(index%4)) + q*(3 + .09*index);
        p.xz += float2(cos(angle),sin(angle))*radius;
        p.y += q*fan.motion.w*(index%3 == 0 ? .23 : 1);
        float d = length(p-eyeAndTime.xyz);
        float trail = index%4 == 0 ? 1.36 + 2.3*pulse : .04;
        p.y += trail*q*o.local.y;
        size = .074 + .004*d;
        o.brightness = smoothstep(0,.065,q)*(1-q*q)*(.78+.64*pulse);
        o.glow = 0;
        o.local *= .71;
    }
    o.position = mul(float4(p,1),viewProjection);
    float2 projection = float2(length(viewProjection._11_21_31),length(viewProjection._12_22_32));
    o.position.xy += projection * (uv*2-1) * size;
    return o;
}

WindPixel WindVS(uint id : SV_VertexID, uint instance : SV_InstanceID)
{
    static const float2 corners[6] = {
        float2(0,0),float2(1,0),float2(0,1),float2(0,1),float2(1,0),float2(1,1)
    };
    Fan fan = fans[instance];
    float t = eyeAndTime.w + fan.motion.y;
    uint quad = id/6;
    float2 uv = corners[id%6];
    WindPixel o;
    if (quad < 32*16)
    {
        uv.y = (quad%16 + uv.y)/16;
        o = Ribbon(fan,t,quad/16,uv);
    }
    else o = Spark(fan,t,quad-32*16,uv);
    // Keep the view clear while crossing through a trail.
    o.brightness *= smoothstep(1,7,o.position.w)*(1-smoothstep(340,650,o.position.w));
    return o;
}

float4 WindPS(WindPixel i) : SV_TARGET
{
    float2 local = i.local/i.taper;
    float r2 = dot(local,local);
    // Widen subpixel cores in the distance while preserving their energy.
    float footprint = length(fwidth(local));
    float filter = rsqrt(1 + 4*footprint*footprint);
    float core = exp2(-34*r2*filter*filter)*filter*(1-i.glow);
    float fringe = exp2(-5*r2)*lerp(.44,1,i.glow);
    float a = saturate((core+fringe)*i.brightness);
    float3 hue = lerp(float3(.025,.96,.78),float3(.90,1,.98),core);
    return float4(hue*a, a*.94);
}
