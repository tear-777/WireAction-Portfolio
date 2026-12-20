#include "Texture.h"

#include <array>
#include <limits>
#include <objbase.h>
#include <vector>
#include <wincodec.h>

#include "../Core/HResult.h"
#include "Renderer.h"

#pragma comment(lib, "windowscodecs.lib")

namespace
{
    /**
     * @brief このスコープ内で行ったCOM初期化を管理します。
     */
    class ComScope
    {
    public:
        ComScope()
            : m_result(
                CoInitializeEx(
                    nullptr,
                    COINIT_MULTITHREADED))
        {
        }

        ~ComScope()
        {
            // S_OKまたはS_FALSEの場合は、
            // この場所で行った初期化を終了する
            if (SUCCEEDED(m_result))
            {
                CoUninitialize();
            }
        }

        ComScope(const ComScope&) = delete;
        ComScope& operator=(const ComScope&) = delete;

        /**
         * @brief COMを利用できる状態か確認します。
         */
        bool IsAvailable() const
        {
            // RPC_E_CHANGED_MODEの場合は、
            // 別の方式ですでにCOMが初期化されている
            return
                SUCCEEDED(m_result) ||
                m_result == RPC_E_CHANGED_MODE;
        }

        HRESULT GetResult() const
        {
            return m_result;
        }

    private:
        HRESULT m_result;
    };
}

Texture::~Texture()
{
    Shutdown();
}

bool Texture::Initialize(
    std::uint32_t width,
    std::uint32_t height,
    const std::uint8_t* pixels, bool mipmaps)
{
    Shutdown();

    if (width == 0 ||
        height == 0 ||
        pixels == nullptr)
    {
        return false;
    }

    // RGBAは1ピクセルにつき4バイト
    // 1行のサイズがUINTの範囲を超えないか確認
    if (width >
        (std::numeric_limits<UINT>::max)() / 4)
    {
        return false;
    }

    ID3D11Device* device =
        Renderer::GetDevice();

    if (device == nullptr)
    {
        return false;
    }

    // 2Dテクスチャの設定
    D3D11_TEXTURE2D_DESC
        textureDescription{};

    textureDescription.Width = width;
    textureDescription.Height = height;
    textureDescription.MipLevels = mipmaps ? 0 : 1;
    textureDescription.ArraySize = 1;

    textureDescription.Format =
        DXGI_FORMAT_R8G8B8A8_UNORM;

    textureDescription.SampleDesc.Count = 1;
    textureDescription.SampleDesc.Quality = 0;

    textureDescription.Usage =
        D3D11_USAGE_DEFAULT;

    textureDescription.BindFlags =
        D3D11_BIND_SHADER_RESOURCE;

    textureDescription.CPUAccessFlags = 0;
    if (mipmaps) {
        if (!Renderer::GetDeviceContext()) return false;
        textureDescription.BindFlags |= D3D11_BIND_RENDER_TARGET;
        textureDescription.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
    }

    // 最初にGPUへ渡す画像データ
    D3D11_SUBRESOURCE_DATA initialData{};

    initialData.pSysMem = pixels;
    initialData.SysMemPitch = width * 4;
    initialData.SysMemSlicePitch = 0;

    // 2Dテクスチャを作成
    const HRESULT textureResult =
        device->CreateTexture2D(
            &textureDescription,
            mipmaps ? nullptr : &initialData,
            m_texture.GetAddressOf());

    if (!DX_CHECK(
        textureResult,
        "ID3D11Device::CreateTexture2D "
        "for color texture"))
    {
        Shutdown();
        return false;
    }

    // シェーダーからテクスチャを参照するための設定
    D3D11_SHADER_RESOURCE_VIEW_DESC
        shaderResourceViewDescription{};

    shaderResourceViewDescription.Format =
        textureDescription.Format;

    shaderResourceViewDescription.ViewDimension =
        D3D11_SRV_DIMENSION_TEXTURE2D;

    shaderResourceViewDescription
        .Texture2D.MostDetailedMip = 0;

    shaderResourceViewDescription
        .Texture2D.MipLevels = mipmaps ? UINT(-1) : 1;

    // ShaderResourceViewを作成
    const HRESULT shaderResourceViewResult =
        device->CreateShaderResourceView(
            m_texture.Get(),
            &shaderResourceViewDescription,
            m_shaderResourceView.GetAddressOf());

    if (!DX_CHECK(
        shaderResourceViewResult,
        "ID3D11Device::CreateShaderResourceView"))
    {
        Shutdown();
        return false;
    }

    if (mipmaps) {
        auto* context=Renderer::GetDeviceContext();
        context->UpdateSubresource(m_texture.Get(),0,nullptr,pixels,width*4,0);
        context->GenerateMips(m_shaderResourceView.Get());
    }
    m_width = width;
    m_height = height;

    return true;
}

