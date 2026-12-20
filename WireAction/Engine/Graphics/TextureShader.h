#pragma once

#include <DirectXMath.h>
#include <d3d11.h>
#include <wrl/client.h>

/**
 * @brief テクスチャ描画用シェーダーを管理します。
 */
class TextureShader
{
public:
    TextureShader() = delete;

    /**
     * @brief シェーダーと定数バッファを作成します。
     */
    static bool Initialize();

    /**
     * @brief WVP行列を頂点シェーダーへ渡します。
     */
    static void SetWorldViewProjection(
        const DirectX::XMMATRIX& matrix);

    /**
     * @brief 描画で使用するシェーダーを設定します。
     */
    static void Bind();

    /**
     * @brief GPUリソースを解放します。
     */
    static void Shutdown();

private:
    static inline Microsoft::WRL::ComPtr<ID3D11VertexShader>
        s_vertexShader;

    static inline Microsoft::WRL::ComPtr<ID3D11PixelShader>
        s_pixelShader;

    static inline Microsoft::WRL::ComPtr<ID3D11InputLayout>
        s_inputLayout;

    static inline Microsoft::WRL::ComPtr<ID3D11Buffer>
        s_transformBuffer;
};