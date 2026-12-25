#pragma once
#include <imgui/imgui.h>

namespace ui
{
    // 在 [Min, Max] 区域绘制日志面板，支持拖选、Ctrl+A、Ctrl+C / Draw log panel in [Min, Max] with drag-select, Ctrl+A and Ctrl+C
    void DrawLogPanel(ImDrawList* ParentDl, ImVec2 Min, ImVec2 Max);
}