#pragma once
#include <DMALibrary/Memory/Memory.h>
#include "common/Data.h"
#include "common/Entitys.h"
#include "common/Offset.h"
#include "Decrypt.h"
#include <Utils/FNVHash.h>
#include <atomic>
#include <array>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// FName 表：槽到名字经两级指针，布局随版本变化，用已知对象名自证缓存 / FName table: two pointer levels to name; layout varies, proven against known object name and cached
class GNames
{
public:
    struct Layout
    {
        int      Valid = 0;
        uint64_t Table = 0;
        int      ChunkSize = 0;
        int      TextOffset = 0x10;
        bool     Header16 = false;    // entry 头 2 字节：bit0 宽字符，长度 >>1，名字紧随 / Entry header 2 bytes: bit0 wide char, len >>1, name follows
        int      ChunkMode = 2;       // 0 明文，1 Arr 明文优先，2 严格 Xe / 0 plaintext, 1 Arr plaintext-first, 2 strict Xe
        int      ElemMode = 2;        // 第二个字段同枚举 / Same enum as previous field
        char     Sample[64] = {};
    };

    // 链上每一级无条件 Xe，默认严格 Xe，Arr 仅兜底 / Every chain level goes Xe unconditionally; strict Xe default, Arr fallback
    static uint64_t DecodePtr(uint64_t Raw, int Mode)
    {
        if (!Raw)
            return 0;
        if (Mode == 0)
            return Offset::IsValidPtr(Raw) ? Raw : 0;
        if (Mode == 1)
            return Decrypt::Arr(Raw);
        const uint64_t Dec = Decrypt::Xe(Raw);
        return Offset::IsValidPtr(Dec) ? Dec : 0;
    }

    static Layout& L()
    {
        static Layout Inst;
        return Inst;
    }

    static std::mutex& Lock()
    {
        static std::mutex Inst;
        return Inst;
    }

    // 解析 entry 原始字节为名字文本，仅接受可打印 ASCII / Parse raw entry bytes to name text, printable ASCII only
    static bool ParseEntryText(const char* Buf, int BufSize, const Layout& Lay, std::string& Out)
    {
        Out.clear();
        if (Lay.Header16)
        {
            // UE4.23+ 分配器格式：uint16 头加文本，无 NUL / UE4.23+ allocator: uint16 header plus text, no NUL
            uint16_t Hdr = 0;
            std::memcpy(&Hdr, Buf, sizeof(Hdr));
            const bool Wide = (Hdr & 1) != 0;
            const int Len = static_cast<int>(Hdr >> 1);
            if (Len <= 0 || Len > 100 || (Wide ? 2 + Len * 2 : 2 + Len) > BufSize)
                return false;

            Out.reserve(Len);
            if (Wide)
            {
                for (int i = 0; i < Len; ++i)
                    Out.push_back(Buf[2 + i * 2]);   // 类名为 ASCII，取低字节 / Class name is ASCII, take low byte
            }
            else
            {
                Out.assign(Buf + 2, Buf + 2 + Len);
            }
        }
        else
        {
            if (Lay.TextOffset < 0 || Lay.TextOffset >= BufSize)
                return false;
            const char* Text = Buf + Lay.TextOffset;
            int Len = 0;
            while ((Lay.TextOffset + Len) < BufSize && Text[Len])
                ++Len;
            if (Len <= 0)
                return false;
            Out.assign(Text, Text + Len);
        }

        for (char c : Out)
        {
            const unsigned char U = static_cast<unsigned char>(c);
            if (U < 0x20 || U > 0x7E)
                return false;
        }

        return !Out.empty();
    }

