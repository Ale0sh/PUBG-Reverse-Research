#pragma once

#include <windows.h>
#include <cstdint>
#include <string>
#include <iostream>
#include <cmath>

#include <Common/Data.h>
#include <Common/Offset.h>
#include <Hack/CenterPlayer.h>
#include <Hack/Decrypt.h>
#include <Hack/GNames.h>
#include <Utils/Utils.h>
#include <cstdio>
#include <share.h>
#include <io.h>
#include <Utils/ue4math/matrix.h>

// 自检：勾选后按周期输出链路常量与实体取样，定位坐标/骨骼/血量/距离/物资偏移问题 / Self-test: periodically dumps chain constants and entity samples to locate coordinate, bone, health, distance and item offset issues
namespace SelfTest
{
	inline bool Enabled = false;
	inline int IntervalMs = 1000;
	inline unsigned long long Rounds = 0;

	inline const char* SceneName()
	{
		switch (GameData.Scene)
		{
		case Scene::Gaming: return "Gaming";
		case Scene::Lobby: return "Lobby";
		default: return "FindProcess";
		}
	}

	inline void DumpChain()
	{
		Utils::Log(0, "[SELFTEST] round=%llu pid=%u base=0x%llX scene=%s map=%s players=%d",
			Rounds, GameData.PID, static_cast<unsigned long long>(GameData.GameBase), SceneName(),
			GameData.MapName.empty() ? "-" : GameData.MapName.c_str(), GameData.PlayerCount);

		const uint64_t Slot = mem.Read<uint64_t>(GameData.GameBase + GameData.Offset["XenuineDecrypt"]);
		const uint64_t RawUw = mem.Read<uint64_t>(GameData.GameBase + GameData.Offset["UWorld"]);
		const uint16_t Mz = mem.Read<uint16_t>(GameData.GameBase);
		Utils::Log(0, "[SELFTEST] heartbeat update=%llu camera=%llu", GameData.UpdateRounds, GameData.CameraRounds);
		Utils::Log(0, "[SELFTEST] probe mz=0x%04X slot=0x%llX raw_uw=0x%llX xe_uw=0x%llX gnames=0x%llX",
			Mz, static_cast<unsigned long long>(Slot), static_cast<unsigned long long>(RawUw),
			static_cast<unsigned long long>(Decrypt::Ptr(RawUw)),
			static_cast<unsigned long long>(GameData.GNames));

		Utils::Log(0, "[SELFTEST] menu show=%d key=0x%X selftest=%d t=%llums",
			GameData.Config.Menu.Show ? 1 : 0, GameData.Config.Menu.ShowKey,
			GameData.Config.Menu.SelfTest ? 1 : 0,
			static_cast<unsigned long long>(GameData.Config.Menu.SelfTestIntervalMs));

		Utils::Log(0, "[SELFTEST] chain uworld=0x%llX gs=0x%llX level=0x%llX actorArray=0x%llX pc=0x%llX pawn=0x%llX vm=0x%llX",
			static_cast<unsigned long long>(GameData.UWorld),
			static_cast<unsigned long long>(GameData.GameState),
			static_cast<unsigned long long>(GameData.CurrentLevel),
			static_cast<unsigned long long>(GameData.ActorArray),
			static_cast<unsigned long long>(GameData.PlayerController),
			static_cast<unsigned long long>(GameData.AcknowledgedPawn),
			static_cast<unsigned long long>(GameData.PlayerCameraManager));

		Utils::Log(0, "[SELFTEST] offsets objid=0x%llX level=0x%llX actors=0x%llX pcm=0x%llX viewtarget=0x%llX",
			static_cast<unsigned long long>(GameData.Offset["ObjID"]),
			static_cast<unsigned long long>(GameData.Offset["CurrentLevel"]),
			static_cast<unsigned long long>(GameData.Offset["Actors"]),
			static_cast<unsigned long long>(GameData.Offset["PlayerCameraManager"]),
			static_cast<unsigned long long>(GameData.Offset["ViewTarget"]));

		Utils::Log(0, "[SELFTEST] offsets mesh=0x%llX charname=0x%llX playerstate=0x%llX root=0x%llX c2w=0x%llX bone=0x%llX stride=0x%llX",
			static_cast<unsigned long long>(GameData.Offset["Mesh"]),
			static_cast<unsigned long long>(GameData.Offset["CharacterName"]),
			static_cast<unsigned long long>(GameData.Offset["PlayerState"]),
			static_cast<unsigned long long>(GameData.Offset["RootComponent"]),
			static_cast<unsigned long long>(GameData.Offset["ComponentToWorld"]),
			static_cast<unsigned long long>(GameData.Offset["StaticMesh"]),
			static_cast<unsigned long long>(GameData.Offset["BoneStride"]));

		Utils::Log(0, "[SELFTEST] camera src=%s loc=(%.1f, %.1f, %.1f) rot=(%.2f, %.2f, %.2f) fov=%.1f fps=%.0f",
			CenterPlayer::IsCameraOwner() ? "center" : "local",
			GameData.Camera.Location.X, GameData.Camera.Location.Y, GameData.Camera.Location.Z,
			GameData.Camera.Rotation.Pitch, GameData.Camera.Rotation.Yaw, GameData.Camera.Rotation.Roll,
			GameData.Camera.FOV, GameData.FPS);

		Utils::Log(0, "[SELFTEST] center lock=%d found=%d name=%s pawn=0x%llX loc=(%.1f, %.1f, %.1f) rot=(%.2f, %.2f)",
			CenterPlayer::S.Lock ? 1 : 0, CenterPlayer::S.Found ? 1 : 0,
			CenterPlayer::S.Name,
			static_cast<unsigned long long>(CenterPlayer::S.Pawn),
			CenterPlayer::S.Location.X, CenterPlayer::S.Location.Y, CenterPlayer::S.Location.Z,
			CenterPlayer::S.Rotation.Pitch, CenterPlayer::S.Rotation.Yaw);

		// GNames 链路探针：无论成败都打一行，判定卡在哪一级 / GNames chain probe: logs one line on success or failure to identify the stuck stage
		{
			static uint64_t LastProbe = 0;
			const uint64_t NowTick = GetTickCount64();
			if (NowTick - LastProbe > 3000)
			{
				LastProbe = NowTick;
				const bool Ok = GNames::Resolve();
				Utils::Log(0, "[GNAMES] resolve=%d valid=%d table=0x%llX sample=%s base=0x%llX slot=0x%llX",
					Ok ? 1 : 0, GNames::L().Valid ? 1 : 0,
					static_cast<unsigned long long>(GNames::L().Table), GNames::L().Sample,
					static_cast<unsigned long long>(GameData.GameBase),
					static_cast<unsigned long long>(GameData.Offset.count("GNames") ? GameData.Offset["GNames"] : 0));
			}
		}
	}

