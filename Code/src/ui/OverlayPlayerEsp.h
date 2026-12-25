#pragma once
#include <imgui/imgui.h>

namespace ui::overlay_player
{
    // 在覆盖层当前窗口 ImDrawList 上绘制人物透视；数据来自玩家快照与相机，开关颜色字号来自透视设置；须在 Begin 之后 End 之前调用 / Draw player ESP on current overlay ImDrawList; data from snapshot and camera, settings from ESP config; call between Begin and End
    void Draw(int Width, int Height);
}