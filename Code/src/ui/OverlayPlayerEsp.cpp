#include "OverlayPlayerEsp.h"
#include "Theme.h"
#include "../core/Settings.h"
#include "SkeletonEsp.h"

// 人物透视：框、骨骼、血条、名字、距离、武器、视线；数据来自玩家快照与相机，开关颜色字号来自透视设置；骨骼按 raw 0x30 数组经 ComponentToWorld 旋转，四肢索引逐角色识别并缓存 / Player ESP: box, skeleton, bar, name, distance, weapon, aim line; data from snapshot and camera, settings from ESP config; raw 0x30 bones rotated by CTW, limbs detected per player and cached
#include <Common/Data.h>
#include <Common/VectorHelper.h>
#include <Utils/Utils.h>

#include <imgui/imgui.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>


namespace ui::overlay_player
{
    namespace
    {
        constexpr int kNumSlots = skel::kNumSlots;

        struct BoneSeg { int A; int B; };
        // 骨骼连线槽位：头颈、脊柱、双臂、双腿 / Skeleton segment slots: head-neck, spine, arms, legs
        constexpr BoneSeg kSegments[] = {
            { 5, 6 },
            { 5, 4 }, { 4, 3 }, { 3, 2 }, { 2, 1 },
            { 5, 8 }, { 8, 9 }, { 9, 10 }, { 10, 11 },
            { 5, 12 }, { 12, 13 }, { 13, 14 }, { 14, 15 },
            { 1, 19 }, { 19, 20 }, { 20, 21 },
            { 1, 16 }, { 16, 17 }, { 17, 18 },
        };

        float UiScaled(float V)
        {
            return V * (ui::S > 0.01f ? ui::S : 1.0f);
        }

        int ToByte(float V)
        {
            const int I = static_cast<int>(V * 255.0f + 0.5f);
            return I < 0 ? 0 : (I > 255 ? 255 : I);
        }

        ImU32 U32(const float C[3], float A = 1.0f)
        {
            return IM_COL32(ToByte(C[0]), ToByte(C[1]), ToByte(C[2]), ToByte(A));
        }

        bool Finite2(const FVector2D& P)
        {
            return std::isfinite(P.X) && std::isfinite(P.Y);
        }

        // 屏幕点合理性：有限且未超出屏幕多个身位 / Screen point sanity: finite and not several screens away
        bool SanePoint(const FVector2D& P, int W, int H)
        {
            if (!Finite2(P))
                return false;
            const float LimX = static_cast<float>(W) * 4.0f + 100.0f;
            const float LimY = static_cast<float>(H) * 4.0f + 100.0f;
            return std::fabs(P.X) <= LimX && std::fabs(P.Y) <= LimY;
        }

        // 描边文字等价实现：绝对坐标直接画到覆盖层 DrawList / Stroke-text equivalent drawn directly to overlay DrawList in absolute coords
        ImVec2 CalcTextSize(ImFont* Font, const char* Text, float Size)
        {
            if (Font == nullptr || Text == nullptr || Text[0] == '\0')
                return ImVec2(0.0f, 0.0f);
            return Font->CalcTextSizeA(Size, FLT_MAX, 0.0f, Text);
        }

        void OText(ImDrawList* Dl, ImFont* Font, const char* Text, ImVec2 Pos, ImU32 Color, float Size, bool Centered, bool AdjustHeight)
        {
            if (Font == nullptr || Text == nullptr || Text[0] == '\0')
                return;
            const ImVec2 Ts = CalcTextSize(Font, Text, Size);
            const float Hx = Centered ? Ts.x * 0.5f : 0.0f;
            const float Vy = AdjustHeight ? Ts.y : 0.0f;
            Dl->AddText(Font, Size, ImVec2(Pos.x - Hx, Pos.y - Vy), Color, Text);
        }