	inline void DumpPlayers()
	{
		auto players = Data::GetPlayers();
		int n = 0;
		for (const auto& item : players)
		{
			if (n >= 3)
				break;
			const Player& p = item.second;
			Utils::Log(0, "[SELFTEST] p%d name=%s ent=0x%llX root=0x%llX mesh=0x%llX bone=0x%llX cnt=%d loc=(%.1f, %.1f, %.1f) hp=%.0f groggy=%.0f dist=%.1f team=%d me=%d",
				n, p.Name.empty() ? "-" : p.Name.c_str(),
				static_cast<unsigned long long>(p.Entity),
				static_cast<unsigned long long>(p.RootComponent),
				static_cast<unsigned long long>(p.MeshComponent),
				static_cast<unsigned long long>(p.StaticMesh), p.BoneCountAlt,
				p.Location.X, p.Location.Y, p.Location.Z,
				p.Health, p.GroggyHealth, p.Distance, p.TeamID,
				p.IsMe ? 1 : 0);
			n++;
		}
		if (n == 0)
			Utils::Log(2, "[SELFTEST] players empty");
	}

	// 扫 PlayerController 指针成员，按 UObject 类名定位 Pawn 真实偏移；每进程只跑一次 / Scan PlayerController pointer members to locate pawn offset by UObject class name; once per process
	inline void ScanPawnOffset()
	{
		static bool Scanned = false;
		if (Scanned || !GameData.PlayerController || Utils::ValidPtr(GameData.PlayerController))
			return;
		Scanned = true;

		const uint64_t PC = GameData.PlayerController;
		Utils::Log(0, "[SELFTEST] pawn scan begin pc=0x%llX", static_cast<unsigned long long>(PC));
		for (uint64_t off = 0x380; off <= 0x660; off += 8)
		{
			const uint64_t Raw = mem.Read<uint64_t>(PC + off);
			if (!Raw)
				continue;
			const uint64_t Obj = Decrypt::Ptr(Raw);
			if (Utils::ValidPtr(Obj))
				continue;
			const int ID = Decrypt::CIndex(static_cast<uint32_t>(mem.Read<uint32_t>(Obj + GameData.Offset["ObjID"])));
			if (ID <= 0 || ID > 4000000)
				continue;
			const std::string Name = GNames::GetName(ID);
			if (Name.empty() || Name == "fail")
				continue;
			Utils::Log(0, "[SELFTEST] pawn cand +0x%llX obj=0x%llX id=%d name=%s",
				static_cast<unsigned long long>(off), static_cast<unsigned long long>(Obj), ID, Name.c_str());
		}
		Utils::Log(0, "[SELFTEST] pawn scan end");
	}

