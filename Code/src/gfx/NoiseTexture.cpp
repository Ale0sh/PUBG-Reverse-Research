#include "NoiseTexture.h"
#include <vector>
#include <cstdint>

ID3D11ShaderResourceView* gfx::CreateNoise(ID3D11Device* Device, int Width, int Height)
{
    if (Device == nullptr || Width <= 0 || Height <= 0)
        return nullptr;

    std::vector<uint32_t> Pixels(static_cast<size_t>(Width) * Height);
    uint32_t State = 0x9E3779B9u;
    auto Next = [&State]() {
        State ^= State << 13;
        State ^= State >> 17;
        State ^= State << 5;
        return State;
    };
    for (size_t I = 0; I < Pixels.size(); ++I)
    {
        const uint32_t V = (Next() >> 24) & 0xFF;
        Pixels[I] = (0xFFu << 24) | (V << 16) | (V << 8) | V;
    }

    D3D11_TEXTURE2D_DESC Desc = {};
    Desc.Width = static_cast<UINT>(Width);
    Desc.Height = static_cast<UINT>(Height);
    Desc.MipLevels = 1;
    Desc.ArraySize = 1;
    Desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    Desc.SampleDesc.Count = 1;
    Desc.Usage = D3D11_USAGE_IMMUTABLE;
    Desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA Data = {};
    Data.pSysMem = Pixels.data();
    Data.SysMemPitch = static_cast<UINT>(Width * sizeof(uint32_t));

    ID3D11Texture2D* Texture = nullptr;
    if (FAILED(Device->CreateTexture2D(&Desc, &Data, &Texture)))
        return nullptr;

    ID3D11ShaderResourceView* View = nullptr;
    const HRESULT Hr = Device->CreateShaderResourceView(Texture, nullptr, &View);
    Texture->Release();
    return SUCCEEDED(Hr) ? View : nullptr;
}