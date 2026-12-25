#pragma once
#include <DMALibrary/Memory/Memory.h>
#include <Common/Data.h>
#include <Common/Offset.h>
#include <Common/Entitys.h>
#include <Utils/Utils.h>
#include <Utils/Throttler.h>
#include <Hack/Decrypt.h>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <queue>
#include <vector>
#include <cmath>
#include <limits>
#include <Hack/GNames.h>
#include <Utils/Timer.h>
#include <Hack/Process.h>
#include <Hack/CenterPlayer.h>

inline std::queue<std::pair<std::string, PlayerRankList>> RankWorkQueue;
inline std::mutex RankQueueMutex;
inline std::condition_variable RankQueueCondition;
inline int PlayerRankWorkCount = 0;

inline uint8_t* xe_decrypt_container = (uint8_t*)VirtualAlloc(nullptr, 0x100, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);


class Players
{
public:
    
    static bool xe_init(const uint64_t offset)
    {
        const uintptr_t decrypt_ptr = *(uintptr_t*)(Process::Dump + offset);
        if (!decrypt_ptr)
            return false;

        uint8_t backup_bytes[0x100];

        mem.Read(decrypt_ptr, (void*)backup_bytes, sizeof(backup_bytes));

        *(uint16_t*)(xe_decrypt_container + 0x0) = static_cast<uint16_t>(0xB848);
        *(uintptr_t*)(xe_decrypt_container + 0x2) = decrypt_ptr + mem.Read<int32_t>((void*)(decrypt_ptr + 0x3)) + 7;

        memcpy(&xe_decrypt_container[0xA], &backup_bytes[0x7], 0x100 - 0xA);
    }

    static uintptr_t xe_decrypt(const uintptr_t encrypted)
    {
        typedef uintptr_t(__fastcall* xe_decrypt_fn_t)(uint64_t, uintptr_t);
        return xe_decrypt_fn_t(xe_decrypt_container)(0, encrypted);
    }

    static void LoadLists(int type)
    {
        std::unordered_map <std::string, int> PlayerWhiteLists;
        std::unordered_map <std::string, int> PlayerBlackLists;
        std::string filename = "Config/BlackLists.txt";
        if (type == 2) {
            filename = "Config/WhiteLists.txt";
        }

        std::ifstream file(filename);
        if (!file.is_open()) {
            return;
        }

        std::string line;
        while (std::getline(file, line)) {
            if (type == 2) {
                PlayerWhiteLists[line] = 1;
            }
            else {
                PlayerBlackLists[line] = 1;
            }
        }

        if (type == 2) {
            Data::SetPlayerWhiteLists(PlayerWhiteLists);
        }
        else {
            Data::SetPlayerBlackLists(PlayerBlackLists);
        }

        file.close();
    }

    static void SaveLists(int type) {

        std::unordered_map <std::string, int> PlayerWhiteLists = Data::GetPlayerWhiteLists();
        std::unordered_map <std::string, int> PlayerBlackLists = Data::GetPlayerBlackLists();
        std::string filename;
        std::unordered_map<std::string, int> currentList;

        if (type == 2) {
            filename = "Config/WhiteLists.txt";
            currentList = PlayerWhiteLists;
        }
        else {
            filename = "Config/BlackLists.txt";
            currentList = PlayerBlackLists;
        }

        std::ofstream file(filename);
        if (!file.is_open()) {
            return;
        }

        for (const auto& entry : currentList) {
            file << entry.first << std::endl;
        }

        file.close();
    }

    static void AddToBlackList(const std::string& name) {
        Data::DeletePlayerWhiteListsItem(name);
        SaveLists(2);
        Data::SetPlayerBlackListsItem(name, 1);
        SaveLists(1);
    }

    static void AddToWhiteList(const std::string& name) {
        Data::DeletePlayerBlackListsItem(name);
        SaveLists(1);
        Data::SetPlayerWhiteListsItem(name, 1);
        SaveLists(2);
    }

    static void RemoveList(const std::string& name) {
        Data::DeletePlayerBlackListsItem(name);
        Data::DeletePlayerWhiteListsItem(name);
        SaveLists(1);
        SaveLists(2);
    }

    static void ReadPlayerLists()
    {
        LoadLists(1);
        LoadLists(2);
    }

    static void UpdateFogPlayers()
    {
        while (true)
        {
            if (GameData.Scene != Scene::Gaming)
            {
                Sleep(GameData.ThreadSleep);
                continue;
            }

            std::unordered_map<uint64_t, FogPlayerInfo> FogPlayerInfos;
            TArray<uint64_t> DormantCharacterClientList = mem.Read<TArray<uint64_t>>(GameData.AntiCheatCharacterSyncManager + GameData.Offset["DormantCharacterClientList"]);
            for (auto FogPlayerEntity : DormantCharacterClientList.GetVector())
            {
                FogPlayerInfo FogPlayer;
                FogPlayerInfos[FogPlayerEntity] = FogPlayer;
            }

            Data::SetFogPlayers(FogPlayerInfos);

            std::this_thread::sleep_for(std::chrono::microseconds(1));
        }
    }