bool Texture::InitializeCheckerboard()
{
    constexpr std::uint32_t width = 2;
    constexpr std::uint32_t height = 2;

    // 2×2のRGBA画像
    const std::array<std::uint8_t, 16> pixels
    {
        // 左上：白
        255, 255, 255, 255,

        // 右上：黒
        20, 20, 20, 255,

        // 左下：黒
        20, 20, 20, 255,

        // 右下：白
        255, 255, 255, 255
    };

    return Initialize(
        width,
        height,
        pixels.data());
}

bool Texture::LoadFromFile(
    const wchar_t* filePath, unsigned maxDimension, bool mipmaps)
{
    if (filePath == nullptr ||
        filePath[0] == L'\0')
    {
        return false;
    }

    // WICを利用するためにCOMを初期化
    ComScope comScope;

    if (!comScope.IsAvailable())
    {
        DX_CHECK(
            comScope.GetResult(),
            "CoInitializeEx");

        return false;
    }

    // ComScopeより後に宣言することで、
    // ComPtrが先に破棄され、その後COMが終了される
    Microsoft::WRL::ComPtr<IWICImagingFactory>
        factory;

    Microsoft::WRL::ComPtr<IWICBitmapDecoder>
        decoder;

    Microsoft::WRL::ComPtr<IWICBitmapFrameDecode>
        frame;

    Microsoft::WRL::ComPtr<IWICFormatConverter>
        converter;

    // WICファクトリーを作成
    HRESULT result =
        CoCreateInstance(
            CLSID_WICImagingFactory,
            nullptr,
            CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(
                factory.GetAddressOf()));

    if (!DX_CHECK(
        result,
        "CoCreateInstance WICImagingFactory"))
    {
        return false;
    }

    // 画像ファイルを開く
    result =
        factory->CreateDecoderFromFilename(
            filePath,
            nullptr,
            GENERIC_READ,
            WICDecodeMetadataCacheOnLoad,
            decoder.GetAddressOf());

    if (!DX_CHECK(
        result,
        "IWICImagingFactory::"
        "CreateDecoderFromFilename"))
    {
        return false;
    }

    // 画像の先頭フレームを取得
    result =
        decoder->GetFrame(
            0,
            frame.GetAddressOf());

    if (!DX_CHECK(
        result,
        "IWICBitmapDecoder::GetFrame"))
    {
        return false;
    }

    // ピクセル形式変換器を作成
    result =
        factory->CreateFormatConverter(
            converter.GetAddressOf());

    if (!DX_CHECK(
        result,
        "IWICImagingFactory::"
        "CreateFormatConverter"))
    {
        return false;
    }

    // 読み込んだ画像をRGBA8形式へ変換
    IWICBitmapSource* source=frame.Get();
    Microsoft::WRL::ComPtr<IWICBitmapScaler> scaler;
    if(maxDimension) {
        UINT w=0,h=0;
        if(FAILED(frame->GetSize(&w,&h)) || !w || !h) return false;
        const UINT largest=w>h?w:h;
        if(largest>maxDimension) {
            const auto scaled=[&](UINT n){return (std::max)(1u,UINT(uint64_t(n)*maxDimension/largest));};
            if(FAILED(factory->CreateBitmapScaler(scaler.GetAddressOf())) ||
                FAILED(scaler->Initialize(frame.Get(),scaled(w),scaled(h),WICBitmapInterpolationModeFant))) return false;
            source=scaler.Get();
        }
    }
    result =
        converter->Initialize(
            source,
            GUID_WICPixelFormat32bppRGBA,
            WICBitmapDitherTypeNone,
            nullptr,
            0.0,
            WICBitmapPaletteTypeCustom);

    if (!DX_CHECK(
        result,
        "IWICFormatConverter::Initialize"))
    {
        return false;
    }

    UINT width = 0;
    UINT height = 0;

    // 画像サイズを取得
    result =
        converter->GetSize(
            &width,
            &height);

    if (!DX_CHECK(
        result,
        "IWICBitmapSource::GetSize"))
    {
        return false;
    }

    if (width == 0 ||
        height == 0)
    {
        return false;
    }

    // RGBAは1ピクセルにつき4バイト
    if (width >
        (std::numeric_limits<UINT>::max)() / 4)
    {
        return false;
    }

    const UINT rowPitch =
        width * 4;

    // 画像全体のサイズがUINTの範囲を
    // 超えないか確認
    if (height >
        (std::numeric_limits<UINT>::max)() /
        rowPitch)
    {
        return false;
    }

    const UINT imageSize =
        rowPitch * height;

    std::vector<std::uint8_t>
        pixels(imageSize);

    // RGBA画像データをCPUメモリへコピー
    result =
        converter->CopyPixels(
            nullptr,
            rowPitch,
            imageSize,
            pixels.data());

    if (!DX_CHECK(
        result,
        "IWICBitmapSource::CopyPixels"))
    {
        return false;
    }

    // RGBA画像データからDirectXテクスチャを作成
    return Initialize(
        width,
        height,
        pixels.data(),mipmaps);
}

