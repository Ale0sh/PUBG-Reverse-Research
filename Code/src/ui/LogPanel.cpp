#include "LogPanel.h"
#include "Theme.h"
#include "Canvas.h"
#include "DebugLog.h"
#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace ui;

namespace
{
    constexpr float kLineH = 19.0f; // 设计像素行高 / Design-pixel row height

    uint64_t g_SelAnchor = 0; // 0 表示无选区 / Zero means no selection
    uint64_t g_SelFocus = 0;
    bool g_StickBottom = true;
    bool g_Focused = false;

    bool InSelection(uint64_t Seq)
    {
        const uint64_t Lo = g_SelAnchor < g_SelFocus ? g_SelAnchor : g_SelFocus;
        const uint64_t Hi = g_SelAnchor > g_SelFocus ? g_SelAnchor : g_SelFocus;
        return Seq >= Lo && Seq <= Hi;
    }

    const char* TagChar(log::Level Lvl)
    {
        switch (Lvl)
        {
        case log::Level::Action: return ">";
        case log::Level::Warn: return "!";
        case log::Level::Error: return "x";
        default: return ".";
        }
    }

    const char* TagCopy(log::Level Lvl)
    {
        switch (Lvl)
        {
        case log::Level::Action: return "ACT";
        case log::Level::Warn: return "WARN";
        case log::Level::Error: return "ERR";
        default: return "INFO";
        }
    }

    ImU32 LevelColor(log::Level Lvl)
    {
        switch (Lvl)
        {
        case log::Level::Action: return col::Text;
        case log::Level::Warn: return col::Warn;
        case log::Level::Error: return col::Error;
        default: return col::TextDim;
        }
    }
}