    // 读取名一次；失败返回 false 且不动缓存 / Read name once; failure returns false and leaves cache untouched
    static bool FetchName(int ID, const Layout& Lay, std::string& Out)
    {
        Out.clear();
        if (!Lay.Table || Lay.ChunkSize <= 0 || ID < 0)
            return false;

        const int64_t ChunkIdx = ID / Lay.ChunkSize;
        const int64_t ElemIdx = ID % Lay.ChunkSize;

        const uint64_t ChunkRaw = mem.Read<uint64_t>(Lay.Table + static_cast<uint64_t>(ChunkIdx) * 8);
        if (!ChunkRaw)
            return false;

        const uint64_t Chunk = DecodePtr(ChunkRaw, Lay.ChunkMode);
        if (!Chunk)
            return false;

        const uint64_t ElemRaw = mem.Read<uint64_t>(Chunk + static_cast<uint64_t>(ElemIdx) * 8);
        if (!ElemRaw)
            return false;

        const uint64_t Entry = DecodePtr(ElemRaw, Lay.ElemMode);
        if (!Entry)
            return false;

        char Buf[0x120] = {};
        if (!mem.Read(Entry, Buf, sizeof(Buf) - 1))
            return false;

        return ParseEntryText(Buf, static_cast<int>(sizeof(Buf)) - 1, Lay, Out);
    }

    // 自证锚点：PersistentLevel 名在各对局固定 / Self-check anchor: PersistentLevel name is fixed across matches
    static int TargetIndex()
    {
        if (GameData.CurrentLevel && GameData.Offset.count("ObjID"))
        {
            const int Raw = mem.Read<int>(GameData.CurrentLevel + GameData.Offset["ObjID"]);
            const int Idx = static_cast<int>(Decrypt::CIndex(static_cast<DWORD>(Raw)));
            if (Idx > 0)
                return Idx;
        }
        return 0;
    }

    static bool TryLayout(uint64_t Table, int ChunkSize, int TextOffset, bool Header16, int ChunkMode, int ElemMode)
    {
        Layout T;
        T.Valid = 1;
        T.Table = Table;
        T.ChunkSize = ChunkSize;
        T.TextOffset = TextOffset;
        T.Header16 = Header16;
        T.ChunkMode = ChunkMode;
        T.ElemMode = ElemMode;

        std::string Name;

        const int Idx = TargetIndex();
        if (Idx > 0 && FetchName(Idx, T, Name) && Name == "PersistentLevel")
        {
            Commit(T, Name);
            return true;
        }

        // 兜底：UE4 FName 表第 0 项恒为 None / Fallback: UE4 FName table entry 0 is always None
        Name.clear();
        if (FetchName(0, T, Name) && Name == "None")
        {
            Commit(T, Name);
            return true;
        }

        return false;
    }

    static void Commit(const Layout& In, const std::string& Sample)
    {
        L() = In;
        strncpy_s(L().Sample, Sample.c_str(), _TRUNCATE);
        std::printf("[GNames] layout table=0x%llX chunk=0x%X text=0x%X hdr16=%d chunkMode=%d elemMode=%d sample=%s\n",
            static_cast<unsigned long long>(In.Table), In.ChunkSize, In.TextOffset,
            In.Header16 ? 1 : 0, In.ChunkMode, In.ElemMode, L().Sample);
        std::fflush(stdout);
    }

