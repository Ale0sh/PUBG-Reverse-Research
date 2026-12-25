#pragma once
#include "imgui.h"

// 本工程自有内置控件配色，仅满足库内自定义绘制分支的编译依赖
namespace Style
{
    inline ImVec4 AccentColor = ImVec4(0.34f, 0.87f, 1.00f, 1.0f);
    inline ImVec4 AccentLowColor = ImVec4(0.34f, 0.87f, 1.00f, 0.5f);
    inline ImVec4 AccentLow = ImVec4(0.34f, 0.87f, 1.00f, 0.5f);
    inline ImVec4 AccentTextColor = ImVec4(0.92f, 0.94f, 0.97f, 1.0f);
    inline ImVec4 AccentTextLowColor = ImVec4(0.92f, 0.94f, 0.97f, 0.5f);

    namespace Text
    {
        inline ImVec4 TextHov = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
        inline ImVec4 Text = ImVec4(0.92f, 0.94f, 0.97f, 1.0f);
    }
    namespace Child
    {
        inline ImVec4 Background = ImVec4(0.08f, 0.10f, 0.15f, 0.96f);
        inline ImVec4 OutlineBackground = ImVec4(0.06f, 0.08f, 0.12f, 1.0f);
        inline float Rounding = 10.0f;
    }
    namespace Checkbox
    {
        inline ImVec4 Background = ImVec4(0.10f, 0.13f, 0.19f, 1.0f);
        inline ImVec4 CircleInactive = ImVec4(0.17f, 0.20f, 0.26f, 1.0f);
        inline ImVec4 OutlineBackground = ImVec4(0.08f, 0.10f, 0.15f, 1.0f);
        inline float Rounding = 12.0f;
    }
    namespace Slider
    {
        inline ImVec4 Background = ImVec4(0.10f, 0.13f, 0.19f, 1.0f);
        inline ImVec4 CircleInactive = ImVec4(0.34f, 0.87f, 1.00f, 1.0f);
        inline float Rounding = 10.0f;
    }
    namespace Combo
    {
        inline ImVec4 Background = ImVec4(0.10f, 0.13f, 0.19f, 1.0f);
        inline ImVec4 OutlineBackground = ImVec4(0.08f, 0.10f, 0.15f, 1.0f);
        inline float Rounding = 8.0f;
    }
    namespace Picker
    {
        inline ImVec4 Background = ImVec4(0.10f, 0.13f, 0.19f, 1.0f);
        inline ImVec4 OutlineBackground = ImVec4(0.08f, 0.10f, 0.15f, 1.0f);
        inline float Rounding = 8.0f;
    }
    namespace Tab
    {
        inline ImVec4 Background = ImVec4(0.10f, 0.13f, 0.19f, 1.0f);
        inline float Rounding = 8.0f;
    }
    namespace SubTab
    {
        inline ImVec4 Background = ImVec4(0.10f, 0.13f, 0.19f, 1.0f);
        inline ImVec4 DefBackground = ImVec4(0.07f, 0.09f, 0.13f, 1.0f);
        inline ImVec4 AccentTextColor = ImVec4(0.05f, 0.07f, 0.10f, 1.0f);
        inline float Rounding = 10.0f;
    }
    namespace Input
    {
        inline ImVec4 Background = ImVec4(0.10f, 0.13f, 0.19f, 1.0f);
        inline ImVec4 OutlineBackground = ImVec4(0.08f, 0.10f, 0.15f, 1.0f);
        inline float Rounding = 8.0f;
    }
    namespace Keybind
    {
        inline ImVec4 Background = ImVec4(0.10f, 0.13f, 0.19f, 1.0f);
        inline ImVec4 OutlineBackground = ImVec4(0.08f, 0.10f, 0.15f, 1.0f);
        inline float Rounding = 8.0f;
    }
}