#include "IconTexture.h"
#include <windows.h>
#include <cstdint>
#include <vector>

ID3D11ShaderResourceView* gfx::CreateFromIconResource(ID3D11Device* Device, int ResourceId, int Size)
{
    if (Device == nullptr || Size <= 0)
        return nullptr;
    HICON Icon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(ResourceId), IMAGE_ICON, Size, Size, LR_DEFAULTCOLOR));
    if (Icon == nullptr)
        return nullptr;

    ICONINFO Ii = {};
    if (!GetIconInfo(Icon, &Ii))
    {
        DestroyIcon(Icon);
        return nullptr;
    }

    BITMAP Bm = {};
    if (Ii.hbmColor == nullptr || GetObjectW(Ii.hbmColor, sizeof(Bm), &Bm) == 0 || Bm.bmWidth <= 0 || Bm.bmHeight <= 0)
    {
        if (Ii.hbmColor) DeleteObject(Ii.hbmColor);
        if (Ii.hbmMask) DeleteObject(Ii.hbmMask);
        DestroyIcon(Icon);
        return nullptr;
    }

    const int W = Bm.bmWidth;
    const int H = Bm.bmHeight;
    BITMAPINFO Bmi = {};
    Bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    Bmi.bmiHeader.biWidth = W;
    Bmi.bmiHeader.biHeight = -H; // 自上而下 / Top-down
    Bmi.bmiHeader.biPlanes = 1;
    Bmi.bmiHeader.biBitCount = 32;
    Bmi.bmiHeader.biCompression = BI_RGB;

    std::vector<uint8_t> Pixels(static_cast<size_t>(W) * H * 4, 0);
    HDC Dc = CreateCompatibleDC(nullptr);
    const int Got = Dc != nullptr ? GetDIBits(Dc, Ii.hbmColor, 0, static_cast<UINT>(H), Pixels.data(), &Bmi, DIB_RGB_COLORS) : 0;
    if (Dc != nullptr)
        DeleteDC(Dc);

    DeleteObject(Ii.hbmColor);
    if (Ii.hbmMask) DeleteObject(Ii.hbmMask);
    DestroyIcon(Icon);

    if (Got == 0)
        return nullptr;

    // 32bpp 图标自带 alpha，全 0 时退化为不透明 / 32bpp icons carry alpha; fall back to opaque when all zero
    bool HasAlpha = false;
    for (size_t I = 3; I < Pixels.size(); I += 4)
    {
        if (Pixels[I] != 0)
        {
            HasAlpha = true;
            break;
        }
    }
    if (!HasAlpha)
    {
        for (size_t I = 3; I < Pixels.size(); I += 4)
            Pixels[I] = 255;
    }

    D3D11_TEXTURE2D_DESC Desc = {};
    Desc.Width = static_cast<UINT>(W);
    Desc.Height = static_cast<UINT>(H);
    Desc.MipLevels = 1;
    Desc.ArraySize = 1;
    Desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    Desc.SampleDesc.Count = 1;
    Desc.Usage = D3D11_USAGE_IMMUTABLE;
    Desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA Data = {};
    Data.pSysMem = Pixels.data();
    Data.SysMemPitch = static_cast<UINT>(W * 4);

    ID3D11Texture2D* Texture = nullptr;
    if (FAILED(Device->CreateTexture2D(&Desc, &Data, &Texture)))
        return nullptr;

    ID3D11ShaderResourceView* View = nullptr;
    const HRESULT Hr = Device->CreateShaderResourceView(Texture, nullptr, &View);
    Texture->Release();
    return SUCCEEDED(Hr) ? View : nullptr;
}