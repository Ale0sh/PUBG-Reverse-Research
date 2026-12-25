#include "Canvas.h"
#include "Theme.h"
#include <imgui/imgui_internal.h>
#include <cmath>

using namespace ui;

namespace
{
    ImU32 BilerpColor(ImVec2 Min, ImVec2 Max, ImVec2 P, ImU32 Tl, ImU32 Tr, ImU32 Br, ImU32 Bl)
    {
        const float Tx = (Max.x > Min.x) ? Clamp01((P.x - Min.x) / (Max.x - Min.x)) : 0.0f;
        const float Ty = (Max.y > Min.y) ? Clamp01((P.y - Min.y) / (Max.y - Min.y)) : 0.0f;
        const ImU32 Top = Mix(Tl, Tr, Tx);
        const ImU32 Bot = Mix(Bl, Br, Tx);
        return Mix(Top, Bot, Ty);
    }
}

void ui::canvas::GradientRoundRect(ImDrawList* Dl, ImVec2 Min, ImVec2 Max, float Rounding, ImU32 Tl, ImU32 Tr, ImU32 Br, ImU32 Bl)
{
    const float W = Max.x - Min.x;
    const float H = Max.y - Min.y;
    if (W <= 0.0f || H <= 0.0f)
        return;

    const float R = ImMin(Rounding, ImMin(W, H) * 0.5f);
    ImVec2 Pts[64];
    int Count = 0;

    if (R > 0.5f)
    {
        const int Steps = (int)ImClamp(R * 0.55f, 4.0f, 12.0f);
        const ImVec2 Centers[4] = {
            ImVec2(Min.x + R, Min.y + R), ImVec2(Max.x - R, Min.y + R),
            ImVec2(Max.x - R, Max.y - R), ImVec2(Min.x + R, Max.y - R),
        };
        const float Start[4] = { 3.14159265f, 4.71238898f, 0.0f, 1.57079633f };
        for (int C = 0; C < 4; ++C)
        {
            for (int I = 0; I <= Steps; ++I)
            {
                const float A = Start[C] + (1.57079633f * I) / Steps;
                Pts[Count++] = ImVec2(Centers[C].x + std::cos(A) * R, Centers[C].y + std::sin(A) * R);
            }
        }
    }
    else
    {
        Pts[Count++] = ImVec2(Min.x, Min.y);
        Pts[Count++] = ImVec2(Max.x, Min.y);
        Pts[Count++] = ImVec2(Max.x, Max.y);
        Pts[Count++] = ImVec2(Min.x, Max.y);
    }

    const unsigned int Base = Dl->_VtxCurrentIdx;
    const ImVec2 Uv = Dl->_Data->TexUvWhitePixel;
    Dl->PrimReserve(Count * 3, Count + 1);

    const ImVec2 Center((Min.x + Max.x) * 0.5f, (Min.y + Max.y) * 0.5f);
    Dl->PrimWriteVtx(Center, Uv, BilerpColor(Min, Max, Center, Tl, Tr, Br, Bl));
    for (int I = 0; I < Count; ++I)
        Dl->PrimWriteVtx(Pts[I], Uv, BilerpColor(Min, Max, Pts[I], Tl, Tr, Br, Bl));
    for (int I = 0; I < Count; ++I)
    {
        Dl->PrimWriteIdx((ImDrawIdx)Base);
        Dl->PrimWriteIdx((ImDrawIdx)(Base + 1 + I));
        Dl->PrimWriteIdx((ImDrawIdx)(Base + 1 + (I + 1) % Count));
    }
}

void ui::canvas::DrawIcon(ImDrawList* Dl, Icon Kind, ImVec2 C, float Size, ImU32 Col, float Thickness)
{
    const float K = Size / 18.0f;
    const float T = Thickness;
    auto P = [&](float X, float Y) { return ImVec2(C.x + X * K, C.y + Y * K); };

    switch (Kind)
    {
    case Icon::Person:
        Dl->AddCircle(P(0.0f, -4.2f), 3.2f * K, Col, 24, T);
        Dl->PathArcTo(P(0.0f, 8.0f), 6.8f * K, 3.14159265f, 6.28318531f);
        Dl->PathStroke(Col, 0, T);
        break;

    case Icon::Loot:
        Dl->AddRect(P(-7.0f, -6.5f), P(7.0f, 7.5f), Col, 0.0f, 0, T);
        Dl->AddLine(P(-7.0f, -1.2f), P(7.0f, -1.2f), Col, T);
        Dl->AddLine(P(0.0f, -1.2f), P(0.0f, 2.0f), Col, T);
        break;

    case Icon::World:
        Dl->AddCircle(C, 7.4f * K, Col, 32, T);
        Dl->AddLine(P(-7.4f, 0.0f), P(7.4f, 0.0f), Col, T);
        Dl->AddBezierCubic(P(0.0f, -7.4f), P(4.8f, -4.2f), P(4.8f, 4.2f), P(0.0f, 7.4f), Col, T);
        Dl->AddBezierCubic(P(0.0f, -7.4f), P(-4.8f, -4.2f), P(-4.8f, 4.2f), P(0.0f, 7.4f), Col, T);
        break;

    case Icon::Vehicle:
        Dl->AddRect(P(-7.5f, -2.5f), P(7.5f, 3.5f), Col, 0.0f, 0, T);
        Dl->AddLine(P(-5.2f, -2.5f), P(-3.2f, -6.5f), Col, T);
        Dl->AddLine(P(-3.2f, -6.5f), P(2.6f, -6.5f), Col, T);
        Dl->AddLine(P(2.6f, -6.5f), P(5.2f, -2.5f), Col, T);
        Dl->AddCircleFilled(P(-4.2f, 3.7f), 1.9f * K, Col, 16);
        Dl->AddCircleFilled(P(4.2f, 3.7f), 1.9f * K, Col, 16);
        break;
    }
}

void ui::canvas::SectionLabel(ImDrawList* Dl, ImVec2 Pos, const char* Str)
{
    Dl->AddLine(ImVec2(Pos.x, Pos.y + D(6.0f)), ImVec2(Pos.x + D(9.0f), Pos.y + D(6.0f)), Alpha(col::Accent, 0.85f), D(1.0f));
    Dl->AddText(Font.Small, Font.Small->FontSize, ImVec2(Pos.x + D(15.0f), Pos.y), col::TextDim, Str);
}