        // 描边文字：四个 ±1px 深灰描边加本体；宽度只测一次，四次描边从同一基准点偏移 / Outlined text: four ±1px dark-gray strokes plus body; width measured once, strokes offset from one baseline
        ImVec2 StrokeText(ImDrawList* Dl, ImFont* Font, const char* Text, ImVec2 Pos, ImU32 Color, float Size, bool Centered, bool AdjustHeight)
        {
            if (Font == nullptr || Text == nullptr || Text[0] == '\0')
                return ImVec2(0.0f, 0.0f);
            const ImU32 Edge = IM_COL32(45, 45, 45, 220);
            const ImVec2 Ts = CalcTextSize(Font, Text, Size);
            const float Hx = Centered ? Ts.x * 0.5f : 0.0f;
            const float Vy = AdjustHeight ? Ts.y : 0.0f;
            const ImVec2 Base(Pos.x - Hx, Pos.y - Vy);
            Dl->AddText(Font, Size, ImVec2(Base.x - 1.0f, Base.y + 1.0f), Edge, Text);
            Dl->AddText(Font, Size, ImVec2(Base.x - 1.0f, Base.y - 1.0f), Edge, Text);
            Dl->AddText(Font, Size, ImVec2(Base.x + 1.0f, Base.y + 1.0f), Edge, Text);
            Dl->AddText(Font, Size, ImVec2(Base.x + 1.0f, Base.y - 1.0f), Edge, Text);
            Dl->AddText(Font, Size, Base, Color, Text);
            return Ts;
        }

        // 横向血条：受伤后白色残影 500ms 回落 / Horizontal health bar: white damage ghost fading over 500ms
        struct HealthBarState
        {
            float BackupHealth = 0.0f;
            bool InBackup = false;
            std::chrono::steady_clock::time_point BackupStart{};
        };
        std::unordered_map<uint64_t, HealthBarState> g_HealthBars;

        constexpr int kBackupDurationMs = 500;

        void DrawHealthBarH(ImDrawList* Dl, uint64_t Key, float MaxHealth, float CurHealth, ImVec2 Pos, ImVec2 Size, ImU32 FillColor)
        {
            if (MaxHealth <= 0.0f || !std::isfinite(MaxHealth) || !std::isfinite(CurHealth))
                return;
            const float Prop = std::clamp(CurHealth / MaxHealth, 0.0f, 1.0f);
            const ImU32 FrameColor = IM_COL32(45, 45, 45, 220);
            const ImU32 BackColor = IM_COL32(30, 30, 30, 150);
            const float Rounding = 1.0f;
            const ImVec2 P2(Pos.x + Size.x, Pos.y + Size.y);

            Dl->AddRectFilled(Pos, P2, BackColor, Rounding);

            HealthBarState& St = g_HealthBars[Key];
            if (St.BackupHealth <= 0.0f || St.BackupHealth < CurHealth)
            {
                St.BackupHealth = CurHealth;
                St.InBackup = false;
            }

            if (St.BackupHealth != CurHealth)
            {
                const auto Now = std::chrono::steady_clock::now();
                if (!St.InBackup)
                {
                    St.BackupStart = Now;
                    St.InBackup = true;
                }
                const long long Elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(Now - St.BackupStart).count();
                if (Elapsed > kBackupDurationMs)
                {
                    St.BackupHealth = CurHealth;
                    St.InBackup = false;
                }
                else if (St.InBackup)
                {
                    const float T = static_cast<float>(Elapsed) / static_cast<float>(kBackupDurationMs);
                    const float BackupWidth = Size.x * std::clamp(St.BackupHealth / MaxHealth, 0.0f, 1.0f);
                    const float LerpWidth = BackupWidth + ((Size.x * Prop) - BackupWidth) * T;
                    const float Alpha = 1.0f - 0.95f * T;
                    Dl->AddRectFilled(Pos, ImVec2(Pos.x + LerpWidth, P2.y),
                        IM_COL32(255, 255, 255, ToByte(Alpha)), Rounding);
                }
            }

            Dl->AddRectFilled(Pos, ImVec2(Pos.x + Size.x * Prop, P2.y), FillColor, Rounding);
            Dl->AddRect(Pos, P2, FrameColor, Rounding, 0, 1.0f);
        }

