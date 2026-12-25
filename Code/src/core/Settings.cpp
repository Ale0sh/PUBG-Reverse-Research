#include "Settings.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace
{
    core::Settings g_Settings;
    std::wstring g_Path;
    bool g_Dirty = false;
    float g_SaveTimer = 0.0f;

    void Trim(std::string& S)
    {
        size_t B = 0;
        while (B < S.size() && (S[B] == ' ' || S[B] == '\t' || S[B] == '\r' || S[B] == '\n'))
            ++B;
        size_t E = S.size();
        while (E > B && (S[E - 1] == ' ' || S[E - 1] == '\t' || S[E - 1] == '\r' || S[E - 1] == '\n'))
            --E;
        S = S.substr(B, E - B);
    }

    bool ParseBool(const std::string& V)
    {
        return V == "1" || V == "true" || V == "True";
    }

    void ParseColor(const std::string& V, float Out[3])
    {
        int R = 0, G = 0, B = 0;
        const char* P = V.c_str();
        char* End = nullptr;
        R = static_cast<int>(std::strtol(P, &End, 10));
        if (End == P || *End != ',')
            return;
        P = End + 1;
        G = static_cast<int>(std::strtol(P, &End, 10));
        if (End == P || *End != ',')
            return;
        P = End + 1;
        B = static_cast<int>(std::strtol(P, &End, 10));
        if (End == P)
            return;
        {
            Out[0] = static_cast<float>(R < 0 ? 0 : (R > 255 ? 255 : R)) / 255.0f;
            Out[1] = static_cast<float>(G < 0 ? 0 : (G > 255 ? 255 : G)) / 255.0f;
            Out[2] = static_cast<float>(B < 0 ? 0 : (B > 255 ? 255 : B)) / 255.0f;
        }
    }

    bool ParseMask(const std::string& V, uint64_t& Out)
    {
        if (V.empty())
            return false;
        char* End = nullptr;
        const unsigned long long X = _strtoui64(V.c_str(), &End, 16);
        if (End == V.c_str() || (End != nullptr && *End != 0))
            return false;
        Out = static_cast<uint64_t>(X);
        return true;
    }

    void WriteColor(std::string& Out, const char* Key, const float C[3])
    {
        char Buf[64];
        std::snprintf(Buf, sizeof(Buf), "%s=%d,%d,%d\n", Key,
            static_cast<int>(C[0] * 255.0f + 0.5f),
            static_cast<int>(C[1] * 255.0f + 0.5f),
            static_cast<int>(C[2] * 255.0f + 0.5f));
        Out += Buf;
    }

    void Load()
    {
        g_Settings = core::Settings();
        if (g_Path.empty())
            return;
        FILE* Fp = nullptr;
        if (_wfopen_s(&Fp, g_Path.c_str(), L"rb") != 0 || Fp == nullptr)
            return;
        char Line[256];
        while (std::fgets(Line, sizeof(Line), Fp) != nullptr)
        {
            std::string S(Line);
            const size_t Eq = S.find('=');
            if (Eq == std::string::npos)
                continue;
            std::string Key = S.substr(0, Eq);
            std::string Val = S.substr(Eq + 1);
            Trim(Key);
            Trim(Val);
            core::EspSettings& E = g_Settings.Esp;
            if (Key == "esp.box") E.Box = ParseBool(Val);
            else if (Key == "esp.skeleton") E.Skeleton = ParseBool(Val);
            else if (Key == "esp.name") E.Name = ParseBool(Val);
            else if (Key == "esp.health") E.Health = ParseBool(Val);
            else if (Key == "esp.distance") E.Distance = ParseBool(Val);
            else if (Key == "esp.weapon") E.Weapon = ParseBool(Val);
            else if (Key == "esp.teammates") E.Teammates = ParseBool(Val);
		else if (Key == "esp.ai_white") E.AiWhite = ParseBool(Val);
            else if (Key == "esp.team_color") ParseColor(Val, E.TeamColor);
            else if (Key == "esp.box_color") ParseColor(Val, E.BoxColor);
            else if (Key == "esp.skeleton_color") ParseColor(Val, E.SkeletonColor);
            else if (Key == "esp.name_color") ParseColor(Val, E.NameColor);
            else if (Key == "esp.health_color") ParseColor(Val, E.HealthColor);
            else if (Key == "esp.distance_color") ParseColor(Val, E.DistanceColor);
            else if (Key == "esp.weapon_color") ParseColor(Val, E.WeaponColor);
            else if (Key == "esp.name_size") { const int V = std::atoi(Val.c_str()); if (V >= 8 && V <= 28) E.NameSize = V; }
            else if (Key == "esp.distance_size") { const int V = std::atoi(Val.c_str()); if (V >= 8 && V <= 28) E.DistanceSize = V; }
            else if (Key == "esp.weapon_size") { const int V = std::atoi(Val.c_str()); if (V >= 8 && V <= 28) E.WeaponSize = V; }
            else if (Key == "esp.aimed") E.Aimed = ParseBool(Val);
            else if (Key == "esp.aimed_color") ParseColor(Val, E.AimedColor);
            else if (Key == "esp.aimed_width") { const int V = std::atoi(Val.c_str()); if (V >= 1 && V <= 5) E.AimedWidth = V; }
            else if (Key == "esp.skeleton_width") { const int V = std::atoi(Val.c_str()); if (V >= 1 && V <= 5) E.SkeletonWidth = V; }
            else if (Key == "esp.health_width") { const int V = std::atoi(Val.c_str()); if (V >= 1 && V <= 8) E.HealthWidth = V; }
            else if (Key == "esp.max_distance") { const int V = std::atoi(Val.c_str()); if (V >= 0 && V <= 1500) E.MaxDistance = V; }
            core::WorldTargetSettings& D = g_Settings.World.DeathBox;
            core::WorldTargetSettings& A = g_Settings.World.AirDrop;
            core::LootSettings& L = g_Settings.Loot;
            core::VehicleSettings& Vh = g_Settings.Vehicle;
            if (Key == "vehicle.show_distance") Vh.ShowDistance = ParseBool(Val);
            else if (Key == "vehicle.show_icon") Vh.ShowIcon = ParseBool(Val);
            else if (Key == "vehicle.show_text") Vh.ShowText = ParseBool(Val);
            else if (Key == "vehicle.max_distance") { const int V = std::atoi(Val.c_str()); if (V >= 50 && V <= 1500) Vh.MaxDistance = V; }
            else if (Key == "vehicle.selected") ParseMask(Val, Vh.Selected);
            if (Key == "loot.preview") L.Preview = ParseBool(Val);
            else if (Key == "loot.show_distance") L.ShowDistance = ParseBool(Val);
            else if (Key == "loot.max_distance") { const int Dv = std::atoi(Val.c_str()); if (Dv >= 50 && Dv <= 1500) L.MaxDistance = Dv; }
            else if (Key == "loot.self_need") L.SelfNeed = ParseBool(Val);
            else if (Key == "loot.guns") ParseMask(Val, L.Selected[0]);
            else if (Key == "loot.attach") ParseMask(Val, L.Selected[1]);
            else if (Key == "loot.supplies") ParseMask(Val, L.Selected[2]);
            else if (Key == "loot.melee") ParseMask(Val, L.Selected[3]);
            else if (Key == "loot.special") ParseMask(Val, L.Selected[4]);
            if (Key == "world.deathbox.enable") D.Enabled = ParseBool(Val);
            else if (Key == "world.airdrop.enable") A.Enabled = ParseBool(Val);
            else if (Key == "world.deathbox_show_items") D.ShowItems = ParseBool(Val);
            else if (Key == "world.airdrop_show_items") A.ShowItems = ParseBool(Val);
            else if (Key == "world.deathbox_color") ParseColor(Val, D.Color);
            else if (Key == "world.airdrop_color") ParseColor(Val, A.Color);
            else if (Key == "world.deathbox_font_size") { const int V = std::atoi(Val.c_str()); if (V >= 8 && V <= 28) D.FontSize = V; }
            else if (Key == "world.airdrop_font_size") { const int V = std::atoi(Val.c_str()); if (V >= 8 && V <= 28) A.FontSize = V; }
            else if (Key == "world.deathbox_size") { const int V = std::atoi(Val.c_str()); if (V >= 20 && V <= 80) D.MarkerSize = V; }
            else if (Key == "world.airdrop_size") { const int V = std::atoi(Val.c_str()); if (V >= 20 && V <= 80) A.MarkerSize = V; }
            else if (Key == "world.deathbox_max_distance") { const int V = std::atoi(Val.c_str()); if (V >= 0 && V <= 1500) D.MaxDistance = V; }
            else if (Key == "world.airdrop_max_distance") { const int V = std::atoi(Val.c_str()); if (V >= 0 && V <= 1500) A.MaxDistance = V; }
        }
        std::fclose(Fp);
        // 车辆表尾部新增越野摩托、自行车与兜底桶；旧版全选位图（22/23/24 项全 1）升级为 25 位全选，自定义勾选保持不变 / Legacy select-all bitmasks (22/23/24 items) upgrade to 25 bits; custom masks stay untouched
        {
            const uint64_t Sel = g_Settings.Vehicle.Selected;
            if (Sel == 0x3FFFFFULL || Sel == 0x7FFFFFULL || Sel == 0xFFFFFFULL)
                g_Settings.Vehicle.Selected = 0x1FFFFFFULL;
        }
    }

    void Save()
    {
        if (g_Path.empty())
            return;
        const core::EspSettings& E = g_Settings.Esp;
        std::string Out = "[esp]\n";
        Out += std::string("esp.box=") + (E.Box ? "1\n" : "0\n");
        Out += std::string("esp.skeleton=") + (E.Skeleton ? "1\n" : "0\n");
        Out += std::string("esp.name=") + (E.Name ? "1\n" : "0\n");
        Out += std::string("esp.health=") + (E.Health ? "1\n" : "0\n");
        Out += std::string("esp.distance=") + (E.Distance ? "1\n" : "0\n");
        Out += std::string("esp.weapon=") + (E.Weapon ? "1\n" : "0\n");
        Out += std::string("esp.teammates=") + (E.Teammates ? "1\n" : "0\n");
        Out += std::string("esp.ai_white=") + (E.AiWhite ? "1\n" : "0\n");
        WriteColor(Out, "esp.team_color", E.TeamColor);
        WriteColor(Out, "esp.box_color", E.BoxColor);
        WriteColor(Out, "esp.skeleton_color", E.SkeletonColor);
        WriteColor(Out, "esp.name_color", E.NameColor);
        WriteColor(Out, "esp.health_color", E.HealthColor);
        WriteColor(Out, "esp.distance_color", E.DistanceColor);
        WriteColor(Out, "esp.weapon_color", E.WeaponColor);
        char Buf[64];
        std::snprintf(Buf, sizeof(Buf), "esp.skeleton_width=%d\n", E.SkeletonWidth);
        Out += Buf;
        std::snprintf(Buf, sizeof(Buf), "esp.health_width=%d\n", E.HealthWidth);
        Out += Buf;
        std::snprintf(Buf, sizeof(Buf), "esp.name_size=%d\n", E.NameSize);
        Out += Buf;
        std::snprintf(Buf, sizeof(Buf), "esp.distance_size=%d\n", E.DistanceSize);
        Out += Buf;
        std::snprintf(Buf, sizeof(Buf), "esp.weapon_size=%d\n", E.WeaponSize);
        Out += Buf;
        Out += std::string("esp.aimed=") + (E.Aimed ? "1\n" : "0\n");
        WriteColor(Out, "esp.aimed_color", E.AimedColor);
        std::snprintf(Buf, sizeof(Buf), "esp.aimed_width=%d\n", E.AimedWidth);
        Out += Buf;
        std::snprintf(Buf, sizeof(Buf), "esp.max_distance=%d\n", E.MaxDistance);
        Out += Buf;
        const core::WorldTargetSettings& D = g_Settings.World.DeathBox;
        const core::WorldTargetSettings& A = g_Settings.World.AirDrop;
        Out += "[world]\n";
        Out += std::string("world.deathbox.enable=") + (D.Enabled ? "1\n" : "0\n");
        Out += std::string("world.deathbox_show_items=") + (D.ShowItems ? "1\n" : "0\n");
        WriteColor(Out, "world.deathbox_color", D.Color);
        std::snprintf(Buf, sizeof(Buf), "world.deathbox_font_size=%d\n", D.FontSize);
        Out += Buf;
        std::snprintf(Buf, sizeof(Buf), "world.deathbox_size=%d\n", D.MarkerSize);
        Out += Buf;
        std::snprintf(Buf, sizeof(Buf), "world.deathbox_max_distance=%d\n", D.MaxDistance);
        Out += Buf;
        Out += std::string("world.airdrop.enable=") + (A.Enabled ? "1\n" : "0\n");
        Out += std::string("world.airdrop_show_items=") + (A.ShowItems ? "1\n" : "0\n");
        WriteColor(Out, "world.airdrop_color", A.Color);
        std::snprintf(Buf, sizeof(Buf), "world.airdrop_font_size=%d\n", A.FontSize);
        Out += Buf;
        std::snprintf(Buf, sizeof(Buf), "world.airdrop_size=%d\n", A.MarkerSize);
        Out += Buf;
        std::snprintf(Buf, sizeof(Buf), "world.airdrop_max_distance=%d\n", A.MaxDistance);
        Out += Buf;
        const core::LootSettings& L = g_Settings.Loot;
        Out += "[loot]\n";
        Out += std::string("loot.preview=") + (L.Preview ? "1\n" : "0\n");
        Out += std::string("loot.show_distance=") + (L.ShowDistance ? "1\n" : "0\n");
        std::snprintf(Buf, sizeof(Buf), "loot.max_distance=%d\n", L.MaxDistance);
        Out += Buf;
        Out += std::string("loot.self_need=") + (L.SelfNeed ? "1\n" : "0\n");
        std::snprintf(Buf, sizeof(Buf), "loot.guns=%016llX\n", static_cast<unsigned long long>(L.Selected[0]));
        Out += Buf;
        std::snprintf(Buf, sizeof(Buf), "loot.attach=%016llX\n", static_cast<unsigned long long>(L.Selected[1]));
        Out += Buf;
        std::snprintf(Buf, sizeof(Buf), "loot.supplies=%016llX\n", static_cast<unsigned long long>(L.Selected[2]));
        Out += Buf;
        std::snprintf(Buf, sizeof(Buf), "loot.melee=%016llX\n", static_cast<unsigned long long>(L.Selected[3]));
        Out += Buf;
        std::snprintf(Buf, sizeof(Buf), "loot.special=%016llX\n", static_cast<unsigned long long>(L.Selected[4]));
        Out += Buf;
        const core::VehicleSettings& Vh = g_Settings.Vehicle;
        Out += "[vehicle]\n";
        Out += std::string("vehicle.show_distance=") + (Vh.ShowDistance ? "1\n" : "0\n");
        Out += std::string("vehicle.show_icon=") + (Vh.ShowIcon ? "1\n" : "0\n");
        Out += std::string("vehicle.show_text=") + (Vh.ShowText ? "1\n" : "0\n");
        std::snprintf(Buf, sizeof(Buf), "vehicle.max_distance=%d\n", Vh.MaxDistance);
        Out += Buf;
        std::snprintf(Buf, sizeof(Buf), "vehicle.selected=%016llX\n", static_cast<unsigned long long>(Vh.Selected));
        Out += Buf;
        FILE* Fp = nullptr;
        if (_wfopen_s(&Fp, g_Path.c_str(), L"wb") != 0 || Fp == nullptr)
            return;
        std::fwrite(Out.data(), 1, Out.size(), Fp);
        std::fclose(Fp);
    }
}

core::Settings& core::Get()
{
    return g_Settings;
}

void core::Init(const wchar_t* Dir)
{
    g_Path = Dir;
    if (!g_Path.empty() && g_Path.back() != L'\\' && g_Path.back() != L'/')
        g_Path.push_back(L'\\');
    g_Path += L"settings.ini";
    Load();
    g_Dirty = false;
    g_SaveTimer = 0.0f;
}

void core::MarkDirty()
{
    g_Dirty = true;
    g_SaveTimer = 0.0f;
}

void core::Tick(float Dt)
{
    if (!g_Dirty)
        return;
    g_SaveTimer += Dt;
    if (g_SaveTimer >= 0.25f)
    {
        Save();
        g_Dirty = false;
        g_SaveTimer = 0.0f;
    }
}

void core::Flush()
{
    if (g_Dirty)
    {
        Save();
        g_Dirty = false;
        g_SaveTimer = 0.0f;
    }
}