#pragma once

#include <windows.h>
#include <iostream>
#include <atomic>
#include <unordered_map>
#include <shared_mutex>
#include <array>
#include <cmath>
#include <limits>
#include <functional>
#include <Common/Constant.h>
#include <Common/Entitys.h>
#include <Common/Bone.h>
#include <DMALibrary/Memory/Memory.h>
#include <nlohmann/json.hpp>
#include <Common/Entitys.h>
#include <Utils/Engine.h>
#include <Utils/ue4math/rotator.h>
#include <Utils/ue4math/transform.h>
#include <Common/VectorHelper.h>
#include <imgui/imgui.h>
#include <deque>
#include <utility>
#include <Utils/FNVHash.h>

struct FRichCurveKeyArray
{
	uintptr_t Data;
	int32_t Count;
};

class USkeletalMeshSocket
{
public:
	uint64_t pSocket;
	struct FName SocketName; // Socket 名偏移 0x28，大小 0x08 / Socket name at 0x28, size 0x08
	struct FName BoneName; // 骨骼名偏移 0x30，大小 0x08 / Bone name at 0x30, size 0x08
	struct FVector RelativeLocation; // 相对位置偏移 0x38，大小 0x0c / Relative location at 0x38, size 0x0c
	struct FRotator RelativeRotation; // 相对旋转偏移 0x44，大小 0x0c / Relative rotation at 0x44, size 0x0c
	struct FVector RelativeScale; // 相对缩放偏移 0x50，大小 0x0c / Relative scale at 0x50, size 0x0c
};

class WeaponData
{
public:
	uint64_t SkeletalMesh;
	uint64_t Skeleton;
	TArray<uint64_t> SkeletalSockets;
	std::vector<USkeletalMeshSocket> SkeletalMeshSockets;
	uint64_t FiringAttachPointSocketBone;

	FRichCurve FloatCurves;
	std::vector<FRichCurveKey> RichCurveKeys;
	char TrajectoryConfig[0x60];
	bool IsInitialized;
	float TrajectoryGravityZ = -9.8f;
	uint64_t Mesh3P;
	FName FiringAttachPoint;
	FName ScopingAttachPoint;
	FRichCurveKeyArray RichCurveKeyArray;
	FTransform ComponentToWorld;
	uint64_t StaticMesh;
	FWeaponTrajectoryConfig TrajectoryConfigs;

	bool ScopeSocket = false;
	uint64_t ScopeAimCameraSocket;
	uint64_t ScopeStaticMeshComponent;

	template<typename T>
	T GetTrajectoryConfig(uint32_t Offset)
	{
		return *(T*)(this->TrajectoryConfig + Offset);
	}
};

struct GNameInfo {
	int ID;
	std::string Name;
	uint64_t pGName;
	uint64_t pName;
	FText FName;
};

struct GTakeHitInfo {
	float ActualDamage;
	struct FName AttackerWeaponName;
	struct FVector AttackerLocation;
};

struct ActorEntityInfo {
	uint64_t Entity;
	int Index;
	int ID;
	int DecodeID;
	EntityInfo EntityInfo;
};

inline static const std::vector<int> BoneIndex = {
		EBoneIndex::ForeHead,
		EBoneIndex::Head,
		EBoneIndex::Neck_01,
		EBoneIndex::Spine_03,
		EBoneIndex::Pelvis,
		EBoneIndex::Upperarm_L,
		EBoneIndex::Lowerarm_L,
		EBoneIndex::Upperarm_R,
		EBoneIndex::Lowerarm_R,
		EBoneIndex::Hand_L,
		EBoneIndex::Hand_R,
		EBoneIndex::Thigh_L,
		EBoneIndex::Calf_L,
		EBoneIndex::Thigh_R,
		EBoneIndex::Calf_R,
		EBoneIndex::Foot_L,
		EBoneIndex::Foot_R,
};

struct VehicleWheelInfo {
	uint64_t Vehicle;
	uint64_t pWheel;
	uint64_t Wheel;
	uint64_t Mesh;
	FVector Location;
	FVector2D ScreenLocation;
	float Health;
	float DampingRate;
	float ShapeRadius;
	FVector OldLocation;
	FVector Velocity;
	WheelState State;
	float Distance;
	FTransform ComponentToWorld;
};

struct VehicleInfo {
	EntityType Type;
	uint64_t Entity;
	int ObjID;
	std::string Name;
	std::string ClassName;	// GNames 原始类名（BP_Mirado_C 等），用于车型筛选与图标选择 / Raw GNames class name such as BP_Mirado_C; used for vehicle filtering and icon selection
	uint64_t RootComponent;
	uint64_t VehicleMovement;
	uint64_t pWheels;
	int WheelsCount;
	int FlatTireCount;
	std::vector<VehicleWheelInfo> Wheels;
	FVector Location;
	FVector2D ScreenLocation;
	float Distance;
};

struct DroppedItemInfo {
	EntityType Type;
	uint64_t Entity;
	int ID;
	uint64_t pDroppedItem;
	uint64_t RootComponent;
	uint64_t ItemTable;
	FVector Location;
	FVector ScreenLocation;
	float Distance;
};

struct ItemInfo {
	EntityType Type;
	WeaponType ItemType;
	uint64_t Entity;
	uint64_t IsEntity;
	uint64_t RootComponent;
	int ID;
	std::string Name;
	std::string DisplayName;
	uint64_t ItemTable;
	FVector Location;
	FVector2D ScreenLocation;
	float Distance;
	bool bHidden = false;
};

struct DroppedItemGroupItemInfo {
	uint64_t pItemGroupComponent;
	uint64_t ItemGroupComponent;
	uint64_t ItemGroupUItem;
	uint64_t ItemTable;
	int ItemID;
};

struct DroppedItemGroupInfo {
	EntityType Type;
	uint64_t Entity;
	int ID;
	uint64_t pDroppedItemGroup;
	int Count;
	std::vector<DroppedItemGroupItemInfo> Items;
};

struct ProjectInfo {
	EntityType Type;
	uint64_t Entity;
	uint64_t pEntity;
	float Time;
	int ID;
	std::string Name;
	std::string EntityName;
	uint64_t RootComponent;
	uint64_t MeshComponent;
	BYTE bVisible = 0;
	FVector Location;
	FVector2D ScreenLocation;
	float Distance;
	float TimeTillExplosion;
	float PostImpactExplosionTimer;
	FVector LastImpactVelocity;
	EProjectileExplodeState ExplodeState;
};