	// 扫本地 Pawn 浮点字段，定位血量与倒地血偏移；每进程只跑一次 / Scan local pawn float fields to locate health and downed-health offsets; once per process
	inline void ScanHealthBlock()
	{
		static bool Scanned = false;
		const uint64_t Pawn = GameData.AcknowledgedPawn;
		if (Scanned || !Pawn || Utils::ValidPtr(Pawn))
			return;
		Scanned = true;

		std::cout << "[HPS] scan begin pawn=0x" << std::hex << Pawn << std::dec << std::endl;
		for (uint64_t off = 0x8C0; off <= 0xB60; off += 4)
		{
			const float V = mem.Read<float>(Pawn + off);
			if (!std::isfinite(V) || V <= 0.0f || V > 1000.0f)
				continue;
			std::cout << "[HPS] +0x" << std::hex << off << std::dec << " = " << V << std::endl;
		}
		for (uint64_t off = 0x1200; off <= 0x1360; off += 4)
		{
			const float V = mem.Read<float>(Pawn + off);
			if (!std::isfinite(V) || V <= 0.0f || V > 1000.0f)
				continue;
			std::cout << "[HPS] +0x" << std::hex << off << std::dec << " = " << V << std::endl;
		}
		std::cout << "[HPS] scan end" << std::endl;
	}

	// 骨骼数组定位：两个候选各读 Root/Pelvis/Head/Foot_L 组件空间平移，选取量级合理的一组 / Bone array location: read component-space translation of Root/Pelvis/Head/Foot_L for both candidates and pick the plausible one
	inline void ScanBoneArray()
	{
		static bool Scanned = false;
		if (Scanned)
			return;

		uint64_t Mesh = 0;
		auto players = Data::GetPlayers();
		if (!players.empty())
			Mesh = players.begin()->second.MeshComponent;
		if (!Mesh || Utils::ValidPtr(Mesh))
			return;
		Scanned = true;

		const uint64_t OFF[2] = { GameData.Offset["StaticMesh"], GameData.Offset["Bones"] };
		const int IDX[4] = { 0, 1, 6, 174 };

		for (int c = 0; c < 2; ++c)
		{
			const uint64_t Data = mem.Read<uint64_t>(Mesh + OFF[c]);
			const int Num = mem.Read<int>(Mesh + OFF[c] + 0x8);
			std::cout << "[BONE] cand" << c << " off=0x" << std::hex << OFF[c] << std::dec
				<< " data=0x" << std::hex << Data << std::dec << " num=" << Num << std::endl;

			if (Data < 0x1000000 || Data > 0x7FFFFFF00000 || (Data % 8) != 0)
				continue;

			for (int b = 0; b < 4; ++b)
			{
				const uint64_t Addr = Data + static_cast<uint64_t>(IDX[b]) * GameData.Offset["BoneStride"];
				FTransform T = mem.Read<FTransform>(Addr);
				std::cout << "[BONE]   idx=" << IDX[b]
					<< " t=(" << T.Translation.X << "," << T.Translation.Y << "," << T.Translation.Z << ")"
					<< " q=(" << T.Rotation.X << "," << T.Rotation.Y << "," << T.Rotation.Z << "," << T.Rotation.W << ")"
					<< std::endl;
			}
		}
		std::cout << "[BONE] scan end" << std::endl;
	}