bool Texture::LoadFromMemory(const std::uint8_t* bytes, std::size_t size, bool mipmaps)
{
    if(!bytes || !size || size>(std::numeric_limits<DWORD>::max)())return false;
    ComScope comScope;
    if(!comScope.IsAvailable())return false;
    Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
    Microsoft::WRL::ComPtr<IWICStream> stream;
    Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
    Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
    Microsoft::WRL::ComPtr<IWICFormatConverter> converter;
    if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(factory.GetAddressOf()))) || FAILED(factory->CreateStream(&stream)) ||
        FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(bytes),static_cast<DWORD>(size))) ||
        FAILED(factory->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnLoad,&decoder)) ||
        FAILED(decoder->GetFrame(0,&frame)) || FAILED(factory->CreateFormatConverter(&converter)) ||
        FAILED(converter->Initialize(frame.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,
            nullptr,0,WICBitmapPaletteTypeCustom)))return false;
    UINT width=0,height=0;
    if(FAILED(converter->GetSize(&width,&height)) || !width || !height || width>16384 || height>16384)return false;
    const UINT stride=width*4,sizeBytes=stride*height;
    std::vector<std::uint8_t> pixels(sizeBytes);
    if(FAILED(converter->CopyPixels(nullptr,stride,sizeBytes,pixels.data())))return false;
    return Initialize(width,height,pixels.data(),mipmaps);
}

void Texture::Bind(
    UINT slot) const
{
    ID3D11DeviceContext* context =
        Renderer::GetDeviceContext();

    if (context == nullptr ||
        !m_shaderResourceView)
    {
        return;
    }

    ID3D11ShaderResourceView* views[]
    {
        m_shaderResourceView.Get()
    };

    context->PSSetShaderResources(
        slot,
        1,
        views);
}

void Texture::Shutdown()
{
    m_shaderResourceView.Reset();
    m_texture.Reset();

    m_width = 0;
    m_height = 0;
}

std::uint32_t Texture::GetWidth() const
{
    return m_width;
}

std::uint32_t Texture::GetHeight() const
{
    return m_height;
}

ID3D11ShaderResourceView*
Texture::GetShaderResourceView() const
{
    return m_shaderResourceView.Get();
}