        // 人物方框：头到 Root 1.09 倍高，宽高比 0.6 / Player box: 1.09x head-to-root height, aspect 0.6
        bool Get2DBox(const FVector2D& Head, const FVector2D& Root, float& X, float& Y, float& W, float& H)
        {
            if (!Finite2(Head) || !Finite2(Root))
                return false;
            if (Root.Y <= Head.Y)
                return false;

            H = static_cast<float>((Root.Y - Head.Y) * 1.09);
            W = static_cast<float>(H * 0.6);
            X = static_cast<float>(Root.X - W / 2.0);
            Y = static_cast<float>(Head.Y - H * 0.08);
            return std::isfinite(X) && std::isfinite(Y) && std::isfinite(W) && std::isfinite(H) && W > 1.0f && H > 1.0f;
        }

        // 玩家表快照：锁内只拷绘制字段，锁外排序、读骨、绘制，写锁不被整帧阻塞 / Player snapshot: copy draw fields under lock, sort/read bones/draw outside; write lock not held for a full frame
        struct PlayerSnap
        {
            uint64_t Entity = 0;
            uint64_t StaticMesh = 0;
            int BoneCountAlt = 0;
            FTransform ComponentToWorld{};
            FVector Location{};
            FVector AimRayOrigin{};
            bool IsMyTeam = false;
            bool IsAimMe = false;
            bool bDead = false;
            EntityType Type{};
            CharacterState State{};
            float Health = 0.0f;
            float HealthMax = 100.0f;
            float GroggyHealth = 0.0f;
            int WeaponID = 0;
            std::string Name;
            std::string ClanName;
            std::string WeaponName;
        };

        bool WeaponTextOk(const PlayerSnap& P)
        {
            return !P.WeaponName.empty() && P.WeaponName != "fail" && P.WeaponName != "Unknown" && P.WeaponID > 0;
        }

        inline float DistSq3(const FVector& A, const FVector& B)
        {
            const float Dx = A.X - B.X, Dy = A.Y - B.Y, Dz = A.Z - B.Z;
            return Dx * Dx + Dy * Dy + Dz * Dz;
        }
    }

