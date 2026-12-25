#pragma once
#include <DMALibrary/Memory/Memory.h>
#include <Common/Data.h>
#include <Common/Entitys.h>
#include <Common/Offset.h>
#include <Utils/Utils.h>
#include <Utils/Throttler.h>
#include <Utils/DiagLog.h>
#include <Hack/GNames.h>
#include <Hack/Decrypt.h>
#include <Utils/FNVHash.h>
#include <cmath>
#include <cstring>
#include <unordered_set>

class Actors
{
public:
    static void Update()
    {
        auto hScatter = mem.CreateScatterHandle();
        Throttler Throttlered;
        int StatVehVm = 0, StatVehWh = 0, StatVehOk = 0;	// 载具链路诊断累计计数 / Accumulated vehicle-chain diagnostic counters
        int WorldClearCount = 0;	// 世界切换清缓存累计次数 / Cache clears on world switch (cumulative)

        while (true)
        {
            if (GameData.Scene != Scene::Gaming)
            {
                Sleep(GameData.ThreadSleep);
                continue;
            }

            // 缓存策略：按本轮可见 Actor 剔除消失条目，常驻不清空 / Cache keeps entries still seen, instead of clearing the table
            (void)0;
            const uint64_t RoundT0 = GetTickCount64();
            static int RoundNo = 0; ++RoundNo;





            std::vector<ActorEntityInfo> Entitys;
            int ProbedCount = 0;
            int CachedCount = 0;

            // Level 槽为密文指针，解密后指向堆上 TArray 头 / Cipher Level slot decrypts to a heap TArray header
            std::vector<uint64_t> Levels;
            Levels.push_back(GameData.CurrentLevel);

            {
                // UWorld Levels 数组为明文，流送子层需全部遍历 / Plaintext ULevel array; streamed sublevels are all traversed
                uint64_t LevelData = mem.Read<uint64_t>(GameData.UWorld + GameData.Offset["Levels"]);
                uint32_t LevelNum = mem.Read<uint32_t>(GameData.UWorld + GameData.Offset["Levels"] + 0x8);
                if (Utils::ValidPtr(LevelData) == false && LevelNum > 0 && LevelNum <= 4096)
                {
                    std::vector<uint64_t> Extra;
                    Extra.resize(LevelNum);
                    mem.Read(LevelData, Extra.data(), LevelNum * 8);
                    for (uint64_t L : Extra)
                    {
                        if (Utils::ValidPtr(L) == false && L != GameData.CurrentLevel)
                            Levels.push_back(L);
                    }
                }
            }

            std::unordered_set<uint64_t> Seen;
            for (uint64_t Level : Levels)
            {
                for (uint64_t Slot : { GameData.Offset["Actors"], GameData.Offset["ActorsForGC"] })
                {
                    const uint64_t HeaderRaw = mem.Read<uint64_t>(Level + Slot);
                    const uint64_t Header = Decrypt::ArrCipher(HeaderRaw);
                    if (Utils::ValidPtr(Header))
                        continue;

                    uint8_t Head[16] = {};
                    if (!mem.Read(Header, Head, sizeof(Head)))
                        continue;

                    uint64_t Data = 0;
                    int32_t Num = 0;
                    int32_t Max = 0;
                    std::memcpy(&Data, Head + 0, 8);
                    std::memcpy(&Num, Head + 8, 4);
                    std::memcpy(&Max, Head + 12, 4);

                    if (Utils::ValidPtr(Data) || Num <= 0 || Num > 60000 || Max < Num)
                        continue;

                    std::vector<uint64_t> Raw;
                    Raw.resize(Num);
                    if (!mem.Read(Data, Raw.data(), static_cast<DWORD>(Num) * 8))
                        continue;

                    for (uint64_t Actor : Raw)
                    {
                        if (Utils::ValidPtr(Actor))
                            continue;
                        if (!Seen.insert(Actor).second)
                            continue;

                        ActorEntityInfo Entity;
                        Entity.Index = static_cast<uint32_t>(Entitys.size());
                        Entity.Entity = Actor;
                        Entity.DecodeID = 0;
                        Entity.ID = 0;
                        Entitys.emplace_back(Entity);
                    }
                }
            }

            std::unordered_map<uint64_t, ActorEntityInfo> CacheEntitys = Data::GetCacheEntitys();
            // 换世界清空实体缓存：堆地址复用会误绑旧条目 / Clear entity cache on world switch; reused heap addresses would misbind stale entries
            {
                static uint64_t LastCacheUw = 0, LastCacheLevel = 0;
                if (GameData.UWorld != LastCacheUw || GameData.CurrentLevel != LastCacheLevel)
                {
                    LastCacheUw = GameData.UWorld;
                    LastCacheLevel = GameData.CurrentLevel;
                    CacheEntitys.clear();
                    Data::SetCacheEntitys({});
                    ++WorldClearCount;
                }
            }
            std::unordered_map<uint64_t, Player> CachePlayers;
            std::unordered_map<uint64_t, VehicleInfo> CacheVehicles;
            std::unordered_map<uint64_t, DroppedItemInfo> CacheDroppedItems;
            std::unordered_map<uint64_t, DroppedItemGroupInfo> CacheDroppedItemGroups;
            std::unordered_map<uint64_t, ProjectInfo> CacheProjects;
            std::unordered_map<uint64_t, PackageInfo> CachePackages;
            std::vector<int> NeedGetNameIDs;




            // 复用上一轮缓存：非 Player/AI 且 DecodeID 有效 / Reuse last-round cache: non Player/AI with valid DecodeID
            std::unordered_set<uint64_t> CachedThisRound;
            CachedThisRound.reserve(Entitys.size() + 16);

            for (ActorEntityInfo& Entity : Entitys)
            {
                if (CacheEntitys.count(Entity.Entity) > 0)
                {
                    const ActorEntityInfo& C = CacheEntitys[Entity.Entity];
                    const bool bIdOk = (C.DecodeID > 0 && C.DecodeID < 1000000);
                    // DecodeID 无效的 Unknown 也缓存，避免每轮重探 / Cache Unknown with invalid DecodeID to free probe slots each round
                    if ((bIdOk || C.EntityInfo.Type == EntityType::Unknown) && C.EntityInfo.Type != EntityType::Player && C.EntityInfo.Type != EntityType::AI)
                    {
                        Entity = C;
                        CachedThisRound.insert(Entity.Entity);
                        continue;
                    }
                }

                mem.AddScatterRead(hScatter, Entity.Entity + GameData.Offset["ObjID"], (int*)&Entity.ID);
            }
            mem.ExecuteReadScatter(hScatter);

            for (ActorEntityInfo& Entity : Entitys)
            {
                if (!Entity.DecodeID) {
                    Entity.DecodeID = Decrypt::CIndex(Entity.ID);
                }

                const bool bCachedRound = CachedThisRound.count(Entity.Entity) != 0;
                // 缓存命中不每轮重探；Unknown 每 16 轮抽样重探 / Cached actors skip reprobe; Unknown sampled 1/16 rounds
                const bool bReprobeUnknown = bCachedRound && Entity.EntityInfo.Type == EntityType::Unknown
                    && (((Entity.Entity >> 4) & 15ULL) == static_cast<uint64_t>(RoundNo & 15));
                // 占位名载具在 GNames 就绪后重探补真名 / Reprobe placeholder-name vehicles after GNames resolves
                const bool bNameStale = bCachedRound && Entity.EntityInfo.Type == EntityType::Vehicle
                    && (Entity.EntityInfo.Name == "Vehicle" || Entity.EntityInfo.Name.empty());
                const bool bSkipProbe = bCachedRound && !bReprobeUnknown && !bNameStale;
                EntityInfo EntityInfo = bSkipProbe ? Entity.EntityInfo : Data::GetGNameListsByIDItem(Entity.DecodeID);

                if (bSkipProbe) ++CachedCount;
                if (!bSkipProbe)
                {
                ++ProbedCount;
                // GNames 不可用时按几何判据定位 Character / Fall back to geometry heuristics for Character when GNames unavailable
                if (EntityInfo.Type != EntityType::Player && EntityInfo.Type != EntityType::AI
                    && EntityInfo.Type != EntityType::Vehicle && EntityInfo.Type != EntityType::DroppedItem
                    && EntityInfo.Type != EntityType::DroppedItemGroup && EntityInfo.Type != EntityType::Project
                    && EntityInfo.Type != EntityType::AirDrop && EntityInfo.Type != EntityType::DeadBox)
                {
                    const uint64_t MeshPtr = mem.Read<uint64_t>(Entity.Entity + GameData.Offset["Mesh"]);
                    if (Utils::ValidPtr(MeshPtr) == false && Offset::IsValidPtr(MeshPtr))
                    {
                        float CTW[12] = {};
                        if (mem.Read(MeshPtr + GameData.Offset["ComponentToWorld"], CTW, sizeof(CTW)))
                        {
                            const float QN = std::sqrt(CTW[0] * CTW[0] + CTW[1] * CTW[1] + CTW[2] * CTW[2] + CTW[3] * CTW[3]);
                            const float ax = std::fabs(CTW[4]), ay = std::fabs(CTW[5]), az = std::fabs(CTW[6]);

                            const bool Qok = (QN > 0.9f && QN < 1.1f);
                            const bool Pok = (ax < 450000.0f && ay < 450000.0f && az < 100000.0f
                                && (ax + ay + az) >= 10.0f);

                            if (Qok && Pok)
                            {
                                // 带 PlayerState 才判为真人，展示模型没有 / Only PlayerState holders count as players; mannequins lack it
                                const uint64_t PsRaw = mem.Read<uint64_t>(Entity.Entity + GameData.Offset["PlayerState"]);
                                const uint64_t Ps = Decrypt::Ptr(PsRaw);
                                if (Utils::ValidPtr(Ps) == false && Offset::IsValidPtr(Ps))
                                {
                                    // 类名可解时优先表内类型与名字，AI 不判成人 / Prefer table type and name; AI is not classified as player
                                    auto Named = GNames::GetInfoByID(Entity.DecodeID);

                                    EntityInfo.Type = (Named.Type == EntityType::AI) ? EntityType::AI : EntityType::Player;
                                    EntityInfo.ID = Entity.DecodeID;
                                    EntityInfo.Name = "Player";
                                    EntityInfo.DisplayName =
                                        ((Named.Type == EntityType::Player || Named.Type == EntityType::AI) && !Named.DisplayName.empty())
                                        ? Named.DisplayName : U8("玩家");
                                }
                            }
                        }
                    }
                }

                // 载具判定：VehicleMovement 轮子数组半径与坐标合法 / Vehicle check: valid wheel radius and coords under VehicleMovement
                if (EntityInfo.Type != EntityType::Player && EntityInfo.Type != EntityType::AI
                    && EntityInfo.Type != EntityType::AirDrop && EntityInfo.Type != EntityType::DeadBox)
                {
                    const uint64_t VmRaw = mem.Read<uint64_t>(Entity.Entity + GameData.Offset["VehicleMovement"]);
                    const uint64_t Vm = Decrypt::Ptr(VmRaw);
                    if (Utils::ValidPtr(Vm) == false && Offset::IsValidPtr(Vm))
                    {
                        ++StatVehVm;
                        const uint64_t WpRaw = mem.Read<uint64_t>(Vm + GameData.Offset["Wheels"]);
                        const uint64_t Wp = Decrypt::Arr(WpRaw);
                        const int32_t Wn = mem.Read<int32_t>(Vm + GameData.Offset["Wheels"] + 0x8);
                        const int32_t Wm = mem.Read<int32_t>(Vm + GameData.Offset["Wheels"] + 0xC);

                        if (Utils::ValidPtr(Wp) == false && Wn >= 2 && Wn <= 12 && Wm >= Wn && Wm <= 200)
                        {
                            ++StatVehWh;
                            int WheelOk = 0;
                            for (int w = 0; w < Wn; ++w)
                            {
                                const uint64_t WRaw = mem.Read<uint64_t>(Wp + w * 8);
                                const uint64_t W = Decrypt::Ptr(WRaw);
                                if (Utils::ValidPtr(W) || !Offset::IsValidPtr(W))
                                    continue;
                                const float R = mem.Read<float>(W + GameData.Offset["ShapeRadius"]);
                                if (R >= 5.0f && R <= 120.0f)
                                    ++WheelOk;
                            }
                            if (WheelOk >= 2)
                            {
                                ++StatVehOk;
                                // 车型名取类名表映射，无映射退回通用名 / Vehicle name from class table; generic fallback when unmapped
                                auto Named = GNames::GetInfoByID(Entity.DecodeID);

                                EntityInfo.Type = EntityType::Vehicle;
                                EntityInfo.ID = Entity.DecodeID;
                                EntityInfo.Name = (!Named.Name.empty() && Named.Name != "fail" && Named.Name != "Unknown")
                                    ? Named.Name : "Vehicle";
                                EntityInfo.DisplayName =
                                    (Named.Type == EntityType::Vehicle && !Named.DisplayName.empty() && Named.DisplayName != "Unknown")
                                    ? Named.DisplayName : U8("车辆");
                            }
                        }
                    }
                }

                if (EntityInfo.Type != EntityType::Player && EntityInfo.Type != EntityType::AI
                    && EntityInfo.Type != EntityType::Vehicle && EntityInfo.Type != EntityType::AirDrop
                    && EntityInfo.Type != EntityType::DeadBox)
                {
                    // 掉落物经 DroppedItem 子对象、ItemTable、ItemID 链识别 / DroppedItem resolved via subobject, ItemTable, ItemID chain
					const uint64_t DiRaw = mem.Read<uint64_t>(Entity.Entity + GameData.Offset["DroppedItem"]);
                    const uint64_t Di = Decrypt::Ptr(DiRaw);
                    if (Utils::ValidPtr(Di) == false && Offset::IsValidPtr(Di))
                    {
                        const uint64_t ItRaw = mem.Read<uint64_t>(Di + GameData.Offset["ItemTable"]);
                        const uint64_t It = Decrypt::Ptr(ItRaw);
                        if (Utils::ValidPtr(It) == false && Offset::IsValidPtr(It))
                        {
                            const uint32_t Oid = mem.Read<uint32_t>(It + GameData.Offset["ItemID"]);
                            if (Oid >= 1 && Oid <= 3000000)
                            {
                                // GNames 不稳时先按 ItemID 链放行，名字后续补 / Keep ItemID chain when GNames unstable; name filled in later
                                const std::string ItemName = GNames::GetName(static_cast<int>(Oid));
                                const bool NameKnown = !ItemName.empty() && ItemName != "fail";
                                if (NameKnown && ItemName.rfind("Item_", 0) != 0)
                                    continue;

                                EntityInfo.Type = EntityType::DroppedItem;
                                EntityInfo.ID = Entity.DecodeID;
                                EntityInfo.Name = "DroppedItem";
                                EntityInfo.DisplayName = U8("物资");
                            }
                        }
                    }
                }

                // 物品包先识别本体，物品列表后续单独补齐 / Package identified first; its item list is filled separately later
                if (EntityInfo.Type == EntityType::Unknown)
                {
                    auto SafePtr = [](uint64_t Raw) -> uint64_t
                    {
                        if (Offset::IsValidPtr(Raw)) return Raw;
                        const uint64_t Dec = Decrypt::Ptr(Raw);
                        return Offset::IsValidPtr(Dec) ? Dec : 0;
                    };
                    const uint64_t Arr = SafePtr(mem.Read<uint64_t>(Entity.Entity + GameData.Offset["ItemPackageItems"]));
                    const int32_t Cnt = mem.Read<int32_t>(Entity.Entity + GameData.Offset["ItemPackageItems"] + 0x8);
                    if (Offset::IsValidPtr(Arr) && Cnt >= 0 && Cnt <= 100)
                    {
                        // 类名优先：已缓存零开销，未缓存仅候选包读一次 / Prefer class name: cached free, unresolved read once per candidate
                        const auto Named = GNames::GetInfoByID(Entity.DecodeID);
                        const std::string& Cls = Named.Name;
                        // 仅认真实包裹类，排除名称含空投关键词的生成器 / Only real package classes; exclude spawners named after air drops
                        const bool NameIsAir =
                            Cls == "CarePackageItem" || Cls == "CarePackageItem_C"
                            || Cls == "MultiCarePackageItem" || Cls == "MultiCarePackageItem_C"
                            || Cls == "TslBalloonCarePackage" || Cls == "TslBalloonCarePackage_C"
                            || Cls == "TslFBRCarePackageItem" || Cls == "TslFBRCarePackageItem_C"
                            || Cls == "Carapackage_RedBox_C" || Cls == "Carapackage_SmallPackage_C";
                        const bool NameIsDead =
                            Cls == "DeathDropItemPackage_C" || Cls == "DeathDropItemPackage"
                            || Cls == "TslDeathDropItemPackage_C" || Cls == "TslDeathDropItemPackage"
                            || Cls == "ItemPackage_Death_C" || Cls == "ItemPackage_Death";
                        const bool NameSaysOther = (Named.Type != EntityType::Unknown && !NameIsAir && !NameIsDead);

                        bool StructOk = false;
                        if (Cnt >= 1)
                        {
                            const uint64_t First = SafePtr(mem.Read<uint64_t>(Arr));
                            const uint64_t Itb = First ? SafePtr(mem.Read<uint64_t>(First + GameData.Offset["ItemTable"])) : 0;
                            const int32_t Oid = Itb ? mem.Read<int32_t>(Itb + GameData.Offset["ItemID"]) : 0;
                            StructOk = (First && Itb && Oid >= 1 && Oid <= 3000000);
                        }

                        // 类名明确为包即标记，否则走物品链兜底 / Mark package on confirmed class name, otherwise fall back to item chain
                        if (NameIsAir || NameIsDead || (StructOk && !NameSaysOther))
                        {
                            const bool IsAir = NameIsAir;
                            EntityInfo.Type = IsAir ? EntityType::AirDrop : EntityType::DeadBox;
                            EntityInfo.ID = Entity.DecodeID;
                            EntityInfo.Name = (!Cls.empty() && Cls != "fail" && Cls != "Unknown")
                                ? Cls : (IsAir ? "AirDrop" : "DeathDropItemPackage_C");
                            EntityInfo.DisplayName = IsAir ? U8("空投") : U8("死亡盒");
                        }
                    }
                }

                // 物资组按几何结构识别，不依赖 GNames / DroppedItemGroup detected by structure, without GNames
                if (EntityInfo.Type == EntityType::Unknown)
                {
                    const uint64_t Arr = mem.Read<uint64_t>(Entity.Entity + GameData.Offset["DroppedItemGroup"]);
                    const int32_t Cnt = mem.Read<int32_t>(Entity.Entity + GameData.Offset["DroppedItemGroup"] + 0x8);
                    if (Offset::IsValidPtr(Arr) && Cnt >= 1 && Cnt <= 100)
                    {
                        const uint64_t Comp = mem.Read<uint64_t>(Arr);
                        const uint64_t UIt = Offset::IsValidPtr(Comp) ? mem.Read<uint64_t>(Comp + GameData.Offset["DroppedItemGroupUItem"]) : 0;
                        const uint64_t Itb = Offset::IsValidPtr(UIt) ? mem.Read<uint64_t>(UIt + GameData.Offset["ItemTable"]) : 0;
                        const int32_t Oid = Offset::IsValidPtr(Itb) ? mem.Read<int32_t>(Itb + GameData.Offset["ItemID"]) : 0;
                        if (Offset::IsValidPtr(Comp) && Offset::IsValidPtr(UIt) && Offset::IsValidPtr(Itb)
                            && Oid >= 1 && Oid <= 3000000)
                        {
                            EntityInfo.Type = EntityType::DroppedItemGroup;
                            EntityInfo.ID = Entity.DecodeID;
                            EntityInfo.Name = "DroppedItemGroup";
                            EntityInfo.DisplayName = U8("物资");
                        }
                    }
                }


                } // 探测保护作用域结束 / End of probe guard scope

                ActorEntityInfo NewActorEntityInfo;
                NewActorEntityInfo.Entity = Entity.Entity;
                NewActorEntityInfo.ID = Entity.ID;
                NewActorEntityInfo.DecodeID = Entity.DecodeID;
                NewActorEntityInfo.EntityInfo = EntityInfo;

                CacheEntitys[Entity.Entity] = NewActorEntityInfo;

                if (EntityInfo.ID == 0) {
                    // 仅上报本轮实际探测的 ID，避免重复解析 / Submit only probed IDs; cached Unknown would be re-resolved needlessly
                    if (!bSkipProbe)
                        NeedGetNameIDs.push_back(Entity.DecodeID);
                }
                else {

                    if (EntityInfo.Type == EntityType::Player || EntityInfo.Type == EntityType::AI) {
                        Player Player;
                        Player.Type = EntityInfo.Type;
                        Player.Entity = Entity.Entity;
                        Player.ObjID = Entity.DecodeID;

                        CachePlayers[Player.Entity] = Player;
                    }

                    if (EntityInfo.Type == EntityType::Project) {
                        ProjectInfo Project;
                        Project.Type = EntityInfo.Type;
                        Project.Entity = Entity.Entity;
                        Project.ID = Entity.DecodeID;
                        Project.Name = EntityInfo.DisplayName;
                        Project.EntityName = EntityInfo.Name;

                        CacheProjects[Project.Entity] = Project;
                    }

                    if (EntityInfo.Type == EntityType::Vehicle) {
                        VehicleInfo Vehicle;
                        Vehicle.Type = EntityInfo.Type;
                        Vehicle.Entity = Entity.Entity;
                        Vehicle.ObjID = Entity.DecodeID;
                        Vehicle.Name = EntityInfo.DisplayName;
                        Vehicle.ClassName = EntityInfo.Name;

                        CacheVehicles[Vehicle.Entity] = Vehicle;
                    }

                    if (EntityInfo.Type == EntityType::DroppedItem) {
                        DroppedItemInfo DroppedItem;
                        DroppedItem.Type = EntityInfo.Type;
                        DroppedItem.Entity = Entity.Entity;
                        DroppedItem.ID = Entity.DecodeID;

                        CacheDroppedItems[DroppedItem.Entity] = DroppedItem;
                    }

                    if (EntityInfo.Type == EntityType::DroppedItemGroup) {
                        DroppedItemGroupInfo DroppedItemGroup;
                        DroppedItemGroup.Type = EntityInfo.Type;
                        DroppedItemGroup.Entity = Entity.Entity;
                        DroppedItemGroup.ID = Entity.DecodeID;

                        CacheDroppedItemGroups[DroppedItemGroup.Entity] = DroppedItemGroup;
                    }

                    if (EntityInfo.Type == EntityType::AirDrop || EntityInfo.Type == EntityType::DeadBox)
                    {
                        PackageInfo Package;
                        Package.Type = EntityInfo.Type;
                        Package.Entity = Entity.Entity;
                        Package.ID = Entity.DecodeID;
                        Package.ClassName = EntityInfo.Name;

                        CachePackages[Package.Entity] = Package;
                    }
                }
            }

            // 剔除本轮可见列表之外的缓存条目 / Drop cache entries absent from this round's seen list
            for (auto It = CacheEntitys.begin(); It != CacheEntitys.end();)
            {
                if (Seen.find(It->first) == Seen.end())
                    It = CacheEntitys.erase(It);
                else
                    ++It;
            }

            Data::SetCachePlayers(CachePlayers);
            Data::SetCacheVehicles(CacheVehicles);
            Data::SetCacheEntitys(CacheEntitys);
            Data::SetCacheDroppedItems(CacheDroppedItems);
            Data::SetCacheDroppedItemGroups(CacheDroppedItemGroups);
            Data::SetCacheProjects(CacheProjects);
            Data::SetCachePackages(CachePackages);

            if (NeedGetNameIDs.size() > 0) {
                GNames::ReadGNames(NeedGetNameIDs);
            }

            // 耗时诊断每 5 秒汇总写入日志 / Timing diagnostics aggregated and logged every 5 seconds
            {
                static uint64_t LastLogTick = 0, AccMs = 0, MaxMs = 0; static int Rounds = 0;
                const uint64_t NowMs = GetTickCount64();
                const uint64_t El = NowMs - RoundT0;
                AccMs += El; ++Rounds;
                if (El > MaxMs) MaxMs = El;
                if (NowMs - LastLogTick >= 5000)
                {
                    Diag::Line("t=%llu actors round avg=%llums max=%llums rounds=%d ent=%d probe=%d cache=%d need=%d drop=%d grp=%d veh=%d vdiag=%d/%d/%d wclr=%d",
                        static_cast<unsigned long long>(NowMs),
                        static_cast<unsigned long long>(AccMs / (Rounds > 0 ? Rounds : 1)),
                        static_cast<unsigned long long>(MaxMs), Rounds,
                        static_cast<int>(Entitys.size()), ProbedCount, CachedCount,
                        static_cast<int>(NeedGetNameIDs.size()),
                        static_cast<int>(CacheDroppedItems.size()), static_cast<int>(CacheDroppedItemGroups.size()),
                        static_cast<int>(CacheVehicles.size()),
                        StatVehVm, StatVehWh, StatVehOk, WorldClearCount);
                    LastLogTick = NowMs; AccMs = 0; MaxMs = 0; Rounds = 0;
                }
            }

            Sleep(30);
        }
        mem.CloseScatterHandle(hScatter);
    }
};