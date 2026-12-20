// C++側のTexture::Bind(0)と対応
Texture2D colorTexture : register(t0);

// C++側のSampler::Bind(0)と対応
SamplerState colorSampler : register(s0);

/**
 * @brief 頂点シェーダーから受け取るデータです。
 */
struct PixelInput
{
    float4 position : SV_POSITION;
    float2 textureCoordinate : TEXCOORD0;
};

float4 main(
    PixelInput input) : SV_TARGET
{
    return colorTexture.Sample(
        colorSampler,
        input.textureCoordinate);
}