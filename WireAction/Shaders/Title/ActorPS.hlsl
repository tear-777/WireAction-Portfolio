#include "Daylight.hlsli"

Texture2D colorTexture : register(t0);
SamplerState colorSampler : register(s0);

struct PixelInput
{
    float4 position : SV_POSITION;
    float3 worldPosition : TEXCOORD1;
    float3 worldNormal : NORMAL;
    float2 textureCoordinate : TEXCOORD0;
};

float3 Visor(float3 paint, float3 reflection, float3 light)
{
    // The painted skyline stays visible below the reflected band of sky.
    float sky = smoothstep(-.25, .65, reflection.y);
    float3 glass = paint * lerp(float3(.74,.63,.48), float3(1,.94,.83), sky);
    float3 reflectedSky = lerp(horizon.rgb,zenith.rgb,sky);
    float highlight = pow(saturate(dot(reflection,light)), 18);
    float streak = 1 - smoothstep(.025,.14,abs(reflection.x - .22*reflection.y - .38));
    return glass * (1-.12*stars) + reflectedSky * (.06 + .15*sky)
        + float3(1,.9,.61) * (.46*streak + .32*highlight*sun);
}

float3 LauncherLight(float3 position, float3 paint)
{
    // Limit the amber light to the two animated reels, including a little spill on metal.
    float radius = launchers[0].w;
    float d = min(distance(position,launchers[0].xyz),distance(position,launchers[1].xyz));
    float falloff = 1 - smoothstep(radius*.30,radius,d);
    float amber = smoothstep(.24,.62,paint.r-paint.b);
    return float3(1,.42,.065) * falloff * (.15+.13*stars+(.52+.23*stars)*amber);
}

float3 DaylitFabric(float3 lit, float front)
{
    // Keep the folds in direct sunlight, then cool the silhouette against the pale sky.
    const float knee = .78;
    float3 excess = max(lit-knee,0);
    float3 fabric = min(lit,knee) + excess / (1 + excess/(1-knee));
    float silhouette = 1 - smoothstep(.04,.37,front);
    return fabric * lerp(1,float3(.60,.70,.80),silhouette);
}

float4 main(PixelInput input) : SV_TARGET
{
    float3 N = normalize(input.worldNormal);
    float3 V = normalize(titleEye.xyz - input.worldPosition);
    float3 L = normalize(towardLight.xyz);
    float4 paint = colorTexture.Sample(colorSampler,input.textureCoordinate);
    float diffuse = saturate(dot(N,L));
    float front = saturate(dot(N,V));
    // A broad camera-side fill brings out fabric folds even with the sun behind the roof.
    float softKey = smoothstep(-.30,.95,dot(N,normalize(float3(-.58,.72,-.50))));
    float3 fill = ambient.rgb + float3(.13,.15,.19)*stars;
    float3 bounce = lerp(horizon.rgb,float3(.50,.69,1),stars);
    float3 light = fill * .92 + direct.rgb*diffuse + bounce*(.35*softKey);
    float3 color = paint.rgb * saturate(light);

    // A soft edge on the lit side, with cooler skylight in the shadows.
    float rim = pow(1-front, 2.1) * lerp(.18,1,smoothstep(-.60,.46,dot(N,L)));
    float3 edge = lerp(direct.rgb,float3(.47,.75,1),stars);
    float3 rimLight = edge * rim * (.55 + .30*stars + .25*shafts) * (1-.65*color);
    color += rimLight;

    // WireRunner atlas: visor in the top half, cream, ivory and folds in the
    // first three tiles of the bottom row.
    if (launchers[0].w <= 0)
        return float4(color,paint.a);
    if (input.textureCoordinate.y < .5)
        return float4(Visor(paint.rgb,reflect(-V,N),L),paint.a);
    if (input.textureCoordinate.y > .875 && input.textureCoordinate.x < .375)
    {
        // Fade with the sun's elevation. The night sky has a separate high key light.
        float daylight = smoothstep(.24,.40,L.y) * smoothstep(.10,1,sun);
        float3 cloth = DaylitFabric(paint.rgb*light + .70*rimLight,front);
        color = lerp(color,cloth,daylight);
    }
    color += LauncherLight(input.worldPosition,paint.rgb);
    return float4(color,paint.a);
}
