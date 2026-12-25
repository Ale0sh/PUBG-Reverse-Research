#pragma once
#include <DMALibrary/Memory/Memory.h>
#include <Common/Data.h>
#include <Common/Entitys.h>
#include <Utils/Utils.h>
#include <Hack/GNames.h>
#include <Hack/Decrypt.h>
#include <Utils/DiagLog.h>
#include <cmath>
#include <unordered_set>
#include "../../core/Settings.h"

class Items
{
public:
    // 自身需要：读本机背包 + 装备链上所有物品的 ItemID（Pawn+0x17E8 → Inventory/Equipment → TArray<UItem*>） / Self-need: read ItemIDs of all items carried in inventory and equipment chain (Pawn+0x17E8 -> Inventory/Equipment -> TArray<UItem*>)
    static std::unordered_set<int> ReadCarriedItemIDs(VMMDLL_SCATTER_HANDLE hScatter)
    {
        std::unordered_set<int> Out;
        const uint64_t Pawn = GameData.AcknowledgedPawn;
        if (Utils::ValidPtr(Pawn)) return Out;
        const uint64_t Facade = Decrypt::Ptr(mem.Read<uint64_t>(Pawn + GameData.Offset["InventoryFacade"]));
        if (Utils::ValidPtr(Facade)) return Out;

        // 0 = 背包 Inventory+0x4F8，1 = 装备链 Equipment+0x4C8 / 0 = inventory Inventory+0x4F8, 1 = equipment chain Equipment+0x4C8
        const uint64_t Containers[2] = {
            mem.Read<uint64_t>(Facade + GameData.Offset["Inventory"]),
            mem.Read<uint64_t>(Facade + GameData.Offset["Equipment"]) };
        const char* ArrayKeys[2] = { "InventoryItems", "ItemsArray" };
        std::vector<uint64_t> Items;
        for (int Pass = 0; Pass < 2; ++Pass)
        {
            if (Utils::ValidPtr(Containers[Pass])) continue;
            const TArray<uint64_t> Arr = mem.Read<TArray<uint64_t>>(Containers[Pass] + GameData.Offset[ArrayKeys[Pass]]);
            const size_t Cnt = Arr.size(512);
            if (Cnt == 0 || Cnt > 512) continue;	// 数量越界按读失败处理 / Out-of-range count treated as read failure
            for (size_t i = 0; i < Cnt; ++i)
            {
                const uint64_t It = Arr[static_cast<int>(i)];
                if (!Utils::ValidPtr(It)) Items.push_back(It);
            }
        }
        if (Items.empty()) return Out;

        std::vector<uint64_t> Tables(Items.size(), 0);
        for (size_t i = 0; i < Items.size(); ++i)
            mem.AddScatterRead(hScatter, Items[i] + GameData.Offset["ItemTable"], &Tables[i]);
        mem.ExecuteReadScatter(hScatter);

        std::vector<int> Ids(Items.size(), 0);
        for (size_t i = 0; i < Items.size(); ++i)
        {
            if (Utils::ValidPtr(Tables[i])) continue;
            mem.AddScatterRead(hScatter, Tables[i] + GameData.Offset["ItemID"], &Ids[i]);
        }
        mem.ExecuteReadScatter(hScatter);

        for (int Id : Ids)
        {
            if (Id > 0) Out.insert(Id);
        }
        return Out;
    }

