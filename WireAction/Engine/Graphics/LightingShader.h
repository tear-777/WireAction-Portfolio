#pragma once

#include <DirectXMath.h>
#include <d3d11.h>
#include <wrl/client.h>
#include "DistanceFog.h"

/**
 * @brief テクスチャと平行光源を使用するシェーダーです。
 */
class LightingShader
{
public:
    LightingShader() = delete;

    static bool Initialize();

    /**
     * @brief ワールド行列とWVP行列を設定します。
     */
    static void SetMatrices(
        const DirectX::XMMATRIX& world,
        const DirectX::XMMATRIX& worldViewProjection,
        const DistanceFog& fog = {});

    /**
     * @brief 平行光源を設定します。
     */
    static void SetDirectionalLight(
        const DirectX::XMFLOAT3& direction,
        const DirectX::XMFLOAT4& color,
        const DirectX::XMFLOAT4& ambientColor,
        const DirectX::XMFLOAT4& rimEyeAndStrength = {});

    static void Bind();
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

    static inline Microsoft::WRL::ComPtr<ID3D11Buffer>
        s_lightBuffer;
};
