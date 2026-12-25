#pragma once

// 车辆透视页静态数据：仅收录原版实装车辆，图标取自本地原版默认外观图 / Vehicle page static data: base-game vehicles only, icons from local base-game renders

namespace ui::vehicle
{
    struct Vehicle
    {
        const char* Name;
        const char* Tag;
        const char* Icon;   // 图标相对路径 / Icon relative path
    };

    inline const Vehicle kVehicles[] = {
        // 陆地载具 / Ground vehicles
        { "达契亚 Dacia",           "陆地载具", "vehicles/icons/dacia.png" },
        { "吉普 UAZ A",             "陆地载具", "vehicles/icons/uaz_a.png" },
        { "吉普 UAZ B",             "陆地载具", "vehicles/icons/uaz_b.png" },
        { "吉普 UAZ C",             "陆地载具", "vehicles/icons/uaz_c.png" },
        { "跑车 Mirado",            "陆地载具", "vehicles/icons/mirado.png" },
        { "敞篷跑车 Mirado",        "陆地载具", "vehicles/icons/mirado_open.png" },
        { "皮卡 Pickup A",          "陆地载具", "vehicles/icons/pickup_a.png" },
        { "皮卡 Pickup B",          "陆地载具", "vehicles/icons/pickup_b.png" },
        { "皮卡 Rony",              "陆地载具", "vehicles/icons/rony.png" },
        { "沙滩车 Buggy",           "陆地载具", "vehicles/icons/buggy.png" },
        { "摩托车 Motorbike",       "陆地载具", "vehicles/icons/motorbike.png" },
        { "踏板车 Scooter",         "陆地载具", "vehicles/icons/scooter.png" },
        { "三轮车 TukTuk",          "陆地载具", "vehicles/icons/tuktuk.png" },
        { "雪地吉普 Lada Niva",     "陆地载具", "vehicles/icons/niva.png" },
        { "雪地摩托 Snowmobile",    "陆地载具", "vehicles/icons/snowmobile.png" },
        { "雪地摩托 Snowbike",      "陆地载具", "vehicles/icons/snowbike.png" },
        { "面包车 Minibus",         "陆地载具", "vehicles/icons/van.png" },
        { "装甲车 BRDM-2",          "陆地载具", "vehicles/icons/brdm.png" },

        // 水上载具 / Watercraft
        { "快艇 PG-117",            "水上载具", "vehicles/icons/boat.png" },
        { "摩托艇 AquaRail",        "水上载具", "vehicles/icons/aquarail.png" },

        // 空中与特殊载具 / Air and special vehicles
        { "动力滑翔机 Motor Glider", "空中载具", "vehicles/icons/motorglider.png" },
        { "物资车 Loot Truck",      "特殊载具", "vehicles/icons/loot_truck.png" },

        // 后续新增追加在末尾，下标不变，旧位图仍可对号 / New entries append at the end so bit positions stay stable
        { "越野摩托 Dirtbike",      "陆地载具", "vehicles/icons/dirtbike.png" },     // 越野摩托 / Dirt bike
        { "自行车 Bicycle",         "陆地载具", "vehicles/icons/bicycle.png" },      // 自行车 / Bicycle
        { "其他载具 Others",        "其他载具", "vehicles/icons/other.png" },       // 表外车型统一归此桶，须保持在表尾，名称取静态表中文名 / Catch-all bucket for other vehicles, kept last; name from the static table
    };

    inline constexpr int kVehicleCount = static_cast<int>(sizeof(kVehicles) / sizeof(kVehicles[0]));
}