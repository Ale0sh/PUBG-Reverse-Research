#include "Menu.h"
#include "Theme.h"
#include "Canvas.h"
#include "LootData.h"
#include "VehicleData.h"
#include "LogPanel.h"
#include "../gfx/NoiseTexture.h"
#include "../gfx/IconTexture.h"
#include "../gfx/ModelPreview.h"
#include "../core/Settings.h"
#include "../backend/GameRuntime.h"
#include "DebugLog.h"
#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <chrono>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <unordered_map>
#include <vector>

using namespace ui;

namespace
{
    // 固定文案，禁止改动 / Fixed text, must not change
    constexpr const char* kFooter = "MEDIA 1.0.0";

    constexpr float kSidebarW = 236.0f;
    constexpr float kContentX = 260.0f;
    constexpr float kCardRPad = 28.0f;
    constexpr float kCardT = 104.0f;
    constexpr float kCardB = 26.0f;

    constexpr float kItemX0 = 14.0f;
    constexpr float kItemX1 = 220.0f;
    constexpr float kItemY0 = 112.0f;
    constexpr float kItemH = 42.0f;
    constexpr float kItemGap = 4.0f;

    constexpr float kLogY = 314.0f;
    constexpr float kLogBottom = 60.0f;
    constexpr float kFooterLine = 48.0f;

    constexpr float kBtnSize = 26.0f;
    constexpr float kBtnGap = 2.0f;
    constexpr float kBtnPad = 22.0f;
    constexpr float kBtnY = 18.0f;

    constexpr float kTransitionSec = 0.26f;
    constexpr float kPageSlide = 18.0f;
    constexpr float kPreviewW = 310.0f;
    constexpr float kPreviewH = 590.0f;

    // 第二行品牌副标题，固定文案 / Second brand subtitle line, fixed text
    constexpr const char* kSubBrand = "PUBG EXTERNAL";

    struct PageDef
    {
        const char* Title;
        canvas::Icon Icon;
    };

    const PageDef kPages[4] = {
        { "人物透视", canvas::Icon::Person },
        { "物资透视", canvas::Icon::Loot },
        { "世界透视", canvas::Icon::World },
        { "车辆透视", canvas::Icon::Vehicle },
    };

    const char* const kNavIds[4] = { "##nav0", "##nav1", "##nav2", "##nav3" };

    struct State
    {
        int Page = 0;
        int PrevPage = 0;
        float PageAnim = 1.0f;
        float IndicatorY = 0.0f;
        bool IndicatorInit = false;
        float Hover[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        float BtnHover[2] = { 0.0f, 0.0f };
    };

    State g_State;
    bool g_StageDragging = false;

    ID3D11ShaderResourceView* g_NoiseSrv = nullptr;
    ImTextureID g_NoiseTex = nullptr;
    ID3D11ShaderResourceView* g_IconSrv = nullptr;
    ImTextureID g_IconTex = nullptr;
    constexpr int kIconResourceId = 101;
    constexpr int kGhostCount = 5;

    struct GhostSlot
    {
        ID3D11Texture2D* Tex = nullptr;
        ID3D11ShaderResourceView* Srv = nullptr;
        int X = 0;
        int Y = 0;
        double Time = 0.0;
        bool Valid = false;
    };
    GhostSlot g_Ghost[kGhostCount];
    int g_GhostHead = 0;

    double NowSeconds()
    {
        using namespace std::chrono;
        return static_cast<double>(duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count()) * 1e-6;
    }

    float ItemY(int Index)
    {
        return kItemY0 + Index * (kItemH + kItemGap);
    }

    void SelectPage(int Index)
    {
        if (Index == g_State.Page)
            return;
        g_State.PrevPage = g_State.Page;
        g_State.Page = Index;
        g_State.PageAnim = 0.0f;
    }

    void DrawSidebar(ImDrawList* Dl, float Dt, float H)
    {
        // 品牌区：图标加两行标题 / Brand area: icon plus two title lines
        Dl->AddImage(g_IconTex, ImVec2(D(18.0f), D(14.0f)), ImVec2(D(58.0f), D(54.0f)));
        Dl->AddText(Font.Brand, Font.Brand->FontSize, ImVec2(D(66.0f), D(15.0f)), col::Text, "MEDIA");
        Dl->AddText(Font.Kicker, Font.Kicker->FontSize, ImVec2(D(66.0f), D(38.0f)), col::TextDim, kSubBrand);

        canvas::SectionLabel(Dl, ImVec2(D(20.0f), D(88.0f)), "导航");

        // 导航目标位置 / Navigation target position
        const float TargetIndY = D(ItemY(g_State.Page));
        if (!g_State.IndicatorInit)
        {
            g_State.IndicatorY = TargetIndY;
            g_State.IndicatorInit = true;
        }
        else
        {
            g_State.IndicatorY = ExpTo(g_State.IndicatorY, TargetIndY, 22.0f, Dt);
        }

        // 选中态底块，整行滑动 / Selection background block sliding across the row
        Dl->AddRectFilled(ImVec2(D(kItemX0), g_State.IndicatorY), ImVec2(D(kItemX1), g_State.IndicatorY + D(kItemH)), IM_COL32(255, 255, 255, 8), D(2.0f));
        Dl->AddRectFilled(ImVec2(D(kItemX0), g_State.IndicatorY + D(8.0f)), ImVec2(D(kItemX0 + 2.0f), g_State.IndicatorY + D(kItemH - 8.0f)), Alpha(col::Accent, 0.85f));

        for (int I = 0; I < 4; ++I)
        {
            const ImVec2 P0(D(kItemX0), D(ItemY(I)));
            const ImVec2 P1(D(kItemX1), D(ItemY(I) + kItemH));
            const ImVec2 Size(P1.x - P0.x, P1.y - P0.y);

            ImGui::SetCursorScreenPos(P0);
            ImGui::InvisibleButton(kNavIds[I], Size);
            const bool Hov = ImGui::IsItemHovered();
            const bool Clk = ImGui::IsItemClicked();

            g_State.Hover[I] = ExpTo(g_State.Hover[I], Hov ? 1.0f : 0.0f, 18.0f, Dt);
            const float Hv = g_State.Hover[I];

            // 当前行与滑动指示块重合程度 / Overlap amount between current row and sliding indicator
            const float Dist = std::fabs(P0.y - g_State.IndicatorY) / D(kItemH);
            const float Active = Clamp01(1.0f - Dist);

            if (Hv > 0.01f && Active < 0.99f)
                Dl->AddRectFilled(P0, P1, IM_COL32(255, 255, 255, (int)(6.0f * Hv * (1.0f - Active))), D(2.0f));

            const ImU32 IconC = Mix(col::TextFaint, col::TextDim, Active);
            canvas::DrawIcon(Dl, kPages[I].Icon, ImVec2(P0.x + D(22.0f), P0.y + Size.y * 0.5f), D(16.0f), IconC, D(1.5f));

            ImU32 TextC = Mix(col::TextDim, col::Text, Active);
            TextC = Mix(TextC, col::Text, Hv * 0.4f * (1.0f - Active));
            Dl->AddText(Font.Nav, Font.Nav->FontSize, ImVec2(P0.x + D(44.0f), P0.y + (Size.y - Font.Nav->FontSize) * 0.5f), TextC, kPages[I].Title);

            if (Clk)
                SelectPage(I);
        }

        // 日志区 / Log area
        DrawLogPanel(Dl, ImVec2(D(20.0f), D(kLogY)), ImVec2(D(218.0f), H - D(kLogBottom)));

        // 底部固定文案 / Bottom fixed text
        Dl->AddLine(ImVec2(D(20.0f), H - D(kFooterLine)), ImVec2(D(218.0f), H - D(kFooterLine)), col::LineSoft, 1.0f);
        Dl->AddText(Font.Kicker, Font.Kicker->FontSize, ImVec2(D(20.0f), H - D(38.0f)), col::TextFaint, kFooter);
    }

    void DrawHeader(ImDrawList* Dl, int Index, float AlphaMul, float XOff)
    {
        if (AlphaMul <= 0.004f)
            return;

        const float X0 = D(kContentX) + XOff;
        Dl->AddText(Font.Title, Font.Title->FontSize, ImVec2(X0, D(36.0f)), Alpha(col::Text, AlphaMul), kPages[Index].Title);
    }

    ImU32 ColorFromRgb(const float C[3], float A)
    {
        const auto ToByte = [](float V) -> int {
            V = Clamp01(V);
            return static_cast<int>(V * 255.0f + 0.5f);
        };
        return IM_COL32(ToByte(C[0]), ToByte(C[1]), ToByte(C[2]), ToByte(A));
    }

    void DrawEspText(ImDrawList* Dl, ImFont* F, float FontSize, ImVec2 Pos, float AlphaMul, ImU32 Col, const char* Text)
    {
        Dl->AddText(F, FontSize, ImVec2(Pos.x + D(1.0f), Pos.y + D(1.0f)), Alpha(IM_COL32(0, 0, 0, 190), AlphaMul), Text);
        Dl->AddText(F, FontSize, Pos, Alpha(Col, AlphaMul), Text);
    }

    // 展示台上的透视预览叠加层 / ESP preview overlay on the display stand
    void DrawEspPreview(ImDrawList* Dl, float AlphaMul, ImVec2 VMin, float StageW, float StageH)
    {
        if (!gfx::preview::Ready())
            return;
        const gfx::preview::PreviewOverlay& Ov = gfx::preview::Overlay();
        if (!Ov.Valid || Ov.Width <= 0.0f || Ov.Height <= 0.0f)
            return;
        const core::EspSettings& Es = core::Get().Esp;
        const float ScX = StageW / Ov.Width;
        const float ScY = StageH / Ov.Height;
        const auto MX = [&](float X) { return VMin.x + X * ScX; };
        const auto MY = [&](float Y) { return VMin.y + Y * ScY; };
        const float L = MX(Ov.BoxMinX), T = MY(Ov.BoxMinY), R = MX(Ov.BoxMaxX), B = MY(Ov.BoxMaxY);
        const float Cx = (L + R) * 0.5f;

        if (Es.Skeleton)
        {
            const ImU32 C = ColorFromRgb(Es.SkeletonColor, 0.95f);
            for (const auto& Sg : Ov.Segments)
                Dl->AddLine(ImVec2(MX(Sg.X0), MY(Sg.Y0)), ImVec2(MX(Sg.X1), MY(Sg.Y1)), Alpha(C, AlphaMul), D(static_cast<float>(Es.SkeletonWidth)));
        }
        if (Es.Box)
        {
            const ImU32 C = ColorFromRgb(Es.BoxColor, 0.95f);
            Dl->AddRect(ImVec2(L, T), ImVec2(R, B), Alpha(C, AlphaMul), 0.0f, 0, D(1.5f));
        }
        // 杀意感知箭头：从敌人额头沿面朝方向指向观看者，随模型旋转跟随 / Aim indicator arrow: from enemy forehead along facing direction, follows model rotation
        if (Es.Aimed && Ov.HasEye && Ov.HasAim)
        {
            const ImVec2 Start(MX(Ov.EyeX), MY(Ov.EyeY));
            const ImVec2 Dir(Ov.AimDx, Ov.AimDy);
            const ImVec2 Perp(-Dir.y, Dir.x);
            const float Len = Ov.AimLen * ScY;
            const float HeadLen = D(9.0f + Es.AimedWidth * 2.0f);
            const float HeadHalf = D(4.0f + Es.AimedWidth * 1.8f);
            const ImVec2 Tip(Start.x + Dir.x * Len, Start.y + Dir.y * Len);
            const ImU32 C = Alpha(ColorFromRgb(Es.AimedColor, 0.95f), AlphaMul);
            const ImVec2 ShaftEnd(Tip.x - Dir.x * HeadLen * 0.55f, Tip.y - Dir.y * HeadLen * 0.55f);
            Dl->AddLine(Start, ShaftEnd, C, D(static_cast<float>(Es.AimedWidth)));
            const ImVec2 Base(Tip.x - Dir.x * HeadLen, Tip.y - Dir.y * HeadLen);
            Dl->AddTriangleFilled(Tip, ImVec2(Base.x + Perp.x * HeadHalf, Base.y + Perp.y * HeadHalf), ImVec2(Base.x - Perp.x * HeadHalf, Base.y - Perp.y * HeadHalf), C);
        }

        // 头顶：血条紧贴方框上沿，名称在血条上方 / Above head: bar flush with box top, name above the bar
        float TopLine = T - D(4.0f);
        if (Es.Health)
        {
            const float BarH = D(static_cast<float>(Es.HealthWidth));
            const float Y1 = TopLine;
            const float Y0 = Y1 - BarH;
            Dl->AddRectFilled(ImVec2(L, Y0), ImVec2(R, Y1), Alpha(IM_COL32(0, 0, 0, 170), AlphaMul), D(1.0f));
            const float InnerW = (R - L) - D(1.0f);
            const float FillW = InnerW * 0.72f;
            Dl->AddRectFilled(ImVec2(L + D(0.5f), Y0 + D(0.5f)), ImVec2(L + D(0.5f) + FillW, Y1 - D(0.5f)), Alpha(ColorFromRgb(Es.HealthColor, 0.95f), AlphaMul), D(0.5f));
            TopLine = Y0 - D(3.0f);
        }
        if (Es.Name)
        {
            const char* Label = "Player_01";
            const float Fs = D(static_cast<float>(Es.NameSize));
            const ImVec2 Ts = Font.Small->CalcTextSizeA(Fs, FLT_MAX, 0.0f, Label);
            DrawEspText(Dl, Font.Small, Fs, ImVec2(Cx - Ts.x * 0.5f, TopLine - Ts.y), AlphaMul, ColorFromRgb(Es.NameColor, 0.95f), Label);
        }

        // 脚下：距离在上，武器名在下 / Below feet: distance above, weapon name below
        float BotY = B + D(4.0f);
        if (Es.Distance)
        {
            char Buf[32];
            std::snprintf(Buf, sizeof(Buf), "%dm", Es.MaxDistance);
            const char* Dist = Buf;
            const float Fs = D(static_cast<float>(Es.DistanceSize));
            const ImVec2 Ts = Font.Small->CalcTextSizeA(Fs, FLT_MAX, 0.0f, Dist);
            DrawEspText(Dl, Font.Small, Fs, ImVec2(Cx - Ts.x * 0.5f, BotY), AlphaMul, ColorFromRgb(Es.DistanceColor, 0.95f), Dist);
            BotY += Ts.y + D(1.0f);
        }
        if (Es.Weapon)
        {
            const char* Wp = "M416";
            const float Fs = D(static_cast<float>(Es.WeaponSize));
            const ImVec2 Ts = Font.Small->CalcTextSizeA(Fs, FLT_MAX, 0.0f, Wp);
            DrawEspText(Dl, Font.Small, Fs, ImVec2(Cx - Ts.x * 0.5f, BotY), AlphaMul, ColorFromRgb(Es.WeaponColor, 0.95f), Wp);
        }
    }

