#pragma once
#include <windows.h>
#include <d3d11.h>

namespace ui
{
    inline constexpr float kDesignWidth = 1180.0f;
    inline constexpr float kDesignHeight = 720.0f;

    bool Init(ID3D11Device* Device, int Width, int Height);
    void Shutdown();
    void Draw(HWND Window);
    // 每帧渲染完成后调用，保存当前帧用于窗口拖动残影 / Call after each frame to store it for window drag ghosting
    void CaptureFrame(ID3D11DeviceContext* Context, ID3D11Texture2D* BackBuffer, HWND Window);
    bool IsDragZone(float X, float Y, float Width, float Height);
}