	inline float Deg2Rad(float d) { return d * 0.0174532925199433f; }

	// 日志落盘；GUI 子系统无控制台时 stdout 全部丢失，共享读便于运行中实时取数 / Logs to disk; GUI builds lack a console, shared reads allow live inspection
	inline void InitLogFile()
	{
		static bool Done = false;
		if (Done)
			return;
		Done = true;
		FILE* fp = _fsopen("SelfTest.log", "w", _SH_DENYWR);
		if (fp == nullptr)
			return;
		_dup2(_fileno(fp), _fileno(stdout));
	}

	// 用指定 FOV 复算投影，仅供日志比对，不参与绘制 / Recompute projection with a given FOV; for log comparison only, not rendering
	inline FVector2D ProjectWithFOV(const FVector& World, float Fov, float& OutDepth)
	{
		OutDepth = 0.f;
		const FMatrix R = GameData.Camera.Rotation.GetMatrix();
		const FVector Ax = R.GetScaledAxisX();
		const FVector Ay = R.GetScaledAxisY();
		const FVector Az = R.GetScaledAxisZ();
		const FVector D = World - GameData.Camera.Location;
		const FVector V(D | Ay, D | Az, D | Ax);
		OutDepth = V.Z;
		if (!(V.Z > 0.001f))
			return FVector2D(INFINITY, INFINITY);
		const float CX = GameData.Config.Overlay.ScreenWidth / 2.0f;
		const float CY = GameData.Config.Overlay.ScreenHeight / 2.0f;
		const float T = tanf(Deg2Rad(Fov) * 0.5f);
		if (!(T > 0.0001f))
			return FVector2D(INFINITY, INFINITY);
		return FVector2D(CX + V.X * (CX / T) / V.Z, CY - V.Y * (CX / T) / V.Z);
	}

	// 投影比对：同时输出当前绘制结果与 80/90/103 三档 FOV 复算结果 / Projection comparison: output current render alongside recomputed results for FOV 80/90/103
	inline void DumpProjection()
	{
		const float SW = static_cast<float>(GameData.Config.Overlay.ScreenWidth);
		const float SH = static_cast<float>(GameData.Config.Overlay.ScreenHeight);
		const float CX = SW / 2.0f;
		const float CY = SH / 2.0f;

		Utils::Log(0, "[PROJ] screen=%.0fx%.0f center=(%.0f,%.0f) camfov=%.2f loc=(%.1f,%.1f,%.1f) rot=(%.2f,%.2f)",
			SW, SH, CX, CY, GameData.Camera.FOV,
			GameData.Camera.Location.X, GameData.Camera.Location.Y, GameData.Camera.Location.Z,
			GameData.Camera.Rotation.Pitch, GameData.Camera.Rotation.Yaw);

		auto players = Data::GetPlayers();
		int n = 0;
		for (const auto& item : players)
		{
			if (n >= 6)
				break;
			const Player& p = item.second;
			if (p.IsMe)
				continue;

			FVector Anchor = p.Location;
			bool HasHead = false;
			auto it = p.Skeleton.LocationBones.find(EBoneIndex::Head);
			if (it != p.Skeleton.LocationBones.end())
			{
				const FVector& H = it->second;
				if (fabsf(H.X) + fabsf(H.Y) + fabsf(H.Z) > 1.0f)
				{
					Anchor = H;
					HasHead = true;
				}
			}

			const FVector2D Now = VectorHelper::WorldToScreen(Anchor);
			float D80 = 0.f, D90 = 0.f, D103 = 0.f;
			const FVector2D P80 = ProjectWithFOV(Anchor, 80.0f, D80);
			const FVector2D P90 = ProjectWithFOV(Anchor, 90.0f, D90);
			const FVector2D P103 = ProjectWithFOV(Anchor, 103.0f, D103);

			const float R = sqrtf((Now.X - CX) * (Now.X - CX) + (Now.Y - CY) * (Now.Y - CY));
			const float Dd = sqrtf((P90.X - P80.X) * (P90.X - P80.X) + (P90.Y - P80.Y) * (P90.Y - P80.Y));

			Utils::Log(0, "[PROJ] n=%d %s head=%d wid=(%.1f,%.1f) z=%.1f now=(%.0f,%.0f) p80=(%.0f,%.0f) p90=(%.0f,%.0f) p103=(%.0f,%.0f) r=%.0f d8090=%.1f k=%.4f",
				n, p.Name.empty() ? "-" : p.Name.c_str(), HasHead ? 1 : 0,
				Anchor.X, Anchor.Y, D80,
				Now.X, Now.Y,
				P80.X, P80.Y, P90.X, P90.Y, P103.X, P103.Y,
				R, Dd, R > 1.0f ? Dd / R : 0.f);
			n++;
		}
		if (n == 0)
			Utils::Log(2, "[PROJ] no target");
	}