struct Player
{
	EntityType Type;
	int ObjID;
	int Sex = 0;
	uint64_t Entity;
	uint64_t IsMe = false;
	uint64_t IsMyTeam = false;
	bool InScreen = true;
	bool InFog = false;
	uint64_t RootComponent;
	uint64_t CharacterMovement;
	uint64_t MeshComponent;
	uint64_t AnimScriptInstance;
	uint64_t StaticMesh;
	int BoneCountAlt = 0;			// SMC+0x8C8 处 TArray.Num / TArray.Num at SMC+0x8C8
	uint64_t Mesh3PComponent = 0;	// 第二候选网格（Entity+Mesh3P=0x820，第三人称可见网格） / Fallback mesh (Entity+Mesh3P=0x820, visible third-person mesh)
	uint64_t StaticMesh3P = 0;		// 从 Mesh3PComponent+StaticMesh 读出的骨骼数组 / Bone array read from Mesh3PComponent+StaticMesh
	int BoneCount3P = 0;			// Mesh3PComponent+StaticMesh+8 处 TArray.Num / TArray.Num at Mesh3PComponent+StaticMesh+8
	BYTE bVisible = 1;
	UCHAR bAlwaysCreatePhysicsState = 0x1;
	uint64_t BoneMatrix;
	uint64_t BoneArray;
	FTransform ComponentToWorld;
	uint64_t SquadComponent;
	uint64_t AimComponent;
	uint64_t RecoilManager;
	FVector Location;
	CharacterState State;
	int Eyes = 0;
	float Health;
	uint64_t HealthCipher = 0;			// TslCharacter+0x9D8 前 8 字节血量密文，供 Decrypt::Health 解算 / First 8 health cipher bytes at TslCharacter+0x9D8, decoded by Decrypt::Health
	float HealthMax = 100.0f;			// TslCharacter+0x9C4 rep=OnRep_HealthMax，明文血量上限 / TslCharacter+0x9C4 rep=OnRep_HealthMax, plaintext health max
	float Distance;
	float GroggyHealth;
	float LastGoodHealth = 100.0f;		// 最近一次读到的有效血量 / Last valid health value read
	bool bHealthUnknown = false;		// 本帧血量缺失，仅影响血量数字，不参与生死判定 / Health missing this frame; affects the number only, not alive-dead checks
	uint32_t BitContainer = 0;			// 生命状态位容器，bit0 倒地 bit1 死亡 / Life-state bit container: bit0 downed, bit1 dead
	bool bDead = false;					// 位容器或物理状态确认的死亡，优先级高于血量 / Death confirmed by bit container or physics state, takes priority over health
	BYTE bKilled = 0;					// APlayerState+0x534，1 字节 bool，服务端下发的死亡标记 / APlayerState+0x534, 1-byte bool, death flag from the server
	bool bGroggy = false;				// 由位容器确认的倒地 / Downed state confirmed by the bit container
	FVector LastGoodLocation;			// 最近一次通过校验的世界坐标 / Last validated world location
	bool bLocationValid = false;		// 本帧坐标是否可信，false 时不绘制 / Whether this frame location is trusted; skipped when false
	uint8_t LocationMissFrames = 0;		// 连续非法坐标帧数，超限停绘，防止定格在旧位置 / Consecutive invalid-location frames; stops drawing past the limit to avoid freezing at the old position
	uint64_t LastLocationOkMs = 0;		// 最近合法坐标时间戳；停绘按时间而非帧数，避免低帧率闪烁 / Timestamp of last valid location; drops use time not frame count to avoid low-FPS flicker
	FVector RootLocation;				// RootComponent 独立坐标源，ComponentToWorld 失效时兜底 / Independent location source from RootComponent, fallback when ComponentToWorld fails
	int KillCount;
	int SurvivalTier;
	int SurvivalLevel;
	EGender Gender;
	BYTE bEncryptedHealth;
	unsigned char EncryptedHealthOffset;
	unsigned char DecryptedHealthOffset;
	EPartnerLevel PartnerLevel;
	float DamageDealtOnEnemy;
	int SpectatedCount = 0;
	int ListType = 0;
	int SquadMemberIndex = 0;
	std::string ClanName;

	GTakeHitInfo TakeHitInfo;
	ECharacterIconType RadarState;

	float LastSubmitTime;
	float LastRenderTime;
	float LastRenderTimeOnScreen;
	bool IsVisible;
	bool IsAimMe = false;
	// 感知连线起点：敌人眼睛世界坐标 / Perception line origin: enemy eye world position
	FVector AimRayOrigin;
	// 上次校验到本次的帧间隔，按速度而非固定距离判定跳变 / Seconds since last validated location; jitter judged by speed not fixed distance
	float LocDeltaSeconds = 0.1f;
	int TeamID = -100;

	FVector Velocity;
	FRotator AimOffsets;
	uint64_t pCharacterName;
	// APlayerState+0x470 为 FString {wchar_t* Data, int32 Num, int32 Max}；CharacterName 为空（观战/尸体/人机）时兜底 / APlayerState+0x470 FString {Data, Num, Max}; fallback when CharacterName is empty (spectated, corpse, AI)
	struct { uint64_t Data = 0; int32_t Num = 0; int32_t Max = 0; } PlayerStateNameRaw;
	ECharacterState CharacterState;
	FText CharacterName;
	uint64_t PlayerState;
	uint64_t WeaponProcessor;
	uint64_t EquippedWeapons;
	BYTE CurrentWeaponIndex;
	uint64_t CurrentWeapon;
	uint64_t EncryptWeaponID;
	int WeaponID;
	float ElapsedCookingTime;
	bool IsScoping;
	std::string WeaponName;
	EntityInfo WeaponEntityInfo;
	EAnimPawnState PreEvalPawnState;
	EWeaponClass WeaponClass;

	std::string AccountId;

