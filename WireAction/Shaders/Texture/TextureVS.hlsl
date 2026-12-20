// ワールド・ビュー・プロジェクション行列
cbuffer TransformBuffer : register(b0)
{
    matrix worldViewProjection;
};

/**
 * @brief C++から受け取る頂点データです。
 */
struct VertexInput
{
    float3 position : POSITION;
    float2 textureCoordinate : TEXCOORD0;
};

/**
 * @brief ピクセルシェーダーへ渡すデータです。
 */
struct PixelInput
{
    float4 position : SV_POSITION;
    float2 textureCoordinate : TEXCOORD0;
};

PixelInput main(
    VertexInput input)
{
    PixelInput output;

    output.position =
        mul(
            float4(input.position, 1.0f),
            worldViewProjection);

    output.textureCoordinate =
        input.textureCoordinate;

    return output;
}