void ui::DrawLogPanel(ImDrawList* ParentDl, ImVec2 Min, ImVec2 Max)
{
    canvas::SectionLabel(ParentDl, Min, "日志");

    const char* Hint = "Ctrl+A  Ctrl+C";
    const float HintW = Font.Small->CalcTextSizeA(Font.Small->FontSize, FLT_MAX, 0.0f, Hint).x;
    ParentDl->AddText(Font.Small, Font.Small->FontSize, ImVec2(Max.x - HintW, Min.y), col::TextFaint, Hint);

    const ImVec2 BoxMin(Min.x, Min.y + D(24.0f));
    const ImVec2 BoxMax = Max;
    const ImVec2 BoxSize(BoxMax.x - BoxMin.x, BoxMax.y - BoxMin.y);

    std::vector<log::Entry> Items;
    {
        std::lock_guard<std::mutex> Lock(log::Mutex());
        Items.assign(log::Entries().begin(), log::Entries().end());
    }
    const int Count = (int)Items.size();

    ImGui::SetCursorScreenPos(BoxMin);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
    ImGui::BeginChild("##logbox", BoxSize, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();

    ImDrawList* Dl = ImGui::GetWindowDrawList();
    const ImVec2 Wp = ImGui::GetWindowPos();
    const ImVec2 Ws = ImGui::GetWindowSize();
    const ImVec2 WpEnd(Wp.x + Ws.x, Wp.y + Ws.y);

    Dl->AddRectFilled(Wp, WpEnd, col::Inset);
    Dl->AddRect(Wp, WpEnd, col::Line, D(2.0f), 0, 1.0f);

    const float LineH = D(kLineH);
    const float PadX = D(8.0f);
    const float PadY = D(6.0f);
    const float ContentH = PadY * 2.0f + (Count > 0 ? Count * LineH : LineH);

    ImGui::SetCursorPos(ImVec2(0.0f, 0.0f));
    ImGui::InvisibleButton("##loghit", ImVec2(ImMax(Ws.x, 1.0f), ImMax(ContentH, Ws.y)));
    const bool Hovered = ImGui::IsItemHovered();
    (void)Hovered;
    const bool Active = ImGui::IsItemActive();
    const bool Clicked = ImGui::IsItemClicked();

    const ImGuiIO& Io = ImGui::GetIO();
    const float ScrollY = ImGui::GetScrollY();

    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        g_Focused = Hovered;

    auto LineAt = [&](float MouseY) -> int {
        if (Count <= 0)
            return 0;
        const float Local = MouseY - Wp.y + ScrollY - PadY;
        int Idx = (int)std::floor(Local / LineH);
        if (Idx < 0)
            Idx = 0;
        if (Idx > Count - 1)
            Idx = Count - 1;
        return Idx;
    };

    if (Clicked && Count > 0)
    {
        const int I = LineAt(Io.MousePos.y);
        g_SelAnchor = Items[I].Seq;
        g_SelFocus = Items[I].Seq;
    }
    else if (Active && ImGui::IsMouseDown(ImGuiMouseButton_Left) && Count > 0)
    {
        const int I = LineAt(Io.MousePos.y);
        g_SelFocus = Items[I].Seq;
    }

    // 快捷键：Ctrl+A 全选，Ctrl+C 复制选区 / Shortcuts: Ctrl+A select all, Ctrl+C copy selection
    if (g_Focused && Io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_A, false))
    {
        if (Count > 0)
        {
            g_SelAnchor = Items.front().Seq;
            g_SelFocus = Items.back().Seq;
        }
    }
    if (g_Focused && Io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_C, false))
    {
        if (Count > 0 && g_SelAnchor != 0)
        {
            const uint64_t Lo = g_SelAnchor < g_SelFocus ? g_SelAnchor : g_SelFocus;
            const uint64_t Hi = g_SelAnchor > g_SelFocus ? g_SelAnchor : g_SelFocus;
            std::string Out;
            for (const log::Entry& E : Items)
            {
                if (E.Seq < Lo || E.Seq > Hi)
                    continue;
                char Head[32];
                std::snprintf(Head, sizeof(Head), "[%s] [%s] ", E.Time, TagCopy(E.Lvl));
                Out += Head;
                Out += E.Text;
                Out += '\n';
            }
            if (!Out.empty())
                ImGui::SetClipboardText(Out.c_str());
        }
    }

    // 滚动跟随：按住选择时不抢占滚动条 / Scroll follow: do not steal the scrollbar while drag-selecting
    const bool AtBottom = ImGui::GetScrollY() >= (ContentH - Ws.y) - D(2.0f);
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
        g_StickBottom = AtBottom || Count * LineH + PadY * 2.0f <= Ws.y;

    Dl->PushClipRect(Wp, WpEnd, true);
    if (Count == 0)
    {
        Dl->AddText(Font.Small, Font.Small->FontSize, ImVec2(Wp.x + PadX, Wp.y + PadY), col::TextFaint, "暂无日志");
    }
    else
    {
        const float TextOffY = (LineH - Font.Small->FontSize) * 0.5f;
        for (int I = 0; I < Count; ++I)
        {
            const log::Entry& E = Items[I];
            const float Y = Wp.y + PadY + I * LineH - ScrollY;
            if (Y + LineH < Wp.y || Y > WpEnd.y)
                continue;

            const bool Sel = g_SelAnchor != 0 && InSelection(E.Seq);
            if (Sel)
                Dl->AddRectFilled(ImVec2(Wp.x + 1.0f, Y), ImVec2(WpEnd.x - 1.0f, Y + LineH), Alpha(col::Accent, 0.20f));

            const ImU32 BaseC = Sel ? col::Text : LevelColor(E.Lvl);
            char TimeBuf[16];
            std::snprintf(TimeBuf, sizeof(TimeBuf), "%s", E.Time);
            const float TimeW = Font.Small->CalcTextSizeA(Font.Small->FontSize, FLT_MAX, 0.0f, TimeBuf).x;

            float X = Wp.x + PadX;
            Dl->AddText(Font.Small, Font.Small->FontSize, ImVec2(X, Y + TextOffY), Sel ? col::Text : col::TextFaint, TimeBuf);
            X += TimeW + D(6.0f);
            Dl->AddText(Font.Small, Font.Small->FontSize, ImVec2(X, Y + TextOffY), BaseC, TagChar(E.Lvl));
            X += Font.Small->CalcTextSizeA(Font.Small->FontSize, FLT_MAX, 0.0f, TagChar(E.Lvl)).x + D(5.0f);
            Dl->AddText(Font.Small, Font.Small->FontSize, ImVec2(X, Y + TextOffY), BaseC, E.Text.c_str());
        }
    }
    Dl->PopClipRect();

    if (g_StickBottom)
        ImGui::SetScrollY(ImMax(0.0f, ContentH - Ws.y));

    ImGui::EndChild();
}