    static void UpdatePlayerLists()
    {
        if (GameData.Scene == Scene::Gaming)
        {
            auto PlayerBlackLists = Data::GetPlayerBlackLists();
            auto PlayerWhiteLists = Data::GetPlayerWhiteLists();
            auto LocalPlayerInfo = GameData.LocalPlayerInfo;
            // 常驻 scatter handle，PID 变化时才重建 / Persistent scatter handle, rebuilt only when PID changes
            static VMMDLL_SCATTER_HANDLE ScatterHandle = nullptr;
            static DWORD ScatterPid = 0;
            if (ScatterHandle == nullptr || ScatterPid != GameData.PID)
            {
                if (ScatterHandle != nullptr)
                    mem.CloseScatterHandle(ScatterHandle);
                ScatterHandle = mem.CreateScatterHandle();
                ScatterPid = GameData.PID;
            }
            if (ScatterHandle == nullptr)
                return;

            std::unordered_map<std::string, GamePlayerInfo> GPlayerLists;
            std::unordered_map<std::string, PlayerRankList> PlayerRankLists = Data::GetPlayerRankLists();

            std::vector<GamePlayerInfo> playerLists;
            // 先验 GameState 指针合法性，再限制 PlayerCount 上限，防垃圾值触发巨量分配 / Validate GameState pointer and cap PlayerCount to avoid huge allocations
            const int Cnt = mem.Read<int>(GameData.GameState + GameData.Offset["PlayerArray"] + 0x8);
            if (Utils::ValidPtr(GameData.GameState) || Cnt <= 0 || Cnt > 512)
            {
                return;
            }
            GameData.PlayerCount = Cnt;
            uint64_t* PlayerArrayBuffer = new uint64_t[GameData.PlayerCount];
            mem.Read(mem.Read<uint64_t>(GameData.GameState + GameData.Offset["PlayerArray"]), PlayerArrayBuffer, sizeof(uint64_t) * GameData.PlayerCount);
            std::vector<uint64_t> PlayerArray(PlayerArrayBuffer, PlayerArrayBuffer + GameData.PlayerCount);
            delete[] PlayerArrayBuffer;	// 玩家列表缓冲复用，避免轮询持续泄漏 / Reuse the player list buffer to avoid per-poll leaks

            for (auto& pPlayerInfo : PlayerArray)
            {
                GamePlayerInfo player;
                player.pPlayerInfo = pPlayerInfo;
                playerLists.push_back(player);
            }

            for (GamePlayerInfo& player : playerLists)
            {
                mem.AddScatterRead(ScatterHandle, player.pPlayerInfo + GameData.Offset["PlayerName"], (uint64_t*)&player.pPlayerName);
                mem.AddScatterRead(ScatterHandle, player.pPlayerInfo + GameData.Offset["PlayerStatusType"], (BYTE*)&player.StatusType);
                mem.AddScatterRead(ScatterHandle, player.pPlayerInfo + GameData.Offset["AccountId"], (uint64_t*)&player.pAccountId);
                mem.AddScatterRead(ScatterHandle, player.pPlayerInfo + GameData.Offset["TeamNumber"], (int*)&player.TeamID);
                mem.AddScatterRead(ScatterHandle, player.pPlayerInfo + GameData.Offset["SquadMemberIndex"], (int*)&player.SquadMemberIndex);
                mem.AddScatterRead(ScatterHandle, player.pPlayerInfo + GameData.Offset["PartnerLevel"], (EPartnerLevel*)&player.PartnerLevel);
                mem.AddScatterRead(ScatterHandle, player.pPlayerInfo + GameData.Offset["PubgIdData"], (FWuPubgIdData*)&player.PubgIdData);
                mem.AddScatterRead(ScatterHandle, player.pPlayerInfo + GameData.Offset["PlayerStatistics"], (int*)&player.KillCount);
                mem.AddScatterRead(ScatterHandle, player.pPlayerInfo + GameData.Offset["DamageDealtOnEnemy"], (float*)&player.DamageDealtOnEnemy);
                mem.AddScatterRead(ScatterHandle, player.pPlayerInfo + GameData.Offset["CharacterClanInfo"] + 0x20, (uint64_t*)&player.pClanName);
            }

            mem.ExecuteReadScatter(ScatterHandle);

            for (GamePlayerInfo& player : playerLists)
            {
                mem.AddScatterRead(ScatterHandle, player.pClanName, (FText*)&player.FClanName);
                mem.AddScatterRead(ScatterHandle, player.pPlayerName, (FText*)&player.FPlayerName);
                mem.AddScatterRead(ScatterHandle, player.pAccountId, (FText*)&player.FAccountId);
            }

            mem.ExecuteReadScatter(ScatterHandle);

            for (GamePlayerInfo& player : playerLists)
            {
                player.ClanName = Utils::UnicodeToAnsi(player.FClanName.buffer);
                player.AccountId = Utils::UnicodeToAnsi(player.FAccountId.buffer);
                player.PlayerName = Utils::UnicodeToAnsi(player.FPlayerName.buffer);
                player.TeamID = (player.TeamID >= 100000) ? (player.TeamID - 100000) : player.TeamID;
                player.IsMyTeam = GameData.LocalPlayerInfo.TeamID == player.TeamID;
                player.IsSelf = LocalPlayerInfo.Name == player.PlayerName;

                if (PlayerBlackLists.find(player.AccountId) != PlayerBlackLists.end()) {
                    player.ListType = 1;
                }
                else if (PlayerWhiteLists.find(player.AccountId) != PlayerWhiteLists.end()) {
                    player.ListType = 2;
                }

                if (player.PubgIdData.SurvivalTier > 0) player.PubgIdData.SurvivalLevel = (player.PubgIdData.SurvivalTier - 1) * 500 + player.PubgIdData.SurvivalLevel;

            }

            for (GamePlayerInfo& player : playerLists)
            {
                if (player.PlayerName == "") {
                    continue;
                }

                GPlayerLists[player.PlayerName] = player;

                if (PlayerRankLists.count(player.PlayerName) == 0 && (player.StatusType == 8 || player.StatusType == 12))
                {
                    PlayerRankList playerRankList;
                    PlayerRankLists[player.PlayerName] = playerRankList;
                    Data::SetPlayerRankListsItem(player.PlayerName, {});
                }
            }

            Data::SetPlayerLists(GPlayerLists);

        }
        else {
            Data::SetPlayerLists({});
        }
    }

