#pragma once
#include <imgui/imgui.h>

namespace ui::canvas
{
    enum class Icon
    {
        Person,
        Loot,
        World,
        Vehicle,
    };

    // 圆角矩形，四角与内部按位置插值颜色 / Rounded rectangle with position-interpolated colors
    void GradientRoundRect(ImDrawList* Dl, ImVec2 Min, ImVec2 Max, float Rounding, ImU32 Tl, ImU32 Tr, ImU32 Br, ImU32 Bl);

    // 线性图标，Size 为外接尺寸 / Stroke icon with Size as bounding box
    void DrawIcon(ImDrawList* Dl, ui::canvas::Icon Kind, ImVec2 Center, float Size, ImU32 Col, float Thickness);

    // 侧栏小节标签：短横线加小号灰字 / Sidebar section label: dash plus small gray text
    void SectionLabel(ImDrawList* Dl, ImVec2 Pos, const char* Str);
}