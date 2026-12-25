#pragma once
#include <d3d11.h>
#include <vector>

namespace gfx::preview
{
    struct OverlaySegment
    {
        float X0, Y0, X1, Y1;
    };

    // 当前帧模型投影结果（像素坐标基于离屏目标尺寸） / Current-frame projection (pixels in offscreen target space)
    struct PreviewOverlay
    {
        bool Valid = false;
        float Width = 0.0f;
        float Height = 0.0f;
        float BoxMinX = 0.0f, BoxMinY = 0.0f, BoxMaxX = 0.0f, BoxMaxY = 0.0f;
        float EyeX = 0.0f, EyeY = 0.0f;
        bool HasEye = false;
        float AimDx = 0.0f, AimDy = 0.0f, AimLen = 0.0f;
        bool HasAim = false;
        std::vector<OverlaySegment> Segments;
    };

    // 初始化离屏 3D 预览：加载男女模型、骨骼姿态与着色器 / Initialize offscreen 3D preview: models, bone poses and shaders
    bool Init(ID3D11Device* Device, const wchar_t* AssetDir, int Width, int Height);
    void Shutdown();
    void SetGender(int Gender);
    int GetGender();
    void Rotate(float DeltaYaw);
    bool Ready();
    void Render(float Dt);
    ID3D11ShaderResourceView* Texture();
    const PreviewOverlay& Overlay();
}