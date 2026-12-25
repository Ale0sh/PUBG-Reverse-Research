#pragma once
#include <d3d11.h>

namespace gfx
{
    // 生成整窗灰度噪点纹理用于细微颗粒质感，失败返回 nullptr / Full-window grayscale noise texture for subtle grain; nullptr on failure
    ID3D11ShaderResourceView* CreateNoise(ID3D11Device* Device, int Width, int Height);
}