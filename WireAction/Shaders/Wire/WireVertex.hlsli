struct WireVertexOutput
{
    float4 position : SV_POSITION;
    float3 normal : NORMAL;
    float3 tint : COLOR;
    float4 surface : TEXCOORD0; // circumference, length in metres, material, projected diameter
    float3 toEye : TEXCOORD1;
    float2 fade : TEXCOORD2;
};
