#pragma once

#include <winsock2.h>
#include <windows.h>
#include <iostream>
#include <Common/Data.h>
#include <DMALibrary/Memory/Memory.h>
#include <thread>
#include <Common/Constant.h>
#include <Utils/Utils.h>
#include <Utils/DiagLog.h>
#include <Utils/Throttler.h>
#include <Common/Entitys.h>
#include <Common/Offset.h>
#include <Common/VectorHelper.h>
#include <cstdint>
#include <cstring>

#include <Utils/Engine.h>
#include <Utils/ue4math/rotator.h>
#include <Utils/ue4math/transform.h>
#include <Utils/Timer.h>
#include <Hack/KeyState.h>
#include <Hack/Decrypt.h>
#include <Hack/GNames.h>
#include <Hack/Players.h>
#include <Hack/Actors.h>
#include <Hack/Vehicles.h>
#include <Hack/Items.h>
#include <Hack/Projects.h>
#include <Hack/Radar.h>
#include <Hack/Process.h>
#include <Common/Config.h>

#include <Hack/Rank.h>
#include <Hack/CenterPlayer.h>
#include <Hack/SelfTest.h>

class Hack
{
public:

    static void Update()
    {
        auto hScatter = mem.CreateScatterHandle();
        while (true)
        {
            GameData.UpdateRounds++;
            // TLB 刷新限频 30 秒，防止 FPGA 阻塞拖垮数据流 / TLB refresh is throttled to 30s to avoid stalling the data stream
            static unsigned long long LastTlbRefresh = 0;
            const unsigned long long NowTick = static_cast<unsigned long long>(GetTickCount64());
            if (NowTick - LastTlbRefresh >= 30000ull) { LastTlbRefresh = NowTick; mem.RefreshTLB(); }

            // 未识别到进程时跳过读取，避免裸 RVA 反复报错 / Skip reads until the game process is found
            if (GameData.GameBase == 0 || GameData.PID == 0)
            {
                Sleep(GameData.ThreadSleep);
                continue;
            }

            // 解密 stub 字节变化即重建缓存算子，防止重加密后失效 / Rebuild cached cipher ops when the decrypt stub changes
            Decrypt::StubDrift();

            const uint64_t RawUwSlot = mem.Read<uint64_t>(GameData.GameBase + GameData.Offset["UWorld"]);
            const uint64_t CandUw = Decrypt::Ptr(RawUwSlot);
            // Utils::ValidPtr 返回 true 表示无效，无效即跳过 / Utils::ValidPtr returns true for invalid pointers; skip those
            if (Utils::ValidPtr(CandUw))
            {
                Sleep(GameData.ThreadSleep);
                continue;
            }

            // 候选 UWorld 须走通 CurrentLevel 与 Actors 头才采纳，脏世界会让下游崩溃 / Accept a UWorld only if CurrentLevel and the Actors header resolve; garbage worlds crash downstream
            {
                const uint64_t RawLvl = mem.Read<uint64_t>(CandUw + GameData.Offset["CurrentLevel"]);
                const uint64_t CandLevel = Decrypt::Ptr(RawLvl);
                uint64_t CandHdrRaw = 0, CandHdr = 0, CandCont = 0;
                uint32_t CandCnt = 0;
                bool WorldOk = Offset::IsValidPtr(CandLevel);
                if (WorldOk)
                {
                    CandHdrRaw = mem.Read<uint64_t>(CandLevel + GameData.Offset["Actors"]);
                    CandHdr = Decrypt::ArrCipher(CandHdrRaw);
                    WorldOk = false;
                    if (Offset::IsValidPtr(CandHdr))
                    {
                        uint8_t Head[16] = {};
                        if (mem.Read(CandHdr, Head, sizeof(Head)))
                        {
                            std::memcpy(&CandCont, Head, 8);
                            std::memcpy(&CandCnt, Head + 8, 4);
                            WorldOk = Offset::IsValidPtr(CandCont) && CandCnt > 0 && CandCnt <= 60000;
                        }
                    }
                }
                if (!WorldOk)
                {
                    static unsigned long long LastRejectLog = 0;
                    const unsigned long long NowMs = static_cast<unsigned long long>(GetTickCount64());
                    if (NowMs - LastRejectLog >= 3000ull)
                    {
                        LastRejectLog = NowMs;
                        const uint64_t CandVtbl = mem.Read<uint64_t>(CandUw);
                        const int CandNameId = static_cast<int>(Decrypt::CIndex(static_cast<DWORD>(mem.Read<uint32_t>(CandUw + GameData.Offset["ObjID"]))));
                        const std::string CandName = GNames::GetName(CandNameId);
                        Diag::Line("t=%llu uw-reject cand=0x%llX name=%s vtbl=0x%llX rawSlot=0x%llX xe=0x%llX rawLvl=0x%llX lvl=0x%llX rawHdr=0x%llX hdr=0x%llX cont=0x%llX n=%u", NowMs,
                            static_cast<unsigned long long>(CandUw), CandName.c_str(), static_cast<unsigned long long>(CandVtbl),
                            static_cast<unsigned long long>(RawUwSlot),
                            static_cast<unsigned long long>(Decrypt::Xe(RawUwSlot)),
                            static_cast<unsigned long long>(RawLvl),
                            static_cast<unsigned long long>(CandLevel),
                            static_cast<unsigned long long>(CandHdrRaw),
                            static_cast<unsigned long long>(CandHdr),
                            static_cast<unsigned long long>(CandCont), CandCnt);
                    }
                    Sleep(GameData.ThreadSleep);
                    continue;
                }
            }
            GameData.UWorld = CandUw;

            GameData.GameInstance = Decrypt::Ptr(mem.Read<uint64_t>(GameData.UWorld + GameData.Offset["GameInstance"]));
            GameData.GNames = GNames::GetGNamesPtr();

            GameData.GameState = Decrypt::Ptr(mem.Read<uint64_t>(GameData.UWorld + GameData.Offset["GameState"]));
            // LocalPlayer 是 TArray：先取 Data 再取 [0] / LocalPlayer is a TArray: take Data then element [0]
            const uint64_t LpArrayData = Decrypt::Arr(mem.Read<uint64_t>(GameData.GameInstance + GameData.Offset["LocalPlayer"]));
            GameData.LocalPlayer = Decrypt::Ptr(LpArrayData ? mem.Read<uint64_t>(LpArrayData) : 0);
            GameData.PlayerController = Decrypt::Ptr(mem.Read<uint64_t>(GameData.LocalPlayer + GameData.Offset["PlayerController"]));
            GameData.AcknowledgedPawn = Decrypt::Ptr(mem.Read<uint64_t>(GameData.PlayerController + GameData.Offset["AcknowledgedPawn"]));
            GameData.CurrentLevel = Decrypt::Ptr(mem.Read<uint64_t>(GameData.UWorld + GameData.Offset["CurrentLevel"]));
            // Actors 槽为密文，ArrCipher 解出堆上的 TArray 头 / Actors slot is encrypted; ArrCipher yields the TArray header
            GameData.ActorArray = Decrypt::ArrCipher(mem.Read<uint64_t>(GameData.CurrentLevel + GameData.Offset["Actors"]));



            uint64_t PlayerCameraManager;
            uint64_t MyHUD;
            BYTE bShowMouseCursor;
            uint64_t PlayerInput;
            uint64_t AntiCheatCharacterSyncManager;
            uint64_t CacheCameraViewTarget;

            mem.AddScatterRead(hScatter, GameData.PlayerController + GameData.Offset["PlayerCameraManager"], &PlayerCameraManager);
            mem.AddScatterRead(hScatter, GameData.PlayerController + GameData.Offset["MyHUD"], &MyHUD);
            mem.AddScatterRead(hScatter, GameData.PlayerController + GameData.Offset["bShowMouseCursor"], &bShowMouseCursor);
            mem.AddScatterRead(hScatter, GameData.PlayerController + GameData.Offset["PlayerInput"], &PlayerInput);
            mem.AddScatterRead(hScatter, GameData.PlayerController + GameData.Offset["AntiCheatCharacterSyncManager"], &AntiCheatCharacterSyncManager);
            mem.AddScatterRead(hScatter, GameData.PlayerCameraManager + GameData.Offset["ViewTarget"], &CacheCameraViewTarget);
            mem.ExecuteReadScatter(hScatter);

            GameData.PlayerCameraManager = PlayerCameraManager;
            GameData.MyHUD = MyHUD;
            GameData.bShowMouseCursor = (bShowMouseCursor & 0x01) != 0;	// UE 位域最低位即 bShowMouseCursor / UE bitfield LSB is bShowMouseCursor
            GameData.PlayerInput = PlayerInput;
            GameData.AntiCheatCharacterSyncManager = AntiCheatCharacterSyncManager;


            // ValidPtr 为 true 表示无效，取反即目标有效 / ValidPtr returns true when invalid; negate to test validity
            if (!Utils::ValidPtr(CacheCameraViewTarget)) {

            // 队伍基准由 Players::Update 从自身实体读取，不再用 ViewTarget 推导 / Team baseline comes from the local pawn in Players::Update, not ViewTarget
            }

            Players::UpdatePlayerLists();
            Radar::UpdateWorldMapInfo();

            if(false){
                uint64_t InventoryFacade = Decrypt::Ptr(mem.Read<uint64_t>(GameData.AcknowledgedPawn + GameData.Offset["InventoryFacade"]));
                uint64_t Inventory = mem.Read<uint64_t>(InventoryFacade + GameData.Offset["Inventory"]);
                auto InventoryItems = mem.Read<TArray<uint64_t>>(Inventory + GameData.Offset["InventoryItems"]);
                struct InventoryItemInfo
                {
                    uint64_t Item;
                    uint64_t ItemTable;
                    int ItemID;
                };
                std::unordered_map<uint64_t, InventoryItemInfo> CacheInventoryItemInfos;
                std::unordered_map<uint64_t, InventoryItemInfo> InventoryItemInfos;
                Utils::Log(1, "InventoryFacade: %p", InventoryFacade);
                Utils::Log(1, "Inventory: %p", Inventory);
                Utils::Log(1, "MaxSpace: %f", mem.Read<float>(Inventory + GameData.Offset["MaxSpace"]));

                for (auto& Item : InventoryItems.GetVector())
                {
                    InventoryItemInfo ItemInfo;
                    ItemInfo.Item = Item;
                    CacheInventoryItemInfos[Item] = ItemInfo;
                }

                auto hScatter = mem.CreateScatterHandle();
                for (auto& Item : CacheInventoryItemInfos)
                {
                    mem.AddScatterRead(hScatter, Item.first + GameData.Offset["ItemTable"], (uint64_t*)&Item.second.ItemTable);
                }
                mem.ExecuteReadScatter(hScatter);
                for (auto& Item : CacheInventoryItemInfos)
                {
                    mem.AddScatterRead(hScatter, Item.second.ItemTable + GameData.Offset["ItemID"], (int*)&Item.second.ItemID);
                }
                mem.ExecuteReadScatter(hScatter);
                mem.CloseScatterHandle(hScatter);

                for (auto& Item : CacheInventoryItemInfos)
                {
                    if (Item.second.ItemID == 0) continue;
                    InventoryItemInfos[Item.first] = Item.second;
                }
            }

            if (false) {
                Utils::Log(1, "GameData.PlayerController: %p", GameData.PlayerController);
                uint64_t ACCharacterSyncManager = mem.Read<uint64_t>(GameData.PlayerController + 0xe18);
                Utils::Log(1, "GameData.ACCharacterSyncManager: %p", ACCharacterSyncManager);




            }
            
            if(false) {
                for (int i = 0x490; i < 0x1000; i++)
                {
                    auto ptr = mem.Read<uint64_t>(GameData.PlayerController + i);
                    if (Utils::ValidPtr(ptr))
                    {
                        continue;
                    }
                    auto ObjID = Decrypt::CIndex(mem.Read<int>(ptr + Offset::ObjID));
                    if (ObjID > 3459965)
                    {
                        continue;
                    }
                    auto Name = GNames::GetName(ObjID);

                    if (Name == "ACCharacterSyncManager")
                    {
                        Utils::Log(1, "%p %d %p", ptr, ObjID, i);
                        std::cout << Name << std::endl;
                    }
                }
            }

            Sleep(300);
        }
        mem.CloseScatterHandle(hScatter);
    }