    // 与 Decrypt::Xe 同源：xor -> rol cl -> xor -> rol rcx，纯本地计算 / Same as Decrypt::Xe locally: xor, rol cl, xor, rol rcx
    static uint64_t Xe(uint64_t Encrypted)
    {
        return Encrypted != NULL ? Decrypt::Xe(Encrypted) : NULL;
    };

    // 指针解密：明文直接用，非法才走 Xe / Pointer decrypt: plaintext first, Xe only when invalid
    static uint64_t Ptr(uint64_t Encrypted)
    {
        return Decrypt::Ptr(Encrypted);
    };

    // 不执行远程函数，可见性由内存读取判定 / No remote function calls; visibility judged from memory reads only

    static void DecryptedFloat(float* a1, unsigned int a2, char a3) {
        uint32_t v7[16] = { static_cast<uint32_t>(GameData.Offset["DecryptedHealthOffsets0"]), static_cast<uint32_t>(GameData.Offset["DecryptedHealthOffsets1"]), static_cast<uint32_t>(GameData.Offset["DecryptedHealthOffsets2"]), static_cast<uint32_t>(GameData.Offset["DecryptedHealthOffsets3"]),
                            static_cast<uint32_t>(GameData.Offset["DecryptedHealthOffsets4"]), static_cast<uint32_t>(GameData.Offset["DecryptedHealthOffsets5"]), static_cast<uint32_t>(GameData.Offset["DecryptedHealthOffsets6"]), static_cast<uint32_t>(GameData.Offset["DecryptedHealthOffsets7"]),
                            static_cast<uint32_t>(GameData.Offset["DecryptedHealthOffsets8"]), static_cast<uint32_t>(GameData.Offset["DecryptedHealthOffsets9"]), static_cast<uint32_t>(GameData.Offset["DecryptedHealthOffsets10"]), static_cast<uint32_t>(GameData.Offset["DecryptedHealthOffsets11"]),
                            static_cast<uint32_t>(GameData.Offset["DecryptedHealthOffsets12"]), static_cast<uint32_t>(GameData.Offset["DecryptedHealthOffsets13"]), static_cast<uint32_t>(GameData.Offset["DecryptedHealthOffsets14"]), static_cast<uint32_t>(GameData.Offset["DecryptedHealthOffsets15"])};

        auto* ptr = reinterpret_cast<unsigned char*>(a1); // 将 float 指针转为字节指针 / Cast float pointer to byte pointer
        for (unsigned int i = 0; i < a2; ++i) {
            char v5 = i + a3;
            ptr[i] ^= reinterpret_cast<char*>(v7)[v5 & 0x3F];
        }
    }

