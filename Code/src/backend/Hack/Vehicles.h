#pragma once
#include <DMALibrary/Memory/Memory.h>
#include <Common/Data.h>
#include <Common/Entitys.h>
#include <Utils/Utils.h>
#include <Hack/GNames.h>
#include <Hack/Decrypt.h>
#include <cmath>
#include <vector>

class Vehicles
{
public:
    static void Update()
    {
        auto hScatter = mem.CreateScatterHandle();
        while (true)
        {
            if (GameData.Scene != Scene::Gaming)
            {
                Data::SetVehicles({});
                Data::SetVehiclWheels({});
                Data::SetPackages({});
                Sleep(GameData.ThreadSleep);
                continue;
            }

            // 载具（4 轮指针链）与包裹（空投/死亡物资盒，5 轮指针链）互不依赖，同层读合并为一次 scatter：9 次往返压到 5 次 / Vehicles (4 hops) and packages (airdrop/death crate, 5 hops) are independent; per-layer reads merged into one scatter, 9 round trips to 5
            {
                std::unordered_map<uint64_t, VehicleInfo> Vehicles = Data::GetCacheVehicles();
                std::unordered_map<uint64_t, VehicleWheelInfo> VehicleWheels = {};
                std::unordered_map<uint64_t, PackageInfo> CachePackages = Data::GetCachePackages();
                const std::unordered_map<uint64_t, PackageInfo> OldPackages = Data::GetPackages();
                auto SafePtr = [](uint64_t Raw) -> uint64_t
                {
                    if (Offset::IsValidPtr(Raw))
                        return Raw;
                    const uint64_t Dec = Decrypt::Ptr(Raw);
                    return Offset::IsValidPtr(Dec) ? Dec : 0;
                };

                // 位置单独缓冲：某一轮 DMA 抖动读失败时不会把盒子位置清零 / Location buffered separately: a flaky DMA read on one pass does not zero the crate location
                std::unordered_map<uint64_t, FVector> NewLocs;
                NewLocs.reserve(CachePackages.size() * 2 + 1);
                for (auto& Item : CachePackages)
                    NewLocs.emplace(Item.first, FVector{});

                // Round 1：载具 Entity -> RootComponent/VehicleMovement；包裹 Entity -> DroppedItemGroup/ItemPackageItems/ItemCount/RootComponent / Round 1: vehicle Entity to RootComponent/VehicleMovement; package Entity to group/items/count/RootComponent
                for (auto& Item : Vehicles)
                {
                    VehicleInfo& Vehicle = Item.second;
                    mem.AddScatterRead(hScatter, Vehicle.Entity + GameData.Offset["RootComponent"], (uint64_t*)&Vehicle.RootComponent);
                    mem.AddScatterRead(hScatter, Vehicle.Entity + GameData.Offset["VehicleMovement"], (uint64_t*)&Vehicle.VehicleMovement);
                }
                for (auto& Item : CachePackages)
                {
                    PackageInfo& Package = Item.second;
                    auto OldIt = OldPackages.find(Item.first);
                    if (OldIt != OldPackages.end())
                        Package.Location = OldIt->second.Location;
                    Package.Items.clear();
                    mem.AddScatterRead(hScatter, Package.Entity + GameData.Offset["DroppedItemGroup"], (uint64_t*)&Package.pDroppedItemGroup);
                    mem.AddScatterRead(hScatter, Package.Entity + GameData.Offset["ItemPackageItems"], (uint64_t*)&Package.pItemArray);
                    mem.AddScatterRead(hScatter, Package.Entity + GameData.Offset["ItemPackageItems"] + 0x8, (int*)&Package.ItemCount);
                    mem.AddScatterRead(hScatter, Package.Entity + GameData.Offset["RootComponent"], (uint64_t*)&Package.RootComponent);
                }
                mem.ExecuteReadScatter(hScatter);

                // Round 2：载具解密 RootComponent 并读 Location/pWheels/WheelsCount；包裹 SafePtr 读 DroppedItemGroup 并展开物品槽位 / Round 2: decrypt vehicle RootComponent and read Location/wheel pointer/count; package SafePtr reads group and expands slots
                for (auto& Item : Vehicles)
                {
                    VehicleInfo& Vehicle = Item.second;
                    Vehicle.RootComponent = Decrypt::Ptr(Vehicle.RootComponent);
                    mem.AddScatterRead(hScatter, Vehicle.RootComponent + GameData.Offset["ComponentLocation"], (FVector*)&Vehicle.Location);
                    mem.AddScatterRead(hScatter, Vehicle.VehicleMovement + GameData.Offset["Wheels"], (uint64_t*)&Vehicle.pWheels);
                    mem.AddScatterRead(hScatter, Vehicle.VehicleMovement + GameData.Offset["Wheels"] + 0x8, (int*)&Vehicle.WheelsCount);
                }
                for (auto& Item : CachePackages)
                {
                    PackageInfo& Package = Item.second;
                    Package.pDroppedItemGroup = SafePtr(Package.pDroppedItemGroup);
                    Package.RootComponent = SafePtr(Package.RootComponent);
                    Package.pItemArray = SafePtr(Package.pItemArray);

                    if (Offset::IsValidPtr(Package.pDroppedItemGroup))
                        mem.AddScatterRead(hScatter, Package.pDroppedItemGroup, (uint64_t*)&Package.DroppedItemGroup);

                    if (Package.ItemCount <= 0 || Package.ItemCount > 100)
                        continue;
                    if (Package.pItemArray == 0)
                        continue;
                    Package.Items.reserve(Package.ItemCount);
                    for (int i = 0; i < Package.ItemCount; i++)
                    {
                        PackageItem Item;
                        Item.pItem = Package.pItemArray + static_cast<uint64_t>(i) * 0x8;
                        Package.Items.push_back(Item);
                    }
                }
                mem.ExecuteReadScatter(hScatter);

                // Round 3：载具投影/距离与车轮指针；包裹坐标与每个物品对象指针 / Round 3: vehicle projection/distance and wheel pointer; package coordinates and per-item object pointer
                for (auto& Item : Vehicles)
                {
                    VehicleInfo& Vehicle = Item.second;
                    Vehicle.ScreenLocation = VectorHelper::WorldToScreen(Vehicle.Location);
                    Vehicle.Distance = GameData.Camera.Location.Distance(Vehicle.Location) / 100.0f;

                    if (Vehicle.WheelsCount == 4)
                    {
                        Vehicle.Wheels.clear();
                        for (size_t i = 0; i < Vehicle.WheelsCount; i++)
                        {
                            VehicleWheelInfo WheelInfo;
                            WheelInfo.pWheel = Vehicle.pWheels + (i * 8);
                            Vehicle.Wheels.emplace_back(WheelInfo);
                        }

                        for (auto& Wheel : Vehicle.Wheels)
                        {
                            mem.AddScatterRead(hScatter, Wheel.pWheel, (uint64_t*)&Wheel.Wheel);
                        }
                    }
                }
                for (auto& Item : CachePackages)
                {
                    PackageInfo& Package = Item.second;
                    Package.DroppedItemGroup = SafePtr(Package.DroppedItemGroup);
                    // 空投箱组件指针在 Actor+0x270；死亡盒无该组件时退回 RootComponent / Airdrop component pointer is Actor+0x270; death crate falls back to RootComponent when absent
                    if (!Offset::IsValidPtr(Package.DroppedItemGroup))
                        Package.DroppedItemGroup = Package.RootComponent;

                    if (Offset::IsValidPtr(Package.DroppedItemGroup))
                        mem.AddScatterRead(hScatter, Package.DroppedItemGroup + GameData.Offset["ComponentLocation"], (FVector*)&NewLocs[Item.first]);

                    for (PackageItem& Pi : Package.Items)
                        mem.AddScatterRead(hScatter, Pi.pItem, (uint64_t*)&Pi.Item);
                }
                mem.ExecuteReadScatter(hScatter);

                // Round 4：载具车轮字段（Location/DampingRate/ShapeRadius）；包裹坐标校验与每个物品的 ItemTable 指针 / Round 4: vehicle wheel fields Location/DampingRate/ShapeRadius; package validation and per-item ItemTable pointer
                for (auto& Item : Vehicles)
                {
                    VehicleInfo& Vehicle = Item.second;
                    if (Vehicle.WheelsCount != 4) continue;

                    for (auto& Wheel : Vehicle.Wheels)
                    {
                        mem.AddScatterRead(hScatter, Wheel.Wheel + GameData.Offset["WheelLocation"], (FVector*)&Wheel.Location);
                        mem.AddScatterRead(hScatter, Wheel.Wheel + GameData.Offset["DampingRate"], &Wheel.DampingRate);
                        mem.AddScatterRead(hScatter, Wheel.Wheel + GameData.Offset["ShapeRadius"], &Wheel.ShapeRadius);
                    }
                }
                for (auto& Item : CachePackages)
                {
                    PackageInfo& Package = Item.second;
                    const FVector& NL = NewLocs[Item.first];
                    if (std::isfinite(NL.X) && std::isfinite(NL.Y) && std::isfinite(NL.Z)
                        && (NL.X != 0.0f || NL.Y != 0.0f || NL.Z != 0.0f))
                        Package.Location = NL;

                    for (PackageItem& Pi : Package.Items)
                    {
                        Pi.Item = SafePtr(Pi.Item);
                        if (Pi.Item != 0)
                            mem.AddScatterRead(hScatter, Pi.Item + GameData.Offset["ItemTable"], (uint64_t*)&Pi.ItemTable);
                    }
                }
                mem.ExecuteReadScatter(hScatter);

                // 载具收尾：轮胎状态、坐标与发布（Round 4 结果已回） / Vehicle finalize: wheel state, location and publish (Round 4 results available)
                for (auto& Item : Vehicles)
                {
                    VehicleInfo& Vehicle = Item.second;
                    if (Vehicle.WheelsCount != 4) continue;

                    for (auto& Wheel : Vehicle.Wheels)
                    {
                        if (Wheel.DampingRate > 2.f || Wheel.DampingRate == 0.1f || Wheel.DampingRate == 0.0f)
                        {
                            Wheel.State = WheelState::FlatTire;
                            Vehicle.FlatTireCount += 1;
                        }

                        Wheel.Vehicle = Vehicle.Entity;
                        Wheel.Distance = GameData.Camera.Location.Distance(Wheel.Location) / 100.f;
                        Wheel.ScreenLocation = VectorHelper::WorldToScreen(Wheel.Location);
                        VehicleWheels[Wheel.Wheel] = Wheel;
                    }
                }
                Data::SetVehicles(Vehicles);
                Data::SetVehiclWheels(VehicleWheels);

                // Round 5：包裹物品 ItemTable -> ItemID / Round 5: package item ItemTable to ItemID
                for (auto& Item : CachePackages)
                {
                    for (PackageItem& Pi : Item.second.Items)
                    {
                        Pi.ItemTable = SafePtr(Pi.ItemTable);
                        if (Pi.ItemTable != 0)
                            mem.AddScatterRead(hScatter, Pi.ItemTable + GameData.Offset["ItemID"], (int*)&Pi.ItemID);
                    }
                }
                mem.ExecuteReadScatter(hScatter);

                // 名字批量补：所有物品 ItemID 合并为 3 次 scatter 读 GNames，不再每件 4 次串行 DMA 单读 / Batch name lookup: all item IDs merged into 3 scatter GNames reads instead of 4 serial DMA reads per item
                std::vector<int> ItemNameIDs;
                ItemNameIDs.reserve(64);
                for (auto& Item : CachePackages)
                    for (PackageItem& Pi : Item.second.Items)
                        if (Pi.ItemID > 0)
                            ItemNameIDs.push_back(Pi.ItemID);
                if (!ItemNameIDs.empty())
                    GNames::WarmNames(ItemNameIDs, hScatter);

                for (auto& Item : CachePackages)
                {
                    PackageInfo& Package = Item.second;
                    for (PackageItem& Pi : Package.Items)
                    {
                        if (Pi.ItemID <= 0)
                            continue;
                        // 只走缓存；本轮没补出的名字留到下一轮，避免卡住整个循环 / Cache-only; unresolved names defer to next pass to avoid blocking the loop
                        EntityInfo ItemInfo = Data::GetGNameListsByIDItem(Pi.ItemID);
                        if (ItemInfo.ID == 0 || ItemInfo.Name.empty() || ItemInfo.Name == "fail" || ItemInfo.Name == "Unknown")
                        {
                            Pi.Name.clear();
                            Pi.DisplayName.clear();
                            continue;
                        }
                        Pi.Type = EntityType::Item;
                        Pi.DisplayName = ItemInfo.DisplayName.empty() ? ItemInfo.Name : ItemInfo.DisplayName;
                        Pi.Name = ItemInfo.Name;
                        Pi.ItemType = ItemInfo.WeaponType;
                    }

                    Package.ScreenLocation = VectorHelper::WorldToScreen(Package.Location);
                    Package.Distance = GameData.Camera.Location.Distance(Package.Location) / 100.0f;
                }

                Data::SetPackages(CachePackages);
            }

            Sleep(100);
        }
        mem.CloseScatterHandle(hScatter);
    }
};