	// 物资/载具链路探针：dropped=掉落物 Actor 数，group=掉落物组 Actor 数，items=最终成品数；items=0 且 dropped/group=0 为 Actor 判定未命中，dropped>0 但 items=0 为名字/ID 过滤砍掉 / Item/vehicle probe: dropped=drop actors, group=group actors, items=final items; items=0 with no drops means actor check missed, drops>0 with items=0 means filter dropped it
	inline void DumpLoot()
	{
		const size_t Dropped = Data::GetCacheDroppedItems().size();
		const size_t Group = Data::GetCacheDroppedItemGroups().size();
		auto Items = Data::GetItems();
		auto Vehicles = Data::GetVehicles();

		Utils::Log(0, "[LOOT] enable=%d dropped=%zu group=%zu items=%zu vehicles=%zu",
			GameData.Config.Item.Enable ? 1 : 0, Dropped, Group, Items.size(), Vehicles.size());

		// 按距离取最近的几条，判断脚边物品是否在表内 / Take the nearest few by distance to check whether nearby items are in the table
		std::vector<const ItemInfo*> Sorted;
		Sorted.reserve(Items.size());
		int Finite = 0;
		for (const auto& It : Items)
		{
			Sorted.push_back(&It.second);
			if (std::isfinite(It.second.ScreenLocation.X) && std::isfinite(It.second.ScreenLocation.Y))
				++Finite;
		}
		std::sort(Sorted.begin(), Sorted.end(), [](const ItemInfo* A, const ItemInfo* B) { return A->Distance < B->Distance; });

		Utils::Log(0, "[LOOT] item_finite_screen=%d/%zu cam=(%.1f,%.1f,%.1f)",
			Finite, Items.size(), GameData.Camera.Location.X, GameData.Camera.Location.Y, GameData.Camera.Location.Z);

		int Shown = 0;
		for (const ItemInfo* P : Sorted)
		{
			if (Shown++ >= 6) break;
			Utils::Log(0, "[LOOT] item id=%d type=%d name='%s' disp='%s' d=%.1f loc=(%.1f,%.1f,%.1f) scr=(%.0f,%.0f)",
				P->ID, static_cast<int>(P->ItemType),
				P->Name.c_str(), P->DisplayName.c_str(), P->Distance,
				P->Location.X, P->Location.Y, P->Location.Z,
				P->ScreenLocation.X, P->ScreenLocation.Y);
		}

		int VShown = 0;
		for (const auto& It : Vehicles)
		{
			if (VShown++ >= 3) break;
			Utils::Log(0, "[LOOT] veh name='%s' d=%.1f scr=(%.0f,%.0f)",
				It.second.Name.c_str(), It.second.Distance,
				It.second.ScreenLocation.X, It.second.ScreenLocation.Y);
		}

		// 沿原始链路读 5 个掉落物：Actor+0x4B0 -> +0xA8 -> +0x270，查看 ID 解出的类名；非 Item_ 开头即被过滤的原因 / Read 5 drops along raw chain Actor+0x4B0 to +0xA8 to +0x270; non-Item_ class name shows why it was filtered
		auto DroppedMap = Data::GetCacheDroppedItems();
		int RawShown = 0, ItemLike = 0;
		for (const auto& It : DroppedMap)
		{
			const uint64_t Di = Decrypt::Ptr(mem.Read<uint64_t>(It.second.Entity + GameData.Offset["DroppedItem"]));
			const uint64_t Tbl = (Di && Offset::IsValidPtr(Di))
				? Decrypt::Ptr(mem.Read<uint64_t>(Di + GameData.Offset["ItemTable"])) : 0;
			const int Id = (Tbl && Offset::IsValidPtr(Tbl))
				? mem.Read<int>(Tbl + GameData.Offset["ItemID"]) : 0;
			const std::string Nm = (Id > 0) ? GNames::GetName(Id) : std::string("n/a");
			if (Nm.rfind("Item_", 0) == 0) ++ItemLike;
			if (RawShown++ < 5)
				Utils::Log(0, "[LOOT] raw ent=0x%llX di=0x%llX tbl=0x%llX id=%d name='%s'",
					static_cast<unsigned long long>(It.second.Entity),
					static_cast<unsigned long long>(Di),
					static_cast<unsigned long long>(Tbl), Id, Nm.c_str());
		}
		Utils::Log(0, "[LOOT] raw_itemlike=%d/%zu", ItemLike, DroppedMap.size());
	}

