#pragma once

#include <d3d11.h>
#include <DirectXMath.h>
#include <wrl/client.h>

/**
 * @brief 移動速度に応じたブラーの設定
 */
struct SpeedBlurSettings
{
    bool enabled = true;
    bool frontBlur = false;
    float clearWidth = .50f;
    float edgeFade = .30f;
    float directionBias = .18f;

    float startSpeed = 12.0f;
    float maxSpeed = 38.0f;

    float maxStrength = 0.06f;
    float centerRadius = 0.15f;
    float responseSpeed = 8.0f;

    float sampleCount = 12.f;
};

/**
 * @brief 速度に応じたラジアルブラーを描画します。
 */
class SpeedBlurRenderer final
{
public:
    bool Initialize();

    void Update(
        float speed,
        float deltaSeconds);

    void UpdateWind(const DirectX::XMFLOAT3& viewVelocity, float deltaSeconds,
        bool showWind=true, float windBoost=0.f, DirectX::XMFLOAT4 edgeGains={});
    ID3D11RenderTargetView* PrepareSceneTarget(ID3D11RenderTargetView* output);
    void Draw(ID3D11RenderTargetView* output);
    void ResetMotion();

    void Shutdown();

    SpeedBlurSettings& GetSettings()
    {
        return m_settings;
    }

    float GetCurrentStrength() const
    {
        return m_currentStrength;
    }

    float GetCurrentSpeed() const
    {
        return m_currentSpeed;
    }

private:
    SpeedBlurSettings m_settings;

    float m_windStrength = 0.f;
    float m_windBoost = 0.f;
    DirectX::XMFLOAT4 m_edgeWind{}; // Left, right, bottom, top
    float m_forwardBias = 0.f;
    float m_windPhase = 0.f;
    DirectX::XMFLOAT3 m_viewDirection{0,0,1};
    float m_currentSpeed = 0.0f;
    float m_currentStrength = 0.0f;

    Microsoft::WRL::ComPtr<ID3D11VertexShader>
        m_vertexShader;

    Microsoft::WRL::ComPtr<ID3D11PixelShader>
        m_pixelShader;

    Microsoft::WRL::ComPtr<ID3D11Buffer>
        m_constantBuffer;

    Microsoft::WRL::ComPtr<ID3D11Texture2D>
        m_sceneTexture;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_sceneTarget;

    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>
        m_shaderResourceView;

    Microsoft::WRL::ComPtr<ID3D11SamplerState>
        m_samplerState;

    Microsoft::WRL::ComPtr<ID3D11DepthStencilState>
        m_depthState;

    Microsoft::WRL::ComPtr<ID3D11RasterizerState>
        m_rasterizerState;
};
