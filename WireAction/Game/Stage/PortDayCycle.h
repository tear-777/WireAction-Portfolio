#pragma once

#include <DirectXMath.h>
#include <d3d11.h>
#include <wrl/client.h>

// Free run owns the clock. Only the city, water, sky and lamp sprites read PS b6.
class PortDayCycle
{
public:
    static constexpr double Period = 600.0;
    bool Initialize();
    void Advance(float deltaSeconds);
    void Bind() const;
    static void Unbind();

    DirectX::XMFLOAT4 PlayerKey() const;
    DirectX::XMFLOAT4 PlayerFill() const;
    float ShadowOpacity() const;
    bool LampsOn() const { return m_frame.phase.w > 0; }

private:
    struct Frame
    {
        DirectX::XMFLOAT4 phase; // morning, sunset, night, lamps
        DirectX::XMFLOAT4 skySun; // direction to sun, visibility
        DirectX::XMFLOAT4 drift;  // cloud and water offsets
    };
    static_assert(sizeof(Frame) == 48);
    Frame m_frame{};
    double m_elapsed = 0;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_constants;
};
