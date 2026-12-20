#include "Renderer.h"

#include "../Core/Application.h"
#include "../Core/HResult.h"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

bool Renderer::Initialize()
{
    // スワップチェインの設定
    DXGI_SWAP_CHAIN_DESC swapChainDescription{};

    swapChainDescription.BufferDesc.Width =
        Application::GetWidth();

    swapChainDescription.BufferDesc.Height =
        Application::GetHeight();

    swapChainDescription.BufferDesc.Format =
        DXGI_FORMAT_R8G8B8A8_UNORM;

    swapChainDescription.BufferDesc.RefreshRate.Numerator = 60;
    swapChainDescription.BufferDesc.RefreshRate.Denominator = 1;

    swapChainDescription.SampleDesc.Count = 1;
    swapChainDescription.SampleDesc.Quality = 0;

    swapChainDescription.BufferUsage =
        DXGI_USAGE_RENDER_TARGET_OUTPUT;

    swapChainDescription.BufferCount = 2;

    swapChainDescription.OutputWindow =
        Application::GetWindow();

    swapChainDescription.Windowed = TRUE;

    swapChainDescription.SwapEffect =
        DXGI_SWAP_EFFECT_FLIP_DISCARD;

    // Device、DeviceContext、SwapChainを作成
    const D3D_FEATURE_LEVEL requestedFeatureLevels[]
    {
        D3D_FEATURE_LEVEL_11_0
    };

    D3D_FEATURE_LEVEL createdFeatureLevel{};

    const HRESULT deviceResult =
        D3D11CreateDeviceAndSwapChain(
            nullptr,
            D3D_DRIVER_TYPE_HARDWARE,
            nullptr,
            0,
            requestedFeatureLevels,
            1,
            D3D11_SDK_VERSION,
            &swapChainDescription,
            s_swapChain.GetAddressOf(),
            s_device.GetAddressOf(),
            &createdFeatureLevel,
            s_deviceContext.GetAddressOf());

    if (!DX_CHECK(
        deviceResult,
        "D3D11CreateDeviceAndSwapChain"))
    {
        Shutdown();
        return false;
    }

    Microsoft::WRL::ComPtr<IDXGIFactory> factory;
    if (SUCCEEDED(s_swapChain->GetParent(IID_PPV_ARGS(factory.GetAddressOf()))))
        factory->MakeWindowAssociation(Application::GetWindow(), DXGI_MWA_NO_ALT_ENTER);
    return CreateTargets();
}

bool Renderer::Resize(unsigned width, unsigned height)
{
    if (!s_swapChain || !width || !height) return false;
    s_deviceContext->OMSetRenderTargets(0, nullptr, nullptr);
    s_renderTargetView.Reset();
    s_depthStencilView.Reset();
    s_depthResource.Reset();
    s_depthStencilTexture.Reset();
    if (!DX_CHECK(s_swapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0), "ResizeBuffers")) return false;
    return CreateTargets();
}