    static void UpdateCamera()
    {
        Throttler Throttlered;
        auto hScatter = mem.CreateScatterHandle();
        CameraData Camera;
        float DeltaSeconds = 0.f;
        float TimeSeconds = 0.f;

        while (true)
        {
            GameData.CameraRounds++;
            if (GameData.Scene != Scene::Gaming || !GameData.Config.Overlay.UseThread || CenterPlayer::IsCameraOwner())
            {
                Sleep(GameData.ThreadSleep);
                continue;
            } 

            if (!GameData.Config.Overlay.UseLastFrameCameraCache)
            {
                mem.AddScatterRead(hScatter, GameData.PlayerCameraManager + GameData.Offset["CameraCacheLocation"], &Camera.Location);
                mem.AddScatterRead(hScatter, GameData.PlayerCameraManager + GameData.Offset["CameraCacheRotation"], &Camera.Rotation);
                mem.AddScatterRead(hScatter, GameData.PlayerCameraManager + GameData.Offset["CameraCacheFOV"], &Camera.FOV);

            }
            else {
                mem.AddScatterRead(hScatter, GameData.PlayerCameraManager + GameData.Offset["LastFrameCameraCacheLocation"], &Camera.Location);
                mem.AddScatterRead(hScatter, GameData.PlayerCameraManager + GameData.Offset["LastFrameCameraCacheRotation"], &Camera.Rotation);
                mem.AddScatterRead(hScatter, GameData.PlayerCameraManager + GameData.Offset["LastFrameCameraCacheFOV"], &Camera.FOV);
            }
            mem.AddScatterRead(hScatter, GameData.UWorld + GameData.Offset["TimeSeconds"], &TimeSeconds);
            mem.ExecuteReadScatter(hScatter);

            GameData.Camera = Camera;
            GameData.WorldTimeSeconds = TimeSeconds;

        }
        mem.CloseScatterHandle(hScatter);
    }

