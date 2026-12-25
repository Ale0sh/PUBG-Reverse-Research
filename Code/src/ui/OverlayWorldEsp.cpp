#include "OverlayWorldEsp.h"
#include "DebugLog.h"
#include "Theme.h"
#include "../core/Settings.h"
#include "LootData.h"
#include "VehicleData.h"

#include <Common/Data.h>
#include <Common/VectorHelper.h>
#include <Hack/GNames.h>
#include <Utils/DiagLog.h>

#include <imgui/imgui.h>
#include <wincodec.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace ui::overlay_world
{
    namespace
    {
        // 覆盖层 D3D11 图标纹理：WIC 解码 PNG，懒加载加缓存 / Overlay D3D11 icon texture: WIC PNG decode, lazy load and cache
        struct TexEntry
        {
            ID3D11ShaderResourceView* Srv = nullptr;
            ID3D11Texture2D* Tex = nullptr;
            int W = 0;
            int H = 0;
            bool Tried = false;
        };

        ID3D11Device* g_Dev = nullptr;
        ID3D11DeviceContext* g_Ctx = nullptr;
        std::wstring g_IconsRoot;
        IWICImagingFactory* g_Wic = nullptr;
        bool g_ComInitTried = false;
        std::unordered_map<std::string, TexEntry> g_TexCache;

        bool EnsureWic()
        {
            if (g_Wic != nullptr)
                return true;
            if (!g_ComInitTried)
            {
                g_ComInitTried = true;
                CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            }
            if (!g_IconsRoot.empty() && g_IconsRoot.back() != L'\\' && g_IconsRoot.back() != L'/')
                g_IconsRoot.push_back(L'\\');
            const HRESULT Hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                IID_PPV_ARGS(&g_Wic));
            return SUCCEEDED(Hr) && g_Wic != nullptr;
        }

        TexEntry& GetIcon(const std::string& RelPath)
        {
            TexEntry& E = g_TexCache[RelPath];
            if (E.Tried)
                return E;
            E.Tried = true;
            if (g_Dev == nullptr || RelPath.empty() || !EnsureWic())
                return E;

            std::wstring WRel(RelPath.begin(), RelPath.end());
            for (wchar_t& C : WRel)
                if (C == L'/')
                    C = L'\\';
            const std::wstring Full = g_IconsRoot + WRel;

            IWICBitmapDecoder* Decoder = nullptr;
            if (FAILED(g_Wic->CreateDecoderFromFilename(Full.c_str(), nullptr, GENERIC_READ,
                WICDecodeMetadataCacheOnLoad, &Decoder)) || Decoder == nullptr)
                return E;
            IWICBitmapFrameDecode* Frame = nullptr;
            IWICFormatConverter* Conv = nullptr;
            do
            {
                if (FAILED(Decoder->GetFrame(0, &Frame)) || Frame == nullptr)
                    break;
                if (FAILED(g_Wic->CreateFormatConverter(&Conv)) || Conv == nullptr)
                    break;
                if (FAILED(Conv->Initialize(Frame, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone,
                    nullptr, 0.0, WICBitmapPaletteTypeCustom)))
                    break;
                UINT W = 0, H = 0;
                if (FAILED(Conv->GetSize(&W, &H)) || W == 0 || H == 0 || W > 1024 || H > 1024)
                    break;

                const UINT Stride = W * 4;
                std::vector<uint8_t> Pixels(static_cast<size_t>(Stride) * H, 0);
                if (FAILED(Conv->CopyPixels(nullptr, Stride, static_cast<UINT>(Pixels.size()), Pixels.data())))
                    break;

                D3D11_TEXTURE2D_DESC Td = {};
                Td.Width = W;
                Td.Height = H;
                Td.MipLevels = 1;
                Td.ArraySize = 1;
                Td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
                Td.SampleDesc.Count = 1;
                Td.Usage = D3D11_USAGE_IMMUTABLE;
                Td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                D3D11_SUBRESOURCE_DATA Init = {};
                Init.pSysMem = Pixels.data();
                Init.SysMemPitch = Stride;
                if (FAILED(g_Dev->CreateTexture2D(&Td, &Init, &E.Tex)) || E.Tex == nullptr)
                    break;
                if (FAILED(g_Dev->CreateShaderResourceView(E.Tex, nullptr, &E.Srv)))
                {
                    E.Tex->Release();
                    E.Tex = nullptr;
                    break;
                }
                E.W = static_cast<int>(W);
                E.H = static_cast<int>(H);
            } while (false);
            if (Conv != nullptr) Conv->Release();
            if (Frame != nullptr) Frame->Release();
            if (Decoder != nullptr) Decoder->Release();
            return E;
        }

        // 通用绘制 / Shared drawing helpers
        inline int ToByte(float V)
        {
            const int I = static_cast<int>(V * 255.0f + 0.5f);
            return I < 0 ? 0 : (I > 255 ? 255 : I);
        }

        inline ImU32 Col(const float C[3], float A = 1.0f)
        {
            return IM_COL32(ToByte(C[0]), ToByte(C[1]), ToByte(C[2]), ToByte(A));
        }

        inline bool Finite2(const FVector2D& P)
        {
            return std::isfinite(P.X) && std::isfinite(P.Y);
        }

        bool SanePoint(const FVector2D& P, int W, int H)
        {
            if (!Finite2(P))
                return false;
            return std::fabs(P.X) <= static_cast<float>(W) * 4.0f + 100.0f &&
                std::fabs(P.Y) <= static_cast<float>(H) * 4.0f + 100.0f;
        }

        bool ValidWorld(const FVector& L)
        {
            if (!std::isfinite(L.X) || !std::isfinite(L.Y) || !std::isfinite(L.Z))
                return false;
            if (std::fabs(L.X) + std::fabs(L.Y) + std::fabs(L.Z) < 1.0f)
                return false;
            return std::fabs(L.X) <= 1000000.0f && std::fabs(L.Y) <= 1000000.0f && std::fabs(L.Z) <= 200000.0f;
        }

        void DrawTextOutlined(ImDrawList* Dl, ImFont* Font, const char* Text, ImVec2 Pos, ImU32 Color, float Size, bool Centered)
        {
            if (Font == nullptr || Text == nullptr || Text[0] == '\0')
                return;
            const ImVec2 Ts = Font->CalcTextSizeA(Size, FLT_MAX, 0.0f, Text);
            const float X = Centered ? (Pos.x - Ts.x * 0.5f) : Pos.x;
            const ImU32 Edge = IM_COL32(20, 20, 20, 220);
            Dl->AddText(Font, Size, ImVec2(X - 1.0f, Pos.y + 1.0f), Edge, Text);
            Dl->AddText(Font, Size, ImVec2(X + 1.0f, Pos.y + 1.0f), Edge, Text);
            Dl->AddText(Font, Size, ImVec2(X - 1.0f, Pos.y - 1.0f), Edge, Text);
            Dl->AddText(Font, Size, ImVec2(X + 1.0f, Pos.y - 1.0f), Edge, Text);
            Dl->AddText(Font, Size, ImVec2(X, Pos.y), Color, Text);
        }

        // 物资表匹配：LootData.h 中文名、图标文件名与物品类名、显示名对应 / Loot matching: LootData.h Chinese names and icon files vs item class and display names
        struct CatEntry
		{
			int Group = 0;
			int Index = 0;
			std::string Name;
			std::string Icon;
			std::string IconRel;	// 图标相对路径建表时拼好，绘制帧不再每次拼串 / Icon relative paths prebuilt at table setup; no string concat per frame
			std::vector<std::string> Keys;
		};

        std::vector<CatEntry> g_Cat;
        std::unordered_map<std::string, int> g_KeyToCat;
        std::unordered_map<std::string, int> g_ItemMatchCache;
        bool g_CatBuilt = false;
        // 目录与匹配缓存用递归锁保护，渲染与外部查询共用 / Catalog and match cache guarded by recursive lock, shared by render and external queries
        std::recursive_mutex g_LootLock;

        std::string NormKey(const std::string& In)
        {
            static const char* const Stop[] = {
                "item", "dropped", "droppeditem", "weapon", "weap", "attach", "ammo", "heal",
                "boost", "equipment", "special", "box", "health", "upper", "lower", "icon", "c"
            };
            std::string Out;
            std::string Tok;
            auto Flush = [&]()
            {
                if (Tok.empty())
                    return;
                bool Drop = false;
                for (const char* S : Stop)
                {
                    if (Tok == S)
                    {
                        Drop = true;
                        break;
                    }
                }
                if (!Drop)
                    Out += Tok;
                Tok.clear();
            };
            for (unsigned char C : In)
            {
                if (C >= 0x80)
                {
                    Tok.push_back(static_cast<char>(C));
                }
                else if (std::isalnum(C))
                {
                    Tok.push_back(static_cast<char>(std::tolower(C)));
                }
                else
                {
                    Flush();
                }
            }
            Flush();
            return Out;
        }

        std::string IconNormKey(const std::string& Rel)
        {
            std::string Base = Rel;
            const size_t Slash = Base.find_last_of("/\\");
            if (Slash != std::string::npos)
                Base.erase(0, Slash + 1);
            const size_t Dot = Base.find_last_of('.');
            if (Dot != std::string::npos)
                Base.erase(Dot);
            if (Base.rfind("icon_", 0) == 0)
                Base.erase(0, 5);
            return NormKey(Base);
        }

        void EnsureCatalog()
        {
            std::lock_guard<std::recursive_mutex> Lock(g_LootLock);
            if (g_CatBuilt)
                return;
            g_CatBuilt = true;
            for (int G = 0; G < 5; ++G)
            {
                const loot::Group& Grp = loot::kGroups[G];
                for (int I = 0; I < Grp.Count; ++I)
                {
                    CatEntry E;
                    E.Group = G;
                    E.Index = I;
                    E.Name = Grp.Items[I].Name;
                    E.Icon = Grp.Items[I].Icon;
                    E.IconRel = "TslGame\\Content\\UI\\item\\" + E.Icon;
                    const std::string K1 = NormKey(E.Name);
                    const std::string K2 = IconNormKey(E.Icon);
                    if (!K1.empty())
                        E.Keys.push_back(K1);
                    if (!K2.empty() && K2 != K1)
                        E.Keys.push_back(K2);
                    const int Idx = static_cast<int>(g_Cat.size());
                    for (const std::string& K : E.Keys)
                    {
                        if (K.size() >= 2 && g_KeyToCat.find(K) == g_KeyToCat.end())
                            g_KeyToCat[K] = Idx;
                    }
                    g_Cat.push_back(std::move(E));
                }
            }

            // 维修套件内部类名 TslWeapon_RepairKit 与图标名不一致，加显式别名防漏配 / Repair kit internal class mismatches icon name; explicit alias prevents missed matches
            for (int I = 0; I < static_cast<int>(g_Cat.size()); ++I)
            {
                if (g_Cat[I].Name == "\xE5\xA4\x9A\xE5\x90\x88\xE4\xB8\x80\xE7\xBB\xB4\xE4\xBF\xAE\xE5\xA5\x97\xE4\xBB\xB6")
                {
                    g_KeyToCat["tslrepairkit"] = I;
                    g_KeyToCat["tslweaponrepairkit"] = I;
                    g_KeyToCat["integratedrepairkit"] = I;
                    g_KeyToCat["itemintegratedrepairkit"] = I;
                    g_KeyToCat["repairkitrenewal"] = I;
                }
                // 折叠自行车别名：物资表条目与落地物品静态表名、类名不同，两头加别名保证折叠态也匹配 / Folded bicycle aliases: table entry and ground-item static names and class differ; aliases on both sides match folded state
                if (g_Cat[I].Name == "\xE5\xB1\xB1\xE5\x9C\xB0\xE8\x87\xAA\xE8\xA1\x8C\xE8\xBD\xA6")
                {
                    g_KeyToCat["\xE6\x8A\x98\xE5\x8F\xA0\xE8\x87\xAA\xE8\xA1\x8C\xE8\xBD\xA6"] = I;
                    g_KeyToCat["mountainbike"] = I;
                    g_KeyToCat["foldedbike"] = I;
                    g_KeyToCat["bicycle"] = I;
                }
                // 背包：图标名只给 _01 型（Back_C_01 等）出了 key，地上物品还有 _02/_08 型 / Backpacks: icon keys only cover the _01 variants (Back_C_01 etc.), ground items also use _02/_08
                // 静态表显示名又统一是「背包Lv3/Lv2/Lv1」，按型号与显示名补别名 / Static table names them 背包Lv3/Lv2/Lv1; add aliases by model and display name
                if (g_Cat[I].Name == "\xE4\xB8\x89\xE7\xBA\xA7\xE8\x83\x8C\xE5\x8C\x85")
                {
                    g_KeyToCat["back01lv3"] = I;
                    g_KeyToCat["back02lv3"] = I;
                    g_KeyToCat["back08lv3"] = I;
                    g_KeyToCat["\xE8\x83\x8C\xE5\x8C\x85lv3"] = I;
                }
                if (g_Cat[I].Name == "\xE4\xBA\x8C\xE7\xBA\xA7\xE8\x83\x8C\xE5\x8C\x85")
                {
                    g_KeyToCat["backf01lv2"] = I;
                    g_KeyToCat["backf02lv2"] = I;
                    g_KeyToCat["\xE8\x83\x8C\xE5\x8C\x85lv2"] = I;
                }
                if (g_Cat[I].Name == "\xE4\xB8\x80\xE7\xBA\xA7\xE8\x83\x8C\xE5\x8C\x85")
                {
                    g_KeyToCat["backe01lv1"] = I;
                    g_KeyToCat["backe02lv1"] = I;
                    g_KeyToCat["\xE8\x83\x8C\xE5\x8C\x85lv1"] = I;
                }
            }
        }

        int FindLootCat(const std::string& Disp, const std::string& Raw)
        {
            std::lock_guard<std::recursive_mutex> Lock(g_LootLock);
            EnsureCatalog();
            const std::string CacheKey = Raw + "|" + Disp;
            auto CIt = g_ItemMatchCache.find(CacheKey);
            if (CIt != g_ItemMatchCache.end())
                return CIt->second;

            int Found = -1;
            std::string Cands[2] = { NormKey(Disp), NormKey(Raw) };
            for (const std::string& K : Cands)
            {
                if (K.size() < 2)
                    continue;
                auto It = g_KeyToCat.find(K);
                if (It != g_KeyToCat.end())
                {
                    Found = It->second;
                    break;
                }
            }
            if (Found < 0)
            {
                // 前后缀包含兜底匹配（如 armore01 与 armore01lv1） / Prefix/suffix containment fallback (e.g. armore01 vs armore01lv1)
                int BestScore = 0;
                for (const std::string& K : Cands)
                {
                    if (K.size() < 4)
                        continue;
                    for (int I = 0; I < static_cast<int>(g_Cat.size()); ++I)
                    {
                        for (const std::string& CK : g_Cat[I].Keys)
                        {
                            const std::string& Short = CK.size() < K.size() ? CK : K;
                            const std::string& Long = CK.size() < K.size() ? K : CK;
                            if (Short.size() < 4 || Long.find(Short) == std::string::npos)
                                continue;
                            const int Score = static_cast<int>(Short.size());
                            if (Score > BestScore)
                            {
                                BestScore = Score;
                                Found = I;
                            }
                        }
                    }
                    if (Found >= 0)
                        break;
                }
            }
            g_ItemMatchCache[CacheKey] = Found;
            return Found;
        }

        ImU32 LootGroupColor(int G)
        {
            switch (G)
            {
            case 0: return IM_COL32(240, 214, 150, 255); // 枪械 / Weapons
            case 1: return IM_COL32(160, 205, 240, 255); // 配件 / Attachments
            case 2: return IM_COL32(150, 235, 170, 255); // 物资 / Supplies
            case 3: return IM_COL32(230, 230, 230, 255); // 近战 / Melee
            default: return IM_COL32(210, 170, 255, 255); // 特殊 / Special
            }
        }

        bool AnyLootSelected(const core::LootSettings& S)
        {
            for (int I = 0; I < 5; ++I)
                if (S.Selected[I] != 0)
                    return true;
            return false;
        }

        void DrawLoot(ImDrawList* Dl, ImFont* Font, int W, int H, float Scale)
        {
            const core::LootSettings& S = core::Get().Loot;
            if (!AnyLootSelected(S))
                return;
            const float MaxDistM = static_cast<float>(std::clamp(S.MaxDistance, 50, 1500));

            struct Entry { FVector Loc; float Dist; int Cat; };
            std::vector<Entry> List;

            Data::WithItems([&](const std::unordered_map<uint64_t, ItemInfo>& Items)
            {
                List.reserve(Items.size());
                for (const auto& Kv : Items)
                {
                    const ItemInfo& It = Kv.second;
                    if (It.bHidden || It.Location.X == 0.0f && It.Location.Y == 0.0f && It.Location.Z == 0.0f)
                        continue;
                    if (!ValidWorld(It.Location))
                        continue;
                    const int Cat = FindLootCat(It.DisplayName, It.Name);
                    if (Cat < 0 || Cat >= static_cast<int>(g_Cat.size()))
                        continue;
                    const CatEntry& E = g_Cat[Cat];
                    if (E.Group < 0 || E.Group >= 5)
                        continue;
                    if (((S.Selected[E.Group] >> E.Index) & 1ULL) == 0)
                        continue;
                    const float DistM = GameData.Camera.Location.Distance(It.Location) / 100.0f;
                    if (!std::isfinite(DistM) || DistM < 0.0f || DistM > MaxDistM)
                        continue;
                    List.push_back(Entry{ It.Location, DistM, Cat });
                }
            });

            std::sort(List.begin(), List.end(), [](const Entry& A, const Entry& B) { return A.Dist > B.Dist; });

            const float FontSize = 12.0f * Scale;
            for (const Entry& En : List)
            {
                if (En.Cat < 0 || En.Cat >= static_cast<int>(g_Cat.size()))
                    continue;
                const CatEntry& E = g_Cat[En.Cat];
                const FVector2D Sp = VectorHelper::WorldToScreen(En.Loc);
                if (!SanePoint(Sp, W, H))
                    continue;
                const float Sx = Sp.X;
                const float Sy = Sp.Y;
                const ImU32 C = LootGroupColor(E.Group);

                // 图标：中心在屏幕点上方，名字贴点下方 / Icon: centered above screen point, name below it
                const float IconH = 24.0f * Scale;
                const TexEntry& Tex = GetIcon(E.IconRel);
                float NameTop = Sy;
                if (Tex.Srv != nullptr && Tex.H > 0)
                {
                    const float IconW = IconH * static_cast<float>(Tex.W) / static_cast<float>(Tex.H);
                    Dl->AddImage(reinterpret_cast<ImTextureID>(Tex.Srv),
                        ImVec2(Sx - IconW * 0.5f, Sy - IconH - 2.0f), ImVec2(Sx + IconW * 0.5f, Sy - 2.0f));
                    NameTop = Sy;
                }
                DrawTextOutlined(Dl, Font, E.Name.c_str(), ImVec2(Sx, NameTop), C, FontSize, true);
                if (S.ShowDistance)
                {
                    char Buf[32];
                    std::snprintf(Buf, sizeof(Buf), "%dM", static_cast<int>(En.Dist + 0.5f));
                    DrawTextOutlined(Dl, Font, Buf, ImVec2(Sx, NameTop + FontSize + 1.0f), IM_COL32(235, 235, 235, 235), FontSize - 1.0f, true);
                }
            }
        }

        // 世界透视：死亡盒与空投 / World ESP: death boxes and airdrops
        void DrawWorld(ImDrawList* Dl, ImFont* Font, int W, int H, float Scale)
        {
            const core::WorldSettings& WS = core::Get().World;
            if (!WS.DeathBox.Enabled && !WS.AirDrop.Enabled)
                return;

            struct Entry { FVector Loc; bool IsAir; float Dist; std::vector<PackageItem> Items; };
            std::vector<Entry> List;

            Data::WithPackages([&](const std::unordered_map<uint64_t, PackageInfo>& Packages)
            {
                for (const auto& Kv : Packages)
                {
                    const PackageInfo& P = Kv.second;
                    const bool IsAir = (P.Type == EntityType::AirDrop);
                    const core::WorldTargetSettings& T = IsAir ? WS.AirDrop : WS.DeathBox;
                    if (!T.Enabled)
                        continue;
                    if (!ValidWorld(P.Location))
                        continue;
                    const float DistM = GameData.Camera.Location.Distance(P.Location) / 100.0f;
                    if (!std::isfinite(DistM) || DistM < 0.0f || DistM > static_cast<float>(T.MaxDistance))
                        continue;
                    List.push_back(Entry{ P.Location, IsAir, DistM, P.Items });
                }
            });

            std::sort(List.begin(), List.end(), [](const Entry& A, const Entry& B) { return A.Dist > B.Dist; });

            for (const Entry& En : List)
            {
                const core::WorldTargetSettings& T = En.IsAir ? WS.AirDrop : WS.DeathBox;
                const FVector2D Sp = VectorHelper::WorldToScreen(En.Loc);
                if (!SanePoint(Sp, W, H))
                    continue;
                const float Sx = Sp.X;
                const float Sy = Sp.Y;
                const ImU32 C = Col(T.Color, 0.96f);
                const float Marker = std::clamp(static_cast<float>(T.MarkerSize) * Scale, 16.0f, 140.0f);

                const TexEntry& Tex = GetIcon(std::string("world\\") + (En.IsAir ? "Airdrop.png" : "DeathBox.png"));
                if (Tex.Srv != nullptr && Tex.W > 0 && Tex.H > 0)
                {
                    Dl->AddImage(reinterpret_cast<ImTextureID>(Tex.Srv),
                        ImVec2(Sx - Marker * 0.5f, Sy - Marker * 0.5f),
                        ImVec2(Sx + Marker * 0.5f, Sy + Marker * 0.5f));
                }
                else
                {
                    Dl->AddRectFilled(ImVec2(Sx - Marker * 0.35f, Sy - Marker * 0.35f),
                        ImVec2(Sx + Marker * 0.35f, Sy + Marker * 0.35f), C, 3.0f);
                }

                const float FontSize = std::clamp(static_cast<float>(T.FontSize) * Scale, 9.0f, 34.0f);
                const char* Title = En.IsAir ? "\xE7\xA9\xBA\xE6\x8A\x95\xE8\xA1\xA5\xE7\xBB\x99" : "\xE6\xAD\xBB\xE4\xBA\xA1\xE7\x9B\x92";
                char Buf[128];
                std::snprintf(Buf, sizeof(Buf), "%s  %d m", Title, static_cast<int>(En.Dist + 0.5f));
                ImVec2 Ts = Font != nullptr ? Font->CalcTextSizeA(FontSize, FLT_MAX, 0.0f, Buf) : ImVec2(80.0f, FontSize);
                float Y = Sy + Marker * 0.5f + 2.0f;
                DrawTextOutlined(Dl, Font, Buf, ImVec2(Sx, Y), C, FontSize, true);
                Y += Ts.y + 1.0f;

                if (T.ShowItems && !En.Items.empty())
                {
                    const float ItemSize = std::max(9.0f, FontSize - 2.0f);
                    const float LineH = ItemSize + 2.0f;
                    int Lines = 0;
                    for (const PackageItem& It : En.Items)
                    {
                        if (Lines >= 28)
                            break;
                        if (It.ItemID <= 0 && It.Name.empty())
                            continue;
                        if (It.Name == "fail" || It.Name == "Unknown")
                            continue;
                        std::string Label = It.DisplayName.empty() || It.DisplayName == "Unknown" ? It.Name : It.DisplayName;
                        if (Label.empty() || Label == "fail")
                            continue;
                        const int Cat = FindLootCat(Label, It.Name);
                        ImU32 IC = C;
                        const char* Show = Label.c_str();
                        if (Cat >= 0)
                        {
                            Show = g_Cat[Cat].Name.c_str();
                            IC = LootGroupColor(g_Cat[Cat].Group);
                        }
                        DrawTextOutlined(Dl, Font, Show, ImVec2(Sx, Y), IC, ItemSize, true);
                        Y += LineH;
                        ++Lines;
                    }
                }
            }
        }

        // 车辆透视 / Vehicle ESP
        int VehicleTypeOf(const std::string& Cls, const std::string& Disp)
        {
            std::string S = Cls;
            for (char& C : S)
                if ((unsigned char)C < 0x80)
                    C = static_cast<char>(std::tolower(static_cast<unsigned char>(C)));
            auto Has = [&](const char* Lit) { return S.find(Lit) != std::string::npos; };
            if (Has("mirado_open")) return 5;
            if (Has("mirado")) return 4;
            if (Has("pickup")) return Has("_b") || Has("pickuptruck_b") ? 7 : 6;
            if (Has("rony")) return 8;
            if (Has("buggy")) return 9;
            if (Has("dirtbike")) return 22;   // BP_Dirtbike_C：独立条目，自带名字和图标 / BP_Dirtbike_C: standalone entry with own name and icon
            if (Has("bicycle")) return 23;    // BP_Bicycle_C：已部署自行车，折叠态在物资表 / BP_Bicycle_C: deployed bicycle; folded state in loot table
            if (Has("motorbike")) return 10;
            if (Has("scooter")) return 11;
            if (Has("tuktuk")) return 12;
            if (Has("niva")) return 13;
            if (Has("snowbike")) return 15;
            if (Has("snowmobile")) return 14;
            if (Has("van_") || Has("minibus")) return 16;
            if (Has("brdm")) return 17;
            if (Has("pg117") || Has("boat_pg")) return 18;
            if (Has("aquarail")) return 19;
            if (Has("motorglider")) return 20;
            if (Has("loottruck")) return 21;
            if (Has("uaz_armored")) return vehicle::kVehicleCount - 1; // 装甲吉普走兜底桶，名字用静态表吉普 / Armored jeep goes to fallback bucket; name from static table
            if (Has("dacia")) return 0;
            if (Has("uaz")) return Has("uaz_b") ? 2 : (Has("uaz_c") ? 3 : 1);

            // 兜底：静态表中文车型名 / Fallback: Chinese vehicle name from static table
            if (Disp.find("\xE8\xB6\x85\xE8\xB7\x91") != std::string::npos) return 5; // 超跑 / Sports supercar
            if (Disp.find("\xE8\xB7\x91\xE8\xBD\xA6") != std::string::npos) return 4; // 跑车 / Sports car
            if (Disp.find("\xE6\xB1\xBD\xE8\xBD\xA6") != std::string::npos) return 0; // 汽车 / Car
            if (Disp.find("\xE5\x90\x89\xE6\x99\xAE") != std::string::npos) return 1; // 吉普 / Jeep
            if (Disp.find("\xE7\x9A\xAE\xE5\x8D\xA1") != std::string::npos) return 6; // 皮卡 / Pickup
            if (Disp.find("\xE6\xB2\x99\xE5\x9C\xB0\xE8\xBD\xA6") != std::string::npos) return 9; // 沙地车 / Dune buggy
            if (Disp.find("\xE8\xB6\x8A\xE9\x87\x8E\xE6\x91\xA9\xE6\x89\x98") != std::string::npos) return 22; // 越野摩托 / Dirt bike
            if (Disp.find("\xE8\x87\xAA\xE8\xA1\x8C\xE8\xBD\xA6") != std::string::npos) return 23; // 自行车，折叠态走物资表 / Bicycle; folded state routed via loot table
            if (Disp.find("\xE6\x91\xA9\xE6\x89\x98\xE8\xBD\xA6") != std::string::npos) return 10;
            if (Disp.find("\xE8\xB8\x8F\xE6\x9D\xBF\xE8\xBD\xA6") != std::string::npos) return 11;
            if (Disp.find("\xE9\x9B\xAA\xE5\x9C\xB0\xE6\x91\xA9\xE6\x89\x98") != std::string::npos) return 14;
            if (Disp.find("\xE9\x9B\xAA\xE5\x9C\xB0\xE5\x90\x89\xE6\x99\xAE") != std::string::npos) return 13;
            if (Disp.find("\xE5\x85\xAC\xE4\xBA\xA4\xE8\xBD\xA6") != std::string::npos) return 16;
            if (Disp.find("\xE8\xA3\x85\xE7\x94\xB2\xE8\xBD\xA6") != std::string::npos) return 17;
            if (Disp.find("\xE5\xBF\xAB\xE8\x89\x87") != std::string::npos) return 18;
            if (Disp.find("\xE6\x91\xA9\xE6\x89\x98\xE8\x89\x87") != std::string::npos) return 19;
            if (Disp.find("\xE6\xBB\x91\xE7\xBF\x94\xE6\x9C\xBA") != std::string::npos) return 20;
            if (Disp.find("\xE7\x89\xA9\xE8\xB5\x84\xE8\xBD\xA6") != std::string::npos) return 21;
            // 表外车型统一归入末尾其他载具兜底桶，显示名取静态表中文名 / Unlisted vehicles go to the trailing other-vehicle bucket; display name from static table
            return vehicle::kVehicleCount - 1;
        }

        void DrawVehicles(ImDrawList* Dl, ImFont* Font, int W, int H, float Scale)
        {
            const core::VehicleSettings& VS = core::Get().Vehicle;
            if (VS.Selected == 0 || (!VS.ShowIcon && !VS.ShowText && !VS.ShowDistance))
                return;

            const float VehMaxDistM = static_cast<float>(std::clamp(VS.MaxDistance, 50, 1500));
            struct Entry { FVector Loc; int Type; float Dist; std::string Label; };
            std::vector<Entry> List;

            Data::WithVehicles([&](const std::unordered_map<uint64_t, VehicleInfo>& Vehicles)
            {
                for (const auto& Kv : Vehicles)
                {
                    const VehicleInfo& V = Kv.second;
                    if (!ValidWorld(V.Location))
                        continue;
                    const int Type = VehicleTypeOf(V.ClassName, V.Name);
                    if (Type < 0 || Type >= vehicle::kVehicleCount)
                        continue;
                    if (((VS.Selected >> Type) & 1ULL) == 0)
                        continue;
                    const float DistM = GameData.Camera.Location.Distance(V.Location) / 100.0f;
                    if (!std::isfinite(DistM) || DistM < 0.0f || DistM > VehMaxDistM)
                        continue;
                    std::string Label = vehicle::kVehicles[Type].Name;
                    if (Type == vehicle::kVehicleCount - 1)
                    {
                        // 兜底桶：名字取静态表中文名（食品运输车、电动巴士、BLANC 等） / Fallback bucket: name from static table (food truck, electric bus, BLANC, etc.)
                        if (!V.Name.empty() && V.Name != "Unknown" && V.Name != "fail")
                            Label = V.Name;
                        else if (!V.ClassName.empty() && V.ClassName != "Unknown")
                            Label = V.ClassName;
                    }
                    List.push_back(Entry{ V.Location, Type, DistM, Label });
                }
            });

            std::sort(List.begin(), List.end(), [](const Entry& A, const Entry& B) { return A.Dist > B.Dist; });

            const ImU32 TextC = IM_COL32(235, 240, 245, 242);
            const ImU32 DistC = IM_COL32(150, 215, 245, 242);
            const float FontSize = 12.0f * Scale;

            for (const Entry& En : List)
            {
                const FVector2D Sp = VectorHelper::WorldToScreen(En.Loc);
                if (!SanePoint(Sp, W, H))
                    continue;
                const float Sx = Sp.X;
                const float Sy = Sp.Y;
                const vehicle::Vehicle& Def = vehicle::kVehicles[En.Type];
                const float IconSize = 44.0f * Scale;

                float TextY = Sy;
                if (VS.ShowIcon)
                {
                    const TexEntry& Tex = GetIcon(std::string("world\\") + Def.Icon);
                    if (Tex.Srv != nullptr && Tex.H > 0)
                    {
                        const float Ih = IconSize;
                        const float Iw = Ih * static_cast<float>(Tex.W) / static_cast<float>(Tex.H);
                        Dl->AddImage(reinterpret_cast<ImTextureID>(Tex.Srv),
                            ImVec2(Sx - Iw * 0.5f, Sy - Ih * 0.5f), ImVec2(Sx + Iw * 0.5f, Sy + Ih * 0.5f));
                    }
                    else
                    {
                        Dl->AddRect(ImVec2(Sx - IconSize * 0.4f, Sy - IconSize * 0.4f),
                            ImVec2(Sx + IconSize * 0.4f, Sy + IconSize * 0.4f), TextC, 2.0f, 0, 1.5f);
                    }
                    TextY = Sy + IconSize * 0.5f + 2.0f;
                }

                if (VS.ShowText)
                {
                    DrawTextOutlined(Dl, Font, En.Label.c_str(), ImVec2(Sx, TextY), TextC, FontSize, true);
                    TextY += FontSize + 2.0f;
                }
                if (VS.ShowDistance)
                {
                    char Buf[32];
                    std::snprintf(Buf, sizeof(Buf), "%d m", static_cast<int>(En.Dist + 0.5f));
                    DrawTextOutlined(Dl, Font, Buf, ImVec2(Sx, TextY), DistC, FontSize, true);
                }
            }
        }
    // 世界透视数据诊断：后台线程每 3 秒统计数据量，变化才写日志 / World ESP data diagnosis: background thread counts size every 3s, logs only on change
        void WorldDiagLoop()
        {
            uint64_t LastTick = 0;
            int LastItems = -1, LastVeh = -1, LastBox = -1, LastAir = -1;
            std::string LastPlayerSig;
            while (true)
            {
                Sleep(3000);
                const uint64_t Now = GetTickCount64();
                if (Now - LastTick < 3000)
                    continue;
                LastTick = Now;
                int NI = 0, NV = 0, NB = 0, NA = 0;
                Data::WithItems([&](const std::unordered_map<uint64_t, ItemInfo>& M) { NI = static_cast<int>(M.size()); });
                Data::WithVehicles([&](const std::unordered_map<uint64_t, VehicleInfo>& M) { NV = static_cast<int>(M.size()); });
                Data::WithPackages([&](const std::unordered_map<uint64_t, PackageInfo>& M)
                {
                    for (const auto& Kv : M)
                    {
                        if (Kv.second.Type == EntityType::AirDrop) ++NA;
                        else ++NB;
                    }
                });
                if (NI != LastItems || NV != LastVeh || NB != LastBox || NA != LastAir)
                {
                    LastItems = NI; LastVeh = NV; LastBox = NB; LastAir = NA;
                    const auto DI = Data::GetCacheDroppedItems();
                    const auto DIG = Data::GetCacheDroppedItemGroups();
                    const int NDi = static_cast<int>(DI.size());
                    const int NDig = static_cast<int>(DIG.size());
                    auto CE = Data::GetCacheEntitys();
                    int TC[16] = {};
                    std::string VCls;
                    for (const auto& Kv : CE)
                    {
                        const int T = static_cast<int>(Kv.second.EntityInfo.Type);
                        if (T >= 0 && T < 16) ++TC[T];
                        if (Kv.second.EntityInfo.Type == EntityType::Vehicle && VCls.empty() && !Kv.second.EntityInfo.Name.empty())
                            VCls = Kv.second.EntityInfo.Name;
                    }
                    Data::WithVehicles([&](const std::unordered_map<uint64_t, VehicleInfo>& M)
                    {
                        for (const auto& Kv : M) if (!Kv.second.ClassName.empty() && VCls.empty()) VCls = Kv.second.ClassName;
                    });
                    ui::log::Info("世界透视数据：物资=%d 载具=%d 死亡盒=%d 空投=%d | 掉落物缓存=%d 物品组=%d 实体缓存=%d 玩家=%d 掉落=%d 载具=%d 死亡盒=%d 车辆类名=%s",
                        NI, NV, NB, NA, NDi, NDig, static_cast<int>(CE.size()), TC[1], TC[3], TC[6], TC[13], VCls.c_str());
                    // 车辆明细诊断：类名、静态表名、映射下标、勾选位，组成变化才写一行 / Vehicle detail diagnosis: class, static name, slot, flags; log a line only when composition changes
                    {
                        std::string VKey, VDet;
                        int VN = 0;
                        Data::WithVehicles([&](const std::unordered_map<uint64_t, VehicleInfo>& M)
                        {
                            for (const auto& Kv : M)
                            {
                                const VehicleInfo& V = Kv.second;
                                const int T = VehicleTypeOf(V.ClassName, V.Name);
                                VKey += V.ClassName; VKey += '|'; VKey += V.Name; VKey += '|';
                                VKey += std::to_string(T); VKey += ';';
                                if (VDet.size() < 1200)
                                {
                                    char B[220];
                                    std::snprintf(B, sizeof(B), "[%s | %s -> T%d | %.0fm | sel=%d] ",
                                        V.ClassName.c_str(), V.Name.c_str(), T,
                                        GameData.Camera.Location.Distance(V.Location) / 100.0f,
                                        (T >= 0 && T < vehicle::kVehicleCount) ? static_cast<int>((core::Get().Vehicle.Selected >> T) & 1ULL) : -1);
                                    VDet += B;
                                }
                                ++VN;
                            }
                        });
                        static std::string LastVKey;
                        if (VKey != LastVKey)
                        {
                            LastVKey = VKey;
                            Diag::Line("t=%llu veh n=%d %s", static_cast<unsigned long long>(GetTickCount64()), VN, VDet.c_str());
                        }
                    }
                    {
                        std::string PkgDump;
                        int Shown = 0;
                        Data::WithPackages([&](const std::unordered_map<uint64_t, PackageInfo>& M)
                        {
                            for (const auto& Kv : M)
                            {
                                char PB[160];
                                std::snprintf(PB, sizeof(PB), "%s[%s] i%d x%.0f y%.0f z%.0f; ",
                                    Kv.second.Type == EntityType::AirDrop ? "A" : "D",
                                    Kv.second.ClassName.empty() ? "?" : Kv.second.ClassName.c_str(),
                                    static_cast<int>(Kv.second.Items.size()),
                                    Kv.second.Location.X, Kv.second.Location.Y, Kv.second.Location.Z);
                                PkgDump += PB;
                                if (++Shown >= 10)
                                    break;
                            }
                        });
                        if (!PkgDump.empty())
                            ui::log::Info("世界包明细：%s", PkgDump.c_str());
                    }
                    const GNames::Layout& GL = GNames::L();
                    std::string NSample;
                    for (const auto& Kv : CE)
                    {
                        if (Kv.second.DecodeID <= 0) continue;
                        const std::string Nm = GNames::GetName(Kv.second.DecodeID);
                        if (Nm == "fail" || Nm.empty()) continue;
                        NSample += std::to_string(Kv.second.DecodeID) + ":" + Nm + " ";
                        if (NSample.size() > 220) break;
                    }
                    const auto GLs = Data::GetGNameListsByID();
                    ui::log::Info("GNames 诊断：valid=%d table=0x%llX chunk=0x%X text=0x%X hdr16=%d cm=%d em=%d sample=%s 缓存ID=%d 抽取=%s",
                        GL.Valid, static_cast<unsigned long long>(GL.Table), GL.ChunkSize, GL.TextOffset,
                        GL.Header16 ? 1 : 0, GL.ChunkMode, GL.ElemMode, GL.Sample,
                        static_cast<int>(GLs.size()), NSample.c_str());
                }

                std::string Sig;
                int NP = 0, NDead = 0, NKilled = 0, NPs0 = 0;
                Data::WithPlayers([&](const std::unordered_map<uint64_t, Player>& M)
                {
                    NP = static_cast<int>(M.size());
                    for (const auto& Kv : M)
                    {
                        const Player& P = Kv.second;
                        if (P.IsMe) continue;
                        if (P.bDead || P.State == CharacterState::Dead) ++NDead;
                        if (P.bKilled) ++NKilled;
                        if (P.PlayerState == 0) ++NPs0;
                        char B[160];
                        std::snprintf(B, sizeof(B), "[%s me=%d dead=%d st=%d kill=%d hp=%.0f lgh=%.0f unk=%d ps0=%d cs=%d] ",
                            P.Name.empty() ? "?" : P.Name.c_str(), P.IsMe != 0, P.bDead ? 1 : 0,
                            static_cast<int>(P.State), static_cast<int>(P.bKilled), P.Health, P.LastGoodHealth,
                            P.bHealthUnknown ? 1 : 0, P.PlayerState == 0 ? 1 : 0, static_cast<int>(P.CharacterState));
                        if (Sig.size() < 600) Sig += B;
                    }
                });
                if (Sig != LastPlayerSig)
                {
                    LastPlayerSig = Sig;
                    ui::log::Info("玩家状态：总=%d 死=%d bKilled=%d PS0=%d | %s", NP, NDead, NKilled, NPs0, Sig.c_str());
                }
            }
        }
    }

    void Init(ID3D11Device* Device, ID3D11DeviceContext* Context, const std::wstring& IconsRoot)
    {
        g_Dev = Device;
        g_Ctx = Context;
        g_IconsRoot = IconsRoot;
    }

    void Shutdown()
    {
        for (auto& Kv : g_TexCache)
        {
            if (Kv.second.Srv != nullptr) Kv.second.Srv->Release();
            if (Kv.second.Tex != nullptr) Kv.second.Tex->Release();
        }
        g_TexCache.clear();
        if (g_Wic != nullptr)
        {
            g_Wic->Release();
            g_Wic = nullptr;
        }
        g_Dev = nullptr;
        g_Ctx = nullptr;
        g_IconsRoot.clear();
    }

    void Draw(int W, int H)
    {
        if (W <= 0 || H <= 0)
            return;
        if (!std::isfinite(GameData.Camera.FOV) || GameData.Camera.FOV <= 1.0f || GameData.Camera.FOV >= 179.0f)
            return;
        ImDrawList* Dl = ImGui::GetWindowDrawList();
        ImFont* Font = ImGui::GetFont();
        if (Dl == nullptr || Font == nullptr)
            return;
        // 数据量诊断已移到后台线程，这里只启动一次 / Size diagnosis moved to background thread; started once here
        static bool DiagStarted = false;
        if (!DiagStarted)
        {
            DiagStarted = true;
            std::thread(WorldDiagLoop).detach();
        }
        const float Scale = static_cast<float>(H) / 1080.0f;
        DrawLoot(Dl, Font, W, H, Scale);
        DrawVehicles(Dl, Font, W, H, Scale);
        DrawWorld(Dl, Font, W, H, Scale);
    }

    // 物资、载具目录解析：界面与外部查询共用同一结果与命名 / Shared loot/vehicle catalog resolution; UI and external queries use the same result and naming
    std::string ResolveLootLabel(const std::string& Disp, const std::string& Raw, int* OutGroup)
    {
        const int Cat = FindLootCat(Disp, Raw);
        if (Cat >= 0)
        {
            if (OutGroup)
                *OutGroup = g_Cat[Cat].Group;
            return g_Cat[Cat].Name;
        }
        if (OutGroup)
            *OutGroup = 2;
        if (!Disp.empty() && Disp != "Unknown" && Disp != "fail")
            return Disp;
        if (!Raw.empty() && Raw != "Unknown" && Raw != "fail")
            return Raw;
        return std::string();
    }

    std::string ResolveVehicleLabel(const std::string& ClassName, const std::string& Disp)
    {
        const int Type = VehicleTypeOf(ClassName, Disp);
        if (Type == vehicle::kVehicleCount - 1)
        {
            // 兜底桶：名称取静态表中文名，与界面同口径 / Fallback bucket: name from static table, same basis as the UI
            if (!Disp.empty() && Disp != "Unknown" && Disp != "fail")
                return Disp;
            if (!ClassName.empty() && ClassName != "Unknown" && ClassName != "fail")
                return ClassName;
        }
        if (Type >= 0 && Type < vehicle::kVehicleCount)
            return vehicle::kVehicles[Type].Name;
        if (!Disp.empty() && Disp != "Unknown" && Disp != "fail")
            return Disp;
        return ClassName.empty() || ClassName == "Unknown" ? std::string() : ClassName;
    }

    bool AnyLootSelected()
    {
        const core::LootSettings& S = core::Get().Loot;
        for (int I = 0; I < 5; ++I)
            if (S.Selected[I] != 0)
                return true;
        return false;
    }

    bool IsLootSelected(const std::string& Disp, const std::string& Raw)
    {
        const int Cat = FindLootCat(Disp, Raw);
        if (Cat < 0)
            return false;
        const CatEntry& E = g_Cat[Cat];
        if (E.Group < 0 || E.Group >= 5)
            return false;
        const core::LootSettings& S = core::Get().Loot;
        return ((S.Selected[E.Group] >> E.Index) & 1ULL) != 0;
    }

    bool IsVehicleSelected(const std::string& ClassName, const std::string& Disp)
    {
        const int Type = VehicleTypeOf(ClassName, Disp);
        if (Type < 0 || Type >= vehicle::kVehicleCount)
            return false;
        const core::VehicleSettings& S = core::Get().Vehicle;
        return ((S.Selected >> Type) & 1ULL) != 0;
    }
}