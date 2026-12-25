#pragma once
#include <d3d11.h>

namespace ui::overlay
{
    // 创建全屏透明置顶穿透覆盖层（独立 D3D11 SwapChain 与 ImGui 上下文） / Create fullscreen click-through overlay (own D3D11 swap chain and ImGui context)
    bool Init(ID3D11Device* Device, ID3D11DeviceContext* Context);
    void Shutdown();
    // 每帧调用：读取快照与设置并绘制 ESP / Per-frame: read snapshot and settings, draw ESP
    void Render();
}