    // 右侧设置区：拨片、字号滑块与颜色选择，改动即写盘并实时预览 / Right settings: toggle, font-size slider and color picker; changes persist and preview live
    void DrawEspSettings(ImDrawList* Dl, float Dt, float AlphaMul, float XOff, ImVec2 PanelMin, ImVec2 PanelMax, float StageRight, bool Interactive)
    {
        core::EspSettings& Es = core::Get().Esp;
        struct Row
        {
            const char* Label;
            bool* Flag;
            float* Col;
            int* Num;
            int Min;
            int Max;
            const char* Prefix;
            bool FixedColor = false;
        };
        static float AiWhiteCol[3] = { 1.0f, 1.0f, 1.0f };
        Row Rows[9] = {
            { "敌人方框透视", &Es.Box, Es.BoxColor, nullptr, 0, 0, "" },
            { "敌人骨骼透视", &Es.Skeleton, Es.SkeletonColor, &Es.SkeletonWidth, 1, 5, "粗细" },
            { "敌人名称透视", &Es.Name, Es.NameColor, &Es.NameSize, 8, 28, "字号" },
            { "敌人血量透视", &Es.Health, Es.HealthColor, &Es.HealthWidth, 1, 8, "粗细" },
            { "敌人距离透视", &Es.Distance, Es.DistanceColor, &Es.DistanceSize, 8, 28, "字号" },
            { "敌人手持武器名字透视", &Es.Weapon, Es.WeaponColor, &Es.WeaponSize, 8, 28, "字号" },
            { "被敌人瞄准时启用杀意感知射线", &Es.Aimed, Es.AimedColor, &Es.AimedWidth, 1, 5, "粗细" },
            { "绘制队友透视", &Es.Teammates, Es.TeamColor, nullptr, 0, 0, "" },
            { "人机显示为白色", &Es.AiWhite, AiWhiteCol, nullptr, 0, 0, "", true },
        };
        const float X0 = StageRight + D(26.0f);
        const float X1 = PanelMax.x - D(22.0f) + XOff;
        const float RowH = D(44.0f);
        const float TrackW = D(36.0f), TrackH = D(18.0f), KnobR = D(6.5f);
        const float Swatch = D(20.0f);
        const float SliderW = D(160.0f);
        const float GrabR = D(6.0f);
        float Y = PanelMin.y + D(22.0f);
        static float Anim[9] = {};
        const ImGuiIO& Io = ImGui::GetIO();

        for (int I = 0; I < 9; ++I)
        {
            const ImVec2 R0(X0, Y);
            const float MidY = Y + RowH * 0.5f;
            const float TrackX = X1 - TrackW;
            const float SwatchX = TrackX - D(24.0f) - Swatch;
            const ImVec2 SwatchPos(SwatchX, MidY - Swatch * 0.5f);
            const bool HasSize = Rows[I].Num != nullptr;
            const float SliderX = HasSize ? (SwatchX - D(24.0f) - SliderW) : 0.0f;
            const float SizeLabelX = HasSize ? (SliderX - D(64.0f)) : 0.0f;
            const float BtnEndX = HasSize ? (SizeLabelX - D(8.0f)) : (SwatchX - D(18.0f));
            const float BtnW = BtnEndX - X0;

            bool HovRow = false;
            bool HovTrack = false;
            if (Interactive)
            {
                ImGui::PushID(I);
                ImGui::SetCursorScreenPos(R0);
                ImGui::InvisibleButton("##row", ImVec2(BtnW, RowH));
                bool Toggle = ImGui::IsItemClicked();
                HovRow = ImGui::IsItemHovered();

                // 拨片本体同样可点 / The toggle body itself is clickable
                ImGui::SetCursorScreenPos(ImVec2(TrackX - D(10.0f), Y));
                ImGui::InvisibleButton("##toggle", ImVec2(TrackW + D(10.0f), RowH));
                Toggle = Toggle || ImGui::IsItemClicked();
                HovTrack = ImGui::IsItemHovered();
                if (Toggle)
                {
                    *Rows[I].Flag = !*Rows[I].Flag;
                    core::MarkDirty();
                }
            }
            if (HovRow)
                Dl->AddRectFilled(R0, ImVec2(X0 + BtnW, Y + RowH), Alpha(IM_COL32(255, 255, 255, 5), AlphaMul), D(2.0f));
            if (HovTrack)
                Dl->AddRectFilled(ImVec2(TrackX - D(10.0f), Y), ImVec2(X1, Y + RowH), Alpha(IM_COL32(255, 255, 255, 5), AlphaMul), D(2.0f));

            Anim[I] = ExpTo(Anim[I], *Rows[I].Flag ? 1.0f : 0.0f, 20.0f, Dt);

            const ImU32 TxtC = Alpha(*Rows[I].Flag ? col::Text : col::TextDim, AlphaMul);
            Dl->AddText(Font.Body, Font.Body->FontSize, ImVec2(X0 + D(10.0f), MidY - Font.Body->FontSize * 0.5f), TxtC, Rows[I].Label);

            // 拨片开关 / Toggle switch
            const ImU32 TrackC = Alpha(Mix(IM_COL32(255, 255, 255, 22), Alpha(col::Accent, 0.88f), Anim[I]), AlphaMul);
            Dl->AddRectFilled(ImVec2(TrackX, MidY - TrackH * 0.5f), ImVec2(TrackX + TrackW, MidY + TrackH * 0.5f), TrackC, TrackH * 0.5f);
            const float Kx = TrackX + TrackH * 0.5f + (TrackW - TrackH) * Anim[I];
            Dl->AddCircleFilled(ImVec2(Kx, MidY), KnobR, Alpha(Mix(IM_COL32(128, 126, 120, 255), IM_COL32(240, 236, 228, 255), Anim[I]), AlphaMul));

            // 字号滑块，自绘拖动跟手 / Custom font-size slider, drag responsive
            if (HasSize)
            {
                const float Tx0 = SliderX + GrabR;
                const float Tx1 = SliderX + SliderW - GrabR;
                bool SliderHov = false;
                bool SliderAct = false;
                if (Interactive)
                {
                    ImGui::SetCursorScreenPos(ImVec2(SliderX - D(6.0f), MidY - D(12.0f)));
                    ImGui::InvisibleButton("##size", ImVec2(SliderW + D(12.0f), D(24.0f)));
                    SliderHov = ImGui::IsItemHovered();
                    SliderAct = ImGui::IsItemActive();
                    const int Range = Rows[I].Max - Rows[I].Min;
                    if (SliderAct)
                    {
                        const float Mx = ImClamp(Io.MousePos.x, Tx0, Tx1);
                        const int NewVal = Rows[I].Min + static_cast<int>(std::lround((Mx - Tx0) / (Tx1 - Tx0) * static_cast<float>(Range)));
                        if (NewVal != *Rows[I].Num)
                        {
                            *Rows[I].Num = NewVal;
                            core::MarkDirty();
                        }
                    }
                    if (SliderAct || SliderHov)
                        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
                }
                const int Range = Rows[I].Max - Rows[I].Min;

                char LabelBuf[64];
                std::snprintf(LabelBuf, sizeof(LabelBuf), "%s %d", Rows[I].Prefix, *Rows[I].Num);
                Dl->AddText(Font.Small, Font.Small->FontSize, ImVec2(SizeLabelX, MidY - Font.Small->FontSize * 0.5f), Alpha((SliderAct || SliderHov) ? col::Text : col::TextDim, AlphaMul), LabelBuf);

                const float T = static_cast<float>(*Rows[I].Num - Rows[I].Min) / static_cast<float>(Range);
                const float Kx2 = Tx0 + (Tx1 - Tx0) * T;
                const float Half = D(2.0f);
                Dl->AddRectFilled(ImVec2(SliderX, MidY - Half), ImVec2(SliderX + SliderW, MidY + Half), Alpha(IM_COL32(255, 255, 255, 22), AlphaMul), Half);
                Dl->AddRectFilled(ImVec2(SliderX, MidY - Half), ImVec2(Kx2, MidY + Half), Alpha(Alpha(col::Accent, 0.90f), AlphaMul), Half);
                Dl->AddCircleFilled(ImVec2(Kx2, MidY), GrabR, Alpha((SliderAct || SliderHov) ? IM_COL32(236, 230, 218, 255) : IM_COL32(204, 198, 186, 255), AlphaMul));
            }

            // 颜色块加弹出拾色器；固定颜色项如人机白色只展示不可改 / Color swatch plus popup picker; fixed colors such as bot white are read-only
            if (Interactive && !Rows[I].FixedColor)
            {
                ImGui::SetCursorScreenPos(SwatchPos);
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(D(4.0f), D(4.0f)));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, D(2.0f));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
                ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, D(3.0f));
                ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 1.0f);
                ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.10f, 0.10f, 0.11f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0.14f, 0.14f, 0.15f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0.18f, 0.18f, 0.19f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.30f, 0.30f, 0.31f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.07f, 0.07f, 0.08f, 0.98f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.81f, 0.80f, 0.77f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Separator, ImVec4(0.30f, 0.30f, 0.31f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_SliderGrab, ImVec4(0.67f, 0.51f, 0.29f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, ImVec4(0.78f, 0.60f, 0.35f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.14f, 0.15f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.20f, 0.21f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.25f, 0.23f, 0.20f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_CheckMark, ImVec4(0.67f, 0.51f, 0.29f, 1.0f));
                ImGui::PushFont(Font.Small);
                if (ImGui::ColorEdit3("##color", Rows[I].Col, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel | ImGuiColorEditFlags_NoAlpha))
                    core::MarkDirty();
                ImGui::PopFont();
                ImGui::PopStyleColor(13);
                ImGui::PopStyleVar(5);
            }
            else
            {
                Dl->AddRectFilled(SwatchPos, ImVec2(SwatchPos.x + Swatch, SwatchPos.y + Swatch), ColorFromRgb(Rows[I].Col, 0.95f * AlphaMul), D(2.0f));
            }
            if (Interactive)
                ImGui::PopID();

            Dl->AddRect(SwatchPos, ImVec2(SwatchPos.x + Swatch, SwatchPos.y + Swatch), Alpha(col::Line, AlphaMul), D(2.0f), 0, 1.0f);
            if (I < 7)
                Dl->AddLine(ImVec2(X0, Y + RowH), ImVec2(X1, Y + RowH), Alpha(IM_COL32(255, 255, 255, 6), AlphaMul), 1.0f);
            Y += RowH;
        }