    static void UpdatePID()
    {
        Throttler Throttlered;
        
        bool GameProcessFound = false;
        bool PrevGameProcessFound = false;
        // 首轮无前态，用它在首次等待时打印一次 / No previous state on the first pass, so the wait prompt prints once
        bool FirstWaitPrinted = false;

        while (true)
        {
            Throttlered.executeTask("UpdatePID", std::chrono::milliseconds(1500), [&GameProcessFound, &PrevGameProcessFound, &FirstWaitPrinted] {
                // 以 PID 判断进程切换，GameBase 可能因 ASLR 重复 / PID detects process switches; GameBase may repeat under ASLR
                static DWORD LastPid = 0;
                DWORD PID = mem.GetTslGamePID();
                if (PID == 0)
                {
                    mem.RefreshAll();
                    GameData.Scene = Scene::FindProcess;
                    GameProcessFound = false;
                    GameData.GameBase = 0;
                    GameData.PID = 0;
                    LastPid = 0;
                    Decrypt::DestroyXe();
                    {
                        static unsigned long long LastZeroLog = 0;
                        const unsigned long long Zt = static_cast<unsigned long long>(GetTickCount64());
                        if (Zt - LastZeroLog >= 5000ull)
                        {
                            LastZeroLog = Zt;
                            Diag::Line("t=%llu pid=0 (GetTslGamePID 未找到)", Zt);
                        }
                    }

                    // 仅在状态切换时打印一次 / Print only on state transitions
                    if (PrevGameProcessFound) {
                        std::printf("The game process has ended\n");
                        std::printf("Wait for game\n");
                        std::fflush(stdout);
                    }
                    else if (FirstWaitPrinted == false) {
                        std::printf("Wait for game\n");
                        std::fflush(stdout);
                        FirstWaitPrinted = true;
                    }
                }
                else {
                    GameProcessFound = true;
                    FirstWaitPrinted = false;	// 断线后重新开启等待提示 / Re-arm the wait prompt after disconnect

                    // 进程变化即销毁旧 Xenuine stub 缓存 / Destroy the cached Xenuine stub when the process changes
                    if (LastPid != PID)
                    {
                        LastPid = PID;
                        Decrypt::DestroyXe();
                    }

                    if (GameProcessFound != PrevGameProcessFound) {
                        GameData.HookBase = mem.GetHookModuleBase();
                        Utils::Log(1, "Successfully found PlayerUnknown's Battlegrounds game progress [%p]", GameData.PID);
                        EntityInit();
                        Data::SetGNameLists(EntityLists);
                        Data::SetGNameListsByID({});
                    }
                } 
                PrevGameProcessFound = GameProcessFound;
            });

            if (GameData.PID != 0) {
                const int MapID = static_cast<int>(Decrypt::CIndex(static_cast<DWORD>(mem.Read<uint64_t>(GameData.UWorld + GameData.Offset["ObjID"]))));
                GameData.MapName = GNames::GetNameByID(MapID);
                Utils::Log(0, "MapID [%d] map=%s", MapID, GameData.MapName.c_str());

                // 场景由链路可用性判定，地图名仅作参考 / Scene is decided by link validity; the map name is informative only
                const uint64_t RawLevel = mem.Read<uint64_t>(GameData.UWorld + GameData.Offset["CurrentLevel"]);
                const uint64_t Level = Decrypt::Ptr(RawLevel);
                uint64_t HeaderRaw = 0, Header = 0;
                uint64_t Container = 0;
                uint32_t ActorCount = 0;
                const bool LevelOk = Offset::IsValidPtr(Level);
                if (LevelOk)
                {
                    HeaderRaw = mem.Read<uint64_t>(Level + GameData.Offset["Actors"]);
                    Header = Decrypt::ArrCipher(HeaderRaw);
                    if (Offset::IsValidPtr(Header))
                    {
                        uint8_t Head[16] = {};
                        if (mem.Read(Header, Head, sizeof(Head)))
                        {
                            std::memcpy(&Container, Head + 0, 8);
                            std::memcpy(&ActorCount, Head + 8, 4);
                            if (ActorCount == 0 || ActorCount > 60000 || !Offset::IsValidPtr(Container))
                            {
                                Container = 0;
                                ActorCount = 0;
                            }
                        }
                    }
                }

                if (Level && Container && ActorCount > 0)
                {
                    GameData.CurrentLevel = Level;
                    GameData.ActorArray = Container;
                    GameData.Scene = Scene::Gaming;
                }
                else if (Level == 0)
                {
                    GameData.Scene = Scene::FindProcess;
                }

                // 链路诊断：值变化即写 SceneDiag.log，否则每 10 秒补一条 / Link diagnostics: write SceneDiag.log on change, else every 10s
                {
                    static uint64_t LastSig = 0;
                    static unsigned long long LastTick = 0;
                    const uint64_t Sig = Level ^ (Header << 1) ^ (Container << 2) ^ (static_cast<uint64_t>(ActorCount) << 20) ^ GameData.UWorld ^ GameData.PID;
                    const unsigned long long NowTick = static_cast<unsigned long long>(GetTickCount64());
                    if (Sig != LastSig || NowTick - LastTick >= 10000ull)
                    {
                        LastSig = Sig;
                        LastTick = NowTick;
                        const GNames::Layout& GL = GNames::L();
                        Diag::Line("t=%llu pid=%lu rounds=%llu uw=0x%llX rawLevel=0x%llX level=0x%llX hdrRaw=0x%llX hdr=0x%llX cont=0x%llX n=%u ok=[%d,%d,%d] xe=%d scene=%d map=%s gn=%d gtbl=0x%llX gcs=%d gm=%d%d",
                            NowTick, static_cast<unsigned long>(GameData.PID),
                            static_cast<unsigned long long>(GameData.UpdateRounds),
                            static_cast<unsigned long long>(GameData.UWorld),
                            static_cast<unsigned long long>(RawLevel),
                            static_cast<unsigned long long>(Level),
                            static_cast<unsigned long long>(HeaderRaw),
                            static_cast<unsigned long long>(Header),
                            static_cast<unsigned long long>(Container),
                            ActorCount,
                            LevelOk ? 1 : 0, Offset::IsValidPtr(Header) ? 1 : 0, Offset::IsValidPtr(Container) ? 1 : 0,
                            Decrypt::Ready() ? 1 : 0,
                            static_cast<int>(GameData.Scene), GameData.MapName.c_str(),
                            GL.Valid, static_cast<unsigned long long>(GL.Table), GL.ChunkSize, GL.ChunkMode, GL.ElemMode);
                    }
                }
            }

            if (GameData.Scene != GameData.PreviousScene) {
                GameData.PreviousScene = GameData.Scene;
                switch (GameData.Scene) {
                case Scene::FindProcess:
                    break;
                case Scene::Lobby:
                    break;
                case Scene::Gaming:
                    Utils::Log(0, "Entered the game scene, World name is [%s]", GameData.MapName.c_str());
                    Players::ReadPlayerLists();
                    break;
                default:
                    break;
                }
            }

            Sleep(1500);
        }
    }

