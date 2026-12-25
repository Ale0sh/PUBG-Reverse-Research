#pragma once
#include <imgui/imgui.h>
#include <cmath>

namespace ui
{
    inline float S = 1.0f;                                   // DPI 缩放系数 / DPI scale factor
    inline float D(float V) { return V * S; }
    inline ImVec2 DV(float X, float Y) { return ImVec2(X * S, Y * S); }

    struct FontSet
    {
        ImFont* Brand = nullptr;   // 品牌主标题（拉丁） / Brand title (Latin)
        ImFont* Kicker = nullptr;  // 小号标签（拉丁） / Small label (Latin)
        ImFont* Title = nullptr;   // 页面标题（中文粗体） / Page title (bold CJK)
        ImFont* Heading = nullptr; // 模块标题（中文粗体） / Section title (bold CJK)
        ImFont* Nav = nullptr;     // 导航文字 / Nav text
        ImFont* Body = nullptr;    // 正文 / Body text
        ImFont* Small = nullptr;   // 小字与日志 / Small text and log
    };
    inline FontSet Font;

    namespace col
    {
        // 低亮度暖灰单色系，适合昏暗环境久看 / Low-brightness warm gray monochrome for dark rooms
        constexpr ImU32 BgTop     = IM_COL32(13, 13, 14, 255);
        constexpr ImU32 BgBottom  = IM_COL32(10, 10, 11, 255);
        constexpr ImU32 Sidebar   = IM_COL32(11, 11, 12, 255);
        constexpr ImU32 Panel     = IM_COL32(16, 16, 17, 255);
        constexpr ImU32 Inset     = IM_COL32(10, 10, 11, 255);
        constexpr ImU32 Line      = IM_COL32(255, 255, 255, 14);
        constexpr ImU32 LineSoft  = IM_COL32(255, 255, 255, 9);
        constexpr ImU32 Text      = IM_COL32(208, 205, 197, 255);
        constexpr ImU32 TextDim   = IM_COL32(138, 135, 128, 255);
        constexpr ImU32 TextFaint = IM_COL32(88, 86, 82, 255);
        constexpr ImU32 Accent    = IM_COL32(172, 130, 74, 255);
        constexpr ImU32 Warn      = IM_COL32(190, 152, 84, 255);
        constexpr ImU32 Error     = IM_COL32(184, 82, 76, 255);
    }

    inline float Clamp01(float V) { return V < 0.0f ? 0.0f : (V > 1.0f ? 1.0f : V); }
    inline float ExpTo(float Cur, float Target, float Speed, float Dt) { return Target + (Cur - Target) * std::exp(-Speed * Dt); }
    inline float EaseOutCubic(float T) { T = Clamp01(T); const float U = 1.0f - T; return 1.0f - U * U * U; }

    inline ImU32 Mix(ImU32 A, ImU32 B, float T)
    {
        T = Clamp01(T);
        const float R = ((A & 0xFF) * (1.0f - T) + (B & 0xFF) * T);
        const float G = (((A >> 8) & 0xFF) * (1.0f - T) + ((B >> 8) & 0xFF) * T);
        const float L = (((A >> 16) & 0xFF) * (1.0f - T) + ((B >> 16) & 0xFF) * T);
        const float H = (((A >> 24) & 0xFF) * (1.0f - T) + ((B >> 24) & 0xFF) * T);
        return IM_COL32((int)(R + 0.5f), (int)(G + 0.5f), (int)(L + 0.5f), (int)(H + 0.5f));
    }

    inline ImU32 Alpha(ImU32 C, float A)
    {
        return (C & 0x00FFFFFFu) | ((ImU32)(((C >> 24) & 0xFF) * Clamp01(A)) << 24);
    }
}