bool Renderer::CreateTargets()
{
    // バックバッファを取得
    Microsoft::WRL::ComPtr<ID3D11Texture2D> backBuffer;

    const HRESULT backBufferResult =
        s_swapChain->GetBuffer(
            0,
            IID_PPV_ARGS(
                backBuffer.GetAddressOf()));

    if (!DX_CHECK(
        backBufferResult,
        "IDXGISwapChain::GetBuffer"))
    {
        Shutdown();
        return false;
    }

    // レンダーターゲットビューを作成
    const HRESULT renderTargetResult =
        s_device->CreateRenderTargetView(
            backBuffer.Get(),
            nullptr,
            s_renderTargetView.GetAddressOf());

    if (!DX_CHECK(
        renderTargetResult,
        "ID3D11Device::CreateRenderTargetView"))
    {
        Shutdown();
        return false;
    }

    // 深度バッファ用テクスチャの設定
    D3D11_TEXTURE2D_DESC depthTextureDescription{};

    D3D11_TEXTURE2D_DESC backBufferDesc{};
    backBuffer->GetDesc(&backBufferDesc);
    depthTextureDescription.Width = backBufferDesc.Width;
    depthTextureDescription.Height = backBufferDesc.Height;

    depthTextureDescription.MipLevels = 1;
    depthTextureDescription.ArraySize = 1;

    depthTextureDescription.Format =
        DXGI_FORMAT_R24G8_TYPELESS;

    depthTextureDescription.SampleDesc.Count = 1;
    depthTextureDescription.SampleDesc.Quality = 0;

    depthTextureDescription.Usage =
        D3D11_USAGE_DEFAULT;

    depthTextureDescription.BindFlags =
        D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;

    depthTextureDescription.CPUAccessFlags = 0;
    depthTextureDescription.MiscFlags = 0;

    // 深度バッファ用テクスチャを作成
    const HRESULT depthTextureResult =
        s_device->CreateTexture2D(
            &depthTextureDescription,
            nullptr,
            s_depthStencilTexture.GetAddressOf());

    if (!DX_CHECK(
        depthTextureResult,
        "ID3D11Device::CreateTexture2D for depth buffer"))
    {
        Shutdown();
        return false;
    }

    // 深度ステンシルビューを作成
    D3D11_DEPTH_STENCIL_VIEW_DESC depthView{};
    depthView.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    depthView.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    const HRESULT depthViewResult =
        s_device->CreateDepthStencilView(
            s_depthStencilTexture.Get(),
            &depthView,
            s_depthStencilView.GetAddressOf());

    if (!DX_CHECK(
        depthViewResult,
        "ID3D11Device::CreateDepthStencilView"))
    {
        Shutdown();
        return false;
    }

    D3D11_SHADER_RESOURCE_VIEW_DESC depthResource{};
    depthResource.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
    depthResource.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    depthResource.Texture2D.MipLevels = 1;
    if (!DX_CHECK(s_device->CreateShaderResourceView(s_depthStencilTexture.Get(), &depthResource,
        s_depthResource.GetAddressOf()), "Create scene depth SRV")) return false;

    // 描画先と深度バッファを設定
    s_deviceContext->OMSetRenderTargets(
        1,
        s_renderTargetView.GetAddressOf(),
        s_depthStencilView.Get());

    // ビューポートを設定
    D3D11_VIEWPORT viewport{};

    viewport.TopLeftX = 0.0f;
    viewport.TopLeftY = 0.0f;

    viewport.Width =
        static_cast<float>(
            backBufferDesc.Width);

    viewport.Height =
        static_cast<float>(
            backBufferDesc.Height);

    viewport.MinDepth = 0.0f;
    viewport.MaxDepth = 1.0f;

    s_deviceContext->RSSetViewports(
        1,
        &viewport);

    return true;
}

void Renderer::BeginFrame(
    float red,
    float green,
    float blue,
    float alpha,
    ID3D11RenderTargetView* sceneTarget)
{
    if (!s_deviceContext ||
        !s_renderTargetView ||
        !s_depthStencilView)
    {
        return;
    }

    const float clearColor[4]
    {
        red,
        green,
        blue,
        alpha
    };

    // 描画先と深度バッファを再設定
    if (!sceneTarget) sceneTarget = s_renderTargetView.Get();
    s_deviceContext->OMSetRenderTargets(
        1,
        &sceneTarget,
        s_depthStencilView.Get());

    // 画面を指定色でクリア
    s_deviceContext->ClearRenderTargetView(
        sceneTarget,
        clearColor);

    // 深度バッファをクリア
    s_deviceContext->ClearDepthStencilView(
        s_depthStencilView.Get(),
        D3D11_CLEAR_DEPTH |
        D3D11_CLEAR_STENCIL,
        1.0f,
        0);
}

void Renderer::EndFrame()
{
    if (!s_swapChain)
    {
        return;
    }

    // 描画結果を画面に表示
    const HRESULT presentResult =
        s_swapChain->Present(
            1,
            0);

    DX_CHECK(
        presentResult,
        "IDXGISwapChain::Present");
}

void Renderer::Shutdown()
{
    if (s_deviceContext)
    {
        s_deviceContext->ClearState();
        s_deviceContext->Flush();
    }

    s_depthStencilView.Reset();
    s_depthResource.Reset();
    s_depthStencilTexture.Reset();
    s_renderTargetView.Reset();
    s_swapChain.Reset();
    s_deviceContext.Reset();
    s_device.Reset();
}

ID3D11Device* Renderer::GetDevice()
{
    return s_device.Get();
}

ID3D11DeviceContext* Renderer::GetDeviceContext()
{
    return s_deviceContext.Get();
}