    static bool Resolve()
    {
        std::lock_guard<std::mutex> Guard(Lock());
        if (L().Valid)
            return true;

        static std::atomic<uint64_t> LastTry{ 0 };
        const uint64_t Now = GetTickCount64();
        if (Now - LastTry.load() < 1500)
            return false;
        LastTry = Now;

        if (!GameData.GameBase || !GameData.Offset.count("GNames"))
            return false;

        const uint64_t SlotRaw = mem.Read<uint64_t>(GameData.GameBase + GameData.Offset["GNames"]);

        // 链路无条件记录一次，SlotRaw 为 0 也可见 / Log chain unconditionally; visible even when SlotRaw is 0
        {
            static std::atomic<int> Logged{ 0 };
            if (Logged.fetch_add(1) < 40)
            {
                std::printf("[GNames] chain base=0x%llX slotRva=0x%llX slotRaw=0x%llX\n",
                    static_cast<unsigned long long>(GameData.GameBase),
                    static_cast<unsigned long long>(GameData.Offset["GNames"]),
                    static_cast<unsigned long long>(SlotRaw));
                std::fflush(stdout);
            }
        }

        if (!SlotRaw)
            return false;

        // 确定性链路：槽与一级均解密，二级为表；首名非 None 则回退一级 / Deterministic chain: decrypt slot and level one, level two is table; fall back to one if name 0 is not None
        const uint64_t P1 = Decrypt::Xe(SlotRaw);
        const uint64_t P2Raw = (P1 && Offset::IsValidPtr(P1)) ? mem.Read<uint64_t>(P1) : 0;
        const uint64_t P2 = P2Raw ? Decrypt::Xe(P2Raw) : 0;

        static std::atomic<int> Logged2{ 0 };
        if (Logged2.fetch_add(1) < 40)
        {
            std::printf("[GNames] chain2 p1=0x%llX p2raw=0x%llX p2=0x%llX\n",
                static_cast<unsigned long long>(P1),
                static_cast<unsigned long long>(P2Raw),
                static_cast<unsigned long long>(P2));
            std::fflush(stdout);
        }

        std::vector<uint64_t> Tables;
        // 优先二级为表，再退回一级 / Prefer level two as table, fall back to level one
        if (P2 && Offset::IsValidPtr(P2))
            Tables.push_back(P2);
        if (P1 && Offset::IsValidPtr(P1) && P1 != P2)
            Tables.push_back(P1);
        // 兼容旧明文与 Arr 路径 / Keep legacy plaintext and Arr paths
        const uint64_t T0 = Decrypt::Arr(SlotRaw);
        if (T0 && Offset::IsValidPtr(T0) && T0 != P1)
            Tables.push_back(T0);

        const int Chunks[] = {
            static_cast<int>(GameData.Offset.count("ChunkSize") ? GameData.Offset["ChunkSize"] : 0x3FB8),
            0x2000
        };
        const struct { int Off; bool Hdr; } Texts[] = { {0x10, false}, {0x2, true}, {0x8, false} };
        // 严格 Xe 优先，其余兜底 / Strict Xe first, other modes as fallback
        const int Modes[][2] = { {2, 2}, {1, 1}, {2, 1}, {1, 2}, {0, 0} };

        for (uint64_t Tab : Tables)
        {
            for (int Cs : Chunks)
            {
                for (const auto& Tx : Texts)
                {
                    for (const auto& M : Modes)
                    {
                        if (TryLayout(Tab, Cs, Tx.Off, Tx.Hdr, M[0], M[1]))
                            return true;
                    }
                }
            }
        }

        return false;
    }

    // 旧接口：返回表基址，失败返回 0 / Legacy interface: return table base, 0 on failure
    static uint64_t GetGNamesPtr()
    {
        if (L().Valid)
            return L().Table;

        if (!GameData.GameBase || !GameData.Offset.count("GNames"))
            return 0;

        // 与 Resolve 同一链路：槽、一级、二级 / Same chain as Resolve: slot, level one, level two
        const uint64_t P1 = Decrypt::Xe(mem.Read<uint64_t>(GameData.GameBase + GameData.Offset["GNames"]));
        if (!P1 || !Offset::IsValidPtr(P1))
            return 0;
        const uint64_t P2 = Decrypt::Xe(mem.Read<uint64_t>(P1));
        return (P2 && Offset::IsValidPtr(P2)) ? P2 : P1;
    }

    static std::string GetName(int ID)
    {
        if (ID <= 0)
            return "fail";

        if (!L().Valid && !Resolve())
            return "fail";

        std::string Name;
        static std::atomic<int> Fails{ 0 };
        if (!FetchName(ID, L(), Name))
        {
            // 单次读失败常见，不据此作废布局，避免陷入节流窗口 / A single read failure is common; do not discard layout or enter throttle window
            if (Fails.fetch_add(1) >= 40)
            {
                Fails = 0;
                L().Valid = 0;
            }
            return "fail";
        }

        Fails = 0;
        return Name.empty() ? "fail" : Name;
    }

