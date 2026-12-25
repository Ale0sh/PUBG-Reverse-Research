#pragma once

#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>

#include <Common/Data.h>
#include <Common/Offset.h>
#include <Common/VectorHelper.h>
#include <DMALibrary/Memory/Memory.h>
#include <Hack/Decrypt.h>
#include <Utils/ue4math/rotator.h>
#include <Utils/ue4math/vector.h>

// 中心玩家：以指定玩家角色作为相机原点，供 ESP 投影使用 / Center player: use a named pawn as camera origin for ESP projection
namespace CenterPlayer
{
	struct State
	{
		char Name[64] = { 0 };			// 中心玩家名，跨对局持久化 / Center player name, persists across matches
		bool Lock = false;				// 是否锁定中心玩家 / Center player lock flag
		bool Found = false;				// 本轮是否解析到角色 / Pawn resolved this frame
		bool RemoteCamera = false;		// true 由角色眼部位置加朝向重建相机，false 用玩家相机缓存；重建缺 TPP 臂长会整体漂移 / true rebuild camera from eye position and rotation, else reuse cached camera; rebuild lacks TPP arm length and drifts
		float FOV = 103.f;				// 中心玩家视场角 / Center player FOV
		float EyeHeight = 88.f;			// 相机相对角色原点高度（站立约 88） / Camera height above pawn origin (~88 standing)
		float Extrapolate = 0.f;		// 同步外推秒数，补偿复制延迟 / Extrapolation seconds to compensate replication lag
		float Smooth = 0.f;				// 视角平滑系数，0 关闭 / Rotation smoothing factor, 0 disables
		float Distance = 0.f;			// 中心玩家与本地角色距离 / Distance between center player and local pawn
		float Health = 0.f;
		float LastCtrlPitch = 0.f;		// 上一帧通过校验的控制俯仰 / Validated control pitch from last frame
		bool HasCtrlPitch = false;
		uint64_t Pawn = 0;				// 中心玩家 Pawn / Center player pawn
		uint64_t RootComponent = 0;
		uint64_t AnimScriptInstance = 0;
		FVector Location;				// 中心玩家世界坐标 / Center player world location
		FRotator Rotation;				// 中心玩家视角朝向 / Center player view rotation
		FVector Velocity;
	};

	inline State S;
	inline SRWLOCK CameraLock = SRWLOCK_INIT;
	inline char LoadedName[64] = { 0 };
	inline float LastSmoothYaw = 0.f;
	inline float LastSmoothPitch = 0.f;

	inline const char* IniPath()
	{
		return "config/CenterPlayer.ini";
	}

	inline void Save()
	{
		CreateDirectoryA("config", nullptr);
		FILE* fp = nullptr;
		if (fopen_s(&fp, IniPath(), "w") != 0 || fp == nullptr)
			return;
		fprintf(fp, "name=%s\n", S.Name);
		fprintf(fp, "lock=%d\n", S.Lock ? 1 : 0);
		fprintf(fp, "remote=%d\n", S.RemoteCamera ? 1 : 0);
		fprintf(fp, "fov=%.3f\neye=%.3f\nextra=%.3f\nsmooth=%.3f\n", S.FOV, S.EyeHeight, S.Extrapolate, S.Smooth);
		fclose(fp);
	}

	inline void Load()
	{
		FILE* fp = nullptr;
		if (fopen_s(&fp, IniPath(), "r") != 0 || fp == nullptr)
			return;
		char line[128] = { 0 };
		while (fgets(line, sizeof(line), fp))
		{
			if (strncmp(line, "name=", 5) == 0)
			{
				char* v = line + 5;
				while (*v == ' ' || *v == '\t') v++;
				size_t n = strlen(v);
				while (n && (v[n - 1] == '\r' || v[n - 1] == '\n')) v[--n] = 0;
				strncpy_s(S.Name, v, _TRUNCATE);
			}
			else if (strncmp(line, "lock=", 5) == 0) S.Lock = atoi(line + 5) != 0;
			else if (strncmp(line, "remote=", 7) == 0) S.RemoteCamera = atoi(line + 7) != 0;
			else if (strncmp(line, "fov=", 4) == 0) S.FOV = static_cast<float>(atof(line + 4));
			else if (strncmp(line, "eye=", 4) == 0) S.EyeHeight = static_cast<float>(atof(line + 4));
			else if (strncmp(line, "extra=", 6) == 0) S.Extrapolate = static_cast<float>(atof(line + 6));
			else if (strncmp(line, "smooth=", 7) == 0) S.Smooth = static_cast<float>(atof(line + 7));
		}
		fclose(fp);
		strncpy_s(LoadedName, S.Name, _TRUNCATE);
	}

	inline bool IsCameraOwner()
	{
		if (!(S.Lock && S.RemoteCamera && S.Found && GameData.Scene == Scene::Gaming))
			return false;
		// 目标为本地角色时真实相机即其视角，接管只会引入重建误差 / Local pawn target already matches real camera; takeover only adds rebuild error
		if (S.Pawn != 0 && S.Pawn == GameData.CameraViewTarget)
			return false;
		// 朝向非法时禁止写入，否则 WorldToScreen 失效导致整屏不绘制 / Reject invalid rotation; otherwise WorldToScreen fails and nothing renders
		const bool PitchOk = std::isfinite(S.Rotation.Pitch) && S.Rotation.Pitch > -89.5f && S.Rotation.Pitch < 89.5f;
		const bool YawOk = std::isfinite(S.Rotation.Yaw) && S.Rotation.Yaw > -360.0f && S.Rotation.Yaw < 360.0f;
		const bool NotBlank = S.Rotation.Pitch != 0.f || S.Rotation.Yaw != 0.f;
		return PitchOk && YawOk && NotBlank;
	}