	std::string Name;
	struct {
		std::unordered_map<int, FTransform> Bones = {
			{EBoneIndex::Root, FTransform()},
			{EBoneIndex::ForeHead, FTransform()},
			{EBoneIndex::Head, FTransform()},
			{EBoneIndex::Neck_01, FTransform()},
			{EBoneIndex::Upperarm_R, FTransform()},
			{EBoneIndex::Lowerarm_R, FTransform()},
			{EBoneIndex::Hand_R, FTransform()},
			{EBoneIndex::Upperarm_L, FTransform()},
			{EBoneIndex::Lowerarm_L, FTransform()},
			{EBoneIndex::Hand_L, FTransform()},
			{EBoneIndex::Spine_01, FTransform()},
			{EBoneIndex::Spine_03, FTransform()},
			{EBoneIndex::Pelvis, FTransform()},
			{EBoneIndex::Thigh_R, FTransform()},
			{EBoneIndex::Calf_R, FTransform()},
			{EBoneIndex::Foot_R, FTransform()},
			{EBoneIndex::Thigh_L, FTransform()},
			{EBoneIndex::Calf_L, FTransform()},
			{EBoneIndex::Foot_L, FTransform()},
		};
		std::unordered_map<int, FVector> LocationBones = {
			{EBoneIndex::Root, FVector()},
			{EBoneIndex::ForeHead, FVector()},
			{EBoneIndex::Head, FVector()},
			{EBoneIndex::Neck_01, FVector()},
			{EBoneIndex::Upperarm_R, FVector()},
			{EBoneIndex::Lowerarm_R, FVector()},
			{EBoneIndex::Hand_R, FVector()},
			{EBoneIndex::Upperarm_L, FVector()},
			{EBoneIndex::Lowerarm_L, FVector()},
			{EBoneIndex::Hand_L, FVector()},
			{EBoneIndex::Spine_01, FVector()},
			{EBoneIndex::Spine_03, FVector()},
			{EBoneIndex::Pelvis, FVector()},
			{EBoneIndex::Thigh_R, FVector()},
			{EBoneIndex::Calf_R, FVector()},
			{EBoneIndex::Foot_R, FVector()},
			{EBoneIndex::Thigh_L, FVector()},
			{EBoneIndex::Calf_L, FVector()},
			{EBoneIndex::Foot_L, FVector()},
		};
		std::unordered_map<int, FVector2D> ScreenBones = {
			{EBoneIndex::Root, FVector2D()},
			{EBoneIndex::ForeHead, FVector2D()},
			{EBoneIndex::Head, FVector2D()},
			{EBoneIndex::Neck_01, FVector2D()},
			{EBoneIndex::Upperarm_R, FVector2D()},
			{EBoneIndex::Lowerarm_R, FVector2D()},
			{EBoneIndex::Hand_R, FVector2D()},
			{EBoneIndex::Upperarm_L, FVector2D()},
			{EBoneIndex::Lowerarm_L, FVector2D()},
			{EBoneIndex::Hand_L, FVector2D()},
			{EBoneIndex::Spine_01, FVector2D()},
			{EBoneIndex::Spine_03, FVector2D()},
			{EBoneIndex::Pelvis, FVector2D()},
			{EBoneIndex::Thigh_R, FVector2D()},
			{EBoneIndex::Calf_R, FVector2D()},
			{EBoneIndex::Foot_R, FVector2D()},
			{EBoneIndex::Thigh_L, FVector2D()},
			{EBoneIndex::Calf_L, FVector2D()},
			{EBoneIndex::Foot_L, FVector2D()},
		};
	} Skeleton;
};

struct ItemDetail
{
	std::string Name;
	std::string DisplayName;
	WeaponType Type;
	int Group = 0;
};

struct CameraData
{
	FVector Location;
	FRotator Rotation;
	float FOV;
};

struct PlayerRankInfo {
	bool Updated;
	std::string Tier = "-";
	std::string SubTier = "";
	int RankPoint = 0;
	float AvgRank = 0;
	float WinRatio = 0;
	float KDA = 0;
	std::string KDAToString = "0.00";
	std::string WinRatioToString = "0.00%";
	std::string TierToString = "-";
	std::string RankPointToString = "-";
};

struct PlayerRankList {
	bool Updated = false;
	std::string AccountId;
	struct PlayerRankInfo FPP;
	struct PlayerRankInfo SquadFPP;
	struct PlayerRankInfo TPP;
	struct PlayerRankInfo SquadTPP;
};

struct GamePlayerInfo {
	uint64_t pPlayerInfo;
	uint64_t pTeam;
	uint64_t pCharacter;
	uint64_t pPlayerName;
	uint64_t pSavedNetworkAddress;
	FText FPlayerName;
	FText FSavedNetworkAddress;
	std::string PlayerName;
	uint64_t pAccountId;
	FText FAccountId;
	FText FNameplateId;
	std::string AccountId;
	int TeamID = 0;
	int SquadMemberIndex = 0;
	bool IsMyTeam = false;
	bool IsSelf = false;
	int PlayerId = 0;
	EPartnerLevel PartnerLevel;
	int KillCount;
	float DamageDealtOnEnemy;
	int StatusType = 8; // 8=存活 11=死亡 12=人机 / 8=alive, 11=dead, 12=AI
	uint64_t pPubgIdData;
	FWuPubgIdData PubgIdData;
	FWuCharacterClanInfo CharacterClanInfo;
	FTslPlayerStatisticsForOwner PlayerStatisticsForOwner;
	uint64_t pClanName;
	FText FClanName;
	std::string ClanName;
	int ListType = 0; // 0=默认 1=黑名单 2=白名单 / 0=default, 1=blacklist, 2=whitelist
};

struct tMapInfo {
	float TimeStamp = 0.0f;

	struct {
		struct PosInfo {
			float Time = 0;
			FVector Pos;
		};
		std::deque<PosInfo> Info;
	} PosInfo;
};

struct FogPlayerInfo
{
	FVector Location;
};

struct PackageItem {
	uint64_t pItem;
	uint64_t Item;
	uint64_t ItemTable;
	int ItemID;
	std::string Name;
	std::string DisplayName;
	EntityType Type;
	WeaponType ItemType;
};

struct PackageInfo {
	EntityType Type;
	uint64_t Entity;
	int ID;
	std::string ClassName;
	uint64_t pDroppedItemGroup;
	uint64_t DroppedItemGroup;
	uint64_t RootComponent;

	uint64_t pItemArray;

	int ItemCount;

	FVector Location;
	FVector2D ScreenLocation;
	float Distance;

	std::vector<PackageItem> Items;
};

struct FGameData
{
	std::string Version = "1.0.9.7";
	nlohmann::json LGKey;

	int FogPlayerCount = 0;
	int SelfSpectatedCount = 0;		// 正在观战本机的人数（TslCharacter+0xFC0） / Number of spectators watching the local player (TslCharacter+0xFC0)

	int ThreadSleep = 2000;
	bool IsLogin = false;
	c_keys Keyboard;
	DWORD PID = 0;
	uint64_t GameBase = 0;
	bool VirtualProtect = false;
	uint64_t HookBase = 0;
	uint64_t GameSize = 0;
	Scene PreviousScene = Scene::FindProcess;
	Scene Scene = Scene::FindProcess;
	std::string MapName;