        // 透视敌人距离：无开关，纯拖动调节 0–1500 米 / ESP enemy distance: no toggle, drag to set 0–1500 m
        Y += D(12.0f);
        const float MidY = Y + RowH * 0.5f;
        Dl->AddText(Font.Body, Font.Body->FontSize, ImVec2(X0 + D(10.0f), MidY - Font.Body->FontSize * 0.5f), Alpha(col::Text, AlphaMul), "透视敌人距离");
        const float SX = X0 + D(160.0f);
        const float SW = D(300.0f);
        const float Tx0 = SX + GrabR;
        const float Tx1 = SX + SW - GrabR;
        bool DHov = false;
        bool DAct = false;
        bool DChanged = false;
        if (Interactive)
        {
            ImGui::PushID(100);
            ImGui::SetCursorScreenPos(ImVec2(SX - D(6.0f), MidY - D(12.0f)));
            ImGui::InvisibleButton("##maxdist", ImVec2(SW + D(12.0f), D(24.0f)));
            DHov = ImGui::IsItemHovered();
            DAct = ImGui::IsItemActive();
            if (DAct)
            {
                const float Mx = ImClamp(Io.MousePos.x, Tx0, Tx1);
                const int NewVal = static_cast<int>(std::lround((Mx - Tx0) / (Tx1 - Tx0) * 1500.0f));
                if (NewVal != Es.MaxDistance)
                {
                    Es.MaxDistance = NewVal;
                    DChanged = true;
                }
            }
            else if (DHov && Io.MouseWheel != 0.0f)
            {
                const int NewVal = ImClamp(Es.MaxDistance + static_cast<int>(Io.MouseWheel) * 25, 0, 1500);
                if (NewVal != Es.MaxDistance)
                {
                    Es.MaxDistance = NewVal;
                    DChanged = true;
                }
            }
            if (DChanged)
                core::MarkDirty();
            if (DAct || DHov)
                ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
            ImGui::PopID();
        }
        const float DT = static_cast<float>(Es.MaxDistance) / 1500.0f;
        const float DKx = Tx0 + (Tx1 - Tx0) * DT;
        const float DHalf = D(2.0f);
        Dl->AddRectFilled(ImVec2(SX, MidY - DHalf), ImVec2(SX + SW, MidY + DHalf), Alpha(IM_COL32(255, 255, 255, 22), AlphaMul), DHalf);
        Dl->AddRectFilled(ImVec2(SX, MidY - DHalf), ImVec2(DKx, MidY + DHalf), Alpha(Alpha(col::Accent, 0.90f), AlphaMul), DHalf);
        Dl->AddCircleFilled(ImVec2(DKx, MidY), GrabR, Alpha((DAct || DHov) ? IM_COL32(236, 230, 218, 255) : IM_COL32(204, 198, 186, 255), AlphaMul));
        char ValBuf[32];
        std::snprintf(ValBuf, sizeof(ValBuf), "%d m", Es.MaxDistance);
        Dl->AddText(Font.Body, Font.Body->FontSize, ImVec2(SX + SW + D(16.0f), MidY - Font.Body->FontSize * 0.5f), Alpha((DAct || DHov) ? col::Text : col::TextDim, AlphaMul), ValBuf);
    }

    void DrawPortraitPage(ImDrawList* Dl, float Dt, float AlphaMul, float XOff, ImVec2 PanelMin, ImVec2 PanelMax)
    {
        if (AlphaMul <= 0.004f)
            return;
        const float StageW = D(kPreviewW);
        const ImVec2 VMin(PanelMin.x + XOff, PanelMin.y);
        const ImVec2 VMax(VMin.x + StageW, PanelMax.y);
        const bool Interactive = (g_State.Page == 0) && g_State.PageAnim >= 1.0f;

        // 展示台底色：比面板略亮的低饱和纵向渐变 / Stand backdrop: slightly lighter low-saturation vertical gradient
        const ImU32 TopC = Alpha(IM_COL32(25, 25, 27, 255), AlphaMul);
        const ImU32 BotC = Alpha(IM_COL32(14, 14, 16, 255), AlphaMul);
        Dl->AddRectFilledMultiColor(VMin, VMax, TopC, TopC, BotC, BotC);

        // 地面软阴影，分层椭圆 / Soft ground shadow, layered ellipses
        const float StageH = VMax.y - VMin.y;
        const ImVec2 ShadowC(VMin.x + StageW * 0.5f, VMin.y + StageH * 0.8985f);
        const float Rx = D(48.0f);
        const float Ry = D(8.0f);
        for (int K = 3; K >= 1; --K)
        {
            const float F = static_cast<float>(K) / 3.0f;
            Dl->AddEllipseFilled(ShadowC, Rx * F * 1.35f, Ry * F * 1.5f, IM_COL32(0, 0, 0, static_cast<int>(70.0f * AlphaMul / F + 0.5f)));
        }

        // 3D 模型预览 / 3D model preview
        if (gfx::preview::Ready() && gfx::preview::Texture() != nullptr)
        {
            Dl->AddImage(reinterpret_cast<ImTextureID>(gfx::preview::Texture()), VMin, VMax, ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), IM_COL32(255, 255, 255, static_cast<int>(255.0f * AlphaMul + 0.5f)));
        }
        else
        {
            Dl->AddText(Font.Small, Font.Small->FontSize, ImVec2(VMin.x + D(18.0f), VMin.y + D(48.0f)), Alpha(col::TextFaint, AlphaMul), "模型资源缺失");
        }

        // 右侧设置区先处理交互，保证开关、颜色、字号当帧生效 / Right settings handle interaction first so toggles, colors and font size take effect this frame
        DrawEspSettings(Dl, Dt, AlphaMul, XOff, PanelMin, PanelMax, VMax.x, Interactive);
        DrawEspPreview(Dl, AlphaMul, VMin, StageW, StageH);

        // 展示台右侧分隔线 / Divider at the right of the stand
        Dl->AddLine(ImVec2(VMax.x, VMin.y), ImVec2(VMax.x, VMax.y), Alpha(col::Line, AlphaMul), 1.0f);

        // 左上角性别切换：男、女 / Top-left gender switch: male, female
        const char* Labels[2] = { "男", "女" };
        const float TabH = D(24.0f);
        const float TabY = VMin.y + D(12.0f);
        float Tx = VMin.x + D(14.0f);
        const int CurGender = gfx::preview::GetGender();
        for (int I = 0; I < 2; ++I)
        {
            const float TextW = Font.Nav->CalcTextSizeA(Font.Nav->FontSize, FLT_MAX, 0.0f, Labels[I]).x;
            const float Tw = TextW + D(14.0f);
            const ImVec2 R0(Tx, TabY);
            const ImVec2 R1(Tx + Tw, TabY + TabH);
            bool Hov = false;
            bool Clk = false;
            if (Interactive)
            {
                ImGui::SetCursorScreenPos(R0);
                ImGui::InvisibleButton(I == 0 ? "##gender_male" : "##gender_female", ImVec2(Tw, TabH));
                Hov = ImGui::IsItemHovered();
                Clk = ImGui::IsItemClicked();
                if (Clk)
                    gfx::preview::SetGender(I);
            }
            const bool Active = (CurGender == I);
            ImU32 TextC = Active ? col::Text : (Hov ? col::TextDim : col::TextFaint);
            TextC = Alpha(TextC, AlphaMul);
            Dl->AddText(Font.Nav, Font.Nav->FontSize, ImVec2(Tx + D(7.0f), TabY + (TabH - Font.Nav->FontSize) * 0.5f), TextC, Labels[I]);
            if (Active)
                Dl->AddRectFilled(ImVec2(Tx + D(7.0f), R1.y - D(2.0f)), ImVec2(Tx + D(7.0f) + TextW, R1.y), Alpha(col::Accent, AlphaMul));
            Tx += Tw + D(2.0f);
        }

        // 展示台拖动旋转：按住左键左右拖动 / Drag to rotate the stand: hold left button and drag horizontally
        if (Interactive)
        {
            const ImGuiIO& Io = ImGui::GetIO();
            if (g_StageDragging)
            {
                if (!Io.MouseDown[0])
                {
                    g_StageDragging = false;
                }
                else
                {
                    gfx::preview::Rotate(Io.MouseDelta.x * -0.011f);
                    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
                }
            }
            else if (Io.MouseClicked[0] && !ImGui::IsAnyItemHovered() && ImGui::IsMouseHoveringRect(VMin, VMax))
            {
                g_StageDragging = true;
            }
            if (!g_StageDragging && !ImGui::IsAnyItemHovered() && ImGui::IsMouseHoveringRect(VMin, VMax))
                ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        }
        else
        {
            g_StageDragging = false;
        }
    }

    // 物资透视页，仅前端 UI / Loot ESP page, UI only

    ID3D11Device* g_MenuDevice = nullptr;
    std::wstring g_LootIconBaseDir;
    std::wstring g_WorldIconDir;
    Microsoft::WRL::ComPtr<IWICImagingFactory> g_WicFactory;
    std::unordered_map<std::string, ID3D11ShaderResourceView*> g_LootIconCache;
    std::unordered_map<std::string, ID3D11ShaderResourceView*> g_WorldIconCache;

    // 解码 PNG 并上传为 D3D11 纹理，失败返回空 / Decode PNG and upload as D3D11 texture; empty on failure
    ID3D11ShaderResourceView* DecodePngToSrv(const std::wstring& Path)
    {
        if (g_MenuDevice == nullptr || Path.empty() || !g_WicFactory)
            return nullptr;

        using Microsoft::WRL::ComPtr;
        ComPtr<IWICBitmapDecoder> Decoder;
        if (FAILED(g_WicFactory->CreateDecoderFromFilename(Path.c_str(), nullptr, GENERIC_READ,
                                                           WICDecodeMetadataCacheOnLoad, &Decoder)))
            return nullptr;
        ComPtr<IWICBitmapFrameDecode> Frame;
        if (FAILED(Decoder->GetFrame(0, &Frame)))
            return nullptr;
        ComPtr<IWICFormatConverter> Converter;
        if (FAILED(g_WicFactory->CreateFormatConverter(&Converter)))
            return nullptr;
        if (FAILED(Converter->Initialize(Frame.Get(), GUID_WICPixelFormat32bppBGRA,
                                         WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
            return nullptr;

        UINT W = 0, H = 0;
        if (FAILED(Converter->GetSize(&W, &H)) || W == 0 || H == 0 || W > 512 || H > 512)
            return nullptr;
        std::vector<uint8_t> Pixels(static_cast<size_t>(W) * H * 4);
        if (FAILED(Converter->CopyPixels(nullptr, W * 4, static_cast<UINT>(Pixels.size()), Pixels.data())))
            return nullptr;

        D3D11_TEXTURE2D_DESC Desc = {};
        Desc.Width = W;
        Desc.Height = H;
        Desc.MipLevels = 1;
        Desc.ArraySize = 1;
        Desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        Desc.SampleDesc.Count = 1;
        Desc.Usage = D3D11_USAGE_IMMUTABLE;
        Desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

        D3D11_SUBRESOURCE_DATA InitData = {};
        InitData.pSysMem = Pixels.data();
        InitData.SysMemPitch = W * 4;

        ComPtr<ID3D11Texture2D> Texture;
        if (FAILED(g_MenuDevice->CreateTexture2D(&Desc, &InitData, &Texture)))
            return nullptr;
        ID3D11ShaderResourceView* Srv = nullptr;
        if (FAILED(g_MenuDevice->CreateShaderResourceView(Texture.Get(), nullptr, &Srv)))
            return nullptr;
        return Srv;
    }

    ID3D11ShaderResourceView* LoadCachedPng(std::unordered_map<std::string, ID3D11ShaderResourceView*>& Cache,
                                            const std::wstring& Path, const std::string& Key)
    {
        auto Found = Cache.find(Key);
        if (Found != Cache.end())
            return Found->second;
        auto [It, Inserted] = Cache.emplace(Key, nullptr);
        (void)Inserted;
        It->second = DecodePngToSrv(Path);
        return It->second;
    }

    // 按需解码游戏图标（PNG 到 D3D11 SRV），加载一次后缓存 / Decode game icons on demand (PNG to D3D11 SRV), cached after first load
    ID3D11ShaderResourceView* LoadLootIcon(const char* RelPath)
    {
        if (RelPath == nullptr || *RelPath == 0 || g_LootIconBaseDir.empty())
            return nullptr;
        std::wstring Path = g_LootIconBaseDir;
        for (const char* P = RelPath; *P != 0; ++P)
            Path.push_back(*P == '/' ? L'\\' : static_cast<wchar_t>(static_cast<unsigned char>(*P)));
        return LoadCachedPng(g_LootIconCache, Path, std::string(RelPath));
    }

    // 世界透视图标（死亡盒、空投），取自 world 图标目录 / World ESP icons (death box, airdrop) from the world icon directory
    ID3D11ShaderResourceView* LoadWorldIcon(const char* FileName)
    {
        if (FileName == nullptr || *FileName == 0 || g_WorldIconDir.empty())
            return nullptr;
        std::wstring Path = g_WorldIconDir;
        for (const char* P = FileName; *P != 0; ++P)
            Path.push_back(*P == '/' ? L'\\' : static_cast<wchar_t>(static_cast<unsigned char>(*P)));
        return LoadCachedPng(g_WorldIconCache, Path, std::string(FileName));
    }

    struct LootColumnState
    {
        std::vector<unsigned char> Checked;
        std::vector<float> Hover;
        std::vector<float> CheckAnim;
        float Scroll = 0.0f;
        float ScrollTarget = 0.0f;
        float HeaderHover = 0.0f;
        float HeaderAnim = 0.0f;
        float ScrollHover = 0.0f;
        float DragOffset = 0.0f;
        float CardHover = 0.0f;
    };

    struct LootUiState
    {
        bool Ready = false;
        LootColumnState Col[5];
        bool PreviewOn = false;
        float PreviewMix = 0.0f;
        float PreviewToggleHover = 0.0f;
        float PreviewToggleAnim = 0.0f;
        bool ShowDistance = false;
        float DistToggleHover = 0.0f;
        float DistToggleAnim = 0.0f;
        bool SelfNeed = false;
        float SelfNeedHover = 0.0f;
        float SelfNeedAnim = 0.0f;
        int PreviewGroup = 0;
        int PreviewItem = 0;
    };

    LootUiState g_Loot;

    struct VehicleUiState
    {
        bool Ready = false;
        std::vector<unsigned char> Checked;
        std::vector<float> Hover;
        std::vector<float> CheckAnim;
        int PreviewIdx = 0;
        float PreviewAnim = 1.0f;
        float Scroll = 0.0f;
        float ScrollTarget = 0.0f;
        float ScrollHover = 0.0f;
        float DragOffset = 0.0f;
        float HeaderHover = 0.0f;
        float HeaderAnim = 0.0f;
        float CardHover[3] = { 0.0f, 0.0f, 0.0f };
        bool Options[3] = { false, false, false };
        float OptHover[3] = { 0.0f, 0.0f, 0.0f };
        float OptAnim[3] = { 0.0f, 0.0f, 0.0f };
    };

    VehicleUiState g_Vehicle;

    void EnsureLootInit()
    {
        if (g_Loot.Ready)
            return;
        const core::LootSettings& LS = core::Get().Loot;
        for (int I = 0; I < 5; ++I)
        {
            const int N = ui::loot::kGroups[I].Count;
            g_Loot.Col[I].Checked.assign(N, 0);
            for (int J = 0; J < N && J < 64; ++J)
                g_Loot.Col[I].Checked[J] = static_cast<unsigned char>((LS.Selected[I] >> J) & 1ULL);
            g_Loot.Col[I].Hover.assign(N, 0.0f);
            g_Loot.Col[I].CheckAnim.assign(N, 0.0f);
            for (int J = 0; J < N; ++J)
                g_Loot.Col[I].CheckAnim[J] = g_Loot.Col[I].Checked[J] ? 1.0f : 0.0f;
        }
        g_Loot.PreviewOn = LS.Preview;
        g_Loot.ShowDistance = LS.ShowDistance;
        g_Loot.SelfNeed = LS.SelfNeed;
        g_Loot.PreviewMix = LS.Preview ? 1.0f : 0.0f;
        g_Loot.PreviewToggleAnim = LS.Preview ? 1.0f : 0.0f;
        g_Loot.DistToggleAnim = LS.ShowDistance ? 1.0f : 0.0f;
        g_Loot.SelfNeedAnim = LS.SelfNeed ? 1.0f : 0.0f;
        g_Loot.Ready = true;
    }

    // 把某一分栏的勾选状态写回设置并触发自动保存 / Persist a section's checked state to settings and trigger auto-save
    void SaveLootColumnMask(int I)
    {
        const int N = ui::loot::kGroups[I].Count;
        const LootColumnState& Col = g_Loot.Col[I];
        uint64_t Mask = 0;
        for (int J = 0; J < N && J < 64; ++J)
        {
            if (Col.Checked[J])
                Mask |= (1ULL << J);
        }
        core::Get().Loot.Selected[I] = Mask;
        core::MarkDirty();
    }

    void EnsureVehicleInit()
    {
        if (g_Vehicle.Ready)
            return;
        const core::VehicleSettings& VS = core::Get().Vehicle;
        const int N = ui::vehicle::kVehicleCount;
        g_Vehicle.Checked.assign(N, 0);
        g_Vehicle.Hover.assign(N, 0.0f);
        g_Vehicle.CheckAnim.assign(N, 0.0f);
        for (int J = 0; J < N && J < 64; ++J)
        {
            g_Vehicle.Checked[J] = static_cast<unsigned char>((VS.Selected >> J) & 1ULL);
            g_Vehicle.CheckAnim[J] = g_Vehicle.Checked[J] ? 1.0f : 0.0f;
        }
        g_Vehicle.Options[0] = VS.ShowDistance;
        g_Vehicle.Options[1] = VS.ShowIcon;
        g_Vehicle.Options[2] = VS.ShowText;
        for (int K = 0; K < 3; ++K)
            g_Vehicle.OptAnim[K] = g_Vehicle.Options[K] ? 1.0f : 0.0f;
        g_Vehicle.Ready = true;
    }

    void SaveVehicleMask()
    {
        uint64_t Mask = 0;
        const int N = ui::vehicle::kVehicleCount;
        for (int J = 0; J < N && J < 64; ++J)
        {
            if (g_Vehicle.Checked[J])
                Mask |= (1ULL << J);
        }
        core::Get().Vehicle.Selected = Mask;
        core::MarkDirty();
    }

    // 状态：0 未选，1 全选，2 部分选中 / State: 0 unchecked, 1 all checked, 2 partial
    void DrawLootCheck(ImDrawList* Dl, ImVec2 Min, float Size, int State, float Hover, float Anim, float AlphaMul)
    {
        const ImVec2 Max(Min.x + Size, Min.y + Size);
        const ImU32 FillUn = IM_COL32(9, 9, 10, 255);
        ImU32 Fill = FillUn;
        if (State == 2)
            Fill = Mix(FillUn, IM_COL32(64, 49, 31, 255), 0.9f);
        else if (State == 1)
            Fill = Mix(FillUn, col::Accent, Anim);

        ImU32 Border = (State != 0) ? col::Accent : Mix(IM_COL32(255, 255, 255, 58), col::Accent, Hover);
        Border = Mix(Border, IM_COL32(220, 176, 112, 255), Hover * 0.55f);

        const float Round = D(2.5f);
        Dl->AddRectFilled(Min, Max, Alpha(Fill, AlphaMul), Round);
        Dl->AddRect(Min, Max, Alpha(Border, AlphaMul), Round, 0, D(1.0f));

        if (State == 1 && Anim > 0.02f)
        {
            const ImU32 TickC = Alpha(IM_COL32(22, 16, 10, 255), AlphaMul * Anim);
            const float T = D(1.9f);
            Dl->AddLine(ImVec2(Min.x + Size * 0.24f, Min.y + Size * 0.53f),
                        ImVec2(Min.x + Size * 0.43f, Min.y + Size * 0.72f), TickC, T);
            Dl->AddLine(ImVec2(Min.x + Size * 0.43f, Min.y + Size * 0.72f),
                        ImVec2(Min.x + Size * 0.77f, Min.y + Size * 0.29f), TickC, T);
        }
        else if (State == 2)
        {
            Dl->AddLine(ImVec2(Min.x + Size * 0.27f, Min.y + Size * 0.5f),
                        ImVec2(Min.x + Size * 0.73f, Min.y + Size * 0.5f),
                        Alpha(IM_COL32(220, 176, 112, 255), AlphaMul), D(1.8f));
        }
    }

    void DrawLootPage(ImDrawList* Dl, float Dt, float AlphaMul, float XOff, ImVec2 PanelMin, ImVec2 PanelMax, bool Interactive)
    {
        if (AlphaMul <= 0.004f)
            return;

        EnsureLootInit();

        const ImGuiIO& Io = ImGui::GetIO();
        const ImVec2 Mouse = Io.MousePos;

        const float PadX = D(18.0f);
        const float PadTop = D(16.0f);
        const float PadBottom = D(14.0f);
        const float Gap = D(10.0f);
        const float X0 = PanelMin.x + PadX + XOff;
        const float X1 = PanelMax.x - PadX + XOff;
        const float CardY0 = PanelMin.y + PadTop;
        const float CardY1 = PanelMax.y - PadBottom;

        g_Loot.PreviewMix = ExpTo(g_Loot.PreviewMix, g_Loot.PreviewOn ? 1.0f : 0.0f, 16.0f, Dt);
        if (std::fabs(g_Loot.PreviewMix - (g_Loot.PreviewOn ? 1.0f : 0.0f)) < 0.002f)
            g_Loot.PreviewMix = g_Loot.PreviewOn ? 1.0f : 0.0f;

        const float PreviewW = D(150.0f);
        const float PreviewGap = D(12.0f);
        const float PreviewE = EaseOutCubic(Clamp01(g_Loot.PreviewMix));
        const float PreviewReserve = (PreviewW + PreviewGap) * PreviewE;
        const float ColW = (X1 - X0 - PreviewReserve - Gap * 4.0f) / 5.0f;

        const float HeaderH = D(46.0f);
        const float RowH = D(28.0f);
        const float CheckS = D(15.0f);

        for (int I = 0; I < 5; ++I)
        {
            LootColumnState& Col = g_Loot.Col[I];
            const ui::loot::Group& Def = ui::loot::kGroups[I];
            const int Count = Def.Count;

            const float Cx0 = X0 + I * (ColW + Gap);
            const float Cx1 = Cx0 + ColW;
            const ImVec2 CMin(Cx0, CardY0);
            const ImVec2 CMax(Cx1, CardY1);

            const bool CardHov = Interactive && Mouse.x >= CMin.x && Mouse.x < CMax.x && Mouse.y >= CMin.y && Mouse.y < CMax.y;
            Col.CardHover = ExpTo(Col.CardHover, CardHov ? 1.0f : 0.0f, 16.0f, Dt);

            // 卡片底：深色渐变加细边，不用 ImGui 默认灰底 / Card background: dark gradient with thin border, not ImGui default gray
            const ImU32 CardTop = Alpha(IM_COL32(23, 23, 24, 255), AlphaMul);
            const ImU32 CardBot = Alpha(IM_COL32(17, 17, 18, 255), AlphaMul);
            canvas::GradientRoundRect(Dl, CMin, CMax, D(3.0f), CardTop, CardTop, CardBot, CardBot);
            const ImU32 BorderC = Mix(Alpha(col::Line, AlphaMul),
                                      Alpha(IM_COL32(255, 255, 255, 32), AlphaMul), Col.CardHover);
            Dl->AddRect(CMin, CMax, BorderC, D(3.0f), 0, D(1.0f));
            if (Col.CardHover > 0.01f)
            {
                Dl->AddLine(ImVec2(CMin.x + D(10.0f), CMin.y + D(1.0f)),
                            ImVec2(CMax.x - D(10.0f), CMin.y + D(1.0f)),
                            Alpha(col::Accent, 0.35f * Col.CardHover * AlphaMul), D(1.0f));
            }

            ImGui::PushID(300 + I);

            // 栏头拦截点击：点标题或计数不穿透到列表项 / Section header intercepts clicks; title or count clicks do not pass to list items
            if (Interactive)
            {
                const float BlockX = CMin.x + D(35.0f);
                const float BlockW = std::max(D(1.0f), CMax.x - BlockX);
                ImGui::SetCursorScreenPos(ImVec2(BlockX, CMin.y));
                ImGui::InvisibleButton("##colheader_block", ImVec2(BlockW, HeaderH));
            }

            // 栏头：全选复选框、标题、已选与总数 / Header: select-all checkbox, title, selected and total count
            int Selected = 0;
            for (int J = 0; J < Count; ++J)
                Selected += Col.Checked[J] ? 1 : 0;

            const ImVec2 AllBtnMin(CMin.x + D(6.0f), CMin.y + (HeaderH - D(30.0f)) * 0.5f);
            bool HovAll = false;
            bool ClkAll = false;
            if (Interactive)
            {
                ImGui::SetCursorScreenPos(AllBtnMin);
                ImGui::InvisibleButton("##all", ImVec2(D(28.0f), D(30.0f)));
                HovAll = ImGui::IsItemHovered();
                ClkAll = ImGui::IsItemClicked();
            }
            Col.HeaderHover = ExpTo(Col.HeaderHover, HovAll ? 1.0f : 0.0f, 18.0f, Dt);

            if (ClkAll && Count > 0)
            {
                const unsigned char V = (Selected >= Count) ? 0 : 1;
                for (int J = 0; J < Count; ++J)
                    Col.Checked[J] = V;
                Selected = V ? Count : 0;
                SaveLootColumnMask(I);
            }

            const bool AllChecked = (Count > 0 && Selected == Count);
            const int MasterState = (Selected == 0) ? 0 : (AllChecked ? 1 : 2);
            Col.HeaderAnim = ExpTo(Col.HeaderAnim, AllChecked ? 1.0f : 0.0f, 22.0f, Dt);

            const ImVec2 AllCheckPos(CMin.x + D(12.0f), CMin.y + HeaderH * 0.5f - CheckS * 0.5f);
            DrawLootCheck(Dl, AllCheckPos, CheckS, MasterState, Col.HeaderHover, Col.HeaderAnim, AlphaMul);

            Dl->AddText(Font.Heading, Font.Heading->FontSize,
                        ImVec2(CMin.x + D(36.0f), CMin.y + (HeaderH - Font.Heading->FontSize) * 0.5f - D(1.0f)),
                        Alpha(col::Text, AlphaMul), Def.Title);

            char CountBuf[32];
            std::snprintf(CountBuf, sizeof(CountBuf), "%d/%d", Selected, Count);
            const ImVec2 CountSz = Font.Small->CalcTextSizeA(Font.Small->FontSize, FLT_MAX, 0.0f, CountBuf);
            const ImU32 CountC = Selected > 0 ? Mix(col::TextDim, col::Accent, 0.85f) : col::TextFaint;
            Dl->AddText(Font.Small, Font.Small->FontSize,
                        ImVec2(CMax.x - D(11.0f) - CountSz.x, CMin.y + (HeaderH - CountSz.y) * 0.5f),
                        Alpha(CountC, AlphaMul), CountBuf);

            Dl->AddLine(ImVec2(CMin.x + D(10.0f), CMin.y + HeaderH - D(1.0f)),
                        ImVec2(CMax.x - D(10.0f), CMin.y + HeaderH - D(1.0f)),
                        Alpha(col::LineSoft, AlphaMul), 1.0f);

            // 列表区：独立滚动 / List area: independent scrolling
            const float ListTop = CMin.y + HeaderH + D(4.0f);
            const float ListBottom = CMax.y - D(7.0f);
            const float ViewH = ListBottom - ListTop;
            const float ContentH = Count * RowH + D(6.0f);
            const float MaxScroll = std::max(0.0f, ContentH - ViewH);

            if (CardHov && std::fabs(Io.MouseWheel) > 0.001f)
                Col.ScrollTarget -= Io.MouseWheel * RowH * 3.0f;
            Col.ScrollTarget = ImClamp(Col.ScrollTarget, 0.0f, MaxScroll);
            Col.Scroll = ExpTo(Col.Scroll, Col.ScrollTarget, 18.0f, Dt);
            if (std::fabs(Col.Scroll - Col.ScrollTarget) < 0.05f)
                Col.Scroll = Col.ScrollTarget;
            Col.Scroll = ImClamp(Col.Scroll, 0.0f, MaxScroll);

            const int First = std::max(0, static_cast<int>(std::floor(Col.Scroll / RowH)) - 1);
            const int Last = std::min(Count - 1, static_cast<int>(std::ceil((Col.Scroll + ViewH) / RowH)) + 1);

            for (int J = 0; J < Count; ++J)
            {
                Col.CheckAnim[J] = ExpTo(Col.CheckAnim[J], Col.Checked[J] ? 1.0f : 0.0f, 22.0f, Dt);
                if (J < First || J > Last)
                    Col.Hover[J] = ExpTo(Col.Hover[J], 0.0f, 18.0f, Dt);
            }

            const float RowX0 = CMin.x + D(5.0f);
            const float RowW = ColW - D(17.0f);

            Dl->PushClipRect(ImVec2(CMin.x + D(1.0f), ListTop), ImVec2(CMax.x - D(1.0f), ListBottom), true);
            for (int J = First; J <= Last; ++J)
            {
                const float RowY = ListTop + J * RowH - Col.Scroll;
                const ImVec2 HitMin(RowX0, RowY);
                const ImVec2 HitMax(RowX0 + RowW, RowY + RowH);

                bool HovRow = false;
                if (Interactive)
                {
                    ImGui::PushID(J);
                    ImGui::SetCursorScreenPos(HitMin);
                    ImGui::InvisibleButton("##row", ImVec2(RowW, RowH));
                    HovRow = ImGui::IsItemHovered();
                    if (ImGui::IsItemClicked())
                    {
                        Col.Checked[J] ^= 1;
                        SaveLootColumnMask(I);
                    }
                    ImGui::PopID();
                }
                Col.Hover[J] = ExpTo(Col.Hover[J], HovRow ? 1.0f : 0.0f, 18.0f, Dt);
                const float Hv = Col.Hover[J];
                const bool Checked = Col.Checked[J] != 0;
                if (HovRow && Count > 0)
                {
                    g_Loot.PreviewGroup = I;
                    g_Loot.PreviewItem = J;
                }

                const ImVec2 RowRectMin(RowX0 + D(1.0f), RowY + D(1.0f));
                const ImVec2 RowRectMax(RowX0 + RowW - D(1.0f), RowY + RowH - D(1.0f));
                if (Checked)
                    Dl->AddRectFilled(RowRectMin, RowRectMax, Alpha(col::Accent, 0.075f * AlphaMul), D(2.0f));
                if (Hv > 0.01f)
                    Dl->AddRectFilled(RowRectMin, RowRectMax,
                                      IM_COL32(255, 255, 255, static_cast<int>(10.0f * Hv * AlphaMul + 0.5f)), D(2.0f));

                const ImVec2 CheckPos(CMin.x + D(12.0f), RowY + (RowH - CheckS) * 0.5f);
                DrawLootCheck(Dl, CheckPos, CheckS, Checked ? 1 : 0, Hv, Col.CheckAnim[J], AlphaMul);

                const ImU32 BaseLabel = Mix(col::TextDim, col::Text, 0.16f);
                const ImU32 LabelC = Checked
                    ? Mix(BaseLabel, col::Text, 0.82f + 0.18f * Hv)
                    : Mix(BaseLabel, col::Text, 0.62f * Hv);
                Dl->AddText(Font.Body, Font.Body->FontSize,
                            ImVec2(CMin.x + D(36.0f), RowY + (RowH - Font.Body->FontSize) * 0.5f - D(0.5f)),
                            Alpha(LabelC, AlphaMul), Def.Items[J].Name);
            }
            Dl->PopClipRect();

            // 细滚动条，可拖动 / Slim scrollbar, draggable
            if (MaxScroll > 0.01f)
            {
                const float TrackTop = ListTop + D(2.0f);
                const float TrackBottom = ListBottom - D(2.0f);
                const float TrackH = TrackBottom - TrackTop;
                const float ThumbH = std::max(D(28.0f), TrackH * ViewH / ContentH);
                const float ThumbTravel = std::max(0.0f, TrackH - ThumbH);
                float ThumbY = TrackTop + (MaxScroll > 0.0f ? (Col.Scroll / MaxScroll) * ThumbTravel : 0.0f);

                bool SbHov = false;
                bool SbActive = false;
                if (Interactive)
                {
                    ImGui::SetCursorScreenPos(ImVec2(CMax.x - D(12.0f), ListTop));
                    ImGui::InvisibleButton("##sb", ImVec2(D(12.0f), ViewH));
                    SbHov = ImGui::IsItemHovered();
                    if (ImGui::IsItemClicked())
                    {
                        const float My = Io.MousePos.y;
                        if (My >= ThumbY && My <= ThumbY + ThumbH)
                            Col.DragOffset = My - ThumbY;
                        else
                            Col.DragOffset = ThumbH * 0.5f;
                    }
                    SbActive = ImGui::IsItemActive();
                    if (SbActive && ThumbTravel > 0.001f)
                    {
                        const float T = (Io.MousePos.y - Col.DragOffset - TrackTop) / ThumbTravel;
                        Col.ScrollTarget = ImClamp(T, 0.0f, 1.0f) * MaxScroll;
                        Col.Scroll = Col.ScrollTarget;
                        ThumbY = TrackTop + (Col.Scroll / MaxScroll) * ThumbTravel;
                    }
                }
                Col.ScrollHover = ExpTo(Col.ScrollHover, (SbHov || SbActive) ? 1.0f : 0.0f, 18.0f, Dt);

                const float CenterX = CMax.x - D(6.0f);
                Dl->AddRectFilled(ImVec2(CenterX - D(1.5f), TrackTop), ImVec2(CenterX + D(1.5f), TrackBottom),
                                  Alpha(IM_COL32(255, 255, 255, 12), AlphaMul), D(1.5f));
                const float ThumbW = D(3.0f) + D(1.0f) * Col.ScrollHover;
                const ImU32 ThumbC = Mix(Mix(col::TextFaint, col::Accent, 0.45f), col::Accent, Col.ScrollHover);
                Dl->AddRectFilled(ImVec2(CenterX - ThumbW * 0.5f, ThumbY),
                                  ImVec2(CenterX + ThumbW * 0.5f, ThumbY + ThumbH),
                                  Alpha(ThumbC, (0.72f + 0.25f * Col.ScrollHover) * AlphaMul), ThumbW * 0.5f);
            }
            else
            {
                Col.ScrollHover = ExpTo(Col.ScrollHover, 0.0f, 18.0f, Dt);
            }

            ImGui::PopID();
        }

        // 右侧物品预览小窗 / Right-side item preview pane
        if (PreviewE > 0.002f && g_Loot.PreviewMix > 0.002f)
        {
            ImGui::PushID(777);
            int G = g_Loot.PreviewGroup;
            if (G < 0 || G >= 5)
                G = 0;
            const ui::loot::Group& PDef = ui::loot::kGroups[G];
            int Idx = g_Loot.PreviewItem;
            if (PDef.Count <= 0)
                Idx = 0;
            else
                Idx = ImClamp(Idx, 0, PDef.Count - 1);
            const ui::loot::Item& Item = PDef.Items[Idx];

            const float A = AlphaMul * Clamp01(PreviewE * 1.15f);
            const float PVH = D(214.0f);
            const float Px1 = X1;
            const float Px0 = X1 - PreviewW;
            const ImVec2 PFullMin(Px0, CardY0);
            const ImVec2 PFullMax(Px1, std::min(CardY1, CardY0 + PVH));
            const ImVec2 PVisMin(Px1 - PreviewW * PreviewE, CardY0);

            Dl->PushClipRect(PVisMin, PFullMax, true);
            canvas::GradientRoundRect(Dl, PFullMin, PFullMax, D(3.0f),
                                      Alpha(IM_COL32(23, 23, 24, 255), A), Alpha(IM_COL32(23, 23, 24, 255), A),
                                      Alpha(IM_COL32(17, 17, 18, 255), A), Alpha(IM_COL32(17, 17, 18, 255), A));
            Dl->AddRect(PFullMin, PFullMax, Alpha(col::Line, A), D(3.0f), 0, D(1.0f));
            Dl->AddRectFilled(ImVec2(Px0 + D(12.0f), CardY0 + D(1.0f)),
                              ImVec2(Px0 + D(42.0f), CardY0 + D(2.0f)),
                              Alpha(col::Accent, 0.85f * A), D(0.5f));

            const float HeadY = CardY0 + D(11.0f);
            Dl->AddText(Font.Body, Font.Body->FontSize, ImVec2(Px0 + D(12.0f), HeadY), Alpha(col::Text, A), "物品预览");
            const ImVec2 CatHdrSz = Font.Small->CalcTextSizeA(Font.Small->FontSize, FLT_MAX, 0.0f, PDef.Title);
            Dl->AddText(Font.Small, Font.Small->FontSize, ImVec2(Px1 - D(12.0f) - CatHdrSz.x, HeadY + D(1.5f)),
                        Alpha(col::TextFaint, A), PDef.Title);

            const float WellSize = D(112.0f);
            const ImVec2 WellMin(Px0 + (PreviewW - WellSize) * 0.5f, CardY0 + D(34.0f));
            const ImVec2 WellMax(WellMin.x + WellSize, WellMin.y + WellSize);
            Dl->AddRectFilled(WellMin, WellMax, Alpha(IM_COL32(9, 9, 10, 255), A), D(2.0f));
            Dl->AddRect(WellMin, WellMax, Alpha(col::LineSoft, A), D(2.0f), 0, D(1.0f));
            const ImVec2 WellC((WellMin.x + WellMax.x) * 0.5f, (WellMin.y + WellMax.y) * 0.5f);
            Dl->AddCircleFilled(WellC, D(40.0f), Alpha(col::Accent, 0.045f * A), 32);

            ID3D11ShaderResourceView* IconSrv = LoadLootIcon(Item.Icon);
            if (IconSrv != nullptr)
            {
                Dl->AddImage(reinterpret_cast<ImTextureID>(IconSrv),
                             ImVec2(WellMin.x + D(5.0f), WellMin.y + D(5.0f)),
                             ImVec2(WellMax.x - D(5.0f), WellMax.y - D(5.0f)),
                             ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
                             IM_COL32(255, 255, 255, static_cast<int>(255.0f * A + 0.5f)));
            }
            else
            {
                const char* Miss = "无图标";
                const ImVec2 MSz = Font.Small->CalcTextSizeA(Font.Small->FontSize, FLT_MAX, 0.0f, Miss);
                Dl->AddText(Font.Small, Font.Small->FontSize,
                            ImVec2(WellC.x - MSz.x * 0.5f, WellC.y - MSz.y * 0.5f),
                            Alpha(col::TextFaint, A), Miss);
            }

            const float MaxNameW = PreviewW - D(20.0f);
            const ImVec2 NameSz = Font.Nav->CalcTextSizeA(Font.Nav->FontSize, FLT_MAX, 0.0f, Item.Name);
            const float NameFit = (NameSz.x > MaxNameW && NameSz.x > 0.0f) ? (MaxNameW / NameSz.x) : 1.0f;
            const float NameFs = Font.Nav->FontSize * NameFit;
            const float NameY = WellMax.y + D(10.0f);
            Dl->AddText(Font.Nav, NameFs,
                        ImVec2(Px0 + (PreviewW - NameSz.x * NameFit) * 0.5f, NameY),
                        Alpha(col::Text, A), Item.Name);

            char CatBuf[64];
            std::snprintf(CatBuf, sizeof(CatBuf), "类别  %s", PDef.Title);
            const ImVec2 CatSz = Font.Small->CalcTextSizeA(Font.Small->FontSize, FLT_MAX, 0.0f, CatBuf);
            Dl->AddText(Font.Small, Font.Small->FontSize,
                        ImVec2(Px0 + (PreviewW - CatSz.x) * 0.5f, NameY + NameSz.y + D(5.0f)),
                        Alpha(col::TextFaint, A), CatBuf);

            Dl->PopClipRect();
            ImGui::PopID();
        }
    }

    // 页头复选框：启用预览、显示距离，位于物资透视标题右侧 / Header checkboxes: enable preview, show distance, right of the loot ESP title
    void DrawLootPreviewToggle(ImDrawList* Dl, float Dt, float AlphaMul, float XOff, bool Interactive)
    {
        if (AlphaMul <= 0.004f)
            return;

        EnsureLootInit();

        const float CheckS = D(15.0f);
        const float CenterY = D(48.5f);
        const float Y = CenterY - CheckS * 0.5f;
        const float HitH = D(28.0f);
        const float HitY = CenterY - HitH * 0.5f;
        const float LabelW1 = Font.Body->CalcTextSizeA(Font.Body->FontSize, FLT_MAX, 0.0f, "启用预览").x;
        const float X1 = D(kContentX) + XOff + D(124.0f);
        const float X2 = X1 + CheckS + D(9.0f) + LabelW1 + D(26.0f);

        auto DrawOne = [&](int Id, const char* BtnId, const char* Label, float X,
                           bool& Value, float& HoverAnim, float& ToggleAnim, const char* Tip = nullptr)
        {
            const float LabelW = Font.Body->CalcTextSizeA(Font.Body->FontSize, FLT_MAX, 0.0f, Label).x;
            const float HitX = X - D(6.0f);
            const float HitW = CheckS + D(9.0f) + LabelW + D(12.0f);

            bool Hov = false;
            bool Clk = false;
            if (Interactive)
            {
                ImGui::PushID(900 + Id);
                ImGui::SetCursorScreenPos(ImVec2(HitX, HitY));
                ImGui::InvisibleButton(BtnId, ImVec2(HitW, HitH));
                Hov = ImGui::IsItemHovered();
                Clk = ImGui::IsItemClicked();
                ImGui::PopID();
                if (Hov && Tip != nullptr)
                {
                    // 提示同滑块：必须切到 Font.Body，默认字体没有中文字形 / Same as sliders: tooltip must use Font.Body, the default font has no CJK glyphs
                    ImGui::PushFont(Font.Body);
                    ImGui::SetTooltip("%s", Tip);
                    ImGui::PopFont();
                }
            }
            if (Clk)
            {
                Value = !Value;
                core::LootSettings& LS = core::Get().Loot;
                if (&Value == &g_Loot.PreviewOn)
                    LS.Preview = Value;
                else if (&Value == &g_Loot.ShowDistance)
                    LS.ShowDistance = Value;
                else if (&Value == &g_Loot.SelfNeed)
                    LS.SelfNeed = Value;
                core::MarkDirty();
            }

            const float Target = Value ? 1.0f : 0.0f;
            HoverAnim = ExpTo(HoverAnim, Hov ? 1.0f : 0.0f, 18.0f, Dt);
            ToggleAnim = ExpTo(ToggleAnim, Target, 22.0f, Dt);
            if (std::fabs(ToggleAnim - Target) < 0.002f)
                ToggleAnim = Target;

            if (HoverAnim > 0.01f)
            {
                Dl->AddRectFilled(ImVec2(HitX, HitY), ImVec2(HitX + HitW, HitY + HitH),
                                  Alpha(IM_COL32(255, 255, 255, 7), HoverAnim * AlphaMul), D(2.0f));
            }

            DrawLootCheck(Dl, ImVec2(X, Y), CheckS, Value ? 1 : 0, HoverAnim, ToggleAnim, AlphaMul);

            const ImU32 TxtC = Mix(col::TextDim, col::Text, 0.25f + 0.75f * HoverAnim);
            Dl->AddText(Font.Body, Font.Body->FontSize,
                        ImVec2(X + CheckS + D(9.0f), CenterY - Font.Body->FontSize * 0.5f - D(0.5f)),
                        Alpha(TxtC, AlphaMul), Label);
        };

        DrawOne(1, "##loot_preview_toggle", "启用预览", X1,
                g_Loot.PreviewOn, g_Loot.PreviewToggleHover, g_Loot.PreviewToggleAnim);
        DrawOne(2, "##loot_distance_toggle", "显示距离", X2,
                g_Loot.ShowDistance, g_Loot.DistToggleHover, g_Loot.DistToggleAnim);

        // 物资最远显示距离：拖动或滚轮步进，松开即自动保存 / Max loot display distance: drag or wheel step, auto-save on release
        core::LootSettings& LS = core::Get().Loot;
        LS.MaxDistance = std::clamp(LS.MaxDistance, 50, 1500);
        const float LabelW2 = Font.Body->CalcTextSizeA(Font.Body->FontSize, FLT_MAX, 0.0f, "显示距离").x;
        const char* SLabel = "最远距离";
        const float SLabelW = Font.Body->CalcTextSizeA(Font.Body->FontSize, FLT_MAX, 0.0f, SLabel).x;
        const float SLabelX = X2 + CheckS + D(9.0f) + LabelW2 + D(30.0f);
        const float SliderW = D(160.0f);
        const float SX0 = SLabelX + SLabelW + D(12.0f);
        const float SX1 = SX0 + SliderW;
        const float Tx0 = SX0 + D(6.0f);
        const float Tx1 = SX1 - D(6.0f);
        constexpr int MinDist = 50;
        constexpr int MaxDist = 1500;
        constexpr int WheelStep = 25;

        bool SHov = false;
        bool SAct = false;
        if (Interactive)
        {
            ImGuiIO& LootIo = ImGui::GetIO();
            ImGui::PushID(905);
            ImGui::SetCursorScreenPos(ImVec2(SX0 - D(8.0f), CenterY - D(14.0f)));
            ImGui::InvisibleButton("##loot_max_distance", ImVec2(SliderW + D(16.0f), D(28.0f)));
            SHov = ImGui::IsItemHovered();
            SAct = ImGui::IsItemActive();
            if (SAct)
            {
                const float Mx = ImClamp(LootIo.MousePos.x, Tx0, Tx1);
                const float Raw = static_cast<float>(MinDist) + (Mx - Tx0) / (Tx1 - Tx0) * static_cast<float>(MaxDist - MinDist);
                const int NewVal = ImClamp(static_cast<int>(std::lround(Raw / static_cast<float>(WheelStep))) * WheelStep, MinDist, MaxDist);
                if (NewVal != LS.MaxDistance)
                {
                    LS.MaxDistance = NewVal;
                    core::MarkDirty();
                }
            }
            else if (SHov && std::fabs(LootIo.MouseWheel) > 0.001f)
            {
                const int Dir = LootIo.MouseWheel > 0.0f ? 1 : -1;
                const int NewVal = ImClamp(LS.MaxDistance + Dir * WheelStep, MinDist, MaxDist);
                if (NewVal != LS.MaxDistance)
                {
                    LS.MaxDistance = NewVal;
                    core::MarkDirty();
                }
            }
            if (SHov || SAct)
            {
                ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
                if (SHov)
                {
                    // SetTooltip 用当前字体（默认是只含拉丁字形的 Font.Brand），中文会变问号 / SetTooltip uses the current font (Font.Brand, Latin only by default); Chinese turns into question marks
                    ImGui::PushFont(Font.Body);
                    ImGui::SetTooltip("物资最远显示距离：%d 米（拖动或滚轮调整，自动保存）", LS.MaxDistance);
                    ImGui::PopFont();
                }
            }
            ImGui::PopID();
        }

        const float TVal = static_cast<float>(LS.MaxDistance - MinDist) / static_cast<float>(MaxDist - MinDist);
        const float Kx = Tx0 + (Tx1 - Tx0) * TVal;
        const float Half = D(2.0f);
        Dl->AddText(Font.Body, Font.Body->FontSize, ImVec2(SLabelX, CenterY - Font.Body->FontSize * 0.5f - D(0.5f)),
                    Alpha((SHov || SAct) ? col::Text : col::TextDim, AlphaMul), SLabel);
        Dl->AddRectFilled(ImVec2(SX0, CenterY - Half), ImVec2(SX1, CenterY + Half),
                          Alpha(IM_COL32(255, 255, 255, 22), AlphaMul), Half);
        Dl->AddRectFilled(ImVec2(SX0, CenterY - Half), ImVec2(Kx, CenterY + Half),
                          Alpha(Alpha(col::Accent, 0.90f), AlphaMul), Half);
        Dl->AddCircleFilled(ImVec2(Kx, CenterY), D(6.0f),
                            Alpha((SAct || SHov) ? IM_COL32(236, 230, 218, 255) : IM_COL32(204, 198, 186, 255), AlphaMul));

        char ValBuf[32];
        std::snprintf(ValBuf, sizeof(ValBuf), "%d m", LS.MaxDistance);
        const ImVec2 Vsz = Font.Small->CalcTextSizeA(Font.Small->FontSize, FLT_MAX, 0.0f, ValBuf);
        Dl->AddText(Font.Small, Font.Small->FontSize, ImVec2(SX1 + D(10.0f), CenterY - Vsz.y * 0.5f),
                    Alpha((SHov || SAct) ? col::Text : col::TextDim, AlphaMul), ValBuf);

        // 自身需要：紧跟在最远距离数值后面，勾选后按背包+装备链已有物品排除地面物资 / Self-need: right after the max-distance value; when checked, ground loot already carried is filtered out
        const float SelfNeedX = SX1 + D(10.0f) + Vsz.x + D(26.0f);
        DrawOne(3, "##loot_self_need_toggle", "自身需要", SelfNeedX,
                g_Loot.SelfNeed, g_Loot.SelfNeedHover, g_Loot.SelfNeedAnim,
                "需要找物资时勾选 会根据背包内已装备的物品排除");
    }

    // 世界透视页（死亡盒、空投），仅前端 UI / World ESP page (death box, airdrop), UI only
    void DrawWorldPage(ImDrawList* Dl, float Dt, float AlphaMul, float XOff, ImVec2 PanelMin, ImVec2 PanelMax, bool Interactive)
    {
        if (AlphaMul <= 0.004f)
            return;

        core::WorldSettings& Ws = core::Get().World;
        const ImGuiIO& Io = ImGui::GetIO();
        const ImVec2 Mouse = Io.MousePos;

        const float Pad = D(16.0f);
        const float Gap = D(16.0f);
        const float X0 = PanelMin.x + Pad + XOff;
        const float X1 = PanelMax.x - Pad + XOff;
        const float CardY0 = PanelMin.y + Pad;
        const float CardY1 = PanelMax.y - Pad;
        const float CardW = (X1 - X0 - Gap) * 0.5f;

        static float ToggleAnim[2] = { 0.0f, 0.0f };
        static float CardHover[2] = { 0.0f, 0.0f };
        static float ItemsAnim[2] = { 0.0f, 0.0f };
        static float ItemsHover[2] = { 0.0f, 0.0f };

        for (int I = 0; I < 2; ++I)
        {
            core::WorldTargetSettings& T = (I == 0) ? Ws.DeathBox : Ws.AirDrop;
            const char* Title = (I == 0) ? "死亡盒透视" : "空投透视";
            const char* SampleName = (I == 0) ? "死亡盒" : "空投补给";
            const char* SampleDist = (I == 0) ? "128 m" : "460 m";

            const float Cx0 = X0 + I * (CardW + Gap);
            const float Cx1 = Cx0 + CardW;
            const ImVec2 CMin(Cx0, CardY0), CMax(Cx1, CardY1);

            const bool CardHov = Interactive && Mouse.x >= CMin.x && Mouse.x < CMax.x && Mouse.y >= CMin.y && Mouse.y < CMax.y;
            CardHover[I] = ExpTo(CardHover[I], CardHov ? 1.0f : 0.0f, 16.0f, Dt);

            // 卡片底：深色渐变加细边 / Card background: dark gradient with thin border
            const ImU32 CardTop = Alpha(IM_COL32(25, 25, 27, 255), AlphaMul);
            const ImU32 CardBot = Alpha(IM_COL32(16, 16, 18, 255), AlphaMul);
            canvas::GradientRoundRect(Dl, CMin, CMax, D(3.0f), CardTop, CardTop, CardBot, CardBot);
            const ImU32 BorderC = Mix(Alpha(col::Line, AlphaMul), Alpha(IM_COL32(255, 255, 255, 34), AlphaMul), CardHover[I]);
            Dl->AddRect(CMin, CMax, BorderC, D(3.0f), 0, D(1.0f));
            if (CardHover[I] > 0.01f)
                Dl->AddLine(ImVec2(Cx0 + D(12.0f), CMin.y + D(1.0f)), ImVec2(Cx1 - D(12.0f), CMin.y + D(1.0f)),
                            Alpha(col::Accent, 0.40f * CardHover[I] * AlphaMul), D(1.0f));

            ImGui::PushID(700 + I);

            // 卡片头：标题、状态、拨片开关，整行可点 / Card header: title, status, toggle; whole row clickable
            const float HeadX0 = Cx0 + D(14.0f);
            const float HeadX1 = Cx1 - D(14.0f);
            const float HeadY = CardY0 + D(14.0f);
            const float HeadH = D(44.0f);
            const float SwW = D(36.0f), SwH = D(18.0f);
            const float SwX = HeadX1 - D(8.0f) - SwW;
            const float MidY = HeadY + HeadH * 0.5f;
            bool HovHead = false, HovSw = false, ClkHead = false;
            if (Interactive)
            {
                ImGui::SetCursorScreenPos(ImVec2(HeadX0, HeadY));
                ImGui::InvisibleButton("##world_head", ImVec2(HeadX1 - HeadX0, HeadH));
                HovHead = ImGui::IsItemHovered();
                ClkHead = ImGui::IsItemClicked();

                ImGui::SetCursorScreenPos(ImVec2(SwX - D(10.0f), HeadY));
                ImGui::InvisibleButton("##world_sw", ImVec2(SwW + D(10.0f), HeadH));
                HovSw = ImGui::IsItemHovered();
                ClkHead = ClkHead || ImGui::IsItemClicked();
            }
            if (ClkHead)
            {
                T.Enabled = !T.Enabled;
                core::MarkDirty();
            }
            if (HovHead || HovSw)
                Dl->AddRectFilled(ImVec2(HeadX0 - D(4.0f), HeadY), ImVec2(HeadX1, HeadY + HeadH),
                                  Alpha(IM_COL32(255, 255, 255, 5), AlphaMul), D(2.0f));

            ToggleAnim[I] = ExpTo(ToggleAnim[I], T.Enabled ? 1.0f : 0.0f, 20.0f, Dt);
            Dl->AddText(Font.Heading, Font.Heading->FontSize, ImVec2(HeadX0 + D(4.0f), HeadY + D(1.0f)),
                        Alpha(T.Enabled ? col::Text : col::TextDim, AlphaMul), Title);

            char StatusBuf[64];
            if (T.Enabled)
                std::snprintf(StatusBuf, sizeof(StatusBuf), "已开启 · 最远 %d m 内显示", T.MaxDistance);
            else
                std::snprintf(StatusBuf, sizeof(StatusBuf), "已关闭 · 最远 %d m", T.MaxDistance);
            Dl->AddText(Font.Small, Font.Small->FontSize, ImVec2(HeadX0 + D(4.0f), HeadY + D(24.0f)),
                        Alpha(T.Enabled ? col::Accent : col::TextFaint, AlphaMul), StatusBuf);

            // 拨片开关 / Toggle switch
            Dl->AddRectFilled(ImVec2(SwX, MidY - SwH * 0.5f), ImVec2(SwX + SwW, MidY + SwH * 0.5f),
                              Alpha(Mix(IM_COL32(255, 255, 255, 22), col::Accent, ToggleAnim[I]), AlphaMul), SwH * 0.5f);
            const float KnobX = SwX + SwH * 0.5f + (SwW - SwH) * ToggleAnim[I];
            Dl->AddCircleFilled(ImVec2(KnobX, MidY), D(6.5f),
                                Alpha(Mix(IM_COL32(128, 126, 120, 255), IM_COL32(240, 236, 228, 255), ToggleAnim[I]), AlphaMul));

            // 实时预览区 / Live preview area
            const float PrevX0 = Cx0 + D(14.0f);
            const float PrevX1 = Cx1 - D(14.0f);
            const float PrevY0 = CardY0 + D(66.0f);
            const float PrevH = D(188.0f);
            const float PrevY1 = PrevY0 + PrevH;
            const ImU32 PTop = Alpha(IM_COL32(21, 21, 23, 255), AlphaMul);
            const ImU32 PBot = Alpha(IM_COL32(11, 11, 12, 255), AlphaMul);
            canvas::GradientRoundRect(Dl, ImVec2(PrevX0, PrevY0), ImVec2(PrevX1, PrevY1), D(3.0f), PTop, PTop, PBot, PBot);
            Dl->AddRect(ImVec2(PrevX0, PrevY0), ImVec2(PrevX1, PrevY1), Alpha(col::LineSoft, AlphaMul), D(3.0f), 0, 1.0f);

            // 取景框四角 / Viewfinder corners
            const ImU32 CornerC = Alpha(IM_COL32(255, 255, 255, 28), AlphaMul);
            const float Ck = D(8.0f);
            const float CkPad = D(10.0f);
            Dl->AddLine(ImVec2(PrevX0 + CkPad, PrevY0 + CkPad), ImVec2(PrevX0 + CkPad + Ck, PrevY0 + CkPad), CornerC, 1.0f);
            Dl->AddLine(ImVec2(PrevX0 + CkPad, PrevY0 + CkPad), ImVec2(PrevX0 + CkPad, PrevY0 + CkPad + Ck), CornerC, 1.0f);
            Dl->AddLine(ImVec2(PrevX1 - CkPad, PrevY0 + CkPad), ImVec2(PrevX1 - CkPad - Ck, PrevY0 + CkPad), CornerC, 1.0f);
            Dl->AddLine(ImVec2(PrevX1 - CkPad, PrevY0 + CkPad), ImVec2(PrevX1 - CkPad, PrevY0 + CkPad + Ck), CornerC, 1.0f);
            Dl->AddLine(ImVec2(PrevX0 + CkPad, PrevY1 - CkPad), ImVec2(PrevX0 + CkPad + Ck, PrevY1 - CkPad), CornerC, 1.0f);
            Dl->AddLine(ImVec2(PrevX0 + CkPad, PrevY1 - CkPad), ImVec2(PrevX0 + CkPad, PrevY1 - CkPad - Ck), CornerC, 1.0f);
            Dl->AddLine(ImVec2(PrevX1 - CkPad, PrevY1 - CkPad), ImVec2(PrevX1 - CkPad - Ck, PrevY1 - CkPad), CornerC, 1.0f);
            Dl->AddLine(ImVec2(PrevX1 - CkPad, PrevY1 - CkPad), ImVec2(PrevX1 - CkPad, PrevY1 - CkPad - Ck), CornerC, 1.0f);

            Dl->AddCircleFilled(ImVec2(PrevX0 + D(16.0f), PrevY0 + D(15.0f)), D(2.5f), Alpha(col::Accent, AlphaMul));
            Dl->AddText(Font.Small, Font.Small->FontSize, ImVec2(PrevX0 + D(24.0f), PrevY0 + D(8.0f)), Alpha(col::TextDim, AlphaMul), "实时预览");

            // 预览示例：颜色、字号、大小实时联动 / Preview sample: color, font size and scale update live together
            const float Pcx = (PrevX0 + PrevX1) * 0.5f;
            const float Ms = D(static_cast<float>(T.MarkerSize));
            const float Fs = D(static_cast<float>(T.FontSize));
            const float TextVis = 0.55f + 0.45f * ToggleAnim[I];
            const ImU32 SampleC = Alpha(ColorFromRgb(T.Color, 0.96f), AlphaMul * TextVis);
            const ImU32 SampleFill = Alpha(ColorFromRgb(T.Color, 0.13f), AlphaMul * TextVis);

            const ImVec2 NameSz = Font.Body->CalcTextSizeA(Fs, FLT_MAX, 0.0f, SampleName);
            const ImVec2 DistSz = Font.Body->CalcTextSizeA(Fs, FLT_MAX, 0.0f, SampleDist);
            const float LabelGap = D(10.0f);
            const float LineGap = D(3.0f);
            const float AreaTop = PrevY0 + D(30.0f);
            const float AreaBottom = PrevY1 - D(12.0f);
            const float LabelBlock = LabelGap + NameSz.y + LineGap + DistSz.y;
            const float IconMax = std::max(D(18.0f), (AreaBottom - AreaTop) - LabelBlock);
            const float IconH = std::min(Ms * (I == 0 ? 1.12f : 0.98f), IconMax);
            const float IconAspect = (I == 0) ? 1.0f : (144.0f / 136.0f);
            const float IconW = IconH * IconAspect;
            const float TotalH = IconH + LabelBlock;
            const float BlockTop = AreaTop + std::max(0.0f, (AreaBottom - AreaTop - TotalH) * 0.5f);
            const float IconX0 = Pcx - IconW * 0.5f;

            // 图标背后的柔光底座，用当前颜色轻微染色，让图片在暗底上更聚焦 / Soft glow behind icons, lightly tinted with current color, focuses the image on dark background
            Dl->AddCircleFilled(ImVec2(Pcx, BlockTop + IconH * 0.52f), IconH * 0.78f,
                                Alpha(ColorFromRgb(T.Color, 0.07f), AlphaMul * TextVis), 32);

            const ImTextureID IconTex = reinterpret_cast<ImTextureID>(LoadWorldIcon(I == 0 ? "DeathBox.png" : "Airdrop.png"));
            if (IconTex != (ImTextureID)0)
            {
                const int Ia = static_cast<int>(Clamp01(AlphaMul * TextVis) * 255.0f + 0.5f);
                Dl->AddImage(IconTex, ImVec2(IconX0, BlockTop), ImVec2(IconX0 + IconW, BlockTop + IconH),
                             ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), IM_COL32(255, 255, 255, Ia));
            }
            else if (I == 0)
            {
                // 兜底：图标文件缺失时才退回矢量 / Fallback: vector used only when the icon file is missing
                const float Bw = Ms * 0.86f;
                const float Bh = Ms * 0.72f;
                const float Bx0 = Pcx - Bw * 0.5f;
                const float By0 = BlockTop;
                const float By1 = By0 + Bh;
                Dl->AddRectFilled(ImVec2(Bx0, By0), ImVec2(Bx0 + Bw, By1), SampleFill, D(2.0f));
                Dl->AddRect(ImVec2(Bx0, By0), ImVec2(Bx0 + Bw, By1), SampleC, D(2.0f), 0, D(2.0f));
                const float LidY = By0 + Bh * 0.30f;
                Dl->AddLine(ImVec2(Bx0, LidY), ImVec2(Bx0 + Bw, LidY), SampleC, D(1.4f));
            }
            else
            {
                const float Bw = Ms * 0.62f;
                const float Bh = Ms * 0.46f;
                const float Bx0 = Pcx - Bw * 0.5f;
                const float By0 = BlockTop + Ms * 0.48f;
                Dl->AddRectFilled(ImVec2(Bx0, By0), ImVec2(Bx0 + Bw, By0 + Bh), SampleFill, D(2.0f));
                Dl->AddRect(ImVec2(Bx0, By0), ImVec2(Bx0 + Bw, By0 + Bh), SampleC, D(2.0f), 0, D(2.0f));
            }

            const float LabelY = BlockTop + IconH + LabelGap;
            DrawEspText(Dl, Font.Body, Fs, ImVec2(Pcx - NameSz.x * 0.5f, LabelY), AlphaMul * TextVis, ColorFromRgb(T.Color, 0.96f), SampleName);
            DrawEspText(Dl, Font.Body, Fs, ImVec2(Pcx - DistSz.x * 0.5f, LabelY + NameSz.y + LineGap),
                        AlphaMul * TextVis * 0.78f, ColorFromRgb(T.Color, 0.96f), SampleDist);

            // 设置区 / Settings area
            const float InnerX0 = Cx0 + D(18.0f);
            const float InnerX1 = Cx1 - D(18.0f);
            const float RowY0 = PrevY1 + D(12.0f);
            const float RowH = D(48.0f);

            // 颜色 / Color
            {
                const float MidRow = RowY0 + RowH * 0.5f;
                Dl->AddText(Font.Body, Font.Body->FontSize, ImVec2(InnerX0, MidRow - Font.Body->FontSize * 0.5f), Alpha(col::Text, AlphaMul), "颜色");

                char Hex[16];
                std::snprintf(Hex, sizeof(Hex), "#%02X%02X%02X",
                    static_cast<int>(Clamp01(T.Color[0]) * 255.0f + 0.5f),
                    static_cast<int>(Clamp01(T.Color[1]) * 255.0f + 0.5f),
                    static_cast<int>(Clamp01(T.Color[2]) * 255.0f + 0.5f));
                const float SwatchS = D(24.0f);
                const float SwatchX = InnerX1 - SwatchS;
                const float SwatchY = MidRow - SwatchS * 0.5f;
                const ImVec2 HexSz = Font.Small->CalcTextSizeA(Font.Small->FontSize, FLT_MAX, 0.0f, Hex);
                Dl->AddText(Font.Small, Font.Small->FontSize, ImVec2(SwatchX - D(10.0f) - HexSz.x, MidRow - HexSz.y * 0.5f), Alpha(col::TextDim, AlphaMul), Hex);

                if (Interactive)
                {
                    ImGui::SetCursorScreenPos(ImVec2(SwatchX, SwatchY));
                    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(D(6.0f), D(6.0f)));
                    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, D(2.0f));
                    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
                    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, D(3.0f));
                    ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 1.0f);
                    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.10f, 0.10f, 0.11f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0.14f, 0.14f, 0.15f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0.18f, 0.18f, 0.19f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.30f, 0.30f, 0.31f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.07f, 0.07f, 0.08f, 0.98f));
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.81f, 0.80f, 0.77f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_Separator, ImVec4(0.30f, 0.30f, 0.31f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_SliderGrab, ImVec4(0.67f, 0.51f, 0.29f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, ImVec4(0.78f, 0.60f, 0.35f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.14f, 0.15f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.20f, 0.21f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.25f, 0.23f, 0.20f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_CheckMark, ImVec4(0.67f, 0.51f, 0.29f, 1.0f));
                    ImGui::PushFont(Font.Small);
                    if (ImGui::ColorEdit3("##world_color", T.Color, ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel | ImGuiColorEditFlags_NoAlpha))
                        core::MarkDirty();
                    ImGui::PopFont();
                    ImGui::PopStyleColor(13);
                    ImGui::PopStyleVar(5);
                }
                else
                {
                    Dl->AddRectFilled(ImVec2(SwatchX, SwatchY), ImVec2(SwatchX + SwatchS, SwatchY + SwatchS), Alpha(ColorFromRgb(T.Color, 0.95f), AlphaMul), D(2.0f));
                    Dl->AddRect(ImVec2(SwatchX, SwatchY), ImVec2(SwatchX + SwatchS, SwatchY + SwatchS), Alpha(col::Line, AlphaMul), D(2.0f), 0, 1.0f);
                }
                Dl->AddLine(ImVec2(InnerX0, RowY0 + RowH), ImVec2(InnerX1, RowY0 + RowH), Alpha(IM_COL32(255, 255, 255, 6), AlphaMul), 1.0f);
            }

            auto DrawWorldSlider = [&](int Row, const char* Label, int& Value, int Min, int Max, int WheelStep, const char* Unit)
            {
                const float Y = RowY0 + RowH * static_cast<float>(Row);
                const float MidRow = Y + RowH * 0.5f;
                const float ValW = D(54.0f);
                const float SliderW = D(172.0f);
                const float SX0 = InnerX1 - ValW - D(10.0f) - SliderW;
                const float SX1 = SX0 + SliderW;
                const float Tx0 = SX0 + D(6.0f);
                const float Tx1 = SX1 - D(6.0f);

                bool Hov = false, Act = false, Changed = false;
                if (Interactive)
                {
                    ImGui::PushID(800 + Row);
                    ImGui::SetCursorScreenPos(ImVec2(SX0 - D(8.0f), MidRow - D(14.0f)));
                    ImGui::InvisibleButton("##world_slider", ImVec2(SliderW + D(16.0f), D(28.0f)));
                    Hov = ImGui::IsItemHovered();
                    Act = ImGui::IsItemActive();
                    if (Act)
                    {
                        const float Mx = ImClamp(Io.MousePos.x, Tx0, Tx1);
                        const int NewVal = Min + static_cast<int>(std::lround((Mx - Tx0) / (Tx1 - Tx0) * static_cast<float>(Max - Min)));
                        if (NewVal != Value) { Value = NewVal; Changed = true; }
                    }
                    else if (Hov && std::fabs(Io.MouseWheel) > 0.001f)
                    {
                        const int Dir = Io.MouseWheel > 0.0f ? 1 : -1;
                        const int NewVal = ImClamp(Value + Dir * WheelStep, Min, Max);
                        if (NewVal != Value) { Value = NewVal; Changed = true; }
                    }
                    if (Changed) core::MarkDirty();
                    if (Hov || Act) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
                    ImGui::PopID();
                }

                Dl->AddText(Font.Body, Font.Body->FontSize, ImVec2(InnerX0, MidRow - Font.Body->FontSize * 0.5f),
                            Alpha((Hov || Act) ? col::Text : col::TextDim, AlphaMul), Label);

                const float TVal = static_cast<float>(Value - Min) / static_cast<float>(Max - Min);
                const float Kx = Tx0 + (Tx1 - Tx0) * TVal;
                const float Half = D(2.0f);
                Dl->AddRectFilled(ImVec2(SX0, MidRow - Half), ImVec2(SX1, MidRow + Half), Alpha(IM_COL32(255, 255, 255, 22), AlphaMul), Half);
                Dl->AddRectFilled(ImVec2(SX0, MidRow - Half), ImVec2(Kx, MidRow + Half), Alpha(Alpha(col::Accent, 0.90f), AlphaMul), Half);
                Dl->AddCircleFilled(ImVec2(Kx, MidRow), D(6.0f),
                                    Alpha((Act || Hov) ? IM_COL32(236, 230, 218, 255) : IM_COL32(204, 198, 186, 255), AlphaMul));

                char ValBuf[32];
                std::snprintf(ValBuf, sizeof(ValBuf), "%d %s", Value, Unit);
                const ImVec2 Vsz = Font.Small->CalcTextSizeA(Font.Small->FontSize, FLT_MAX, 0.0f, ValBuf);
                Dl->AddText(Font.Small, Font.Small->FontSize, ImVec2(InnerX1 - Vsz.x, MidRow - Vsz.y * 0.5f),
                            Alpha((Hov || Act) ? col::Text : col::TextDim, AlphaMul), ValBuf);

                if (Row < 4)
                    Dl->AddLine(ImVec2(InnerX0, Y + RowH), ImVec2(InnerX1, Y + RowH), Alpha(IM_COL32(255, 255, 255, 6), AlphaMul), 1.0f);
            };

            DrawWorldSlider(1, "字号", T.FontSize, 8, 28, 1, "px");
            DrawWorldSlider(2, "大小", T.MarkerSize, 20, 80, 2, "px");
            DrawWorldSlider(3, "最远显示距离", T.MaxDistance, 0, 1500, 25, "m");

            // 显示内容开关：盒内物资、空投内物资 / Content toggles: loot in boxes, loot in airdrops
            {
                const char* ItemsLabel = (I == 0) ? "盒内物资显示" : "空投内物资显示";
                const float Y = RowY0 + RowH * 4.0f;
                const float MidRow = Y + RowH * 0.5f;
                bool HovRow = false, ClkRow = false;
                if (Interactive)
                {
                    ImGui::SetCursorScreenPos(ImVec2(InnerX0 - D(8.0f), Y + D(3.0f)));
                    ImGui::InvisibleButton("##world_items", ImVec2(InnerX1 - InnerX0 + D(16.0f), RowH - D(6.0f)));
                    HovRow = ImGui::IsItemHovered();
                    ClkRow = ImGui::IsItemClicked();
                }
                if (ClkRow)
                {
                    T.ShowItems = !T.ShowItems;
                    core::MarkDirty();
                }
                ItemsHover[I] = ExpTo(ItemsHover[I], HovRow ? 1.0f : 0.0f, 18.0f, Dt);
                ItemsAnim[I] = ExpTo(ItemsAnim[I], T.ShowItems ? 1.0f : 0.0f, 20.0f, Dt);

                if (ItemsHover[I] > 0.01f)
                    Dl->AddRectFilled(ImVec2(InnerX0 - D(8.0f), Y + D(3.0f)), ImVec2(InnerX1 + D(8.0f), Y + RowH - D(3.0f)),
                                      Alpha(IM_COL32(255, 255, 255, 5), AlphaMul * ItemsHover[I]), D(2.0f));

                Dl->AddText(Font.Body, Font.Body->FontSize, ImVec2(InnerX0, MidRow - Font.Body->FontSize * 0.5f),
                            Alpha((HovRow || T.ShowItems) ? col::Text : col::TextDim, AlphaMul), ItemsLabel);

                const float SmW = D(32.0f), SmH = D(16.0f);
                const float SmX = InnerX1 - SmW;
                const float SmY = MidRow - SmH * 0.5f;
                Dl->AddRectFilled(ImVec2(SmX, SmY), ImVec2(SmX + SmW, SmY + SmH),
                                  Alpha(Mix(IM_COL32(255, 255, 255, 22), col::Accent, ItemsAnim[I]), AlphaMul), SmH * 0.5f);
                const float KnobX = SmX + SmH * 0.5f + (SmW - SmH) * ItemsAnim[I];
                Dl->AddCircleFilled(ImVec2(KnobX, MidRow), D(5.5f),
                                    Alpha(Mix(IM_COL32(128, 126, 120, 255), IM_COL32(240, 236, 228, 255), ItemsAnim[I]), AlphaMul));
            }

            const float FootY = RowY0 + RowH * 5.0f + D(6.0f);
            Dl->AddText(Font.Small, Font.Small->FontSize, ImVec2(InnerX0, FootY), Alpha(col::TextFaint, AlphaMul),
                        "拖动或滚轮调节 · 改动自动保存");

            ImGui::PopID();
        }
    }

    // 车辆透视页：预览图、车辆列表、显示选项，仅前端 UI / Vehicle ESP page: preview, list, display options, UI only
    void DrawVehiclePage(ImDrawList* Dl, float Dt, float AlphaMul, float XOff, ImVec2 PanelMin, ImVec2 PanelMax, bool Interactive)
    {
        if (AlphaMul <= 0.004f)
            return;

        EnsureVehicleInit();

        const ImGuiIO& Io = ImGui::GetIO();
        const ImVec2 Mouse = Io.MousePos;

        const float Pad = D(16.0f);
        const float Gap = D(14.0f);
        const float X0 = PanelMin.x + Pad + XOff;
        const float X1 = PanelMax.x - Pad + XOff;
        const float CardY0 = PanelMin.y + Pad;
        const float CardY1 = PanelMax.y - Pad;

        const int Count = ui::vehicle::kVehicleCount;
        const float ContentW = X1 - X0;
        const float PrevW = D(300.0f);
        const float ListW = D(348.0f);
        const float OptW = std::max(D(150.0f), ContentW - PrevW - ListW - Gap * 2.0f);
        const float PrevX0 = X0;
        const float PrevX1 = PrevX0 + PrevW;
        const float ListX0 = PrevX1 + Gap;
        const float ListX1 = ListX0 + ListW;
        const float OptX0 = ListX1 + Gap;
        const float OptX1 = OptX0 + OptW;

        const ImVec2 PrevMin(PrevX0, CardY0), PrevMax(PrevX1, CardY1);
        const ImVec2 ListMin(ListX0, CardY0), ListMax(ListX1, CardY1);
        const ImVec2 OptMin(OptX0, CardY0), OptMax(OptX1, CardY1);

        const float HeaderH = D(46.0f);
        const float RowH = D(34.0f);
        const float CheckS = D(15.0f);

        auto IsInRect = [&](ImVec2 P, ImVec2 A, ImVec2 B) -> bool
        {
            return Interactive && P.x >= A.x && P.x < B.x && P.y >= A.y && P.y < B.y;
        };

        auto DrawCard = [&](int Idx, ImVec2 Min, ImVec2 Max, bool Hovered)
        {
            g_Vehicle.CardHover[Idx] = ExpTo(g_Vehicle.CardHover[Idx], Hovered ? 1.0f : 0.0f, 16.0f, Dt);
            const ImU32 CardTop = Alpha(IM_COL32(23, 23, 24, 255), AlphaMul);
            const ImU32 CardBot = Alpha(IM_COL32(17, 17, 18, 255), AlphaMul);
            canvas::GradientRoundRect(Dl, Min, Max, D(3.0f), CardTop, CardTop, CardBot, CardBot);
            const ImU32 BorderC = Mix(Alpha(col::Line, AlphaMul),
                                      Alpha(IM_COL32(255, 255, 255, 32), AlphaMul), g_Vehicle.CardHover[Idx]);
            Dl->AddRect(Min, Max, BorderC, D(3.0f), 0, D(1.0f));
            if (g_Vehicle.CardHover[Idx] > 0.01f)
            {
                Dl->AddLine(ImVec2(Min.x + D(10.0f), Min.y + D(1.0f)),
                            ImVec2(Max.x - D(10.0f), Min.y + D(1.0f)),
                            Alpha(col::Accent, 0.35f * g_Vehicle.CardHover[Idx] * AlphaMul), D(1.0f));
            }
        };

        // 左：车辆预览 / Left: vehicle preview
        {
            const bool PrevHov = IsInRect(Mouse, PrevMin, PrevMax);
            DrawCard(0, PrevMin, PrevMax, PrevHov);

            Dl->AddRectFilled(ImVec2(PrevMin.x + D(12.0f), PrevMin.y + D(1.0f)),
                              ImVec2(PrevMin.x + D(44.0f), PrevMin.y + D(2.0f)),
                              Alpha(col::Accent, 0.85f * AlphaMul), D(0.5f));
            Dl->AddText(Font.Body, Font.Body->FontSize, ImVec2(PrevMin.x + D(14.0f), PrevMin.y + D(14.0f)),
                        Alpha(col::Text, AlphaMul), "预览图");

            int PIdx = ImClamp(g_Vehicle.PreviewIdx, 0, std::max(0, Count - 1));
            const ui::vehicle::Vehicle& PV = ui::vehicle::kVehicles[PIdx];
            g_Vehicle.PreviewAnim = std::min(1.0f, g_Vehicle.PreviewAnim + Dt * 5.5f);
            const float PA = EaseOutCubic(g_Vehicle.PreviewAnim);

            const ImVec2 TagSz = Font.Small->CalcTextSizeA(Font.Small->FontSize, FLT_MAX, 0.0f, PV.Tag);
            Dl->AddText(Font.Small, Font.Small->FontSize,
                        ImVec2(PrevMax.x - D(14.0f) - TagSz.x, PrevMin.y + D(15.0f)),
                        Alpha(col::TextFaint, AlphaMul), PV.Tag);

            const ImVec2 WellMin(PrevMin.x + D(16.0f), PrevMin.y + D(50.0f));
            const ImVec2 WellMax(PrevMax.x - D(16.0f), PrevMin.y + D(326.0f));
            const ImVec2 WellC((WellMin.x + WellMax.x) * 0.5f, (WellMin.y + WellMax.y) * 0.5f);
            Dl->AddRectFilled(WellMin, WellMax, Alpha(IM_COL32(9, 9, 10, 255), AlphaMul), D(3.0f));
            Dl->AddRect(WellMin, WellMax, Alpha(col::LineSoft, AlphaMul), D(3.0f), 0, D(1.0f));

            // 柔光背景加地面线，让透明底车辆图标有展示台质感 / Soft backdrop and ground line give transparent vehicle icons a stand feel
            Dl->AddCircleFilled(WellC, D(94.0f), Alpha(col::Accent, 0.055f * AlphaMul), 48);
            Dl->AddCircleFilled(WellC, D(66.0f), Alpha(col::Accent, 0.035f * AlphaMul), 48);
            Dl->AddLine(ImVec2(WellMin.x + D(28.0f), WellC.y + D(76.0f)),
                        ImVec2(WellMax.x - D(28.0f), WellC.y + D(76.0f)),
                        Alpha(col::LineSoft, AlphaMul), 1.0f);
            Dl->AddLine(ImVec2(WellC.x - D(64.0f), WellC.y + D(80.0f)),
                        ImVec2(WellC.x + D(64.0f), WellC.y + D(80.0f)),
                        Alpha(col::Accent, 0.16f * AlphaMul), 1.0f);

            ID3D11ShaderResourceView* IconSrv = LoadWorldIcon(PV.Icon);
            if (IconSrv != nullptr)
            {
                const float ImgS = D(238.0f) * (0.93f + 0.07f * PA);
                const ImVec2 IMin(WellC.x - ImgS * 0.5f, WellC.y - ImgS * 0.5f - D(4.0f));
                const ImVec2 IMax(IMin.x + ImgS, IMin.y + ImgS);
                const int Ia = static_cast<int>(Clamp01(AlphaMul * PA) * 255.0f + 0.5f);
                Dl->AddImage(reinterpret_cast<ImTextureID>(IconSrv), IMin, IMax,
                             ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), IM_COL32(255, 255, 255, Ia));
            }
            else
            {
                const char* Miss = "无图标";
                const ImVec2 MSz = Font.Small->CalcTextSizeA(Font.Small->FontSize, FLT_MAX, 0.0f, Miss);
                Dl->AddText(Font.Small, Font.Small->FontSize,
                            ImVec2(WellC.x - MSz.x * 0.5f, WellC.y - MSz.y * 0.5f),
                            Alpha(col::TextFaint, AlphaMul), Miss);
            }

            const ImVec2 NameSz = Font.Heading->CalcTextSizeA(Font.Heading->FontSize, FLT_MAX, 0.0f, PV.Name);
            Dl->AddText(Font.Heading, Font.Heading->FontSize,
                        ImVec2(PrevMin.x + D(18.0f), WellMax.y + D(18.0f)),
                        Alpha(col::Text, AlphaMul * (0.55f + 0.45f * PA)), PV.Name);

            Dl->AddText(Font.Body, Font.Body->FontSize,
                        ImVec2(PrevMin.x + D(18.0f), WellMax.y + D(18.0f) + NameSz.y + D(2.0f)),
                        Alpha(col::TextDim, AlphaMul), PV.Tag);

            // 透视内容胶囊：直观显示三个开关当前状态 / ESP content pill: shows the current state of the three toggles
            {
                const float ChipTitleY = WellMax.y + D(76.0f);
                Dl->AddText(Font.Small, Font.Small->FontSize,
                            ImVec2(PrevMin.x + D(18.0f), ChipTitleY),
                            Alpha(col::TextFaint, AlphaMul), "透视内容");
                const char* ChipNames[3] = { "距离", "图标", "文字" };
                const float ChipGap = D(7.0f);
                const float ChipH = D(28.0f);
                const float ChipW = (PrevMax.x - PrevMin.x - D(36.0f) - ChipGap * 2.0f) / 3.0f;
                for (int K = 0; K < 3; ++K)
                {
                    const float Cx = PrevMin.x + D(18.0f) + K * (ChipW + ChipGap);
                    const float Cy = ChipTitleY + D(19.0f);
                    const bool On = g_Vehicle.Options[K];
                    const ImVec2 A(Cx, Cy), B(Cx + ChipW, Cy + ChipH);
                    Dl->AddRectFilled(A, B, On ? Alpha(col::Accent, 0.15f * AlphaMul)
                                               : Alpha(IM_COL32(255, 255, 255, 6), AlphaMul), D(2.0f));
                    Dl->AddRect(A, B, On ? Alpha(col::Accent, 0.55f * AlphaMul)
                                         : Alpha(col::LineSoft, AlphaMul), D(2.0f), 0, D(1.0f));
                    char ChipBuf[40];
                    std::snprintf(ChipBuf, sizeof(ChipBuf), "%s %s", ChipNames[K], On ? "开" : "关");
                    const ImVec2 CSz = Font.Small->CalcTextSizeA(Font.Small->FontSize, FLT_MAX, 0.0f, ChipBuf);
                    Dl->AddText(Font.Small, Font.Small->FontSize,
                                ImVec2(Cx + (ChipW - CSz.x) * 0.5f, Cy + (ChipH - CSz.y) * 0.5f),
                                Alpha(On ? col::Text : col::TextFaint, AlphaMul), ChipBuf);
                }
            }

            const float StatusLineY = PrevMax.y - D(62.0f);
            Dl->AddLine(ImVec2(PrevMin.x + D(18.0f), StatusLineY),
                        ImVec2(PrevMax.x - D(18.0f), StatusLineY),
                        Alpha(col::LineSoft, AlphaMul), 1.0f);

            const bool PChecked = g_Vehicle.Checked[PIdx] != 0;
            const float StatusMid = StatusLineY + D(22.0f);
            Dl->AddCircleFilled(ImVec2(PrevMin.x + D(24.0f), StatusMid), D(3.0f),
                                Alpha(PChecked ? col::Accent : col::TextFaint, AlphaMul), 16);
            Dl->AddText(Font.Body, Font.Body->FontSize,
                        ImVec2(PrevMin.x + D(35.0f), StatusMid - Font.Body->FontSize * 0.5f - D(0.5f)),
                        Alpha(PChecked ? col::Text : col::TextDim, AlphaMul),
                        PChecked ? "已勾选 · 将参与车辆透视" : "未勾选 · 仅预览");

            Dl->AddText(Font.Small, Font.Small->FontSize,
                        ImVec2(PrevMin.x + D(18.0f), PrevMax.y - D(32.0f)),
                        Alpha(col::TextFaint, AlphaMul), "鼠标悬停右侧列表可切换预览");
        }

        // 中：车辆列表 / Middle: vehicle list
        {
            const bool ListHov = IsInRect(Mouse, ListMin, ListMax);
            DrawCard(1, ListMin, ListMax, ListHov);

            ImGui::PushID(600);

            // 栏头标题区域拦截点击，避免误触列表项 / Header title area intercepts clicks to avoid touching list items
            if (Interactive)
            {
                const float BlockX = ListMin.x + D(35.0f);
                const float BlockW = std::max(D(1.0f), ListMax.x - BlockX);
                ImGui::SetCursorScreenPos(ImVec2(BlockX, ListMin.y));
                ImGui::InvisibleButton("##veh_header_block", ImVec2(BlockW, HeaderH));
            }

            int Selected = 0;
            for (int J = 0; J < Count; ++J)
                Selected += g_Vehicle.Checked[J] ? 1 : 0;

            const ImVec2 AllBtnMin(ListMin.x + D(6.0f), ListMin.y + (HeaderH - D(30.0f)) * 0.5f);
            bool HovAll = false;
            bool ClkAll = false;
            if (Interactive)
            {
                ImGui::SetCursorScreenPos(AllBtnMin);
                ImGui::InvisibleButton("##veh_all", ImVec2(D(28.0f), D(30.0f)));
                HovAll = ImGui::IsItemHovered();
                ClkAll = ImGui::IsItemClicked();
            }
            g_Vehicle.HeaderHover = ExpTo(g_Vehicle.HeaderHover, HovAll ? 1.0f : 0.0f, 18.0f, Dt);
            if (ClkAll && Count > 0)
            {
                const unsigned char V = (Selected >= Count) ? 0 : 1;
                for (int J = 0; J < Count; ++J)
                    g_Vehicle.Checked[J] = V;
                Selected = V ? Count : 0;
                SaveVehicleMask();
            }

            const bool AllChecked = (Count > 0 && Selected == Count);
            const int MasterState = (Selected == 0) ? 0 : (AllChecked ? 1 : 2);
            g_Vehicle.HeaderAnim = ExpTo(g_Vehicle.HeaderAnim, AllChecked ? 1.0f : 0.0f, 22.0f, Dt);

            const ImVec2 AllCheckPos(ListMin.x + D(12.0f), ListMin.y + HeaderH * 0.5f - CheckS * 0.5f);
            DrawLootCheck(Dl, AllCheckPos, CheckS, MasterState, g_Vehicle.HeaderHover, g_Vehicle.HeaderAnim, AlphaMul);

            Dl->AddText(Font.Heading, Font.Heading->FontSize,
                        ImVec2(ListMin.x + D(36.0f), ListMin.y + (HeaderH - Font.Heading->FontSize) * 0.5f - D(1.0f)),
                        Alpha(col::Text, AlphaMul), "车辆列表");

            char CountBuf[32];
            std::snprintf(CountBuf, sizeof(CountBuf), "%d/%d", Selected, Count);
            const ImVec2 CountSz = Font.Small->CalcTextSizeA(Font.Small->FontSize, FLT_MAX, 0.0f, CountBuf);
            const ImU32 CountC = Selected > 0 ? Mix(col::TextDim, col::Accent, 0.85f) : col::TextFaint;
            Dl->AddText(Font.Small, Font.Small->FontSize,
                        ImVec2(ListMax.x - D(11.0f) - CountSz.x, ListMin.y + (HeaderH - CountSz.y) * 0.5f),
                        Alpha(CountC, AlphaMul), CountBuf);

            Dl->AddLine(ImVec2(ListMin.x + D(10.0f), ListMin.y + HeaderH - D(1.0f)),
                        ImVec2(ListMax.x - D(10.0f), ListMin.y + HeaderH - D(1.0f)),
                        Alpha(col::LineSoft, AlphaMul), 1.0f);

            const float ListTop = ListMin.y + HeaderH + D(4.0f);
            const float ListBottom = ListMax.y - D(8.0f);
            const float ViewH = ListBottom - ListTop;
            const float ContentH = Count * RowH + D(6.0f);
            const float MaxScroll = std::max(0.0f, ContentH - ViewH);

            if (ListHov && std::fabs(Io.MouseWheel) > 0.001f)
                g_Vehicle.ScrollTarget -= Io.MouseWheel * RowH * 3.0f;
            g_Vehicle.ScrollTarget = ImClamp(g_Vehicle.ScrollTarget, 0.0f, MaxScroll);
            g_Vehicle.Scroll = ExpTo(g_Vehicle.Scroll, g_Vehicle.ScrollTarget, 18.0f, Dt);
            if (std::fabs(g_Vehicle.Scroll - g_Vehicle.ScrollTarget) < 0.05f)
                g_Vehicle.Scroll = g_Vehicle.ScrollTarget;
            g_Vehicle.Scroll = ImClamp(g_Vehicle.Scroll, 0.0f, MaxScroll);

            const int First = std::max(0, static_cast<int>(std::floor(g_Vehicle.Scroll / RowH)) - 1);
            const int Last = std::min(Count - 1, static_cast<int>(std::ceil((g_Vehicle.Scroll + ViewH) / RowH)) + 1);

            for (int J = 0; J < Count; ++J)
            {
                g_Vehicle.CheckAnim[J] = ExpTo(g_Vehicle.CheckAnim[J], g_Vehicle.Checked[J] ? 1.0f : 0.0f, 22.0f, Dt);
                if (J < First || J > Last)
                    g_Vehicle.Hover[J] = ExpTo(g_Vehicle.Hover[J], 0.0f, 18.0f, Dt);
            }

            const float RowX0 = ListMin.x + D(5.0f);
            const float RowW = ListW - D(17.0f);
            const float IconSize = D(27.0f);

            Dl->PushClipRect(ImVec2(ListMin.x + D(1.0f), ListTop), ImVec2(ListMax.x - D(1.0f), ListBottom), true);
            for (int J = First; J <= Last; ++J)
            {
                const float RowY = ListTop + J * RowH - g_Vehicle.Scroll;
                const ImVec2 HitMin(RowX0, RowY);
                const ImVec2 HitMax(RowX0 + RowW, RowY + RowH);

                bool HovRow = false;
                if (Interactive)
                {
                    ImGui::PushID(J);
                    ImGui::SetCursorScreenPos(HitMin);
                    ImGui::InvisibleButton("##vrow", ImVec2(RowW, RowH));
                    HovRow = ImGui::IsItemHovered();
                    if (ImGui::IsItemClicked())
                    {
                        g_Vehicle.Checked[J] ^= 1;
                        SaveVehicleMask();
                    }
                    ImGui::PopID();
                }
                g_Vehicle.Hover[J] = ExpTo(g_Vehicle.Hover[J], HovRow ? 1.0f : 0.0f, 18.0f, Dt);
                const float Hv = g_Vehicle.Hover[J];
                const bool Checked = g_Vehicle.Checked[J] != 0;

                if (HovRow)
                {
                    if (g_Vehicle.PreviewIdx != J)
                    {
                        g_Vehicle.PreviewIdx = J;
                        g_Vehicle.PreviewAnim = 0.0f;
                    }
                }

                const ImVec2 RowRectMin(RowX0 + D(1.0f), RowY + D(1.0f));
                const ImVec2 RowRectMax(RowX0 + RowW - D(1.0f), RowY + RowH - D(1.0f));
                if (Checked)
                    Dl->AddRectFilled(RowRectMin, RowRectMax, Alpha(col::Accent, 0.075f * AlphaMul), D(2.0f));
                if (Hv > 0.01f)
                    Dl->AddRectFilled(RowRectMin, RowRectMax,
                                      IM_COL32(255, 255, 255, static_cast<int>(10.0f * Hv * AlphaMul + 0.5f)), D(2.0f));

                const ImVec2 CheckPos(ListMin.x + D(12.0f), RowY + (RowH - CheckS) * 0.5f);
                DrawLootCheck(Dl, CheckPos, CheckS, Checked ? 1 : 0, Hv, g_Vehicle.CheckAnim[J], AlphaMul);

                const ImVec2 IcoMin(ListMin.x + D(35.0f), RowY + (RowH - IconSize) * 0.5f);
                ID3D11ShaderResourceView* RowIcon = LoadWorldIcon(ui::vehicle::kVehicles[J].Icon);
                if (RowIcon != nullptr)
                {
                    const float IA = AlphaMul * (Checked ? 1.0f : (0.84f + 0.16f * Hv));
                    Dl->AddImage(reinterpret_cast<ImTextureID>(RowIcon), IcoMin,
                                 ImVec2(IcoMin.x + IconSize, IcoMin.y + IconSize),
                                 ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
                                 IM_COL32(255, 255, 255, static_cast<int>(Clamp01(IA) * 255.0f + 0.5f)));
                }

                const ImU32 BaseLabel = Mix(col::TextDim, col::Text, 0.16f);
                const ImU32 LabelC = Checked
                    ? Mix(BaseLabel, col::Text, 0.82f + 0.18f * Hv)
                    : Mix(BaseLabel, col::Text, 0.62f * Hv);
                Dl->AddText(Font.Body, Font.Body->FontSize,
                            ImVec2(ListMin.x + D(67.0f), RowY + (RowH - Font.Body->FontSize) * 0.5f - D(0.5f)),
                            Alpha(LabelC, AlphaMul), ui::vehicle::kVehicles[J].Name);
            }
            Dl->PopClipRect();

            // 细滚动条，可拖动 / Slim scrollbar, draggable
            if (MaxScroll > 0.01f)
            {
                const float TrackTop = ListTop + D(2.0f);
                const float TrackBottom = ListBottom - D(2.0f);
                const float TrackH = TrackBottom - TrackTop;
                const float ThumbH = std::max(D(28.0f), TrackH * ViewH / ContentH);
                const float ThumbTravel = std::max(0.0f, TrackH - ThumbH);
                float ThumbY = TrackTop + (MaxScroll > 0.0f ? (g_Vehicle.Scroll / MaxScroll) * ThumbTravel : 0.0f);

                bool SbHov = false;
                bool SbActive = false;
                if (Interactive)
                {
                    ImGui::SetCursorScreenPos(ImVec2(ListMax.x - D(12.0f), ListTop));
                    ImGui::InvisibleButton("##veh_sb", ImVec2(D(12.0f), ViewH));
                    SbHov = ImGui::IsItemHovered();
                    if (ImGui::IsItemClicked())
                    {
                        const float My = Io.MousePos.y;
                        if (My >= ThumbY && My <= ThumbY + ThumbH)
                            g_Vehicle.DragOffset = My - ThumbY;
                        else
                            g_Vehicle.DragOffset = ThumbH * 0.5f;
                    }
                    SbActive = ImGui::IsItemActive();
                    if (SbActive && ThumbTravel > 0.001f)
                    {
                        const float T = (Io.MousePos.y - g_Vehicle.DragOffset - TrackTop) / ThumbTravel;
                        g_Vehicle.ScrollTarget = ImClamp(T, 0.0f, 1.0f) * MaxScroll;
                        g_Vehicle.Scroll = g_Vehicle.ScrollTarget;
                        ThumbY = TrackTop + (g_Vehicle.Scroll / MaxScroll) * ThumbTravel;
                    }
                }
                g_Vehicle.ScrollHover = ExpTo(g_Vehicle.ScrollHover, (SbHov || SbActive) ? 1.0f : 0.0f, 18.0f, Dt);

                const float CenterX = ListMax.x - D(6.0f);
                Dl->AddRectFilled(ImVec2(CenterX - D(1.5f), TrackTop), ImVec2(CenterX + D(1.5f), TrackBottom),
                                  Alpha(IM_COL32(255, 255, 255, 12), AlphaMul), D(1.5f));
                const float ThumbW = D(3.0f) + D(1.0f) * g_Vehicle.ScrollHover;
                const ImU32 ThumbC = Mix(Mix(col::TextFaint, col::Accent, 0.45f), col::Accent, g_Vehicle.ScrollHover);
                Dl->AddRectFilled(ImVec2(CenterX - ThumbW * 0.5f, ThumbY),
                                  ImVec2(CenterX + ThumbW * 0.5f, ThumbY + ThumbH),
                                  Alpha(ThumbC, (0.72f + 0.25f * g_Vehicle.ScrollHover) * AlphaMul), ThumbW * 0.5f);
            }
            else
            {
                g_Vehicle.ScrollHover = ExpTo(g_Vehicle.ScrollHover, 0.0f, 18.0f, Dt);
            }

            ImGui::PopID();
        }

        // 右：显示选项 / Right: display options
        {
            const bool OptHov = IsInRect(Mouse, OptMin, OptMax);
            DrawCard(2, OptMin, OptMax, OptHov);

            ImGui::PushID(601);

            Dl->AddRectFilled(ImVec2(OptMin.x + D(12.0f), OptMin.y + D(1.0f)),
                              ImVec2(OptMin.x + D(40.0f), OptMin.y + D(2.0f)),
                              Alpha(col::Accent, 0.85f * AlphaMul), D(0.5f));
            Dl->AddText(Font.Body, Font.Body->FontSize, ImVec2(OptMin.x + D(14.0f), OptMin.y + D(14.0f)),
                        Alpha(col::Text, AlphaMul), "显示选项");
            Dl->AddLine(ImVec2(OptMin.x + D(10.0f), OptMin.y + HeaderH - D(1.0f)),
                        ImVec2(OptMax.x - D(10.0f), OptMin.y + HeaderH - D(1.0f)),
                        Alpha(col::LineSoft, AlphaMul), 1.0f);

            const char* OptLabels[3] = { "显示距离", "显示图标", "显示文字" };
            const float OptRowH = D(46.0f);
            const float OptRowX0 = OptMin.x + D(7.0f);
            const float OptRowW = (OptMax.x - OptMin.x) - D(14.0f);

            for (int K = 0; K < 3; ++K)
            {
                const float RowY = OptMin.y + D(54.0f) + K * OptRowH;
                bool Hov = false;
                bool Clk = false;
                if (Interactive)
                {
                    ImGui::PushID(K);
                    ImGui::SetCursorScreenPos(ImVec2(OptRowX0, RowY + D(3.0f)));
                    ImGui::InvisibleButton("##veh_opt", ImVec2(OptRowW, OptRowH - D(6.0f)));
                    Hov = ImGui::IsItemHovered();
                    Clk = ImGui::IsItemClicked();
                    ImGui::PopID();
                }
                if (Clk)
                {
                    g_Vehicle.Options[K] = !g_Vehicle.Options[K];
                    core::VehicleSettings& VS = core::Get().Vehicle;
                    if (K == 0)
                        VS.ShowDistance = g_Vehicle.Options[K];
                    else if (K == 1)
                        VS.ShowIcon = g_Vehicle.Options[K];
                    else
                        VS.ShowText = g_Vehicle.Options[K];
                    core::MarkDirty();
                }

                const float OptTarget = g_Vehicle.Options[K] ? 1.0f : 0.0f;
                g_Vehicle.OptHover[K] = ExpTo(g_Vehicle.OptHover[K], Hov ? 1.0f : 0.0f, 18.0f, Dt);
                g_Vehicle.OptAnim[K] = ExpTo(g_Vehicle.OptAnim[K], OptTarget, 22.0f, Dt);
                if (std::fabs(g_Vehicle.OptAnim[K] - OptTarget) < 0.002f)
                    g_Vehicle.OptAnim[K] = OptTarget;

                if (g_Vehicle.OptHover[K] > 0.01f)
                    Dl->AddRectFilled(ImVec2(OptRowX0, RowY + D(3.0f)), ImVec2(OptRowX0 + OptRowW, RowY + OptRowH - D(3.0f)),
                                      Alpha(IM_COL32(255, 255, 255, 7), g_Vehicle.OptHover[K] * AlphaMul), D(2.0f));

                const ImVec2 CheckPos(OptRowX0 + D(9.0f), RowY + (OptRowH - CheckS) * 0.5f);
                DrawLootCheck(Dl, CheckPos, CheckS, g_Vehicle.Options[K] ? 1 : 0,
                              g_Vehicle.OptHover[K], g_Vehicle.OptAnim[K], AlphaMul);
                const ImU32 TxtC = Mix(col::TextDim, col::Text, 0.25f + 0.75f * g_Vehicle.OptHover[K]);
                Dl->AddText(Font.Body, Font.Body->FontSize,
                            ImVec2(CheckPos.x + CheckS + D(10.0f), RowY + (OptRowH - Font.Body->FontSize) * 0.5f - D(0.5f)),
                            Alpha(TxtC, AlphaMul), OptLabels[K]);
            }

            // 车辆最远显示距离：拖动或滚轮步进，松开即自动保存 / Max vehicle display distance: drag or wheel step, auto-save on release
            {
                core::VehicleSettings& VSet = core::Get().Vehicle;
                constexpr int MinV = 50;
                constexpr int MaxV = 1500;
                constexpr int StepV = 25;
                VSet.MaxDistance = std::clamp(VSet.MaxDistance, MinV, MaxV);
                const float SliderW = OptRowW - D(18.0f);
                const float SX0 = OptRowX0 + D(9.0f);
                const float SX1 = SX0 + SliderW;
                const float Tx0 = SX0 + D(6.0f);
                const float Tx1 = SX1 - D(6.0f);
                const float LabelY = OptMin.y + D(54.0f) + 3 * OptRowH + D(10.0f);
                const float BarY = LabelY + D(28.0f);

                bool SHov = false;
                bool SAct = false;
                if (Interactive)
                {
                    ImGui::PushID(9051);
                    ImGui::SetCursorScreenPos(ImVec2(SX0 - D(8.0f), BarY - D(14.0f)));
                    ImGui::InvisibleButton("##veh_max_distance", ImVec2(SliderW + D(16.0f), D(28.0f)));
                    SHov = ImGui::IsItemHovered();
                    SAct = ImGui::IsItemActive();
                    if (SAct)
                    {
                        const float Mx = ImClamp(Io.MousePos.x, Tx0, Tx1);
                        const float Raw = static_cast<float>(MinV) + (Mx - Tx0) / (Tx1 - Tx0) * static_cast<float>(MaxV - MinV);
                        const int NewVal = ImClamp(static_cast<int>(std::lround(Raw / static_cast<float>(StepV))) * StepV, MinV, MaxV);
                        if (NewVal != VSet.MaxDistance)
                        {
                            VSet.MaxDistance = NewVal;
                            core::MarkDirty();
                        }
                    }
                    else if (SHov && std::fabs(Io.MouseWheel) > 0.001f)
                    {
                        const int Dir = Io.MouseWheel > 0.0f ? 1 : -1;
                        const int NewVal = ImClamp(VSet.MaxDistance + Dir * StepV, MinV, MaxV);
                        if (NewVal != VSet.MaxDistance)
                        {
                            VSet.MaxDistance = NewVal;
                            core::MarkDirty();
                        }
                    }
                    if (SHov || SAct)
                    {
                        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
                        if (SHov)
                        {
                            // 同上：提示框必须用中文字体，否则中文全是问号 / Same as above: tooltip must use the Chinese font, otherwise Chinese turns into question marks
                            ImGui::PushFont(Font.Body);
                            ImGui::SetTooltip("车辆最远显示距离：%d 米（拖动或滚轮调整，自动保存）", VSet.MaxDistance);
                            ImGui::PopFont();
                        }
                    }
                    ImGui::PopID();
                }

                const float TVal = static_cast<float>(VSet.MaxDistance - MinV) / static_cast<float>(MaxV - MinV);
                const float Kx = Tx0 + (Tx1 - Tx0) * TVal;
                const float Half = D(2.0f);
                Dl->AddText(Font.Body, Font.Body->FontSize, ImVec2(SX0, LabelY),
                            Alpha((SHov || SAct) ? col::Text : col::TextDim, AlphaMul), "最远显示距离");
                char DvBuf[32];
                std::snprintf(DvBuf, sizeof(DvBuf), "%d m", VSet.MaxDistance);
                const ImVec2 DvSz = Font.Small->CalcTextSizeA(Font.Small->FontSize, FLT_MAX, 0.0f, DvBuf);
                Dl->AddText(Font.Small, Font.Small->FontSize, ImVec2(SX1 - DvSz.x, LabelY + D(3.0f)),
                            Alpha((SHov || SAct) ? col::Text : col::TextDim, AlphaMul), DvBuf);
                Dl->AddRectFilled(ImVec2(SX0, BarY - Half), ImVec2(SX1, BarY + Half),
                                  Alpha(IM_COL32(255, 255, 255, 22), AlphaMul), Half);
                Dl->AddRectFilled(ImVec2(SX0, BarY - Half), ImVec2(Kx, BarY + Half),
                                  Alpha(Alpha(col::Accent, 0.90f), AlphaMul), Half);
                Dl->AddCircleFilled(ImVec2(Kx, BarY), D(6.0f),
                                    Alpha((SAct || SHov) ? IM_COL32(236, 230, 218, 255) : IM_COL32(204, 198, 186, 255), AlphaMul));
            }

            const float SaveY = OptMax.y - D(48.0f);
            Dl->AddLine(ImVec2(OptMin.x + D(14.0f), SaveY),
                        ImVec2(OptMax.x - D(14.0f), SaveY),
                        Alpha(col::LineSoft, AlphaMul), 1.0f);
            Dl->AddCircleFilled(ImVec2(OptMin.x + D(19.0f), SaveY + D(20.0f)), D(2.5f),
                                Alpha(col::Accent, 0.95f * AlphaMul), 12);
            Dl->AddText(Font.Small, Font.Small->FontSize,
                        ImVec2(OptMin.x + D(28.0f), SaveY + D(13.0f)),
                        Alpha(col::TextFaint, AlphaMul), "改动自动保存");

            ImGui::PopID();
        }
    }

    void DrawPageBody(ImDrawList* Dl, int Index, float Dt, float AlphaMul, float XOff, ImVec2 PanelMin, ImVec2 PanelMax)
    {
        if (AlphaMul <= 0.004f)
            return;

        Dl->PushClipRect(PanelMin, PanelMax, true);
        if (Index == 0)
        {
            DrawPortraitPage(Dl, Dt, AlphaMul, XOff, PanelMin, PanelMax);
        }
        else if (Index == 1)
        {
            const bool Interactive = (Index == g_State.Page) && g_State.PageAnim >= 0.999f && AlphaMul >= 0.995f;
            DrawLootPage(Dl, Dt, AlphaMul, XOff, PanelMin, PanelMax, Interactive);
        }
        else if (Index == 2)
        {
            const bool Interactive = (Index == g_State.Page) && g_State.PageAnim >= 0.999f && AlphaMul >= 0.995f;
            DrawWorldPage(Dl, Dt, AlphaMul, XOff, PanelMin, PanelMax, Interactive);
        }
        else if (Index == 3)
        {
            const bool Interactive = (Index == g_State.Page) && g_State.PageAnim >= 0.999f && AlphaMul >= 0.995f;
            DrawVehiclePage(Dl, Dt, AlphaMul, XOff, PanelMin, PanelMax, Interactive);
        }
        else
        {
            Dl->AddText(Font.Heading, Font.Heading->FontSize, ImVec2(PanelMin.x + D(30.0f) + XOff, PanelMin.y + D(28.0f)), Alpha(col::TextDim, AlphaMul), "模块未接入");
        }
        Dl->PopClipRect();
    }

    void DrawWindowControls(ImDrawList* Dl, HWND Window, float Dt, float W)
    {
        const float Btn = D(kBtnSize);
        const float Gap = D(kBtnGap);
        const float CloseX = W - D(kBtnPad) - Btn;
        const float MinX = CloseX - Gap - Btn;
        const float Y0 = D(kBtnY);
        const ImVec2 Sizes(Btn, Btn);

        ImGui::SetCursorScreenPos(ImVec2(MinX, Y0));
        ImGui::InvisibleButton("##min", Sizes);
        const bool MinHov = ImGui::IsItemHovered();
        const bool MinClk = ImGui::IsItemClicked();

        ImGui::SetCursorScreenPos(ImVec2(CloseX, Y0));
        ImGui::InvisibleButton("##close", Sizes);
        const bool CloseHov = ImGui::IsItemHovered();
        const bool CloseClk = ImGui::IsItemClicked();

        g_State.BtnHover[0] = ExpTo(g_State.BtnHover[0], MinHov ? 1.0f : 0.0f, 22.0f, Dt);
        g_State.BtnHover[1] = ExpTo(g_State.BtnHover[1], CloseHov ? 1.0f : 0.0f, 22.0f, Dt);

        // 最小化 / Minimize
        if (g_State.BtnHover[0] > 0.01f)
            Dl->AddRectFilled(ImVec2(MinX, Y0), ImVec2(MinX + Btn, Y0 + Btn), IM_COL32(255, 255, 255, (int)(10.0f * g_State.BtnHover[0])), D(2.0f));
        {
            const ImU32 C = Mix(col::TextFaint, col::TextDim, g_State.BtnHover[0]);
            const ImVec2 Cc(MinX + Btn * 0.5f, Y0 + Btn * 0.5f);
            Dl->AddLine(ImVec2(Cc.x - D(5.0f), Cc.y), ImVec2(Cc.x + D(5.0f), Cc.y), C, D(1.3f));
        }

        // 关闭 / Close
        if (g_State.BtnHover[1] > 0.01f)
            Dl->AddRectFilled(ImVec2(CloseX, Y0), ImVec2(CloseX + Btn, Y0 + Btn), Alpha(col::Error, 0.7f * g_State.BtnHover[1]), D(2.0f));
        {
            const ImU32 C = Mix(col::TextFaint, col::Text, g_State.BtnHover[1]);
            const ImVec2 Cc(CloseX + Btn * 0.5f, Y0 + Btn * 0.5f);
            const float R = D(4.0f);
            Dl->AddLine(ImVec2(Cc.x - R, Cc.y - R), ImVec2(Cc.x + R, Cc.y + R), C, D(1.3f));
            Dl->AddLine(ImVec2(Cc.x + R, Cc.y - R), ImVec2(Cc.x - R, Cc.y + R), C, D(1.3f));
        }

        if (MinClk)
            ShowWindow(Window, SW_MINIMIZE);
        if (CloseClk)
            DestroyWindow(Window);
    }
}