    static void WriteFunction()
    {
        // 调试写内存入口已停用，仅保留空转 / The debug write entry is disabled and only idles
        while (true)
        {
            Sleep(1000);
        }
    }

    static void Init()
    {
        while (true)
        {
            if (!GameData.Config.Window.IsLogin)
            {
                Sleep(10);
                continue;
            }
            break;
        }

        Offset::Init();

        EntityInit();

        for (const auto& item : EntityLists)
        {
            if (item.second.Type == EntityType::Item)
            {
                ItemDetail Detail;
                Detail.Name = item.first;
                Detail.DisplayName = item.second.DisplayName;
                Detail.Type = item.second.WeaponType;

                if (Detail.Type == WeaponType::AR || Detail.Type == WeaponType::DMR || Detail.Type == WeaponType::SR)
                {
                    Detail.Group = 1;
                }
                else if (Detail.Type == WeaponType::Sight)
                {
                    Detail.Group = 2;
                }
                else if (Detail.Type == WeaponType::Drug)
                {
                    Detail.Group = 4;
                }
                else if (Detail.Type == WeaponType::Armor)
                {
                    Detail.Group = 3;
                }

                GameData.Config.Item.Lists[item.first] = Detail;
            }
        }

        Config::Load();

        // DMA 未就绪时后台重试，避免阻塞后续线程 / Retry DMA init until ready so later threads can start
        while (!mem.Init("TslGame.exe", false, false))
        {
            std::printf("[!] DMA init failed, retry in 3s (check FT601 USB / FPGA power)\n");
            std::fflush(stdout);
            Sleep(3000);
        }
        Utils::Log(1, "DMA initilize success");

        KeyState::Init();

        Data::SetGNameLists(EntityLists);
        Data::SetGNameListsByID({});

        std::thread UpdatePIDThread(UpdatePID);
        std::thread UpdateThread(Update);
        std::thread UpdateKeyStateThread(KeyState::Update);
        std::thread UpdateActorsThread(Actors::Update);
        std::thread UpdatePlayersThread(Players::Update);
        std::thread UpdatePlayerFogsThread(Players::UpdateFogPlayers);
        std::thread UpdateVehiclesThread(Vehicles::Update);
        std::thread UpdateCameraThread(UpdateCamera);
        std::thread UpdateCenterPlayerThread(CenterPlayer::Run);
        std::thread SelfTestThread(SelfTest::Run);
        std::thread UpdateItemsThread(Items::Update);
        std::thread UpdateProjectsThread(Projects::Update);
        std::thread UpdateRadarThread(Radar::Update);
        std::thread UpdateRankThread(Rank::Update);
        
        UpdatePIDThread.join();
    }
};