	uint64_t UWorld;
	uint64_t GNames;
	uint64_t GameState;
	bool BucksackStatus;
	uint64_t GameInstance;
	uint64_t LocalPlayer;
	uint64_t PlayerController;
	bool bShowMouseCursor;
	uint64_t AcknowledgedPawn;
	uint64_t PlayerInput;
	uint64_t LocalPlayerPawn;
	uint64_t PlayerCameraManager;
	uint64_t CameraViewTarget;
	int LocalPlayerTeamID;
	uint64_t CameraRootComponent;
	FRotator ControlRotation;
	uint64_t MyHUD;
	uint64_t CurrentLevel;
	uint64_t ActorArray;
	uint64_t ActorArrayEmpty;
	uint64_t AntiCheatCharacterSyncManager;
	uint64_t pMatrix;
	BYTE Matrix[64];
	float MatrixVp[4][4];
	D3DMATRIX ViewMatrix;
	int MyTeamID;
	int ActorCount;
	uint64_t Actor;
	Player LocalPlayerInfo;
	float WorldTimeSeconds = 0.f;
	float DeltaSeconds = 0.f;
	float FPS = 0.f;
	bool LineTraceSingle = false;

	CameraData Camera;

	std::unordered_map<std::string, uint64_t, FnvHash> Offset;
	std::unordered_map<std::string, EntityInfo, FnvHash> DefaultEntityLists;
	std::unordered_map<std::string, EntityInfo, FnvHash> GNameLists;
	std::unordered_map<int, EntityInfo> GNameListsByID;

	struct
	{
		FVector WorldOriginLocation;
		float ImageMapSize = 204000.f;
		float ImageMapHeight = 8192.f;

		FMapSize MapSize;
		uint64_t MapGrid;
		uint64_t MapWidget;
		uint64_t MiniMapWidget;
		uint64_t Slot;
		bool Visibility;
		FMargin Layout;
		FVector2D Alignment;
		FVector2D Position;
		float ZoomFactor;
		FVector2D WorldCenterLocation;
		float MapSizeFactored;
		FVector SafetyZonePosition;
		float SafetyZoneRadius;
		FVector BlueZonePosition;
		float BlueZoneRadius;
		int SelectMinimapSizeIndex;
		float VehicleSpeed;
		float MiniRadarDistance;
		bool bRadarExtended;
		FVector2D MiniRadarSizeLarge;
		FVector2D MiniRadarFromLarge;
		FVector2D MiniRadarSizeNormal;
		FVector2D MiniRadarFromNormal;
		bool MiniRadarVisibility;
	} Radar;

	mutable std::shared_mutex EnemyInfoMapMutex;
	std::unordered_map<uint64_t, tMapInfo> EnemyInfoMap;

	struct
	{
		mutable std::shared_mutex GNameListsMutex;

		mutable std::shared_mutex CacheEntitysMutex;
		std::unordered_map<uint64_t, ActorEntityInfo> CacheEntitys;

		mutable std::shared_mutex CachePlayersMutex;
		std::unordered_map<uint64_t, Player> CachePlayers;

		mutable std::shared_mutex PlayersDataMutex;
		std::unordered_map<uint64_t, Player> PlayersData;

		mutable std::shared_mutex PlayersMutex;
		std::unordered_map<uint64_t, Player> Players;

		mutable std::shared_mutex CacheVehiclesMutex;
		std::unordered_map<uint64_t, VehicleInfo> CacheVehicles;

		mutable std::shared_mutex VehiclesMutex;
		std::unordered_map<uint64_t, VehicleInfo> Vehicles;

		mutable std::shared_mutex VehicleWheelsMutex;
		std::unordered_map<uint64_t, VehicleWheelInfo> VehicleWheels;

		mutable std::shared_mutex CacheDroppedItemsMutex;
		std::unordered_map<uint64_t, DroppedItemInfo> CacheDroppedItems;

		mutable std::shared_mutex CacheDroppedItemGroupsMutex;
		std::unordered_map<uint64_t, DroppedItemGroupInfo> CacheDroppedItemGroups;

		mutable std::shared_mutex ItemsMutex;
		std::unordered_map<uint64_t, ItemInfo> Items;

		mutable std::shared_mutex CacheProjectsMutex;
		std::unordered_map<uint64_t, ProjectInfo> CacheProjects; 
		
		mutable std::shared_mutex ProjectsMutex;
		std::unordered_map<uint64_t, ProjectInfo> Projects;

		mutable std::shared_mutex FogPlayersMutex;
		std::unordered_map<uint64_t, FogPlayerInfo> FogPlayers;

		mutable std::shared_mutex CachePackagesMutex;
		std::unordered_map<uint64_t, PackageInfo> CachePackages;

		mutable std::shared_mutex PackagesMutex;
		std::unordered_map<uint64_t, PackageInfo> Packages;
	} Actors;

	struct
	{
		struct
		{
			bool Enable = true;
			bool FusionMode = false;
			bool UseLastFrameCameraCache = false;
			bool UseThread = false;
			int MonitorCurrentIdx = 0;
			int ScreenWidth = 1728;
			int ScreenHeight = 1080;
			int ScreenX = 0;
			int ScreenY = 0;
			bool ShowFPS = true;
			bool VSync = true;
			HWND hWnd = NULL;
			FVector2D SettingSize = {};
			FVector2D SettingPos = {};
			FVector2D AuthSize = {};
			FVector2D AuthPos = {};
			bool Click = false;
		} Overlay;

		struct
		{
			int ClearKey = VK_F9;
		} Function;

		struct
		{
			bool Enable = true;
			bool Stroke = true;
			int DistanceStyle = 1;
			int HealthBarStyle = 0;
			bool VisibleCheck = true;
			bool AimExpandInfo = true;
			bool DynamicHealthColor = true;
			bool TargetedRay = true;
			bool VisibleCheckRay = false;
			bool LockedHiddenBones = false;

			int RankMode = 0;
			char RankSize[256] = "30";
			std::string RankModeUrl = "";
			bool Tier = true;
			bool RankPoint = true;
			bool KDA = true;

			bool ShowInfos[17] = {
				true, false, true, true, true, false, true, true, false, true, true, false, false, false, true, false, false
			};
			int DistanceMax = 1000;
			int SkeletonWidth = 1;
			int FontSize = 14;
			int WeaponDistanceMax = 100;
			int InfoDistanceMax = 100;
			int RayWidth = 2;
			int FocusModeKey = 192;
			bool FocusMode = false;

			struct
			{
				struct
				{
					float Line[4] = { 225.0f / 255.0f, 0.0f / 255.0f, 0.0f / 255.0f, 255.0f / 255.0f };
				} Ray;