    static void Update()
    {
        Throttler Throttlered;
        Throttler ThrottleredSleep;
        auto hScatter = mem.CreateScatterHandle();
        std::unordered_map<uint64_t, tMapInfo> EnemyInfoMap;
        // 线程常驻 Player 缓存（仅本线程写），等价于 Data::GetPlayersData()，省去每轮深拷贝 / Thread-local player cache equivalent to Data::GetPlayersData()
        std::unordered_map<uint64_t, Player> PlayersData;
        float TimeSeconds = 0.f;
        while (true)
        {
            if (GameData.Scene != Scene::Gaming)
            {
                TimeSeconds = 0.f;
                GameData.FogPlayerCount = 0;
                EnemyInfoMap.clear();
                Data::SetPlayerLists({});
                GameData.LocalPlayerInfo = Player();
                Sleep(GameData.ThreadSleep);
                continue;
            }



            int FogPlayerCount = 0;

            std::unordered_map<uint64_t, Player> CachePlayers = Data::GetCachePlayers();
            // PlayersData 已改为线程常驻，FogPlayers 无用拷贝已删 / PlayersData is thread-resident; unused FogPlayers copy removed

            Throttlered.executeTask("UpdatePlayersData", std::chrono::milliseconds(88), [&hScatter, &CachePlayers, &PlayersData] {
                for (auto& Item : CachePlayers)
                {
                    Player& Player = Item.second;

                    mem.AddScatterRead(hScatter, Player.Entity + GameData.Offset["RootComponent"], (uint64_t*)&Player.RootComponent);
                    mem.AddScatterRead(hScatter, Player.Entity + GameData.Offset["CharacterMovement"], (uint64_t*)&Player.CharacterMovement);
                    mem.AddScatterRead(hScatter, Player.Entity + GameData.Offset["Mesh"], (uint64_t*)&Player.MeshComponent);
                    Player.Mesh3PComponent = 0;
                    mem.AddScatterRead(hScatter, Player.Entity + GameData.Offset["Mesh3P"], (uint64_t*)&Player.Mesh3PComponent);
                    mem.AddScatterRead(hScatter, Player.Entity + GameData.Offset["PlayerState"], (uint64_t*)&Player.PlayerState);
                    mem.AddScatterRead(hScatter, Player.Entity + GameData.Offset["GroggyHealth"], (float*)&Player.GroggyHealth);
                    mem.AddScatterRead(hScatter, Player.Entity + GameData.Offset["SpectatedCount"], (int*)&Player.SpectatedCount);
                    mem.AddScatterRead(hScatter, Player.Entity + GameData.Offset["LastTeamNum"], (int*)&Player.TeamID);
                    mem.AddScatterRead(hScatter, Player.Entity + GameData.Offset["CharacterName"], (uint64_t*)&Player.pCharacterName);
                    mem.AddScatterRead(hScatter, Player.Entity + GameData.Offset["CharacterState"], (ECharacterState*)&Player.CharacterState);
                    mem.AddScatterRead(hScatter, Player.Entity + GameData.Offset["AimOffsets"], (FRotator*)&Player.AimOffsets);
                    mem.AddScatterRead(hScatter, Player.Entity + GameData.Offset["WeaponProcessor"], (uint64_t*)&Player.WeaponProcessor);
                    mem.AddScatterRead(hScatter, Player.Entity + GameData.Offset["Gender"], (EGender*)&Player.Gender);
                    mem.AddScatterRead(hScatter, Player.Entity + GameData.Offset["bEncryptedHealth"], (BYTE*)&Player.bEncryptedHealth);
                    mem.AddScatterRead(hScatter, Player.Entity + GameData.Offset["EncryptedHealthOffset"], (unsigned char*)&Player.EncryptedHealthOffset);
                    mem.AddScatterRead(hScatter, Player.Entity + GameData.Offset["DecryptedHealthOffset"], (unsigned char*)&Player.DecryptedHealthOffset);
                    mem.AddScatterRead(hScatter, Player.Entity + GameData.Offset["BitContainerNormalValue"], (uint32_t*)&Player.BitContainer);
                }
                mem.ExecuteReadScatter(hScatter);

                for (auto& Item : CachePlayers)
                {
                    Player& Player = Item.second;


                    // 统一走 Ptr 自适应：明文直接用，密文才 Xe，避免二次解密 / Always use Ptr: plaintext as-is, Xe only for ciphertext
                    Player.RootComponent = Ptr(Player.RootComponent);
                    Player.CharacterMovement = Ptr(Player.CharacterMovement);
                    Player.PlayerState = Ptr(Player.PlayerState);
                    Player.MeshComponent = Ptr(Player.MeshComponent);
                    Player.Mesh3PComponent = Ptr(Player.Mesh3PComponent);


                    mem.AddScatterRead(hScatter, Player.pCharacterName, (FText*)&Player.CharacterName);
                    mem.AddScatterRead(hScatter, Player.MeshComponent + GameData.Offset["AnimScriptInstance"], (uint64_t*)&Player.AnimScriptInstance);
                    mem.AddScatterRead(hScatter, Player.RootComponent + GameData.Offset["ComponentLocation"], (FVector*)&Player.RootLocation);
                    // 死亡标记在 APlayerState 上 / Death flag lives on APlayerState
                    mem.AddScatterRead(hScatter, Player.PlayerState + GameData.Offset["PlayerStateKilled"], (BYTE*)&Player.bKilled);
                    // 昵称兜底：APlayerState+0x470 的 FString / Nickname fallback: FString at APlayerState+0x470
                    mem.AddScatterRead(hScatter, Player.PlayerState + GameData.Offset["PlayerName"], &Player.PlayerStateNameRaw);
                }
                mem.ExecuteReadScatter(hScatter);

                auto GamePlayerLists = Data::GetPlayerLists();

                // 自己只认 PlayerController+0x4B0 的本地 Pawn，观战时 CameraViewTarget 指向别人 / Self is the local Pawn at PlayerController+0x4B0; CameraViewTarget points elsewhere when spectating
                const bool IsCameraOwner = CenterPlayer::IsCameraOwner();
                uint64_t SelfEntity = IsCameraOwner ? CenterPlayer::S.Pawn : GameData.AcknowledgedPawn;

                // 该链路可能整段读成 0：用 Mesh 的 ComponentToWorld 与相机位置最接近者兜底（5 米内） / Chain may read all-zero: fall back to the Mesh ComponentToWorld nearest the camera within 5 m
                if (SelfEntity == 0 && GameData.Camera.Location.Length() > 1.0f)
                {
                    float BestDist = 500.0f;
                    for (const auto& Entry : CachePlayers)
                    {
                        const Player& Cand = Entry.second;
                        if (!Cand.MeshComponent)
                            continue;

                        float CTW[12] = {};
                        if (!mem.Read(Cand.MeshComponent + GameData.Offset["ComponentToWorld"], CTW, sizeof(CTW)))
                            continue;

                        const float QN = std::sqrt(CTW[0] * CTW[0] + CTW[1] * CTW[1] + CTW[2] * CTW[2] + CTW[3] * CTW[3]);
                        if (!(QN > 0.9f && QN < 1.1f))
                            continue;

                        const FVector CandLoc(CTW[4], CTW[5], CTW[6]);
                        if (!std::isfinite(CandLoc.X) || !std::isfinite(CandLoc.Y) || !std::isfinite(CandLoc.Z))
                            continue;

                        const float D = GameData.Camera.Location.Distance(CandLoc);
                        if (std::isfinite(D) && D < BestDist)
                        {
                            BestDist = D;
                            SelfEntity = Cand.Entity;
                        }
                    }
                }

                // 队伍基准只认自己实体的 TeamID，避免观战或自由视角写入别人的队号 / Team base uses the own entity TeamID only
                int TeamBase = GameData.LocalPlayerTeamID;
                if (SelfEntity != 0)
                {
                    for (const auto& Entry : CachePlayers)
                    {
                        if (Entry.second.Entity == SelfEntity)
                        {
                            const int T = Entry.second.TeamID;
                            TeamBase = (T >= 100000) ? (T - 100000) : T;
                            break;
                        }
                    }
                }
                GameData.LocalPlayerTeamID = TeamBase;

                // 观战本机人数：本轮找到自己才更新，否则归 0 防残留 / Spectator count updated only when self is found, else reset to 0
                bool SelfFound = false;

                for (auto& Item : CachePlayers)
                {
                    Player& Player = Item.second;

                    if (SelfEntity != 0 && Player.Entity == SelfEntity)
                    {
                        Player.IsMe = true;
                        SelfFound = true;
                        GameData.SelfSpectatedCount = Player.SpectatedCount;	// 观战本机的人数 / Spectator count
                    }
                    Player.TeamID = (Player.TeamID >= 100000) ? (Player.TeamID - 100000) : Player.TeamID;
                    Player.IsMyTeam = Player.TeamID == TeamBase;
                    Player.InScreen = true;
                    Player.Name = Utils::RemoveBracketsAndTrim(Utils::UnicodeToAnsi(Player.CharacterName.buffer));

                    // CharacterName 为空时用 PlayerState 的 FString 兜底 / Empty CharacterName falls back to the PlayerState FString
                    if (Player.Name.empty()
                        && Offset::IsValidPtr(Player.PlayerStateNameRaw.Data)
                        && Player.PlayerStateNameRaw.Num > 0
                        && Player.PlayerStateNameRaw.Num <= 64)
                    {
                        wchar_t RawName[64] = {};
                        if (mem.Read(Player.PlayerStateNameRaw.Data, RawName, Player.PlayerStateNameRaw.Num * sizeof(wchar_t)))
                            Player.Name = Utils::RemoveBracketsAndTrim(Utils::UnicodeToAnsi((char*)RawName));
                    }

                    GamePlayerInfo PlayerInfo = GamePlayerLists[Player.Name];

                    Player.ClanName = PlayerInfo.ClanName;
                    Player.SurvivalLevel = PlayerInfo.PubgIdData.SurvivalLevel;
                    Player.PartnerLevel = PlayerInfo.PartnerLevel;
                    Player.DamageDealtOnEnemy = PlayerInfo.DamageDealtOnEnemy;
                    Player.KillCount = PlayerInfo.KillCount;
                    Player.ListType = PlayerInfo.ListType;
                    Player.SquadMemberIndex = PlayerInfo.SquadMemberIndex;
                    Player.AccountId = PlayerInfo.AccountId;

                    FVector2D WorldToScreen = VectorHelper::WorldToScreen(Player.Location);

                    if (!Player.IsMe && (WorldToScreen.X < -100 || WorldToScreen.X > GameData.Config.Overlay.ScreenWidth + 100 || WorldToScreen.Y < -100 || WorldToScreen.Y > GameData.Config.Overlay.ScreenHeight + 100))
                    {
                        Player.InScreen = false;
                        continue;
                    }

                    mem.AddScatterRead(hScatter, Player.AnimScriptInstance + GameData.Offset["PreEvalPawnState"], (EAnimPawnState*)&Player.PreEvalPawnState);
                    mem.AddScatterRead(hScatter, Player.WeaponProcessor + GameData.Offset["EquippedWeapons"], (uint64_t*)&Player.EquippedWeapons);
                    mem.AddScatterRead(hScatter, Player.WeaponProcessor + GameData.Offset["CurrentWeaponIndex"], (BYTE*)&Player.CurrentWeaponIndex);
                }

                // 本轮未找到自己：观战数归 0 / Self not found this round: spectator count reset to 0
                if (!SelfFound)
                    GameData.SelfSpectatedCount = 0;

                mem.ExecuteReadScatter(hScatter);

                for (auto& Item : CachePlayers)
                {
                    Player& Player = Item.second;

                    if (!Player.InScreen)
                    {
                        continue;
                    }

                    if (Player.CurrentWeaponIndex >= 0 && Player.CurrentWeaponIndex < 8)
                    {
                        mem.AddScatterRead(hScatter, Player.EquippedWeapons + Player.CurrentWeaponIndex * 8, (uint64_t*)&Player.CurrentWeapon);
                    }
                }

                mem.ExecuteReadScatter(hScatter);

                for (auto& Item : CachePlayers)
                {
                    Player& Player = Item.second;

                    if (!Player.InScreen)
                    {
                        continue;
                    }

                    Player.WeaponID = 0;	// 本轮未读到武器即清零，避免二次解密 / Clear weapon ID when not read this round to avoid double decryption
                    if (Player.CurrentWeapon > 0)
                    {
                        mem.AddScatterRead(hScatter, Player.CurrentWeapon + GameData.Offset["ObjID"], (int*)&Player.WeaponID);
                        mem.AddScatterRead(hScatter, Player.CurrentWeapon + GameData.Offset["WeaponConfig_WeaponClass"], (EWeaponClass*)&Player.WeaponClass);

                        if (Player.IsMe) { 
                            mem.AddScatterRead(hScatter, Player.CurrentWeapon + GameData.Offset["ElapsedCookingTime"], (float*)&Player.ElapsedCookingTime);
                            mem.AddScatterRead(hScatter, Player.AnimScriptInstance + GameData.Offset["bIsScoping_CP"], (bool*)&Player.IsScoping);
                        }
                    }
                }

                mem.ExecuteReadScatter(hScatter);

                // 武器 ID 解出后立即 WarmNames 预热并当轮兜底查询，避免类名 Unknown 导致不绘制 / Warm weapon names right after decryption with same-round fallback lookup
                std::vector<int> WeaponNameIds;
                WeaponNameIds.reserve(CachePlayers.size());
                for (auto& Item : CachePlayers)
                {
                    Player& Player = Item.second;

                    if (!Player.InScreen) continue;	// 屏外未读武器时 WeaponID 沿用上轮已解值 / Off-screen: keep last decrypted WeaponID
                    Player.WeaponID = Decrypt::CIndex(Player.WeaponID);
                    if (Player.WeaponID > 0)
                        WeaponNameIds.push_back(Player.WeaponID);
                }
                if (!WeaponNameIds.empty())
                    GNames::WarmNames(WeaponNameIds, hScatter);

                for (auto& Item : CachePlayers)
                {
                    Player& Player = Item.second;

                    Player.WeaponEntityInfo = Data::GetGNameListsByIDItem(Player.WeaponID);
                    if (Player.WeaponID > 0 && Player.WeaponEntityInfo.ID <= 0)
                        Player.WeaponEntityInfo = GNames::GetInfoByID(Player.WeaponID);
                    Player.WeaponName = Player.WeaponEntityInfo.DisplayName;

                    PlayersData[Player.Entity] = Player;
                }
                });

            for (auto& Item : CachePlayers)
            {
                Player& Player = Item.second;

                if (PlayersData.count(Player.Entity) > 0)
                {
                    Player = PlayersData[Player.Entity];
                    Player.InScreen = true;
                }
            }

            for (auto& Item : CachePlayers)
            {
                Player& Player = Item.second;

                // 读失败时缓冲不写入；NaN 哨兵仅表示未读到 / Failed reads leave buffers untouched; NaN sentinel means no data
                Player.Health = std::numeric_limits<float>::quiet_NaN();

                // 血量取 0x9D8 密文块首 8 字节，ct[3]^0x1D 还原字节 2，指数恒 0x42 / Health from 0x9D8 cipher block: ct[3]^0x1D restores byte 2, exponent fixed 0x42
                Player.HealthCipher = 0;
                mem.AddScatterRead(hScatter, Player.Entity + GameData.Offset["Health"], (uint64_t*)&Player.HealthCipher);
                // SDK: ATslCharacterBase+0xA08 为血量上限（100.0），0x9C0 在本版非 float / SDK: ATslCharacterBase+0xA08 is max health (100.0); 0x9C0 is not a float here
                mem.AddScatterRead(hScatter, Player.Entity + GameData.Offset["HealthMax"], (float*)&Player.HealthMax);

                mem.AddScatterRead(hScatter, Player.MeshComponent + GameData.Offset["Eyes"], (int*)&Player.Eyes);
                mem.AddScatterRead(hScatter, Player.MeshComponent + GameData.Offset["StaticMesh"], (uint64_t*)&Player.StaticMesh);
                mem.AddScatterRead(hScatter, Player.MeshComponent + GameData.Offset["StaticMesh"] + 0x8, (int*)&Player.BoneCountAlt);
                // 第二候选 Mesh3P，Mesh 无效时改用 / Second candidate Mesh3P when Mesh is invalid
                Player.StaticMesh3P = 0;
                Player.BoneCount3P = 0;
                if (Player.Mesh3PComponent)
                {
                    mem.AddScatterRead(hScatter, Player.Mesh3PComponent + GameData.Offset["StaticMesh"], (uint64_t*)&Player.StaticMesh3P);
                    mem.AddScatterRead(hScatter, Player.Mesh3PComponent + GameData.Offset["StaticMesh"] + 0x8, (int*)&Player.BoneCount3P);
                }
                mem.AddScatterRead(hScatter, Player.MeshComponent + GameData.Offset["bAlwaysCreatePhysicsState"], (UCHAR*)&Player.bAlwaysCreatePhysicsState);
                mem.AddScatterRead(hScatter, Player.MeshComponent + GameData.Offset["ComponentToWorld"], (FTransform*)&Player.ComponentToWorld);
                mem.AddScatterRead(hScatter, Player.RootComponent + GameData.Offset["ComponentLocation"], (FVector*)&Player.RootLocation);


            }

            mem.ExecuteReadScatter(hScatter);

            // 骨骼数组位于 SMC+0x8C8（226 节），0xAF8 恒空；无效则整帧丢弃骨骼 / Bone array at SMC+0x8C8 (226 entries); 0xAF8 is empty; drop bones if invalid
            for (auto& Item : CachePlayers)
            {
                Player& Player = Item.second;

                auto BoneOk = [](uint64_t Sm, int Cnt) {
                    return Cnt >= 64 && Cnt <= 512
                        && Sm >= 0x1000000 && Sm <= 0x7FFFFFF00000 && (Sm % 8) == 0;
                };
                const bool Ok = BoneOk(Player.StaticMesh, Player.BoneCountAlt);
                // Mesh 无效时试用 Mesh3P（Entity+0x820）的静态网格骨骼数组 / Fall back to Mesh3P (Entity+0x820) static mesh bone array
                const bool Ok3P = BoneOk(Player.StaticMesh3P, Player.BoneCount3P);

                if (!Ok && Ok3P)
                {
                    Player.StaticMesh = Player.StaticMesh3P;
                    Player.BoneCountAlt = Player.BoneCount3P;
                }
                else if (!Ok)
                {
                    Player.StaticMesh = 0;
                }
            }

            // 坐标在此定稿共用；SMC ComponentToWorld 保证框骨对齐，非法或跳变沿用上次值 / Position finalized here; SMC ComponentToWorld aligns box and skeleton, invalid jumps keep last value
            {
                // 跳变阈值按真实帧间隔换算，不写死距离 / Jump threshold scaled by the real frame interval
                static unsigned long long LastLocTickMs = 0;
                const unsigned long long NowLocTickMs = static_cast<unsigned long long>(GetTickCount64());
                float DtSec = 0.1f;
                if (LastLocTickMs != 0)
                    DtSec = static_cast<float>(NowLocTickMs - LastLocTickMs) / 1000.0f;
                LastLocTickMs = NowLocTickMs;
                DtSec = std::clamp(DtSec, 0.01f, 5.0f);

                for (auto& Item : CachePlayers)
                {
                    Item.second.LocDeltaSeconds = DtSec;
                }
            }

            for (auto& Item : CachePlayers)
            {
                Player& Player = Item.second;

                // 上一帧恢复值供绘制用，不作帧间比对基准 / Restored value is display-only, not a comparison baseline
                const FVector PrevLoc = Player.LastGoodLocation;
                const bool HadPrev = Player.bLocationValid;

                // 两个独立坐标源（SMC ComponentToWorld 与 RootComponent），任一通过即采用 / Two independent sources (SMC ComponentToWorld, RootComponent); any valid one wins
                const FVector Cand[2] = { Player.RootLocation, Player.ComponentToWorld.Translation };

                FVector NewLoc(0.f, 0.f, 0.f);
                bool GotOne = false;

                for (int i = 0; i < 2; i++)
                {
                    const FVector Cur = Cand[i];
                    const bool Finite = std::isfinite(Cur.X) && std::isfinite(Cur.Y) && std::isfinite(Cur.Z);
                    // 世界坐标厘米制，超出 ±1e6 视为垃圾 / World scale in cm; beyond ±1e6 is garbage
                    const bool InRange = Finite && std::fabs(Cur.X) < 1200000.0f
                        && std::fabs(Cur.Y) < 1200000.0f && std::fabs(Cur.Z) < 200000.0f
                        && (std::fabs(Cur.X) + std::fabs(Cur.Y) + std::fabs(Cur.Z)) > 1.0f;
                    if (!InRange)
                        continue;

                    if (HadPrev)
                    {
                        const float Delta = Cur.Distance(PrevLoc);
                        // 单帧位移上限按实际帧间隔换算：60 m/s 上限，间隔下限 0.05s / Per-frame displacement limit: 60 m/s cap with a 0.05 s interval floor
                        constexpr float MaxSpeedCmPerSec = 6000.0f;
                        const float Dt = std::clamp(Player.LocDeltaSeconds, 0.05f, 2.0f);
                        const float MaxStep = MaxSpeedCmPerSec * Dt;

                        if (!std::isfinite(Delta) || Delta > MaxStep)
                            continue;
                    }

                    NewLoc = Cur;
                    GotOne = true;
                    break;
                }

                if (GotOne)
                {
                    Player.Location = NewLoc;
                    Player.LastGoodLocation = NewLoc;
                    Player.bLocationValid = true;
                    Player.LocationMissFrames = 0;
                    Player.LastLocationOkMs = GetTickCount64();
                }
                else
                {
                    // 停绘改为时间判据：700ms 内读不到才判丢，短暂抖动沿用上帧值 / Stop-drawing uses a time criterion: 700 ms tolerance keeps brief jitter smooth
                    if (Player.LocationMissFrames < 255)
                        Player.LocationMissFrames++;

                    const uint64_t NowMs = GetTickCount64();
                    const bool Expired = Player.LastLocationOkMs == 0
                        || (NowMs - Player.LastLocationOkMs) > 700;

                    if (Expired)
                    {
                        Player.bLocationValid = false;
                    }
                    else if (HadPrev)
                    {
                        Player.Location = PrevLoc;
                    }
                    else
                    {
                        Player.bLocationValid = false;
                    }
                }
            }

            // 血量仅在明确读到 0 时判死，读不到沿用上次值，避免误杀 / Death only on explicit zero health; unknown keeps the last value
            for (auto& Item : CachePlayers)
            {
                Player& Player = Item.second;

                // 上限先行校验，用于约束血量解密候选 / Validate max health first; it constrains health decode candidates
                if (!std::isfinite(Player.HealthMax) || Player.HealthMax < 1.0f || Player.HealthMax > 1000.0f)
                    Player.HealthMax = 100.0f;

                // 血量解密：ct[3]^0x1D 还原字节 2，指数在 0x40/0x41/0x42 中按上限选择 / Health decode: ct[3]^0x1D restores byte 2; exponent chosen from 0x40/0x41/0x42 by max health
                if (Player.HealthCipher != 0)
                    Player.Health = Decrypt::Health(Player.HealthCipher, Player.HealthMax);

                const bool Valid = std::isfinite(Player.Health)
                    && Player.Health >= 0.0f
                    && Player.Health <= Player.HealthMax + 1.0f;	// 允许 1 点浮点余量 / Allow 1 point of float tolerance

                if (Valid)
                {
                    Player.LastGoodHealth = Player.Health;
                    Player.bHealthUnknown = false;
                }
                else
                {
                    // 读不到时沿用上次血量并标记未知 / Keep the last health and flag unknown when unreadable
                    Player.Health = Player.LastGoodHealth;
                    Player.bHealthUnknown = true;
                }

                if (!std::isfinite(Player.GroggyHealth) || Player.GroggyHealth < 0.0f || Player.GroggyHealth > 1000.0f)
                    Player.GroggyHealth = 0.0f;


                // 物理状态 4 为尸体残骸；死亡判定统一在后面循环处理 / State 4 is ragdoll; death is decided in the later loop only

                if (!Player.bLocationValid)
                {
                    // 无有效坐标，投影无意义 / No valid position: skip projection
                    Player.InScreen = false;
                    continue;
                }

                {
                    FVector2D WorldToScreen = VectorHelper::WorldToScreen(Player.Location);

                    // 投影失败返回 INFINITY，NaN 比较恒假，这里显式判 / Projection failure returns INFINITY; checked explicitly since NaN compares false
                    if (!std::isfinite(WorldToScreen.X) || !std::isfinite(WorldToScreen.Y)
                        || WorldToScreen.X < -100 || WorldToScreen.X > GameData.Config.Overlay.ScreenWidth + 100
                        || WorldToScreen.Y < -100 || WorldToScreen.Y > GameData.Config.Overlay.ScreenHeight + 100)
                    {
                        Player.InScreen = false;
                        continue;
                    }
                }

                if (!Player.InScreen || Player.IsMe || Player.IsMyTeam)
                {
                    continue;
                }

                for (EBoneIndex Bone : SkeletonLists::Bones)
                {
                    int BoneIndex = Bone;
                    mem.AddScatterRead(hScatter, Player.StaticMesh + (static_cast<unsigned long long>(BoneIndex) * 0x30), (FTransform*)&Player.Skeleton.Bones[Bone]);
                }
            }

            mem.ExecuteReadScatter(hScatter);


            for (auto& Item : CachePlayers)
            {
                Player& Player = Item.second;

                Player.IsVisible = Player.Eyes >= GameData.LocalPlayerInfo.Eyes;
                Player.Distance = GameData.Camera.Location.Distance(Player.Location) / 100.0f;
                Player.IsAimMe = false;
                Player.AimRayOrigin = FVector();

                // GroggyHealth 越界归零，防垃圾正值误判倒地 / Out-of-range GroggyHealth resets to zero
                if (!std::isfinite(Player.GroggyHealth) || Player.GroggyHealth < 0.0f || Player.GroggyHealth > 1000.0f)
                    Player.GroggyHealth = 0.0f;

                // 死亡判定：bKilled 优先于血量；PlayerState 连续两帧为空也判死 / Death: bKilled beats health; two consecutive null PlayerState frames also mean dead
                static std::unordered_map<uint64_t, int> Ps0Frames;
                if (Player.IsMe) Ps0Frames[Player.Entity] = 0;
                else if (Player.PlayerState == 0) Ps0Frames[Player.Entity] += 1;
                else Ps0Frames[Player.Entity] = 0;
                const bool ExplicitDead = (Player.bKilled != 0) || (Ps0Frames[Player.Entity] >= 2);

                Player.State = ExplicitDead ? CharacterState::Dead :
                    (Player.LastGoodHealth > 0.0f || Player.bHealthUnknown) ? CharacterState::Alive :
                    Player.GroggyHealth > 0.0f ? CharacterState::Groggy :
                    CharacterState::Dead;

                Player.bGroggy = (Player.State == CharacterState::Groggy);
                Player.bDead = (Player.State == CharacterState::Dead);

                if (Player.CharacterState == ECharacterState::Offline)
                {
                    // 掉线 / Disconnected
                    Player.RadarState = ECharacterIconType::Quitter;
                }
                else if (Player.State == CharacterState::Groggy)
                {
                    // 倒地 / Downed
                    Player.RadarState = ECharacterIconType::Groggy;
                }

                float TimeStampDelta = GameData.WorldTimeSeconds - EnemyInfoMap[Player.Entity].TimeStamp;
                EnemyInfoMap[Player.Entity].TimeStamp = GameData.WorldTimeSeconds;
                // 位置记录 / Position record
                [&] {
                    auto& PosInfo = EnemyInfoMap[Player.Entity].PosInfo.Info;

                    if (Player.State == CharacterState::Dead) {
                        PosInfo.clear();
                    }
                    else {

                        if (TimeStampDelta)
                            PosInfo.push_front({ GameData.WorldTimeSeconds, Player.Location });

                        if (PosInfo.size() > 200)
                            PosInfo.pop_back();

                        float SumTimeDelta = 0.0f;
                        FVector SumPosDif;

                        for (size_t i = 1; i < PosInfo.size(); i++) {
                            const float DeltaTime = PosInfo[i - 1].Time - PosInfo[i].Time;
                            const FVector DeltaPos = PosInfo[i - 1].Pos - PosInfo[i].Pos;
                            const FVector DeltaVelocity = DeltaPos * (1.0f / DeltaTime);
                            const float DeltaSpeedPerHour = DeltaVelocity.Length() / 100.0f * 3.6f;

                            if (DeltaTime > 0.05f || DeltaSpeedPerHour > 500.0f) {
                                PosInfo.clear();
                            }
                            else {
                                SumTimeDelta = SumTimeDelta + DeltaTime;
                                SumPosDif = SumPosDif + DeltaPos;

                                if (SumTimeDelta > 0.15f)
                                    break;
                            }
                        }
                        if (SumTimeDelta > 0.1f) {
                            Player.Velocity = SumPosDif * (1.0f / SumTimeDelta);
                        }
                    }
                    }();

                PlayersData[Player.Entity] = Player;

                if (Player.IsMe)
                {

                    GameData.LocalPlayerInfo = Player;
                    GameData.LocalPlayerTeamID = Player.TeamID;
                }

                if (!Player.InScreen || Player.IsMe || Player.IsMyTeam)
                {
                    continue;
                }

                // 先刷新骨骼世界坐标，视线判定必须用本帧数据 / Refresh bone world positions first; aim check uses current-frame data
                for (EBoneIndex Bone : SkeletonLists::Bones)
                {
                    Player.Skeleton.LocationBones[Bone] = VectorHelper::GetBoneWithRotation(Player.Skeleton.Bones[Bone], Player.ComponentToWorld);
                    Player.Skeleton.ScreenBones[Bone] = VectorHelper::WorldToScreen(Player.Skeleton.LocationBones[Bone]);
                }

                // 杀意感知：敌→我的 Yaw/Pitch 与敌人 AimOffsets(0x1A30) 逐轴比对，阈值 2 度 / Aimed-at check: compare enemy-to-me Yaw/Pitch with AimOffsets (0x1A30), 2-degree threshold
                {
                    FVector AimFov = VectorHelper::CalculateAngles(Player.Location, GameData.LocalPlayerInfo.Location);
                    FRotator AmiMz = Player.AimOffsets;
                    AmiMz.Clamp();

                    // ±180° 边界直接相减会出错，需按角度差处理 / Wrap-aware angle difference at the ±180° boundary
                    float YawDelta = std::fmod(std::abs(AimFov.X - AmiMz.Yaw), 360.0f);
                    if (YawDelta > 180.0f)
                        YawDelta = 360.0f - YawDelta;

                    const int32_t AimX = int32_t(YawDelta);
                    const int32_t AimY = int32_t(std::abs(AimFov.Y - AmiMz.Pitch));

                    if (AimX <= 2 && AimY <= 2)
                    {
                        Player.IsAimMe = true;

                        auto LIt = Player.Skeleton.LocationBones.find(static_cast<int>(EBoneIndex::Head));
                        Player.AimRayOrigin = (LIt != Player.Skeleton.LocationBones.end()) ? LIt->second : Player.Location;
                    }
                }

            }

            Data::SetPlayers(CachePlayers);
            Data::SetPlayersData(PlayersData);
            GameData.FogPlayerCount = FogPlayerCount;
            // 轮末 sleep 2ms 让出 CPU，保持 88ms 节拍 / Sleep 2 ms per round to yield CPU without affecting the 88 ms cadence
            Sleep(2);
        }
        mem.CloseScatterHandle(hScatter);
    }
};
