struct VSOutput
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
};

VSOutput main(uint id : SV_VertexID)
{
    VSOutput output;

    float2 uv = float2(
        (id << 1) & 2,
        id & 2
    );

    output.position = float4(
        uv.x * 2.0f - 1.0f,
        1.0f - uv.y * 2.0f,
        0.0f,
        1.0f
    );

    output.uv = uv;

    return output;
}