				struct
				{
					// 敌人：紫 / Enemy: purple
					float Info[4] = { 200.0f / 255.0f, 110.0f / 255.0f, 255.0f / 255.0f, 255.0f / 255.0f };
					float Skeleton[4] = { 200.0f / 255.0f, 110.0f / 255.0f, 255.0f / 255.0f, 255.0f / 255.0f };
				} Default;

				struct
				{
					// 队友：绿 / Teammate: green
					float Info[4] = { 80.0f / 255.0f, 230.0f / 255.0f, 90.0f / 255.0f, 255.0f / 255.0f };
					float Skeleton[4] = { 80.0f / 255.0f, 230.0f / 255.0f, 90.0f / 255.0f, 255.0f / 255.0f };
				} Partner;

				struct
				{
					// 倒地：黄 / Downed: yellow
					float Info[4] = { 255.0f / 255.0f, 220.0f / 255.0f, 50.0f / 255.0f, 255.0f / 255.0f };
					float Skeleton[4] = { 255.0f / 255.0f, 220.0f / 255.0f, 50.0f / 255.0f, 255.0f / 255.0f };
				} Groggy;

				struct
				{
					// 危险：红 / Dangerous: red
					float Info[4] = { 255.0f / 255.0f, 60.0f / 255.0f, 60.0f / 255.0f, 255.0f / 255.0f };
					float Skeleton[4] = { 255.0f / 255.0f, 60.0f / 255.0f, 60.0f / 255.0f, 255.0f / 255.0f };
				} Dangerous;

				struct
				{
					// 黑名单不单独配色，跟随敌人紫 / Blacklist has no own color, follows enemy purple
					float Info[4] = { 200.0f / 255.0f, 110.0f / 255.0f, 255.0f / 255.0f, 255.0f / 255.0f };
					float Skeleton[4] = { 200.0f / 255.0f, 110.0f / 255.0f, 255.0f / 255.0f, 255.0f / 255.0f };
				} Blacklist;

				struct
				{
					// 白名单不单独配色，跟随队友绿 / Whitelist has no own color, follows teammate green
					float Info[4] = { 80.0f / 255.0f, 230.0f / 255.0f, 90.0f / 255.0f, 255.0f / 255.0f };
					float Skeleton[4] = { 80.0f / 255.0f, 230.0f / 255.0f, 90.0f / 255.0f, 255.0f / 255.0f };
				} Whitelist;

				struct
				{
					// 人机：白 / AI: white
					float Info[4] = { 255.0f / 255.0f, 255.0f / 255.0f, 255.0f / 255.0f, 255.0f / 255.0f };
					float Skeleton[4] = { 255.0f / 255.0f, 255.0f / 255.0f, 255.0f / 255.0f, 255.0f / 255.0f };
				} AI;

				struct
				{
					// 可见：粉 / Visible: pink
					float Info[4] = { 255.0f / 255.0f, 140.0f / 255.0f, 200.0f / 255.0f, 255.0f / 255.0f };
					float Skeleton[4] = { 255.0f / 255.0f, 140.0f / 255.0f, 200.0f / 255.0f, 255.0f / 255.0f };
				} Visible;
			} Color;
		} ESP;

		struct
		{
			bool Enable = true;
			int EnableKey = VK_F1;
			int GroupKey = VK_F1;
			int DistanceMax = 50;
			int FontSize = 13;
			char SearchInput[64] = "";
			int FilterMode = 1;			// 0=全部物资 1=仅筛选目标 / 0=all items, 1=filtered targets only
			std::vector<std::string> SearchFilters = {
				"三级套", "S1897", "S686", "M762", "ACE32", "红点",
				"6倍", "8倍", "能量饮料", "止痛药"
			};
			bool Combination = false;
			bool ShowIcon = true;
			bool ShowDistance = true;
			bool AccessoriesFilter = true;
			int ThresholdX = 80;
			int ThresholdY = 15;
			int GroupAKey = VK_NUMPAD0;
			int GroupBKey = VK_NUMPAD1;
			int GroupCKey = VK_NUMPAD2;
			int GroupDKey = VK_NUMPAD3;	
			int ShowGroup = 1;
			float GroupAColor[4] = { 255.0f / 255.0f, 0.0f / 255.0f, 0.0f / 255.0f, 255.0f / 255.0f };
			float GroupBColor[4] = { 220.f / 255.0f, 220.0f / 255.0f, 170.0f / 255.0f, 255.0f / 255.0f };
			float GroupCColor[4] = { 190.0f / 255.0f, 183.0f / 255.0f, 255.0f / 255.0f, 255.0f / 255.0f };
			float GroupDColor[4] = { 176.f / 255.0f, 206.0f / 255.0f, 156.0f / 255.0f, 255.0f / 255.0f };

			std::unordered_map<std::string, ItemDetail, FnvHash> Lists = {

			};
		} Item;

		struct
		{
			struct
			{
				bool ShowPlayer = true;
				bool ShowVehicle = true;
				bool ShowAirDrop = true;
				bool ShowDeadBox = true;
				int FontSize = 14;
			} Main;

			struct
			{
				bool ShowPlayer = true;
				bool ShowVehicle = true;
				bool ShowAirDrop = true;
				bool ShowDeadBox = true;
				int FontSize = 10;
			} Mini;
		} Radar;

		struct
		{
			bool Enable = true;
			int DistanceMax = 100;
			int FontSize = 14;
			bool ShowChareTime = true;
			int ChareFontSize = 14;
			float Color[4] = { 255.0f / 255.0f, 0.f / 255.0f, 0.f / 255.0f, 255.0f / 255.0f };
			float ChareColor[4] = { 255.0f / 255.0f, 0.f / 255.0f, 0.f / 255.0f, 255.0f / 255.0f };
		} Project;

		struct
		{
			bool Enable = false;
			int EnableKey = VK_F4;
			int DistanceMax = 600;
			int FontSize = 14;
			float Color[4] = { 255.0f / 255.0f, 255.0f / 255.0f, 255.0f / 255.0f, 255.0f / 255.0f };
		} Vehicle;

		struct
		{
			bool Enable = true;
			bool ShowItems = true;
			int EnableKey = VK_F5;
			int DistanceMax = 1000;
			int FontSize = 14;
			float Color[4] = { 255.0f / 255.0f, 255.0f / 255.0f, 255.0f / 255.0f, 255.0f / 255.0f };
		} AirDrop;