    // 批量补名，命中静态表带类型与显示名；单次限量避免拖垮绘制线程 / Batch name fill: static hits carry type and display name; capped per call to spare render thread
    static void ReadGNames(std::vector<int> ids)
    {
        if (ids.empty())
            return;

        // 表未解析成功时空转等待，Resolve 自证后再补 / Idle until Resolve self-checks succeeds before filling names
        if (!L().Valid && !Resolve())
            return;

        auto GNameData = Data::GetGNameListsAndGNameListsByID();
        auto GNameLists = GNameData.first;
        auto GNameListsByID = GNameData.second;

        int Fetched = 0;
        for (int ID : ids)
        {
            if (ID <= 0)
                continue;
            if (GNameListsByID.count(ID) > 0)
                continue;
            if (Fetched >= 1024)
                break;
            ++Fetched;

            const std::string Name = GetName(ID);
            if (Name == "fail" || Name.empty())
                continue;

            EntityInfo Info = Data::GetGNameListsItem(Name);
            if (Info.Type == EntityType::Unknown)
            {
                // 静态表未覆盖的类名按前缀关键字归类并清洗显示名 / Unmapped class names classified by prefix keywords, display name cleaned
                EntityInfo ByKey = ClassifyEntityByName(Name);
                if (ByKey.Type != EntityType::Unknown)
                {
                    Info.Type = ByKey.Type;
                    Info.WeaponType = ByKey.WeaponType;
                    Info.DisplayName = ByKey.DisplayName;
                }
                else if (Info.DisplayName == "Unknown" || Info.DisplayName.empty())
                    Info.DisplayName = Name;
            }

            Info.ID = ID;
            Info.Name = Name;

            GNameLists[Name] = Info;
            GNameListsByID[ID] = Info;
        }

        Data::SetGNameListsAndGNameListsByID(GNameLists, GNameListsByID);
    }

