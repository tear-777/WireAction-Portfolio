#pragma once

#include <d3d11.h>
#include <wrl/client.h>
#include <DirectXMath.h>

#include "../../Engine/Graphics/Texture.h"

class Camera;

/**
 * @brief スカイボックスの描画を管理します。
 */
class SkyBoxRenderer final
{
public:
    enum class DrawOrder { Background, AfterOpaque };
    bool Initialize(const wchar_t* texturePath);
    bool InitializeProcedural(const wchar_t* pixelShaderPath, DrawOrder order = DrawOrder::Background);

    void Draw(const Camera& camera);

    void Shutdown();

private:
    bool InitializeSky(const wchar_t* texturePath, const wchar_t* pixelShaderPath, DrawOrder order);
    Texture m_texture;

    Microsoft::WRL::ComPtr<ID3D11VertexShader>
        m_vertexShader;

    Microsoft::WRL::ComPtr<ID3D11PixelShader>
        m_pixelShader;

    Microsoft::WRL::ComPtr<ID3D11Buffer>
        m_constantBuffer;

    Microsoft::WRL::ComPtr<ID3D11SamplerState>
        m_samplerState;

    Microsoft::WRL::ComPtr<ID3D11DepthStencilState>
        m_depthState;

    Microsoft::WRL::ComPtr<ID3D11RasterizerState>
        m_rasterizerState;
};
