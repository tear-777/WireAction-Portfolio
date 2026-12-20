#pragma once

#include <d3d11.h>
#include <DirectXMath.h>
#include <wrl/client.h>
#include "DistanceFog.h"

class BasicShader
{
public:
    BasicShader() = delete;

    static bool Initialize();
    static void Bind();

    static void SetWorldViewProjection(
        const DirectX::XMMATRIX& matrix,
        const DirectX::XMMATRIX& world = DirectX::XMMatrixIdentity(),
        const DistanceFog& fog = {});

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