bool ui::Init(ID3D11Device* Device, int Width, int Height)
{
    g_NoiseSrv = gfx::CreateNoise(Device, Width, Height);
    g_NoiseTex = reinterpret_cast<ImTextureID>(g_NoiseSrv);
    if (g_NoiseSrv == nullptr)
        return false;

    g_IconSrv = gfx::CreateFromIconResource(Device, kIconResourceId, 128);
    g_IconTex = reinterpret_cast<ImTextureID>(g_IconSrv);
    if (g_IconSrv == nullptr)
        return false;

    // 拖动残影：创建若干帧历史纹理 / Drag ghosting: keep several historical frame textures
    for (int I = 0; I < kGhostCount; ++I)
    {
        D3D11_TEXTURE2D_DESC Td = {};
        Td.Width = static_cast<UINT>(Width);
        Td.Height = static_cast<UINT>(Height);
        Td.MipLevels = 1;
        Td.ArraySize = 1;
        Td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        Td.SampleDesc.Count = 1;
        Td.Usage = D3D11_USAGE_DEFAULT;
        Td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(Device->CreateTexture2D(&Td, nullptr, &g_Ghost[I].Tex)))
            return false;
        if (FAILED(Device->CreateShaderResourceView(g_Ghost[I].Tex, nullptr, &g_Ghost[I].Srv)))
            return false;
    }

    ImGuiIO& Io = ImGui::GetIO();

    auto FindFont = [](std::initializer_list<const char*> Paths) -> const char* {
        for (const char* P : Paths)
        {
            if (GetFileAttributesA(P) != INVALID_FILE_ATTRIBUTES)
                return P;
        }
        return nullptr;
    };

    const char* CnRegular = FindFont({ "C:\\Windows\\Fonts\\msyh.ttc", "C:\\Windows\\Fonts\\simhei.ttf" });
    const char* CnBold = FindFont({ "C:\\Windows\\Fonts\\msyhbd.ttc", "C:\\Windows\\Fonts\\msyh.ttc", "C:\\Windows\\Fonts\\simhei.ttf" });
    const char* Latin = FindFont({ "C:\\Windows\\Fonts\\bahnschrift.ttf", "C:\\Windows\\Fonts\\consola.ttf", "C:\\Windows\\Fonts\\segoeui.ttf" });
    if (CnRegular == nullptr || CnBold == nullptr)
        return false;
    if (Latin == nullptr)
        Latin = CnRegular;

    const ImWchar* CnRanges = Io.Fonts->GetGlyphRangesChineseFull();
    const ImWchar* LatinRanges = Io.Fonts->GetGlyphRangesDefault();

    auto Load = [&](const char* Path, float Size, const ImWchar* Ranges) -> ImFont* {
        ImFontConfig Cfg;
        Cfg.OversampleH = 2;
        Cfg.OversampleV = 1;
        Cfg.PixelSnapH = true;
        return Io.Fonts->AddFontFromFileTTF(Path, D(Size), &Cfg, Ranges);
    };

    Font.Brand = Load(Latin, 18.0f, LatinRanges);
    Font.Kicker = Load(Latin, 10.5f, LatinRanges);
    Font.Title = Load(CnBold, 25.0f, CnRanges);
    Font.Heading = Load(CnBold, 17.0f, CnRanges);
    Font.Nav = Load(CnRegular, 15.0f, CnRanges);
    Font.Body = Load(CnRegular, 13.5f, CnRanges);
    Font.Small = Load(CnRegular, 12.0f, CnRanges);

    if (!Font.Brand || !Font.Kicker || !Font.Title || !Font.Heading || !Font.Nav || !Font.Body || !Font.Small)
        return false;

    // 3D 预览资源目录：可执行文件同级 assets 文件夹 / 3D preview asset directory: assets folder next to the executable
    wchar_t ExePath[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, ExePath, MAX_PATH) > 0)
    {
        std::wstring Dir(ExePath);
        const size_t Slash = Dir.find_last_of(L"\\/");
        const std::wstring ExeDir = (Slash == std::wstring::npos) ? std::wstring() : Dir.substr(0, Slash + 1);
        log::InitFile(ExeDir + L"media.log");

        // 物资图标：WIC 解码 PNG 所需设备与图标根目录 / Loot icons: device and icon root directory needed for WIC PNG decode
        g_MenuDevice = Device;
        g_LootIconBaseDir = ExeDir + L"Icons\\TslGame\\Content\\UI\\item\\";
        g_WorldIconDir = ExeDir + L"Icons\\world\\";
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        IWICImagingFactory* Wic = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&Wic))))
            g_WicFactory.Attach(Wic);

        // 启动运行时后端并初始化核心模块 / Start the runtime backend and initialize the core module
        runtime::Start();
        core::Init(ExeDir.c_str());
        const std::wstring Assets = ExeDir + L"assets";
        const int PvW = static_cast<int>(std::lround(D(kPreviewW)));
        const int PvH = static_cast<int>(std::lround(D(kPreviewH)));
        gfx::preview::Init(Device, Assets.c_str(), PvW, PvH);
    }

    return true;
}