    static std::unordered_map<int, int> GetWeaponAttachedItems(VMMDLL_SCATTER_HANDLE hScatter)
    {
        struct FWeaponAttachmentItem
        {
            uint64_t Item;
            uint64_t WeaponAttachmentData;
            int ItemID;
            EntityInfo EntityInfo;
        };

        uint64_t CurrentWeapon = GameData.LocalPlayerInfo.CurrentWeapon;
        std::vector<FWeaponAttachmentItem> WeaponAttachmentItems;
        std::unordered_map<int, int> WeaponAttachmentItemID;


        if (!GameData.Config.Item.AccessoriesFilter)
        {
            return WeaponAttachmentItemID;
        }

        if (Utils::ValidPtr(CurrentWeapon)) return WeaponAttachmentItemID;
        TArray<uint64_t> AttachedItems = mem.Read<TArray<uint64_t>>(CurrentWeapon + GameData.Offset["AttachedItems"]);
        for (const auto& Item : AttachedItems.GetVector())
        {
            if (Utils::ValidPtr(Item)) continue;
            FWeaponAttachmentItem WeaponAttachmentItem;
            WeaponAttachmentItem.Item = Item;
            WeaponAttachmentItems.emplace_back(WeaponAttachmentItem);
        }

        if (WeaponAttachmentItems.size() == 0) return WeaponAttachmentItemID;

        for (auto& Item : WeaponAttachmentItems)
        {
            mem.AddScatterRead(hScatter, Item.Item + GameData.Offset["WeaponAttachmentData"], &Item.WeaponAttachmentData);
        }

        mem.ExecuteReadScatter(hScatter);

        for (auto& Item : WeaponAttachmentItems)
        {
            mem.AddScatterRead(hScatter, Item.WeaponAttachmentData + GameData.Offset["ItemID"], &Item.ItemID);
        }

        mem.ExecuteReadScatter(hScatter);

        std::vector<int> NeedGetNameIDs;
        for (auto& Item : WeaponAttachmentItems)
        {
            WeaponAttachmentItemID[Item.ItemID] = Item.ItemID;

        }


        return WeaponAttachmentItemID;
    }