    // 批量预取合并为三次 scatter 读，替代逐物品串行单读 / Batch prefetch merges three scatter reads, replacing per-item serial reads
    static void WarmNames(const std::vector<int>& Ids, VMMDLL_SCATTER_HANDLE SharedScatter = nullptr)
    {
        if (Ids.empty())
            return;
        if (!L().Valid && !Resolve())
            return;
        const Layout Lay = L();
        if (!Lay.Table || Lay.ChunkSize <= 0)
            return;

        std::vector<int> Need;
        Need.reserve(Ids.size());
        std::unordered_set<int> Seen;
        Seen.reserve(Ids.size() * 2 + 1);
        for (int ID : Ids)
        {
            if (ID <= 0)
                continue;
            if (!Seen.insert(ID).second)
                continue;
            EntityInfo Cached = Data::GetGNameListsByIDItem(ID);
            if (Cached.ID > 0)
                continue;
            Need.push_back(ID);
        }
        if (Need.empty())
            return;
        if (Need.size() > 1024)
            Need.resize(1024);

        const bool OwnHandle = (SharedScatter == nullptr);
        VMMDLL_SCATTER_HANDLE hScatter = OwnHandle ? mem.CreateScatterHandle() : SharedScatter;
        if (!hScatter)
            return;

        // 第一层 chunk 指针，同 chunk 只读一次 / Layer one: chunk pointer, read once per chunk
        std::unordered_map<int64_t, uint64_t> ChunkRaw;
        ChunkRaw.reserve(Need.size() * 2 + 1);
        for (int ID : Need)
        {
            const int64_t CIdx = ID / Lay.ChunkSize;
            if (ChunkRaw.find(CIdx) == ChunkRaw.end())
            {
                ChunkRaw.emplace(CIdx, 0);
                mem.AddScatterRead(hScatter, Lay.Table + static_cast<uint64_t>(CIdx) * 8, &ChunkRaw[CIdx]);
            }
        }
        mem.ExecuteReadScatter(hScatter);

        // 第二层 entry 指针，按 chunk 解码后读取 / Layer two: entry pointer read after per-chunk decode
        struct Node2 { int ID; uint64_t Chunk; uint64_t ElemRaw; };
        std::vector<Node2> S2(Need.size());
        size_t N2 = 0;
        for (int ID : Need)
        {
            const int64_t CIdx = ID / Lay.ChunkSize;
            const int64_t EIdx = ID % Lay.ChunkSize;
            auto It = ChunkRaw.find(CIdx);
            if (It == ChunkRaw.end() || !It->second)
                continue;
            const uint64_t Chunk = DecodePtr(It->second, Lay.ChunkMode);
            if (!Chunk)
                continue;
            Node2& N = S2[N2];
            N.ID = ID;
            N.Chunk = Chunk;
            N.ElemRaw = 0;
            mem.AddScatterRead(hScatter, Chunk + static_cast<uint64_t>(EIdx) * 8, &N.ElemRaw);
            ++N2;
        }
        if (N2 == 0)
        {
            if (OwnHandle)
                mem.CloseScatterHandle(hScatter);
            return;
        }
        mem.ExecuteReadScatter(hScatter);

        // 第三层 entry 内容 / Layer three: entry content
        struct Node3 { int ID; uint64_t Entry; char Buf[0x120]; };
        std::vector<Node3> S3(N2);
        size_t N3 = 0;
        for (size_t i = 0; i < N2; ++i)
        {
            if (!S2[i].ElemRaw)
                continue;
            const uint64_t Entry = DecodePtr(S2[i].ElemRaw, Lay.ElemMode);
            if (!Entry)
                continue;
            Node3& N = S3[N3];
            N.ID = S2[i].ID;
            N.Entry = Entry;
            std::memset(N.Buf, 0, sizeof(N.Buf));
            mem.AddScatterReadRequest(hScatter, Entry, N.Buf, sizeof(N.Buf) - 1);
            ++N3;
        }
        if (N3 > 0)
            mem.ExecuteReadScatter(hScatter);
        if (OwnHandle)
            mem.CloseScatterHandle(hScatter);

        for (size_t i = 0; i < N3; ++i)
        {
            std::string Name;
            if (!ParseEntryText(S3[i].Buf, static_cast<int>(sizeof(S3[i].Buf)) - 1, Lay, Name))
                continue;

            EntityInfo Info = Data::GetGNameListsItem(Name);
            if (Info.Type == EntityType::Unknown)
            {
                EntityInfo ByKey = ClassifyEntityByName(Name);
                if (ByKey.Type != EntityType::Unknown)
                {
                    Info.Type = ByKey.Type;
                    Info.WeaponType = ByKey.WeaponType;
                    Info.DisplayName = ByKey.DisplayName;
                }
                else if (Info.DisplayName == "Unknown" || Info.DisplayName.empty())
                    Info.DisplayName = Name;
            }
            Info.ID = S3[i].ID;
            Info.Name = Name;
            Data::SetGNameListsAndGNameListsByIDItem(Name, Info, S3[i].ID, Info);
        }
    }

    static EntityInfo GetInfoByID(int ID)
    {
        EntityInfo entityInfo = Data::GetGNameListsByIDItem(ID);

        if (entityInfo.ID > 0) {
            return entityInfo;
        }

        std::string names = GetName(ID);

        if (names != "fail") {
            EntityInfo GNameItem = Data::GetGNameListsItem(names);

            if (GNameItem.Type == EntityType::Unknown)
            {
                EntityInfo ByKey = ClassifyEntityByName(names);
                if (ByKey.Type != EntityType::Unknown)
                {
                    GNameItem.Type = ByKey.Type;
                    GNameItem.WeaponType = ByKey.WeaponType;
                    GNameItem.DisplayName = ByKey.DisplayName;
                }
                else if (GNameItem.DisplayName == "Unknown" || GNameItem.DisplayName.empty())
                    GNameItem.DisplayName = names;
            }

            GNameItem.ID = ID;
            GNameItem.Name = names;

            Data::SetGNameListsAndGNameListsByIDItem(names, GNameItem, ID, GNameItem);
            return GNameItem;
        }

        return EntityInfo{};
    }

    static std::string GetNameByID(int ID)
    {
        EntityInfo entityInfo = Data::GetGNameListsByIDItem(ID);
        if (entityInfo.ID > 0) {
            return entityInfo.Name;
        }

        return GetName(ID);
    }

    // 旧接口仅保留编译兼容，已无实际用途 / Legacy interface kept for compile compatibility only, unused
    static void GetGNameLists()
    {
    }
};