void ui::Shutdown()
{
    runtime::Stop();
    core::Flush();
    gfx::preview::Shutdown();
    for (auto& Kv : g_LootIconCache)
    {
        if (Kv.second != nullptr)
        {
            Kv.second->Release();
            Kv.second = nullptr;
        }
    }
    g_LootIconCache.clear();
    for (auto& Kv : g_WorldIconCache)
    {
        if (Kv.second != nullptr)
        {
            Kv.second->Release();
            Kv.second = nullptr;
        }
    }
    g_WorldIconCache.clear();
    g_WicFactory.Reset();
    g_MenuDevice = nullptr;
    if (g_NoiseSrv)
    {
        g_NoiseSrv->Release();
        g_NoiseSrv = nullptr;
    }
    g_NoiseTex = nullptr;
    if (g_IconSrv)
    {
        g_IconSrv->Release();
        g_IconSrv = nullptr;
    }
    g_IconTex = nullptr;
    for (int I = 0; I < kGhostCount; ++I)
    {
        if (g_Ghost[I].Srv)
        {
            g_Ghost[I].Srv->Release();
            g_Ghost[I].Srv = nullptr;
        }
        if (g_Ghost[I].Tex)
        {
            g_Ghost[I].Tex->Release();
            g_Ghost[I].Tex = nullptr;
        }
        g_Ghost[I].Valid = false;
    }
    g_GhostHead = 0;
    log::CloseFile();
}