		struct
		{
			bool Enable = false;
			bool ShowItems = true;
			int EnableKey = VK_F6;
			int DistanceMax = 100;
			int FontSize = 14;
			float Color[4] = { 255.0f / 255.0f, 255.0f / 255.0f, 255.0f / 255.0f, 255.0f / 255.0f };
		} DeadBox;

		struct
		{
			bool Enable = false;
			bool ShowDistance = true;
			int DistanceMax = 200;
			int FontSize = 14;
		} Early;

		struct
		{
			bool Show = true;
			int ShowKey = VK_INSERT;			// INS 呼出快捷键 / INS toggle key
			bool SelfTest = false;				// 自检输出开关 / Self-test output switch
			int SelfTestIntervalMs = 1000;		// 自检周期 / Self-test interval
		} Menu;

		struct
		{
			bool Setting = true;
			bool Players = false;
			bool Main = true;
			bool IsLogin = false;
			struct
			{
				char LoginUsername[128];
				char LoginPassword[128];
				char RegUsername[128];
				char RegPassword[128];
				char UnBindLoginUsername[128];
				char UnBindLoginPassword[128];
				char Key[128];
			} LoginForm;
		} Window;

		struct
		{
			int RankMode = 2;
			int MarkKey = VK_MBUTTON;
		} PlayerList;

		struct
		{
			std::string cardKey;
			char globalBuf[1024] = "\0";
		} eyou;

	} Config;

	mutable std::shared_mutex PlayerRankListsMutex;
	mutable std::shared_mutex PlayerBlackListsMutex;
	mutable std::shared_mutex PlayerWhiteListsMutex;
	mutable std::shared_mutex PlayerListsMutex;

	std::unordered_map<std::string, GamePlayerInfo> PlayerLists;
	std::unordered_map<std::string, PlayerRankList> PlayerRankLists;
	std::unordered_map<std::string, int> PlayerBlackLists;
	std::unordered_map<std::string, int> PlayerWhiteLists;

	int PlayerCount = 0;
	unsigned long long UpdateRounds = 0;		// 主刷新线程心跳计数器 / Main refresh thread heartbeat counter
	unsigned long long CameraRounds = 0;		// 相机线程心跳计数器 / Camera thread heartbeat counter
};

extern FGameData GameData;

namespace Data
{
	// 数据变化计数：任一更新即加 1，消费线程据此避免空转，不设帧率硬上限 / Data-change counter: incremented on any update; the consumer thread avoids idle spin, no fixed frame cap
	inline std::atomic<uint64_t> EspDataVersion{ 0 };
	inline void BumpEspVersion() { EspDataVersion.fetch_add(1, std::memory_order_relaxed); }

