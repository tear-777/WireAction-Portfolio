#pragma once

#include <d3d11.h>
#include <wrl/client.h>

/**
 * @brief テクスチャの補間方法とアドレス方法を管理します。
 */
class Sampler
{
public:
    Sampler() = default;
    ~Sampler();

    Sampler(const Sampler&) = delete;
    Sampler& operator=(const Sampler&) = delete;

    /**
     * @brief 線形補間と繰り返し設定で初期化します。
     */
    bool Initialize(unsigned maxAnisotropy = 1);

    /**
     * @brief サンプラーをピクセルシェーダーへ設定します。
     */
    void Bind(
        UINT slot = 0) const;

    /**
     * @brief GPUリソースを解放します。
     */
    void Shutdown();

private:
    Microsoft::WRL::ComPtr<ID3D11SamplerState>
        m_samplerState;
};