	// 掉落物子对象偏移反推：对前 6 个 Actor 扫 0x300~0x640（步长 8），若 p -> p+0xA8 -> +0x270 解出 Item_ 名字，则 p 为真实 DroppedItem 子对象；以地上确有物品反推，不靠 SDK 猜 / Drop sub-object reverse: scan first 6 actors 0x300-0x640 step 8; if p to p+0xA8 to +0x270 resolves an Item_ name, p is the real DroppedItem sub-object
	inline void ScanDroppedOffsets()
	{
		if (Rounds % 5 != 0) return;

		auto DroppedMap = Data::GetCacheDroppedItems();
		if (DroppedMap.empty()) return;

		int Actors = 0, Hits = 0;
		for (const auto& It : DroppedMap)
		{
			if (Actors++ >= 6) break;
			const uint64_t Ent = It.second.Entity;

			for (uint64_t Off = 0x300; Off <= 0x640; Off += 8)
			{
				const uint64_t P = Decrypt::Ptr(mem.Read<uint64_t>(Ent + Off));
				if (!P || !Offset::IsValidPtr(P)) continue;

				const uint64_t Tbl = Decrypt::Ptr(mem.Read<uint64_t>(P + GameData.Offset["ItemTable"]));
				if (!Tbl || !Offset::IsValidPtr(Tbl)) continue;

				const int Id = mem.Read<int>(Tbl + GameData.Offset["ItemID"]);
				if (Id <= 0 || Id > 3000000) continue;

				const std::string Nm = GNames::GetName(Id);
				if (Nm.rfind("Item_", 0) != 0) continue;

				++Hits;
				Utils::Log(0, "[LOOTSCAN] ent=0x%llX off=0x%llX p=0x%llX id=%d name='%s'",
					static_cast<unsigned long long>(Ent), static_cast<unsigned long long>(Off),
					static_cast<unsigned long long>(P), Id, Nm.c_str());
			}
		}
		Utils::Log(0, "[LOOTSCAN] done hits=%d", Hits);
	}

	inline void DumpOnce()
	{
		Rounds++;
		DumpChain();
		ScanPawnOffset();
		ScanHealthBlock();
		ScanBoneArray();
		DumpPlayers();
		DumpProjection();
		DumpLoot();
		ScanDroppedOffsets();
	}

	inline void Run()
	{
		while (true)
		{
			Enabled = GameData.Config.Menu.SelfTest;
			IntervalMs = GameData.Config.Menu.SelfTestIntervalMs;
			if (Enabled) {
				Utils::LogVerbose.store(true, std::memory_order_relaxed);
				InitLogFile();
			}

			if (Enabled && GameData.Config.Window.IsLogin && GameData.PID != 0)
				DumpOnce();
			else
				Rounds = 0;

			Sleep(IntervalMs < 200 ? 200 : IntervalMs);
		}
	}
}
