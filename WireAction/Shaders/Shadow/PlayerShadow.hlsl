cbuffer ShadowFrame : register(b0)
{
    row_major float4x4 modelToLightClip;
    row_major float4x4 viewProjection;
    float4 receiver;        // XYZ hit position, W opacity
    float4 across;          // Half-width on the receiver plane
    float4 down;            // Half-height on the receiver plane
    float4 receiverNormal;
    float4 eye;
    float4 depthParams;     // Perspective _33, filter radius in UV
};

float4 SilhouetteVS(float3 p : POSITION) : SV_POSITION
{
    return mul(float4(p, 1), modelToLightClip);
}

float SilhouettePS() : SV_TARGET { return 1; }

struct ProjectedVertex
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    float3 onPlane : TEXCOORD1;
};

ProjectedVertex ProjectVS(uint id : SV_VertexID)
{
    ProjectedVertex v;
    v.uv = float2(id & 1, id >> 1);
    float2 offset = v.uv * 2 - 1;
    v.onPlane = receiver.xyz + across.xyz * offset.x + down.xyz * offset.y;
    v.position = mul(float4(v.onPlane, 1), viewProjection);
    return v;
}

Texture2D<float> silhouette : register(t0);
Texture2D<float> sceneDepth : register(t1);
SamplerState linearClamp : register(s0);

float4 ProjectPS(ProjectedVertex v) : SV_TARGET
{
    // Sample opaque geometry before wires, particles and HUD. Clip the decal at
    // roof edges and wherever the foreground hides the receiving surface.
    float depth = sceneDepth.Load(int3(int2(v.position.xy), 0));
    if (depth >= 1) discard;
    float3 toPlane = v.onPlane - eye.xyz;
    // Both depths are post-projection. Perspective _43 cancels in the ratio
    // between their view-space distances along this pixel's camera ray.
    float relativeGap = (v.position.z - depth) / (depth - depthParams.x);
    float planeError = abs(relativeGap * dot(toPlane, receiverNormal.xyz));
    float contact = 1 - smoothstep(.055, .17, planeError);
    float r = depthParams.y;
    float mask = silhouette.SampleLevel(linearClamp, v.uv, 0) * .36;
    mask += .16 * (silhouette.SampleLevel(linearClamp, v.uv + float2(r,r), 0)
                 + silhouette.SampleLevel(linearClamp, v.uv + float2(-r,r), 0)
                 + silhouette.SampleLevel(linearClamp, v.uv + float2(r,-r), 0)
                 + silhouette.SampleLevel(linearClamp, v.uv - float2(r,r), 0));
    return float4(0, 0, 0, receiver.w * mask * contact);
}