void ui::CaptureFrame(ID3D11DeviceContext* Context, ID3D11Texture2D* BackBuffer, HWND Window)
{
    if (Context == nullptr || BackBuffer == nullptr || Window == nullptr)
        return;
    if (IsIconic(Window))
        return;
    GhostSlot& G = g_Ghost[g_GhostHead];
    if (G.Tex == nullptr)
        return;
    POINT P = { 0, 0 };
    if (!ClientToScreen(Window, &P))
        return;
    Context->CopyResource(G.Tex, BackBuffer);
    G.X = P.x;
    G.Y = P.y;
    G.Time = NowSeconds();
    G.Valid = true;
    g_GhostHead = (g_GhostHead + 1) % kGhostCount;
}

void ui::Draw(HWND Window)
{
    ImGuiIO& Io = ImGui::GetIO();
    const float Dt = ImClamp(Io.DeltaTime, 0.0001f, 0.1f);
    const float W = Io.DisplaySize.x;
    const float H = Io.DisplaySize.y;

    // 3D 展示台每帧更新：旋转与切换动画 / Update the 3D stand per frame: rotation and switch animation
    core::Tick(Dt);
    gfx::preview::Render(Dt);

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(Io.DisplaySize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##media_root", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleVar(2);

    ImDrawList* Dl = ImGui::GetWindowDrawList();

    // 背景：近黑纵向微渐变加左侧栏底色 / Background: near-black slight vertical gradient plus sidebar base color
    Dl->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(W, H), col::BgTop, col::BgTop, col::BgBottom, col::BgBottom);
    Dl->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(D(kSidebarW), H), col::Sidebar);
    Dl->AddLine(ImVec2(D(kSidebarW), 0.0f), ImVec2(D(kSidebarW), H), col::Line, 1.0f);

    DrawSidebar(Dl, Dt, H);

    // 内容区静态框架 / Static frame of the content area
    const float CLp = D(kContentX);
    const float CRp = W - D(kCardRPad);
    const ImVec2 PanelMin(CLp, D(kCardT));
    const ImVec2 PanelMax(CRp, H - D(kCardB));

    Dl->AddLine(ImVec2(CLp, D(88.0f)), ImVec2(CRp, D(88.0f)), col::LineSoft, 1.0f);

    Dl->AddRectFilled(PanelMin, PanelMax, col::Panel, D(2.0f));
    Dl->AddRect(PanelMin, PanelMax, col::Line, D(2.0f), 0, 1.0f);

    // 页面切换动画：0 到 1 / Page switch animation: 0 to 1
    if (g_State.PageAnim < 1.0f)
        g_State.PageAnim = ImMin(1.0f, g_State.PageAnim + Dt / kTransitionSec);
    const float T = g_State.PageAnim;
    const float In = EaseOutCubic(Clamp01((T - 0.12f) / 0.88f));
    const float Out = Clamp01(T / 0.70f);
    const float OutAlpha = (1.0f - Out) * (1.0f - Out);
    const float Slide = D(kPageSlide);
    const float InXOff = (1.0f - In) * Slide;
    const float OutXOff = -Out * Slide * 0.45f;

    // 页头动画 / Header animation
    Dl->PushClipRect(ImVec2(D(kSidebarW) + 1.0f, D(14.0f)), ImVec2(W, D(88.0f)), true);
    if (T < 1.0f && g_State.PrevPage != g_State.Page)
    {
        DrawHeader(Dl, g_State.PrevPage, OutAlpha, OutXOff);
        if (g_State.PrevPage == 1)
            DrawLootPreviewToggle(Dl, Dt, OutAlpha, OutXOff, false);
    }
    DrawHeader(Dl, g_State.Page, In, InXOff);
    if (g_State.Page == 1)
        DrawLootPreviewToggle(Dl, Dt, In, InXOff, T >= 0.999f && In >= 0.995f);
    Dl->PopClipRect();

    // 页体动画 / Body animation
    if (T < 1.0f && g_State.PrevPage != g_State.Page)
        DrawPageBody(Dl, g_State.PrevPage, Dt, OutAlpha, OutXOff, PanelMin, PanelMax);
    Dl->PushClipRect(PanelMin, PanelMax, true);
    DrawPageBody(Dl, g_State.Page, Dt, In, InXOff, PanelMin, PanelMax);
    Dl->PopClipRect();

    if (T >= 1.0f)
        g_State.PrevPage = g_State.Page;

    // 整窗细噪点叠层 / Full-window fine noise overlay
    Dl->AddImage(g_NoiseTex, ImVec2(0.0f, 0.0f), ImVec2(W, H), ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), IM_COL32(255, 255, 255, 5));

    // 拖动残影：历史帧按窗口位移偏移叠加，短暂淡出，仅窗口移动时可见 / Drag ghosting: history frames offset by window displacement, fade briefly, visible only while moving
    if (!IsIconic(Window))
    {
        POINT Cur = { 0, 0 };
        if (ClientToScreen(Window, &Cur))
        {
            constexpr double kLife = 0.13;
            constexpr float kPeak = 0.25f;
            const double Now = NowSeconds();
            for (int I = 0; I < kGhostCount; ++I)
            {
                const GhostSlot& G = g_Ghost[I];
                if (!G.Valid || G.Srv == nullptr)
                    continue;
                const double Age = Now - G.Time;
                if (Age < 0.0 || Age >= kLife)
                    continue;
                const float OffX = static_cast<float>(G.X - Cur.x);
                const float OffY = static_cast<float>(G.Y - Cur.y);
                if (std::fabs(OffX) + std::fabs(OffY) < 0.5f)
                    continue;
                const float F = 1.0f - static_cast<float>(Age / kLife);
                const int Ai = static_cast<int>(kPeak * F * 255.0f + 0.5f);
                if (Ai <= 0)
                    continue;
                Dl->AddImage(reinterpret_cast<ImTextureID>(G.Srv), ImVec2(OffX, OffY), ImVec2(OffX + W, OffY + H), ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), IM_COL32(255, 255, 255, Ai));
            }
        }
    }

    DrawWindowControls(Dl, Window, Dt, W);

    ImGui::End();
}

bool ui::IsDragZone(float X, float Y, float Width, float Height)
{
    // 侧栏：品牌区、底部空白及控件两侧边距可拖动，导航与日志区域留给控件 / Sidebar: brand area, bottom gap and control margins draggable; nav and log areas reserved for controls
    if (X < D(kSidebarW))
    {
        if (Y < D(100.0f) || Y > Height - D(52.0f))
            return true;
        return X < D(kItemX0) || X > D(kItemX1);
    }
    // 内容区：顶部页头区域可拖动；右侧让出窗口按钮，页头复选框区域交还给 ImGui 处理点击 / Content: top header area draggable; right side reserved for window buttons; header checkbox area left to ImGui for clicks
    if (X < Width - D(90.0f) && Y >= 0.0f && Y < D(56.0f))
    {
        if (Y >= D(24.0f) && X >= D(kContentX + 95.0f) && X <= D(kContentX + 365.0f))
            return false;
        return true;
    }
    return false;
}