    void Draw(int W, int H)
    {
        if (W <= 0 || H <= 0)
            return;

        ImDrawList* Dl = ImGui::GetWindowDrawList();
        ImFont* Font = ImGui::GetFont();
        if (Dl == nullptr || Font == nullptr)
            return;

        const core::EspSettings& Es = core::Get().Esp;

        const float CamFov = GameData.Camera.FOV;
        const FVector CamLoc = GameData.Camera.Location;

        // 相机合法性前置判断，省无效投影 / Pre-check camera validity to skip useless projection
        if (!std::isfinite(CamFov) || CamFov <= 1.0f || CamFov >= 179.0f)
            return;

        const float ScreenF = static_cast<float>(W);
        const float ScreenHf = static_cast<float>(H);

        struct Candidate { PlayerSnap P; float DistM = 0.0f; };
        std::vector<Candidate> Candidates;
        Candidates.reserve(128);

        // 锁内仅筛选与轻量字段拷贝；锁外排序、读骨、绘制 / Filter and copy light fields under lock; sort, bone read and draw outside
        Data::WithPlayers([&](const std::unordered_map<uint64_t, Player>& Players)
        {
            for (const auto& Item : Players)
            {
                const Player& P = Item.second;

                // 准入：自己、已死、坐标不可信、不在屏内一律不画 / Admission: skip self, dead, invalid coords, off-screen
                if (!P.InScreen || !P.bLocationValid || P.IsMe)
                    continue;
                if (P.IsMyTeam && !Es.Teammates)
                    continue;
                if (P.bDead || P.State == CharacterState::Dead)
                    continue;
                if (P.Entity == 0)
                    continue;

                // 距离按本帧相机位置快照计算，挡非有限、负数、超距 / Distance from this frame's camera snapshot; reject non-finite, negative, over-range
                const float DistM = CamLoc.Distance(P.Location) / 100.0f;
                if (!std::isfinite(DistM) || DistM < 0.0f || DistM > static_cast<float>(Es.MaxDistance))
                    continue;

                Candidate C;
                C.DistM = DistM;
                PlayerSnap& S = C.P;
                S.Entity = P.Entity;
                S.StaticMesh = P.StaticMesh;
                S.BoneCountAlt = P.BoneCountAlt;
                S.ComponentToWorld = P.ComponentToWorld;
                S.Location = P.Location;
                S.AimRayOrigin = P.AimRayOrigin;
                S.IsMyTeam = (P.IsMyTeam != 0);
                S.IsAimMe = P.IsAimMe;
                S.bDead = P.bDead;
                S.Type = P.Type;
                S.State = P.State;
                S.Health = P.Health;
                S.HealthMax = P.HealthMax;
                S.GroggyHealth = P.GroggyHealth;
                S.WeaponID = P.WeaponID;
                S.Name = P.Name;
                S.ClanName = P.ClanName;
                S.WeaponName = P.WeaponName;
                Candidates.push_back(std::move(C));
            }

            // 清理离场玩家的血条残影状态，避免内存增长 / Clean up health-bar ghost state of absent players to bound memory
            if (g_HealthBars.size() > 256)
            {
                for (auto It = g_HealthBars.begin(); It != g_HealthBars.end();)
                {
                    if (Players.find(It->first) == Players.end())
                        It = g_HealthBars.erase(It);
                    else
                        ++It;
                }
            }
        });

        if (Candidates.empty())
            return;

        // 按距离从远到近绘制，近处压在最上层 / Draw far to near so close players stay on top
        std::sort(Candidates.begin(), Candidates.end(), [](const Candidate& A, const Candidate& B)
        {
            return A.DistM > B.DistM;
        });

        // 骨骼一帧一次 scatter 批量读取；DMA 与四肢识别不再阻塞更新线程 / Bones read in one scatter batch per frame; DMA and limb detection do not block updates
        std::vector<skel::Request> Reqs;
        Reqs.reserve(Candidates.size());
        for (const Candidate& C : Candidates)
        {
            skel::Request R;
            R.Key = C.P.Entity;
            R.BoneData = C.P.StaticMesh;
            R.BoneCount = C.P.BoneCountAlt;
            R.Ctw = &C.P.ComponentToWorld;
            R.FallbackLoc = C.P.Location;
            Reqs.push_back(R);
        }
        std::vector<skel::Result> Skels;
        const uint64_t NowMs = GetTickCount64();
        skel::ReadBatch(Reqs, Skels, NowMs);
        skel::Prune(NowMs);

        for (size_t Idx = 0; Idx < Candidates.size(); ++Idx)
        {
            const Candidate& Entry = Candidates[Idx];
            const PlayerSnap& P = Entry.P;
            const bool Mate = P.IsMyTeam;
            const bool Enemy = !Mate;
                // 人机强制白色：方框、骨骼、名称、血量、距离、武器、射线 / Bot forced white: box, skeleton, name, bar, distance, weapon, aim line
                const bool AiWhite = Es.AiWhite && P.Type == EntityType::AI;
                const ImU32 AiWhiteCol = IM_COL32(255, 255, 255, 245);

                const ImU32 BoxCol = AiWhite ? AiWhiteCol : (Enemy ? U32(Es.BoxColor, 0.96f) : U32(Es.TeamColor, 0.96f));
                const ImU32 SkelCol = AiWhite ? AiWhiteCol : (Enemy ? U32(Es.SkeletonColor, 0.96f) : U32(Es.TeamColor, 0.96f));
                const ImU32 NameCol = AiWhite ? AiWhiteCol : (Enemy ? U32(Es.NameColor, 0.96f) : U32(Es.TeamColor, 0.96f));
                const ImU32 HealthCol = AiWhite ? AiWhiteCol : (Enemy ? U32(Es.HealthColor, 0.96f) : U32(Es.TeamColor, 0.96f));
                const ImU32 DistCol = AiWhite ? AiWhiteCol : (Enemy ? U32(Es.DistanceColor, 0.96f) : U32(Es.TeamColor, 0.96f));
                const ImU32 WeaponCol = AiWhite ? AiWhiteCol : (Enemy ? U32(Es.WeaponColor, 0.96f) : U32(Es.TeamColor, 0.96f));

                // 槽位世界坐标转屏幕坐标 / Convert slot world coordinates to screen
                const skel::Result& Sk = Skels[Idx];
                FVector World[kNumSlots];
                FVector2D Screen[kNumSlots];
                bool Valid[kNumSlots] = {};
                for (int S = 0; S < kNumSlots; ++S)
                {
                    World[S] = Sk.World[S];
                    Screen[S] = FVector2D(0.0f, 0.0f);
                    if (!Sk.Valid[S])
                        continue;
                    const FVector& Wp = Sk.World[S];
                    if (!std::isfinite(Wp.X) || !std::isfinite(Wp.Y) || !std::isfinite(Wp.Z))
                        continue;
                    // 骨骼有效性：非零、坐标合理、相对角色小于 200cm / Bone validity: nonzero, sane coords, within 200cm of player
                    if (Wp.X == 0.0f && Wp.Y == 0.0f && Wp.Z == 0.0f)
                        continue;
                    if (std::fabs(Wp.X) > 1.0e6f || std::fabs(Wp.Y) > 1.0e6f || std::fabs(Wp.Z) > 1.0e6f)
                        continue;
                    if (DistSq3(Wp, P.Location) > 200.0f * 200.0f)
                        continue;
                    Screen[S] = VectorHelper::WorldToScreen(Wp);
                    if (!SanePoint(Screen[S], W, H))
                        continue;
                    Valid[S] = true;
                }

                // 关键锚点 Root 与 Head 必须有效，否则跳过整人 / Root and Head anchors must be valid, else skip the player
                if (!Valid[skel::kSlotRoot] || !Valid[skel::kSlotHead])
                    continue;

                const FVector2D RootPos = Screen[skel::kSlotRoot];
                const FVector2D HeadPos = Screen[skel::kSlotHead];
                // 头顶锚点优先 ForeHead(raw 15)，无效退回 Head / Head anchor prefers ForeHead(raw 15), falls back to Head
                const FVector2D ForeHeadPos = Valid[skel::kSlotHeadTop] ? Screen[skel::kSlotHeadTop] : HeadPos;

                // 人物方框几何 / Player box geometry
                float Bx = 0.0f, By = 0.0f, Bw = 0.0f, Bh = 0.0f;
                const bool HasBox = Get2DBox(HeadPos, RootPos, Bx, By, Bw, Bh);
                const bool BoxOk = HasBox && Bw <= ScreenF * 8.0f && Bh <= ScreenHf * 8.0f;
                if (Es.Box && BoxOk)
                {
                    Dl->AddRect(ImVec2(Bx, By), ImVec2(Bx + Bw, By + Bh), BoxCol, 0.0f, 0, UiScaled(1.5f));
                }

                // 骨骼连线：两端有效且世界长度不超过 75cm 才画 / Skeleton links: draw only if both ends valid and world length <=75cm
                if (Es.Skeleton)
                {
                    const float Thickness = UiScaled(static_cast<float>(Es.SkeletonWidth));
                    for (const BoneSeg& Seg : kSegments)
                    {
                        if (!Valid[Seg.A] || !Valid[Seg.B])
                            continue;
                        const float LenSq = DistSq3(World[Seg.A], World[Seg.B]);
                        if (!(LenSq > 0.0001f) || LenSq > 75.0f * 75.0f)
                            continue;
                        Dl->AddLine(
                            ImVec2(Screen[Seg.A].X, Screen[Seg.A].Y),
                            ImVec2(Screen[Seg.B].X, Screen[Seg.B].Y),
                            SkelCol, Thickness);
                    }
                }

                // 文本排版顺序与偏移 / Text layout order and offsets
                const float FontSize = static_cast<float>(std::clamp(Es.NameSize, 8, 32));
                const float Scale = FontSize / 14.0f;
                ImVec2 Pos(static_cast<float>(static_cast<int>(RootPos.X)), static_cast<float>(static_cast<int>(ForeHeadPos.Y)));

                // 血条：头顶横条 / Health bar: horizontal bar above head
                if (Es.Health && BoxOk)
                {
                    const float BarH = std::max(4.0f, static_cast<float>(Es.HealthWidth) + 2.0f) * Scale;
                    const ImVec2 BarSize(26.0f * Scale, BarH);
                    const ImVec2 BarPos(Bx + Bw * 0.5f - BarSize.x * 0.5f, Pos.y - BarSize.y - 1.0f);
                    const float CurHealth = (P.State == CharacterState::Groggy) ? P.GroggyHealth : P.Health;
                    if (P.State == CharacterState::Groggy)
                        DrawHealthBarH(Dl, P.Entity, 100.0f, CurHealth, BarPos, BarSize, NameCol);
                    else
                        DrawHealthBarH(Dl, P.Entity, P.HealthMax, CurHealth, BarPos, BarSize, HealthCol);
                    Pos.y -= 8.0f * Scale;
                }

                // 名字：有战队名时前缀 [CLAN] / Name: prefix [CLAN] when clan tag exists
                if (Es.Name)
                {
                    std::string InfoText;
                    if (!P.ClanName.empty())
                        InfoText += "[" + P.ClanName + "] ";
                    InfoText += P.Name;
                    if (!InfoText.empty())
                    {
                        const ImVec2 Ts = StrokeText(Dl, Font, InfoText.c_str(), Pos, NameCol, FontSize, true, true);
                        Pos.y -= Ts.y;
                    }
                }

                // 距离：Root 下方，%dM / Distance: below Root, %dM
                Pos.x = static_cast<float>(static_cast<int>(RootPos.X));
                Pos.y = static_cast<float>(static_cast<int>(RootPos.Y));

                const float DistSize = static_cast<float>(std::clamp(Es.DistanceSize, 8, 32));
                if (Es.Distance)
                {
                    char Buf[32];
                    std::snprintf(Buf, sizeof(Buf), "%dM", static_cast<int>(Entry.DistM));
                    const ImVec2 Ts = StrokeText(Dl, Font, Buf, Pos, DistCol, DistSize, true, false);
                    Pos.y += Ts.y - 2.0f;
                }

                // 武器：距离下方 / Weapon: below distance
                if (Es.Weapon && WeaponTextOk(P))
                {
                    const float WeaponSize = static_cast<float>(std::clamp(Es.WeaponSize, 8, 32));
                    const ImVec2 Ts = StrokeText(Dl, Font, P.WeaponName.c_str(), Pos, WeaponCol, WeaponSize, true, false);
                    Pos.y += Ts.y - 2.0f;
                }

                // 视线：敌人看向时从其眼睛连到屏幕中心，出屏夹到边缘 / Aim line: enemy gaze from eye to screen center, clamped to edge when off-screen
                if (Es.Aimed && P.IsAimMe && Enemy)
                {
                    FVector EyesWorld = P.AimRayOrigin;
                    if (EyesWorld.X == 0.0f && EyesWorld.Y == 0.0f && EyesWorld.Z == 0.0f)
                    {
                        if (Valid[skel::kSlotHead] && Valid[skel::kSlotHeadTop])
                        {
                            EyesWorld.X = (World[skel::kSlotHead].X + World[skel::kSlotHeadTop].X) * 0.5f;
                            EyesWorld.Y = (World[skel::kSlotHead].Y + World[skel::kSlotHeadTop].Y) * 0.5f;
                            EyesWorld.Z = (World[skel::kSlotHead].Z + World[skel::kSlotHeadTop].Z) * 0.5f;
                        }
                        else if (Valid[skel::kSlotHead])
                            EyesWorld = World[skel::kSlotHead];
                        else
                            EyesWorld = P.Location;
                    }

                    const FVector2D EyeScreen = VectorHelper::WorldToScreen(EyesWorld);
                    if (Finite2(EyeScreen))
                    {
                        const ImVec2 MePt(ScreenF * 0.5f, ScreenHf * 0.5f);
                        const float Ex = std::clamp(static_cast<float>(EyeScreen.X), 0.0f, ScreenF);
                        const float Ey = std::clamp(static_cast<float>(EyeScreen.Y), 0.0f, ScreenHf);
                        Dl->AddLine(MePt, ImVec2(Ex, Ey), AiWhite ? AiWhiteCol : U32(Es.AimedColor, 1.0f), UiScaled(static_cast<float>(std::max(1, Es.AimedWidth))));
                    }
                }
            }
        }
    }