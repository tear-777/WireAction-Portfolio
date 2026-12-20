#pragma once

#include <d3d11.h>
#include <wrl/client.h>

class Renderer
{
public:
    Renderer() = delete;

    /**
     * @brief Direct3D 11を初期化します。
     */
    static bool Initialize();
    static bool Resize(unsigned width, unsigned height);

    /**
     * @brief 1フレームの描画を開始します。
     */
    static void BeginFrame(
        float red,
        float green,
        float blue,
        float alpha = 1.0f,
        ID3D11RenderTargetView* sceneTarget = nullptr);

    /**
     * @brief 描画結果を画面へ表示します。
     */
    static void EndFrame();

    /**
     * @brief Direct3D 11を終了します。
     */
    static void Shutdown();

    static ID3D11Device* GetDevice();
    static ID3D11DeviceContext* GetDeviceContext();
    static ID3D11RenderTargetView* GetBackBufferView() { return s_renderTargetView.Get(); }
    static ID3D11ShaderResourceView* GetSceneDepth() { return s_depthResource.Get(); }

private:
    static bool CreateTargets();
    static inline Microsoft::WRL::ComPtr<ID3D11Device>
        s_device;

    static inline Microsoft::WRL::ComPtr<ID3D11DeviceContext>
        s_deviceContext;

    static inline Microsoft::WRL::ComPtr<IDXGISwapChain>
        s_swapChain;

    static inline Microsoft::WRL::ComPtr<ID3D11RenderTargetView>
        s_renderTargetView;

    static inline Microsoft::WRL::ComPtr<ID3D11Texture2D>
        s_depthStencilTexture;

    static inline Microsoft::WRL::ComPtr<ID3D11DepthStencilView>
        s_depthStencilView;
    static inline Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> s_depthResource;
};