	inline void CopyName(const char* src)
	{
		strncpy_s(S.Name, src ? src : "", _TRUNCATE);
	}

	// 按名字在玩家表中定位中心玩家；对局切换与重启后由名字重新锚定 / Locate center player by name; re-anchor by name after match or game restart
	inline void Resolve()
	{
		S.Pawn = 0;
		S.RootComponent = 0;
		S.AnimScriptInstance = 0;
		S.Found = false;
		if (S.Name[0] == 0)
			return;

		const std::string target(S.Name);
		auto players = Data::GetPlayers();
		for (const auto& item : players)
		{
			const Player& p = item.second;
			if (p.Entity == 0)
				continue;

			const bool NameHit = !p.Name.empty()
				&& (p.Name == target || _stricmp(p.Name.c_str(), target.c_str()) == 0);
			const bool IdHit = !p.AccountId.empty() && p.AccountId == target;
			if (NameHit || IdHit)
			{
				S.Pawn = p.Entity;
				S.RootComponent = p.RootComponent;
				S.AnimScriptInstance = p.AnimScriptInstance;
				S.Distance = p.Distance;
				S.Health = p.Health;
				S.Found = p.Entity != 0;
				return;
			}
		}

		// 玩家表未完成时退化到 PlayerState 名单，仅取位置无关信息 / Fall back to PlayerState list when incomplete; use location-independent data
		auto lists = Data::GetPlayerLists();
		auto it = lists.find(target);
		if (it != lists.end())
		{
			S.Health = 0.f;
			S.Found = false;
		}
	}

	// 每帧写相机：位置取包围体原点加眼高，朝向取复制朝向与动画控制朝向 / Per-frame camera: location from bounds origin plus eye height, rotation from replicated and animated control
	inline void Tick()
	{
		if (!S.Pawn || !S.RootComponent)
			return;

		const uint64_t root = S.RootComponent;

		// FTransform：0x00 四元数，0x10 平移 / FTransform: 0x00 quaternion, 0x10 translation
		float xf[12] = { 0 };
		if (!mem.Read(root + GameData.Offset["ComponentToWorld"], xf, sizeof(xf)))
			return;

		FVector loc(xf[4], xf[5], xf[6]);
		loc.Z += S.EyeHeight;

		// FRepMovement：0x00 线速度，0x24 朝向 / FRepMovement: 0x00 linear velocity, 0x24 rotation
		float rep[12] = { 0 };
		FRotator rot{ 0, 0, 0 };
		if (mem.Read(S.Pawn + GameData.Offset["ReplicatedMovement"], rep, sizeof(rep)))
		{
			S.Velocity = FVector(rep[0], rep[1], rep[2]);
			rot = FRotator(rep[9], rep[10], rep[11]);
		}

		// 动画实例控制朝向携带俯仰，优先采用；单帧跳变过大视为脏值丢弃 / Animated control rotation carries pitch and takes priority; large per-frame jump is discarded as stale
		if (S.AnimScriptInstance)
		{
			float cr[3] = { 0 };
			if (mem.Read(S.AnimScriptInstance + GameData.Offset["ControlRotation_CP"], cr, sizeof(cr)))
			{
				const bool PitchOk = std::isfinite(cr[0]) && cr[0] > -89.5f && cr[0] < 89.5f;
				const bool YawOk = std::isfinite(cr[1]);
				const bool NotBlank = (cr[0] != 0.f || cr[1] != 0.f);
				const bool PitchJump = S.HasCtrlPitch && fabsf(cr[0] - S.LastCtrlPitch) > 45.f;
				if (PitchOk && YawOk && NotBlank && !PitchJump)
				{
					rot.Pitch = cr[0];
					rot.Yaw = cr[1];
					S.LastCtrlPitch = cr[0];
					S.HasCtrlPitch = true;
				}
			}
		}

		if (S.Extrapolate > 0.f)
		{
			loc.X += S.Velocity.X * S.Extrapolate;
			loc.Y += S.Velocity.Y * S.Extrapolate;
			loc.Z += S.Velocity.Z * S.Extrapolate;
		}

		if (S.Smooth > 0.f)
		{
			const float k = S.Smooth;
			rot.Pitch = LastSmoothPitch + (rot.Pitch - LastSmoothPitch) / k;
			rot.Yaw = VectorHelper::SmoothOutYaw(rot.Yaw, LastSmoothYaw, k);
		}
		LastSmoothPitch = rot.Pitch;
		LastSmoothYaw = rot.Yaw;

		S.Location = loc;
		S.Rotation = rot;

		if (!IsCameraOwner())
			return;

		AcquireSRWLockExclusive(&CameraLock);
		GameData.Camera.Location = loc;
		GameData.Camera.Rotation = rot;
		ReleaseSRWLockExclusive(&CameraLock);
	}

	inline void Run()
	{
		Load();
		uint32_t tick = 0;
		while (true)
		{
			if (!GameData.Config.Window.IsLogin || GameData.Scene != Scene::Gaming || !S.Lock)
			{
				S.Found = false;
				S.Pawn = 0;
				Sleep(50);
				continue;
			}

			if ((tick++ % 60u) == 0u)
				Resolve();

			if (S.Found)
				Tick();

			Sleep(4);
		}
	}
}