	inline void SetCachePackages(std::unordered_map<uint64_t, PackageInfo> value)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.Actors.CachePackagesMutex);
		if (value.size() == 0)
		{
			GameData.Actors.CachePackages.clear();
		}
		else {
			GameData.Actors.CachePackages = std::move(value);
		}
	}

	inline std::unordered_map<uint64_t, PackageInfo> GetCachePackages()
	{
		std::shared_lock<std::shared_mutex> lock(GameData.Actors.CachePackagesMutex);
		return GameData.Actors.CachePackages;
	}

	inline void SetPackages(std::unordered_map<uint64_t, PackageInfo> value)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.Actors.PackagesMutex);
		if (value.size() == 0)
		{
			GameData.Actors.Packages.clear();
		}
		else {
			GameData.Actors.Packages = std::move(value);
		}
	}

	inline std::unordered_map<uint64_t, PackageInfo> GetPackages()
	{
		std::shared_lock<std::shared_mutex> lock(GameData.Actors.PackagesMutex);
		return GameData.Actors.Packages;
	}

	inline std::unordered_map<uint64_t, tMapInfo> GetEnemyInfoMap()
	{
		std::shared_lock<std::shared_mutex> lock(GameData.EnemyInfoMapMutex);
		return GameData.EnemyInfoMap;
	}

	inline void SetEnemyInfoMap(std::unordered_map<uint64_t, tMapInfo> value)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.EnemyInfoMapMutex);
		if (value.size() == 0)
		{
			GameData.EnemyInfoMap.clear();
		}
		else {
			GameData.EnemyInfoMap = std::move(value);
		}
	}

	inline std::unordered_map<std::string, GamePlayerInfo> GetPlayerLists()
	{
		std::shared_lock<std::shared_mutex> lock(GameData.PlayerListsMutex);
		return GameData.PlayerLists;
	}

	inline void SetPlayerLists(std::unordered_map<std::string, GamePlayerInfo> value)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.PlayerListsMutex);
		if (value.size() == 0)
		{
			GameData.PlayerLists.clear();
		}
		else {
			GameData.PlayerLists = std::move(value);
		}
	}

	inline std::unordered_map<std::string, PlayerRankList> GetPlayerRankLists()
	{
		std::shared_lock<std::shared_mutex> lock(GameData.PlayerRankListsMutex);
		return GameData.PlayerRankLists;
	}

	inline void SetPlayerRankLists(std::unordered_map<std::string, PlayerRankList> value)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.PlayerRankListsMutex);
		GameData.PlayerRankLists = std::move(value);
	}

	inline PlayerRankList GetPlayerRankListsItem(std::string key)
	{
		std::shared_lock<std::shared_mutex> lock(GameData.PlayerRankListsMutex);
		return GameData.PlayerRankLists[key];
	}

	inline void SetPlayerRankListsItem(std::string key, PlayerRankList value)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.PlayerRankListsMutex);
		GameData.PlayerRankLists[key] = value;
	}

	inline int GetPlayerWhiteListsItem(std::string key)
	{
		std::shared_lock<std::shared_mutex> lock(GameData.PlayerWhiteListsMutex);
		if (GameData.PlayerWhiteLists.count(key) > 0)
		{
			return GameData.PlayerWhiteLists[key];
		}

		return 0;
	}

	inline void DeletePlayerWhiteListsItem(std::string key)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.PlayerWhiteListsMutex);
		GameData.PlayerWhiteLists.erase(key);
	}

	inline void SetPlayerWhiteListsItem(std::string key, int value)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.PlayerWhiteListsMutex);
		GameData.PlayerWhiteLists[key] = value;
	}

	inline void SetPlayerWhiteLists(std::unordered_map<std::string, int> value)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.PlayerWhiteListsMutex);
		GameData.PlayerWhiteLists = std::move(value);
	}

	inline std::unordered_map<std::string, int> GetPlayerWhiteLists()
	{
		std::shared_lock<std::shared_mutex> lock(GameData.PlayerWhiteListsMutex);
		return GameData.PlayerWhiteLists;
	}

	inline int GetPlayerBlackListsItem(std::string key)
	{
		std::shared_lock<std::shared_mutex> lock(GameData.PlayerBlackListsMutex);
		if (GameData.PlayerBlackLists.count(key) > 0)
		{
			return GameData.PlayerBlackLists[key];
		}

		return 0;
	}

	inline void DeletePlayerBlackListsItem(std::string key)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.PlayerBlackListsMutex);
		GameData.PlayerBlackLists.erase(key);
	}

	inline void SetPlayerBlackListsItem(std::string key, int value)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.PlayerBlackListsMutex);
		GameData.PlayerBlackLists[key] = value;
	}

	inline void SetPlayerBlackLists(std::unordered_map<std::string, int> value)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.PlayerBlackListsMutex);
		GameData.PlayerBlackLists = std::move(value);
	}

	inline void SetPlayerListsItem(std::string name, GamePlayerInfo value)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.PlayerListsMutex);
		GameData.PlayerLists[name] = value;
	}

	inline std::unordered_map<std::string, int> GetPlayerBlackLists()
	{
		std::shared_lock<std::shared_mutex> lock(GameData.PlayerBlackListsMutex);
		return GameData.PlayerBlackLists;
	}

	inline void SetCachePlayers(std::unordered_map<uint64_t, Player> value)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.Actors.CachePlayersMutex);
		if (value.size() == 0)
		{
			GameData.Actors.CachePlayers.clear();
		}
		else {
			GameData.Actors.CachePlayers = std::move(value);
		}
	}

	inline std::unordered_map<uint64_t, Player> GetCachePlayers()
	{
		std::shared_lock<std::shared_mutex> lock(GameData.Actors.CachePlayersMutex);
		return GameData.Actors.CachePlayers;
	}

	inline void SetCacheEntitys(std::unordered_map<uint64_t, ActorEntityInfo> value)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.Actors.CacheEntitysMutex);
		if (value.size() == 0)
		{
			GameData.Actors.CacheEntitys.clear();
		}
		else {
			GameData.Actors.CacheEntitys = std::move(value);
		}
	}

	inline std::unordered_map<uint64_t, ActorEntityInfo> GetCacheEntitys()
	{
		std::shared_lock<std::shared_mutex> lock(GameData.Actors.CacheEntitysMutex);
		return GameData.Actors.CacheEntitys;
	}

	inline void SetPlayersData(std::unordered_map<uint64_t, Player> value)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.Actors.PlayersDataMutex);
		if (value.size() == 0)
		{
			GameData.Actors.PlayersData.clear();
		}
		else {
			GameData.Actors.PlayersData = std::move(value);
		}
	}

	inline std::unordered_map<uint64_t, Player> GetPlayersData()
	{
		std::shared_lock<std::shared_mutex> lock(GameData.Actors.PlayersDataMutex);
		return GameData.Actors.PlayersData;
	}

	inline void SetPlayers(std::unordered_map<uint64_t, Player> value)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.Actors.PlayersMutex);
		if (value.size() == 0)
		{
			GameData.Actors.Players.clear();
		}
		else {
			GameData.Actors.Players = std::move(value);
		}
		BumpEspVersion();
	}

	inline std::unordered_map<uint64_t, Player> GetPlayers()
	{
		std::shared_lock<std::shared_mutex> lock(GameData.Actors.PlayersMutex);
		return GameData.Actors.Players;
	}

	// 只读访问玩家表本体，省去每帧整表深拷贝；调用方须在持锁期内用完 / Read-only player map access avoids a per-frame deep copy; callers must finish while the lock is held
	inline void WithPlayers(const std::function<void(const std::unordered_map<uint64_t, Player>&)>& Fn)
	{
		std::shared_lock<std::shared_mutex> lock(GameData.Actors.PlayersMutex);
		Fn(GameData.Actors.Players);
	}

	inline void WithVehicles(const std::function<void(const std::unordered_map<uint64_t, VehicleInfo>&)>& Fn)
	{
		std::shared_lock<std::shared_mutex> lock(GameData.Actors.VehiclesMutex);
		Fn(GameData.Actors.Vehicles);
	}

	inline void WithItems(const std::function<void(const std::unordered_map<uint64_t, ItemInfo>&)>& Fn)
	{
		std::shared_lock<std::shared_mutex> lock(GameData.Actors.ItemsMutex);
		Fn(GameData.Actors.Items);
	}

	inline void WithPackages(const std::function<void(const std::unordered_map<uint64_t, PackageInfo>&)>& Fn)
	{
		std::shared_lock<std::shared_mutex> lock(GameData.Actors.PackagesMutex);
		Fn(GameData.Actors.Packages);
	}

	inline Player GetPlayersItem(uint64_t Key)
	{
		std::shared_lock<std::shared_mutex> lock(GameData.Actors.PlayersMutex);
		return GameData.Actors.Players[Key];
	}

	inline void SetVehicles(std::unordered_map<uint64_t, VehicleInfo> value)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.Actors.VehiclesMutex);
		if (value.size() == 0)
		{
			GameData.Actors.Vehicles.clear();
		}
		else {
			GameData.Actors.Vehicles = std::move(value);
		}
		BumpEspVersion();
	}

	inline std::unordered_map<uint64_t, VehicleInfo> GetVehicles()
	{
		std::shared_lock<std::shared_mutex> lock(GameData.Actors.VehiclesMutex);
		return GameData.Actors.Vehicles;
	}

	inline void SetCacheVehicles(std::unordered_map<uint64_t, VehicleInfo> value)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.Actors.CacheVehiclesMutex);
		if (value.size() == 0)
		{
			GameData.Actors.CacheVehicles.clear();
		}
		else {
			GameData.Actors.CacheVehicles = std::move(value);
		}
	}

	inline std::unordered_map<uint64_t, VehicleInfo> GetCacheVehicles()
	{
		std::shared_lock<std::shared_mutex> lock(GameData.Actors.CacheVehiclesMutex);
		return GameData.Actors.CacheVehicles;
	}

	inline void SetVehiclWheels(std::unordered_map<uint64_t, VehicleWheelInfo> value)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.Actors.VehicleWheelsMutex);
		if (value.size() == 0)
		{
			GameData.Actors.VehicleWheels.clear();
		}
		else {
			GameData.Actors.VehicleWheels = std::move(value);
		}
	}

	inline std::unordered_map<uint64_t, VehicleWheelInfo> GetVehicleWheels()
	{
		std::shared_lock<std::shared_mutex> lock(GameData.Actors.VehicleWheelsMutex);
		return GameData.Actors.VehicleWheels;
	}

	inline VehicleWheelInfo GetVehicleWheelsItem(uint64_t Key)
	{
		std::shared_lock<std::shared_mutex> lock(GameData.Actors.VehicleWheelsMutex);
		return GameData.Actors.VehicleWheels[Key];
	}

	inline std::unordered_map<std::string, EntityInfo, FnvHash> GetGNameLists()
	{
		std::shared_lock<std::shared_mutex> lock(GameData.Actors.GNameListsMutex);
		return GameData.GNameLists;
	}

	inline std::pair<std::unordered_map<std::string, EntityInfo, FnvHash>, std::unordered_map<int, EntityInfo>> GetGNameListsAndGNameListsByID()
	{
		std::shared_lock<std::shared_mutex> lock(GameData.Actors.GNameListsMutex);
		return { GameData.GNameLists, GameData.GNameListsByID };
	}

	inline void SetGNameLists(std::unordered_map<std::string, EntityInfo, FnvHash> value)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.Actors.GNameListsMutex);
		GameData.GNameLists = std::move(value);
	}

	inline void ClearGNameListsAndGNameListsByID()
	{
		std::unique_lock<std::shared_mutex> lock(GameData.Actors.GNameListsMutex);
		GameData.GNameListsByID.clear();
	}

	inline void SetGNameListsAndGNameListsByID(const std::unordered_map<std::string, EntityInfo, FnvHash>& value, const std::unordered_map<int, EntityInfo>& value1)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.Actors.GNameListsMutex);
		for (auto item : value)
		{
			GameData.GNameLists[item.first] = item.second;
		}
		for (auto item : value1)
		{
			GameData.GNameListsByID[item.first] = item.second;
		}
	}

	inline void SetGNameListsAndGNameListsByIDItem(std::string key, EntityInfo value, int key1, EntityInfo value1)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.Actors.GNameListsMutex);
		GameData.GNameLists[key] = value;
		GameData.GNameListsByID[key1] = value1;
	}

	inline std::unordered_map<int, EntityInfo> GetGNameListsByID()
	{
		std::shared_lock<std::shared_mutex> lock(GameData.Actors.GNameListsMutex);
		return GameData.GNameListsByID;
	}

	inline void SetGNameListsByID(std::unordered_map<int, EntityInfo> value)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.Actors.GNameListsMutex);
		GameData.GNameListsByID = std::move(value);
	}

	inline EntityInfo GetGNameListsByIDItem(int key)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.Actors.GNameListsMutex);
		if (GameData.GNameListsByID.count(key) > 0)
		{
			return GameData.GNameListsByID[key];
		}

		return EntityInfo{ "Unknown", EntityType::Unknown, 0, WeaponType::Other };
	}

	inline EntityInfo GetGNameListsItem(std::string key)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.Actors.GNameListsMutex);
		if (GameData.GNameLists.count(key) > 0)
		{
			return GameData.GNameLists[key];
		}

		return EntityInfo{ "Unknown", EntityType::Unknown, 0, WeaponType::Other };
	}

	inline void SetCacheDroppedItems(std::unordered_map<uint64_t, DroppedItemInfo> value)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.Actors.CacheDroppedItemsMutex);
		if (value.size() == 0)
		{
			GameData.Actors.CacheDroppedItems.clear();
		}
		else {
			GameData.Actors.CacheDroppedItems = std::move(value);
		}
	}

	inline std::unordered_map<uint64_t, DroppedItemInfo> GetCacheDroppedItems()
	{
		std::shared_lock<std::shared_mutex> lock(GameData.Actors.CacheDroppedItemsMutex);
		return GameData.Actors.CacheDroppedItems;
	}

	inline void SetCacheDroppedItemGroups(std::unordered_map<uint64_t, DroppedItemGroupInfo> value)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.Actors.CacheDroppedItemGroupsMutex);
		if (value.size() == 0)
		{
			GameData.Actors.CacheDroppedItemGroups.clear();
		}
		else {
			GameData.Actors.CacheDroppedItemGroups = std::move(value);
		}
	}

	inline std::unordered_map<uint64_t, DroppedItemGroupInfo> GetCacheDroppedItemGroups()
	{
		std::shared_lock<std::shared_mutex> lock(GameData.Actors.CacheDroppedItemGroupsMutex);
		return GameData.Actors.CacheDroppedItemGroups;
	}

	inline void SetItems(std::unordered_map<uint64_t, ItemInfo> value)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.Actors.ItemsMutex);
		if (value.size() == 0)
		{
			GameData.Actors.Items.clear();
		}
		else {
			GameData.Actors.Items = std::move(value);
		}
		BumpEspVersion();
	}

	inline std::unordered_map<uint64_t, ItemInfo> GetItems()
	{
		std::shared_lock<std::shared_mutex> lock(GameData.Actors.ItemsMutex);
		return GameData.Actors.Items;
	}

	inline void SetCacheProjects(std::unordered_map<uint64_t, ProjectInfo> value)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.Actors.CacheProjectsMutex);
		if (value.size() == 0)
		{
			GameData.Actors.CacheProjects.clear();
		}
		else {
			GameData.Actors.CacheProjects = std::move(value);
		}
	}

	inline std::unordered_map<uint64_t, ProjectInfo> GetCacheProjects()
	{
		std::shared_lock<std::shared_mutex> lock(GameData.Actors.CacheProjectsMutex);
		return GameData.Actors.CacheProjects;
	}

	inline void SetProjects(std::unordered_map<uint64_t, ProjectInfo> value)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.Actors.ProjectsMutex);
		if (value.size() == 0)
		{
			GameData.Actors.Projects.clear();
		}
		else {
			GameData.Actors.Projects = std::move(value);
		}
	}

	inline std::unordered_map<uint64_t, ProjectInfo> GetProjects()
	{
		std::shared_lock<std::shared_mutex> lock(GameData.Actors.ProjectsMutex);
		return GameData.Actors.Projects;
	}

	inline std::unordered_map<uint64_t, FogPlayerInfo> GetFogPlayers()
	{
		std::shared_lock<std::shared_mutex> lock(GameData.Actors.FogPlayersMutex);
		return GameData.Actors.FogPlayers;
	}

	inline void SetFogPlayers(std::unordered_map<uint64_t, FogPlayerInfo> value)
	{
		std::unique_lock<std::shared_mutex> lock(GameData.Actors.FogPlayersMutex);
		if (value.size() == 0)
		{
			GameData.Actors.FogPlayers.clear();
		}
		else {
			GameData.Actors.FogPlayers = std::move(value);
		}
	}
}