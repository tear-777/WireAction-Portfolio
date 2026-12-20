#pragma once

#include <cstdint>
#include <cstddef>

#include <d3d11.h>
#include <wrl/client.h>

/**
 * @brief DirectX 11の2Dテクスチャを管理します。
 */
class Texture
{
public:
    Texture() = default;
    ~Texture();

    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    /**
     * @brief RGBA画像データからテクスチャを作成します。
     */
    bool Initialize(
        std::uint32_t width,
        std::uint32_t height,
        const std::uint8_t* pixels, bool mipmaps=false);

    /**
     * @brief 動作確認用の市松模様を作成します。
     */
    bool InitializeCheckerboard();

    /**
     * @brief PNG、JPEGなどの画像を読み込みます。
     */
    bool LoadFromMemory(const std::uint8_t* bytes, std::size_t size, bool mipmaps=false);

    bool LoadFromFile(
        const wchar_t* filePath, unsigned maxDimension=0, bool mipmaps=false);

    /**
     * @brief ピクセルシェーダーへ設定します。
     */
    void Bind(
        UINT slot = 0) const;

    void Shutdown();

    std::uint32_t GetWidth() const;
    std::uint32_t GetHeight() const;

    ID3D11ShaderResourceView*
        GetShaderResourceView() const;

private:
    Microsoft::WRL::ComPtr<ID3D11Texture2D>
        m_texture;

    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>
        m_shaderResourceView;

    std::uint32_t m_width = 0;
    std::uint32_t m_height = 0;
};
