#pragma once

#include <cstdint>

namespace core
{
    // 人物透视设置（默认关闭，改动自动写盘） / Player ESP settings (off by default, autosaved)
    struct EspSettings
    {
        bool Box = false;
        bool Skeleton = false;
        bool Name = false;
        bool Health = false;
        bool Distance = false;
        bool Weapon = false;
        bool Teammates = false;
        bool AiWhite = false;
        float TeamColor[3] = { 0.25f, 0.90f, 0.45f };
        float BoxColor[3] = { 0.84f, 0.80f, 0.70f };
        float SkeletonColor[3] = { 0.702f, 0.349f, 1.0f };
        float NameColor[3] = { 0.0f, 0.835f, 0.953f };
        float HealthColor[3] = { 0.922f, 0.235f, 0.235f };
        float DistanceColor[3] = { 0.0f, 0.349f, 0.925f };
        float WeaponColor[3] = { 0.976f, 0.0f, 0.463f };
        int SkeletonWidth = 2;
        int HealthWidth = 3;
        int NameSize = 12;
        int DistanceSize = 12;
        int WeaponSize = 12;
        bool Aimed = false;
        float AimedColor[3] = { 0.882f, 0.0f, 0.0f };
        int AimedWidth = 2;
        int MaxDistance = 1000;
    };

    // 世界透视单个目标（死亡盒 / 空投） / World ESP target (death box / airdrop)
    struct WorldTargetSettings
    {
        bool Enabled = false;
        bool ShowItems = false;
        float Color[3] = { 0.84f, 0.80f, 0.70f };
        int FontSize = 14;
        int MarkerSize = 46;
        int MaxDistance = 500;
    };

    struct WorldSettings
    {
        WorldTargetSettings DeathBox;
        WorldTargetSettings AirDrop;
        WorldSettings()
        {
            AirDrop.Color[0] = 0.92f;
            AirDrop.Color[1] = 0.52f;
            AirDrop.Color[2] = 0.32f;
            AirDrop.MarkerSize = 50;
            AirDrop.MaxDistance = 1000;
        }
    };

    // 物资透视设置：五个分栏勾选位图与两个开关 / Loot ESP settings: five tab bitmasks and two switches
    struct LootSettings
    {
        bool Preview = false;
        bool ShowDistance = false;
        bool SelfNeed = false;		// 自身需要：勾选后按背包+装备链已有物品排除地面物资 / Self-need: filter out ground loot already carried
        int MaxDistance = 1000;
        uint64_t Selected[5] = { 0, 0, 0, 0, 0 };
    };

    // 车辆透视设置：三个显示开关与车辆勾选位图 / Vehicle ESP settings: three switches and a vehicle bitmask
    struct VehicleSettings
    {
        bool ShowDistance = false;
        bool ShowIcon = false;
        bool ShowText = false;
        int MaxDistance = 1000;
        uint64_t Selected = 0;
    };

    struct Settings
    {
        EspSettings Esp;
        WorldSettings World;
        LootSettings Loot;
        VehicleSettings Vehicle;
    };

    Settings& Get();
    // 保存于 exe 同目录 settings.ini / Stored in settings.ini beside the exe
    void Init(const wchar_t* Dir);
    void MarkDirty();
    void Tick(float Dt);
    void Flush();
}