    static void Update()
    {
        auto hScatter = mem.CreateScatterHandle();
        std::unordered_map<uint64_t, ItemInfo> CacheItems;
        while (true)
        {
            if (GameData.Scene != Scene::Gaming)
            {
                CacheItems.clear();
                Data::SetItems({});
                Sleep(GameData.ThreadSleep);
                continue;
            }

            if (!GameData.Config.Item.Enable)
            {
                CacheItems.clear();
                Data::SetItems({});
                Sleep(200);
                continue;
            }

            // 固定 200ms 一轮：原实现 Sleep(200) 内再套 300ms 节流，扫描 400~600ms 才一轮，物资刷新偏慢 / Fixed 200ms cycle; old nested 300ms throttle made scans run every 400-600ms and delayed item refresh
            const uint64_t RoundT0 = GetTickCount64();
            std::unordered_map<int, int> WeaponAttachmentItemID = GetWeaponAttachedItems(hScatter);

            // 自身需要：勾选时取本机背包+装备链上的 ItemID 集合，地面物资同 ID 的直接不画 / Self-need: when checked, collect ItemIDs from inventory and equipment chain; ground loot with the same ID is not drawn
            const bool SelfNeed = core::Get().Loot.SelfNeed;
            std::unordered_set<int> CarriedIDs;
            if (SelfNeed)
                CarriedIDs = ReadCarriedItemIDs(hScatter);

            {

                std::unordered_map<uint64_t, DroppedItemInfo> CacheDroppedItems = Data::GetCacheDroppedItems();
                std::unordered_map<uint64_t, DroppedItemGroupInfo> CacheDroppedItemGroups = Data::GetCacheDroppedItemGroups();

                // 物品组（5 轮指针链）与掉落物列（3 轮指针链）互不依赖，同层合并为一次 scatter：9 次往返压到 5 次 / Item groups (5 hops) and drops (3 hops) are independent; per-layer reads merged into one scatter, 9 round trips to 5

                // Round 1：物品组 Entity -> DroppedItemGroup/Count；掉落物 Entity -> DroppedItem/RootComponent / Round 1: group Entity to DroppedItemGroup/Count; drop Entity to DroppedItem/RootComponent
                for (auto& Item : CacheDroppedItemGroups)
                {
                    mem.AddScatterRead(hScatter, Item.second.Entity + GameData.Offset["DroppedItemGroup"], (uint64_t*)&Item.second.pDroppedItemGroup);
                    mem.AddScatterRead(hScatter, Item.second.Entity + GameData.Offset["DroppedItemGroup"] + 0x8, (int*)&Item.second.Count);
                }
                for (auto& Item : CacheDroppedItems)
                {
                    mem.AddScatterRead(hScatter, Item.second.Entity + GameData.Offset["DroppedItem"], (uint64_t*)&Item.second.pDroppedItem);
                    mem.AddScatterRead(hScatter, Item.second.Entity + GameData.Offset["RootComponent"], (uint64_t*)&Item.second.RootComponent);
                }
                mem.ExecuteReadScatter(hScatter);

                // 物品组展开槽位（本地计算）；掉落物解密并准备 Round 2 的 pDroppedItem -> ItemTable / Expand group slots locally; decrypt drops and prepare Round 2 pDroppedItem to ItemTable
                for (auto& Item : CacheDroppedItemGroups)
                {
                    if (Item.second.Count <= 0 || Item.second.Count > 100)
                    {
                        continue;
                    }

                    for (int i = 0; i < Item.second.Count; i++)
                    {
                        DroppedItemGroupItemInfo DroppedItemGroupItem;
                        DroppedItemGroupItem.pItemGroupComponent = Item.second.pDroppedItemGroup + i * 0x10;
                        Item.second.Items.push_back(DroppedItemGroupItem);
                    }
                }
                for (auto& Item : CacheDroppedItems)
                {
                    Item.second.RootComponent = Decrypt::Ptr(Item.second.RootComponent);
                    Item.second.pDroppedItem = Decrypt::Ptr(Item.second.pDroppedItem);
                    mem.AddScatterRead(hScatter, Item.second.pDroppedItem + GameData.Offset["ItemTable"], (uint64_t*)&Item.second.ItemTable);
                }

                // Round 2：物品组槽位 -> ItemGroupComponent；掉落物 pDroppedItem -> ItemTable / Round 2: group slot to ItemGroupComponent; drop pDroppedItem to ItemTable
                for (auto& Item : CacheDroppedItemGroups)
                {
                    for (auto& DroppedItemGroupItem : Item.second.Items)
                    {
                        mem.AddScatterRead(hScatter, DroppedItemGroupItem.pItemGroupComponent, (uint64_t*)&DroppedItemGroupItem.ItemGroupComponent);
                    }
                }
                mem.ExecuteReadScatter(hScatter);

                // Round 3：物品组 ItemGroupComponent -> ItemGroupUItem；掉落物 ItemTable -> ItemID / Round 3: group ItemGroupComponent to ItemGroupUItem; drop ItemTable to ItemID
                for (auto& Item : CacheDroppedItemGroups)
                {
                    for (auto& DroppedItemGroupItem : Item.second.Items)
                    {
                        mem.AddScatterRead(hScatter, DroppedItemGroupItem.ItemGroupComponent + GameData.Offset["DroppedItemGroupUItem"], (uint64_t*)&DroppedItemGroupItem.ItemGroupUItem);
                    }
                }
                for (auto& Item : CacheDroppedItems)
                {
                    mem.AddScatterRead(hScatter, Item.second.ItemTable + GameData.Offset["ItemID"], (int*)&Item.second.ID);
                }
                mem.ExecuteReadScatter(hScatter);

                // Round 4：物品组 ItemGroupUItem -> ItemTable / Round 4: group ItemGroupUItem to ItemTable
                for (auto& Item : CacheDroppedItemGroups)
                {
                    for (auto& DroppedItemGroupItem : Item.second.Items)
                    {
                        mem.AddScatterRead(hScatter, DroppedItemGroupItem.ItemGroupUItem + GameData.Offset["ItemTable"], (uint64_t*)&DroppedItemGroupItem.ItemTable);
                    }
                }
                mem.ExecuteReadScatter(hScatter);

                // Round 5：物品组 ItemTable -> ItemID / Round 5: group ItemTable to ItemID
                for (auto& Item : CacheDroppedItemGroups)
                {
                    for (auto& DroppedItemGroupItem : Item.second.Items)
                    {
                        mem.AddScatterRead(hScatter, DroppedItemGroupItem.ItemTable + GameData.Offset["ItemID"], (int*)&DroppedItemGroupItem.ItemID);
                    }
                }
                mem.ExecuteReadScatter(hScatter);

                std::unordered_map<uint64_t, ItemInfo> AddCacheItems;
                // 1.5 秒粘滞表：提前声明，自身需要排除掉的物品要当场从表里删掉 / 1.5s sticky table: declared early so items filtered out by SelfNeed can be erased on the spot
                static std::unordered_map<uint64_t, std::pair<ItemInfo, std::chrono::steady_clock::time_point>> Sticky;

                for (auto& Item : CacheDroppedItemGroups)
                {
                    for (auto& DroppedItemGroupItem : Item.second.Items)
                    {
                        if (WeaponAttachmentItemID.count(DroppedItemGroupItem.ItemID) > 0)
                        {
                            continue;
                        }

                        if (DroppedItemGroupItem.ItemID == 0) continue;

                        if (SelfNeed && CarriedIDs.count(DroppedItemGroupItem.ItemID) > 0)
                        {
                            Sticky.erase(DroppedItemGroupItem.pItemGroupComponent);
                            continue;
                        }

                        ItemInfo ItemInfo;
                        ItemInfo.Entity = DroppedItemGroupItem.pItemGroupComponent;
                        ItemInfo.ID = DroppedItemGroupItem.ItemID;
                        ItemInfo.RootComponent = DroppedItemGroupItem.ItemGroupComponent;
                        ItemInfo.ItemTable = DroppedItemGroupItem.ItemTable;

                        AddCacheItems[ItemInfo.Entity] = ItemInfo;
                    }
                }

                for (auto& Item : CacheDroppedItems)
                {
                    if (WeaponAttachmentItemID.count(Item.second.ID) > 0)
                    {
                        continue;
                    }

                    if (Item.second.ID == 0) continue;

                    if (SelfNeed && CarriedIDs.count(Item.second.ID) > 0)
                    {
                        Sticky.erase(Item.second.Entity);
                        continue;
                    }

                    ItemInfo ItemInfo;
                    ItemInfo.Entity = Item.second.Entity;
                    ItemInfo.ID = Item.second.ID;
                    ItemInfo.RootComponent = Item.second.RootComponent;
                    ItemInfo.ItemTable = Item.second.ItemTable;

                    AddCacheItems[ItemInfo.Entity] = ItemInfo;
                }

                CacheItems.clear();
                std::vector<int> NeedGetNameIDs;
                for (auto& Item : AddCacheItems)
                {
                    EntityInfo EntityInfo = Data::GetGNameListsByIDItem(Item.second.ID);

                    if (EntityInfo.ID == 0)
                    {
                        NeedGetNameIDs.push_back(Item.second.ID);

                        // 名字未解析出的物资先按物资照画，下一轮名字补齐后自动变准确；旧实现直接跳过导致新扔物资延迟出现 / Unnamed items are drawn first and corrected next round; old skip delayed newly dropped items
                        Item.second.Type = EntityType::Item;
                        Item.second.Name = "";
                        Item.second.DisplayName = "\xE7\x89\xA9" "\xE8\xB5\x84";
                        CacheItems[Item.second.Entity] = Item.second;
                    }
                    else {
                        // 静态表只收 167 条常见物资，枪与配件多数不在表内；GNames 类名带 Item_ 前缀即放行，旧实现一律 continue 丢掉地上的枪 / Static table holds 167 common items; pass GNames class names with Item_ prefix instead of dropping ground weapons
                        bool bIsItem = (EntityInfo.Type == EntityType::Item);
                        if (!bIsItem && !EntityInfo.Name.empty() && EntityInfo.Name.rfind("Item_", 0) == 0)
                        {
                            bIsItem = true;
                            EntityInfo.Type = EntityType::Item;
                        }
                        if (!bIsItem) continue;

                        // 表中没有的走原始类名：去掉 Item_ 前缀与 _C 后缀，至少识别出物品类型 / Missing entries fall back to raw class name: strip Item_ prefix and _C suffix to identify type
                        std::string Disp = EntityInfo.DisplayName;
                        if (Disp.empty() || Disp == "Unknown")
                        {
                            Disp = EntityInfo.Name;
                            if (Disp.rfind("Item_", 0) == 0) Disp.erase(0, 5);
                            if (Disp.size() > 2 && Disp.compare(Disp.size() - 2, 2, "_C") == 0)
                                Disp.erase(Disp.size() - 2);
                        }

                        Item.second.Type = EntityType::Item;
                        Item.second.DisplayName = Disp;
                        Item.second.Name = EntityInfo.Name;
                        Item.second.ItemType = EntityInfo.WeaponType;

                        CacheItems[Item.second.Entity] = Item.second;
                    }
                }

                // 缓存每 2 秒清空重建；未扫到的物品保留 1.5 秒宽限做粘滞，连续 1.5 秒扫不到才删除，避免抖动闪消失（原为 12 秒） / Cache rebuilds every 2s; missed items stay 1.5s as grace to avoid flicker, removed after 1.5s absent (was 12s)
                const auto StickyNow = std::chrono::steady_clock::now();
                for (auto& Alive : CacheItems)
                    Sticky[Alive.first] = { Alive.second, StickyNow };
                for (auto StickyIt = Sticky.begin(); StickyIt != Sticky.end();)
                {
                    if (StickyNow - StickyIt->second.second > std::chrono::milliseconds(1500))
                    {
                        StickyIt = Sticky.erase(StickyIt);
                        continue;
                    }
                    if (CacheItems.find(StickyIt->first) == CacheItems.end())
                        CacheItems[StickyIt->first] = StickyIt->second.first;
                    ++StickyIt;
                }

                if (NeedGetNameIDs.size() > 0) {
                    GNames::ReadGNames(NeedGetNameIDs);
                }

                // 耗时诊断（SceneDiag.log）：每 5 秒汇总一次 / Timing diagnostic (SceneDiag.log): aggregated every 5 seconds
                {
                    static uint64_t LastLogTick = 0, AccMs = 0; static int Rounds = 0;
                    const uint64_t NowMs = GetTickCount64();
                    AccMs += NowMs - RoundT0; ++Rounds;
                    if (NowMs - LastLogTick >= 5000)
                    {
                        Diag::Line("t=%llu items round avg=%llums rounds=%d add=%d cur=%d need=%d sticky=%d",
                            static_cast<unsigned long long>(NowMs),
                            static_cast<unsigned long long>(AccMs / (Rounds > 0 ? Rounds : 1)), Rounds,
                            static_cast<int>(AddCacheItems.size()), static_cast<int>(CacheItems.size()),
                            static_cast<int>(NeedGetNameIDs.size()), static_cast<int>(Sticky.size()));
                        LastLogTick = NowMs; AccMs = 0; Rounds = 0;
                    }
                }

            }

            for (auto& Item : CacheItems)
            {
                if (WeaponAttachmentItemID.count(Item.second.ID) > 0)
                {
                    Item.second.bHidden = true;
                    continue;
                }
                mem.AddScatterRead(hScatter, Item.second.RootComponent + GameData.Offset["ComponentLocation"], (FVector*)&Item.second.Location);
            }

            mem.ExecuteReadScatter(hScatter);

            for (auto& Item : CacheItems)
            {
                // 坐标合法性校验：必须为有限值、非全 0、不超地图量级（|x|,|y| ≤ 1e6，|z| ≤ 2e5），否则丢弃；旧实现用垃圾坐标投影产生幽灵物资 / Coordinate sanity: finite, non-zero, within map bounds (|x|,|y| ≤ 1e6, |z| ≤ 2e5); invalid dropped, garbage coords once produced ghost items
                const FVector& L = Item.second.Location;
                const bool Finite = std::isfinite(L.X) && std::isfinite(L.Y) && std::isfinite(L.Z);
                const bool NonZero = (std::fabs(L.X) + std::fabs(L.Y) + std::fabs(L.Z)) > 1.0f;
                const bool InRange = Finite && NonZero
                    && std::fabs(L.X) <= 1000000.0f && std::fabs(L.Y) <= 1000000.0f && std::fabs(L.Z) <= 200000.0f;
                if (!InRange)
                {
                    Item.second.bHidden = true;
                    continue;
                }
                Item.second.ScreenLocation = VectorHelper::WorldToScreen(Item.second.Location);
                Item.second.Distance = GameData.Camera.Location.Distance(Item.second.Location) / 100.0f;
            }

            Data::SetItems(CacheItems);

            Sleep(200);
        }
        mem.CloseScatterHandle(hScatter);
    }
};