#pragma once
#include <cstdint>
#include "common/Data.h"
#include <nlohmann/json.hpp>
#include <iostream>
#include <string>

// TslGame 2612.1.2.7 偏移：对齐公开 SDK 表（2026-12-16），SDK 未列项保留 DMA 实测值并标注 / TslGame 2612.1.2.7 offsets aligned to public SDK table (2026-12-16); SDK-missing entries keep marked DMA-measured values
namespace Offset
{
	// ===== 全局槽（模块 RVA） / Global slots (module RVA) =====
	constexpr uint64_t XenuineDecrypt = 0x14385E28;		// 解密 stub 槽；锚点槽 0x15E78878 / 0x160C3990 / 0x160C7068 解出 BASE / Decrypt stub slot; anchor slots resolve BASE
	constexpr uint64_t UWorld = 0x15E70B58;				// 加密 / Encrypted
	constexpr uint64_t GObjects = 0x15E32908;			// 加密 / Encrypted
	constexpr uint64_t GObjectsCount = 0x15E32918;		// 明文 u32 / Plain u32
	constexpr uint64_t GNames = 0x16112650;				// 槽地址；实测 resolve=1 valid=1，读 0x16112660 会偏一个 qword / Slot address; resolve=1 valid=1, 0x16112660 is off by one qword
	constexpr uint64_t GNamesPtr = 0x0;
	constexpr uint64_t PhysxSDK = 0x15949508;
	constexpr uint64_t UnrealEngine = 0x15B66700;
	constexpr uint32_t ChunkSize = 0x3FB8;
	constexpr uint64_t NameEntryTextOffset = 0x10;
	constexpr uint64_t GObjectItemStride = 0x18;

	// ===== UObject 头 / UObject header =====
	constexpr uint64_t ObjID = 0x08;					// FName ComparisonIndex(u32)，加密 / FName ComparisonIndex (u32), encrypted
	constexpr uint64_t UObjectNameNumber = 0x0C;
	constexpr uint64_t UObjectInternalIndex = 0x14;
	constexpr uint64_t UObjectObjectFlags = 0x10;
	constexpr uint64_t UObjectOuterPrivate = 0x18;		// 加密 / Encrypted
	constexpr uint64_t UObjectClassPrivate = 0x20;		// SDK：ClassPrivate 在 0x20，OuterPrivate 在 0x18 / SDK: ClassPrivate 0x20, OuterPrivate 0x18
	constexpr uint64_t UFieldNext = 0x28;
	constexpr uint64_t UStructChildren = 0xB8;
	constexpr uint64_t UStructSuperStruct = 0x58;
	constexpr uint64_t UStructPropertiesSize = 0xD8;
	constexpr uint64_t UPropertyElementSize = 0x6C;
	constexpr uint64_t UPropertyPropertyFlags = 0x78;
	constexpr uint64_t UPropertyArrayDim = 0x48;
	constexpr uint64_t UPropertyInner = 0x80;
	constexpr uint64_t UFunctionFunctionFlags = 0x108;
	constexpr uint64_t UFunctionFunc = 0xF0;
	constexpr uint64_t UEnumNames = 0x40;

	// ===== ClassPrivate / OuterPrivate 解密常量 / Decrypt constants =====
	constexpr uint64_t ClassXor1 = 0xA204C0C32A08DA9C;
	constexpr uint64_t ClassRor = 3;
	constexpr uint64_t ClassAnd = 0xFFFFFFFFFFFFFFF8;
	constexpr uint64_t ClassShl = 29;
	constexpr uint64_t ClassXor2 = 0xF00C06E6B1F93EB4;
	constexpr uint64_t OuterXor1 = 0x38E940FF661B9582;
	constexpr uint64_t OuterRor = 41;
	constexpr uint64_t OuterShr = 9;
	constexpr uint64_t OuterShrMask = 0x7FFFFF00000000;
	constexpr uint64_t OuterShl = 55;
	constexpr uint64_t OuterXor2 = 0x1F1EA0D7CFE7612A;

	// ===== UWorld -> 全局对象 / UWorld to globals =====
	constexpr uint64_t GameInstance = 0x290;
	constexpr uint64_t CurrentLevel = 0x810;			// 以 SDK 为准 / Per SDK
	constexpr uint64_t GameState = 0x4C0;
	constexpr uint64_t Levels = 0x510;
	constexpr uint64_t TimeSeconds = 0x788;
	constexpr uint64_t WorldToMap = 0x800;

	// ===== ULevel -> Actor 数组 / ULevel to Actor array =====
	constexpr uint64_t Actors = 0x200;
	constexpr uint64_t ActorArrayOffset = 0x000;
	constexpr uint64_t ActorsForGC = 0x218;

	// ===== 玩家控制器链 / UGameInstance, ULocalPlayer, APlayerController ======
	constexpr uint64_t LocalPlayer = 0x90;
	constexpr uint64_t PlayerController = 0x30;
	constexpr uint64_t AcknowledgedPawn = 0x4B0;
	constexpr uint64_t MyHUD = 0x4D0;
	constexpr uint64_t PlayerCameraManager = 0x4D8;
	constexpr uint64_t PlayerInput = 0x550;
	constexpr uint64_t bShowMouseCursor = 0x660;		// 以 SDK 为准 / Per SDK
	constexpr uint64_t InputYawScale = 0x654;
	constexpr uint64_t InputAxisProperties = 0x130;		// 以 SDK 为准 / Per SDK
	constexpr uint64_t ControlRotation = 0x45C;
	constexpr uint64_t TargetViewRotation = 0x4EC;

	// ===== 相机（PlayerCameraManager） / Camera =====
	constexpr uint64_t ViewTarget = 0xA40;
	constexpr uint64_t CameraCacheLocation = 0xA68;		// 以 SDK 为准 / Per SDK
	constexpr uint64_t CameraCacheRotation = 0x1008;	// 以 SDK 为准 / Per SDK
	constexpr uint64_t CameraCacheFOV = 0x1018;			// 以 SDK 为准 / Per SDK
	constexpr uint64_t LastFrameCameraCacheLocation = 0x1068;
	constexpr uint64_t LastFrameCameraCacheRotation = 0x1008;
	constexpr uint64_t LastFrameCameraCacheFOV = 0x1018;
	constexpr uint64_t CameraDefaultFOV = 0x1D0C;
	constexpr uint64_t CameraViewPitchMin = 0x424;
	constexpr uint64_t CameraViewPitchMax = 0x1D24;
	constexpr uint64_t CameraFreeCamDistance = 0x1644;

	// ===== AActor 结构 / AActor =====
	constexpr uint64_t RootComponent = 0xF8;
	constexpr uint64_t ReplicatedMovement = 0x80;
	constexpr uint64_t RepMovementLocation = 0x18;
	constexpr uint64_t RepMovementRotation = 0x24;
	constexpr uint64_t Owner = 0x70;
	constexpr uint64_t ActorRole = 0x388;
	constexpr uint64_t bAlwaysCreatePhysicsState = 0x320;

	// ===== USceneComponent ===== FTransform 布局：Rotation 0x00、Translation 0x10、Scale 0x20；+0x120 四元数，+0x130 世界坐标 / USceneComponent: FTransform layout quat 0x00, translation 0x10, scale 0x20; +0x120 quaternion, +0x130 world position
	constexpr uint64_t ComponentToWorld = 0x120;
	constexpr uint64_t ComponentLocation = 0x130;
	constexpr uint64_t RelativeLocation = 0x1F8;
	constexpr uint64_t RelativeRotation = 0x204;
	constexpr uint64_t AttachParent = 0x1B8;
	constexpr uint64_t ComponentVelocity = 0x1F8;
	// Mesh+0x8C8 为 TArray<FTransform> 数据指针，count 在 +0x8D0 / Mesh+0x8C8 is the TArray data pointer, count at +0x8D0
	constexpr uint64_t StaticMesh = 0x8C8;

	// ===== Pawn 与角色 / APawn, ACharacter =====
	constexpr uint64_t PlayerState = 0x440;
	constexpr uint64_t PawnController = 0x430;
	constexpr uint64_t CharacterMovement = 0x7A0;
	constexpr uint64_t CapsuleComponent = 0x4D0;
	constexpr uint64_t CrouchedEyeHeight = 0x6F0;
	constexpr uint64_t Eyes = 0x544;					// 以 SDK 为准 / Per SDK
	constexpr uint64_t LastUpdateVelocity = 0x2F0;
	constexpr uint64_t SphereRadius = 0x7D0;

	// ===== 骨骼网格 / Mesh, USkeletalMeshComponent =====
	constexpr uint64_t Mesh = 0x5D0;
	constexpr uint64_t SkeletalMesh = 0x8B8;
	constexpr uint64_t AnimScriptInstance = 0xB20;
	constexpr uint64_t Mesh3P = 0x820;

	// ===== 角色 / TslCharacter =====
	constexpr uint64_t CharacterName = 0x1868;
	constexpr uint64_t Gender = 0xAE8;
	constexpr uint64_t DBNOHealth = 0x16E8;
	constexpr uint64_t DBNOHealthMax = 0x1364;
	constexpr uint64_t GroggyHealth = 0x16E8;
	constexpr uint64_t WeaponProcessor = 0x9F0;
	constexpr uint64_t InventoryFacade = 0x17E8;
	constexpr uint64_t VehicleRiderComponent = 0x1EF0;
	constexpr uint64_t AimOffsets = 0x1A30;
	constexpr uint64_t FirstPersonCamera = 0xF38;
	constexpr uint64_t ThirdPersonCamera = 0xF68;
	constexpr uint64_t ScopingCamera = 0xF78;
	constexpr uint64_t UpdateCameraComponent = 0x1EB0;
	constexpr uint64_t PreEvalPawnState = 0x660;
	constexpr uint64_t CharacterState = 0xF2D;
	constexpr uint64_t LastTeamNum = 0x2220;
	constexpr uint64_t SpectatedCount = 0xFC0;
	constexpr uint64_t DamageDealtOnEnemy = 0x570;
	constexpr uint64_t PartnerLevel = 0x718;
	constexpr uint64_t TeamNumber = 0x4F8;
	constexpr uint64_t SquadMemberIndex = 0x540;
	constexpr uint64_t PlayerStatusType = 0x438;
	constexpr uint64_t SurvivalTier = 0xC78;			// 以 SDK 为准 / Per SDK
	constexpr uint64_t SurvivalLevel = 0xC7C;			// 以 SDK 为准 / Per SDK
	constexpr uint64_t CharacterClanInfo = 0x8C8;		// 以 SDK 为准 / Per SDK
	constexpr uint64_t AntiCheatCharacterSyncManager = 0xD78;	// 以 SDK 为准 / Per SDK
	constexpr uint64_t bIsDBNO_CP = 0x8F2;
	constexpr uint64_t bIsActiveRagdoll_CP = 0x8F5;
	constexpr uint64_t bIsScoping_CP = 0x865;
	constexpr uint64_t bIsReloading_CP = 0x765;			// 以 SDK 为准 / Per SDK
	constexpr uint64_t ControlRotation_CP = 0x67C;
	constexpr uint64_t RecoilADSRotation_CP = 0x824;	// 以 SDK 为准 / Per SDK
	constexpr uint64_t RecoilRollValue_CP = 0x820;
	constexpr uint64_t LeanLeftAlpha_CP = 0x6C4;
	constexpr uint64_t LeanRightAlpha_CP = 0x6C8;
	constexpr uint64_t PubgIdData = 0xC58;

	// ===== 玩家状态 / APlayerState =====
	constexpr uint64_t PlayerArray = 0x420;
	constexpr uint64_t PlayerName = 0x470;
	constexpr uint64_t PlayerId = 0x468;
	constexpr uint64_t AccountId = 0x9B8;
	constexpr uint64_t PlayerStatistics = 0x4A8;
	constexpr uint64_t Ping = 0x474;
	constexpr uint64_t PlayerStateKilled = 0x534;		// bool(1B)，禁止按 u32 读 / bool (1 byte), never read as u32

	// ===== 血量密文块 / Health cipher block =====
	constexpr uint64_t HeaFlag = 0x388;
	constexpr uint64_t HealthBlock = 0x9D8;				// Health4：密文块起点 / Health4: cipher block start
	constexpr uint64_t HealthBlockKeyIndex = 0x9E8;		// Health6：密钥索引 / Health6: key index
	constexpr uint64_t HealthBlockIndex = 0x9EC;		// Health3：索引 / Health3: index
	constexpr uint64_t bHealthBlockEncrypted = 0x9ED;	// Health5：加密标志 / Health5: encrypted flag
	constexpr uint64_t HealthBlockXorKey = 0x1D;
	constexpr uint64_t HealthBlockCipherByte = 0x3;
	constexpr uint64_t HealthMax = 0xA08;				// Health2，明文上限 100.0 / Health2, plaintext max 100.0
	constexpr uint64_t HealthMaxAlt = 0x9C0;			// Health1：备用血量上限 / Health1: alternate health max
	constexpr uint32_t HealthBlockSize = 0x18;
	constexpr uint64_t HealthBlockMirror = 0xA00;

	constexpr uint64_t DBNOHealthBlock = 0x2F18;
	constexpr uint64_t DBNOHealthBlockKeyIndex = 0x2F28;
	constexpr uint64_t DBNOHealthBlockIndex = 0x2F2C;
	constexpr uint64_t bDBNOHealthBlockEncrypted = 0x2F2D;

	constexpr uint64_t BitContainerNormalValue = 0x19D0;
	constexpr uint64_t BitContainerSkipOwnerValue = 0x19A0;
	constexpr uint32_t LifeBitDBNO = 0x1;
	constexpr uint32_t LifeBitDead = 0x2;
	constexpr uint64_t bIsDBNO1 = 0x2F00;
	constexpr uint64_t bIsDBNO2 = 0x2F01;
	constexpr uint64_t bIsDBNO0 = 0x2F02;

	constexpr uint64_t Health1 = 0x9C0;
	constexpr uint64_t Health2 = 0xA08;
	constexpr uint64_t Health3 = 0x9EC;
	constexpr uint64_t Health4 = 0x9D8;
	constexpr uint64_t Health5 = 0x9ED;
	constexpr uint64_t Health6 = 0x9E8;

	// ===== 骨骼 / Bones =====
	constexpr uint64_t BoneArray = 0x8C8;
	constexpr uint64_t BoneArrayBoneSpace = 0x8D8;
	constexpr uint32_t BoneStride = 0x30;
	constexpr uint32_t BoneCount = 226;
	constexpr uint32_t BoneOffsetRotation = 0x00;
	constexpr uint32_t BoneOffsetPosition = 0x10;
	constexpr uint32_t BoneOffsetScale = 0x1C;
	constexpr uint64_t Bones = 0x8C8;
	constexpr uint64_t BoneArrayCache = 0x8D8;			// 同 BoneArrayBoneSpace / Same as BoneArrayBoneSpace
	constexpr uint32_t BonePosOffset = 0x10;
	constexpr uint64_t SkeletalMeshAsset = 0x8B8;

	// ===== 武器 / Weapons =====
	constexpr uint64_t CurrentAmmoData = 0xED0;			// 以 SDK 为准 / Per SDK
	constexpr uint64_t CurrentWeaponIndex = 0x1D1;
	constexpr uint64_t EquippedWeapons = 0x120;
	constexpr uint64_t WeaponTrajectoryData = 0x11D0;
	constexpr uint64_t WeaponConfig_WeaponClass = 0x568;	// 以 SDK 为准 / Per SDK
	constexpr uint64_t TrajectoryConfig = 0x100;
	constexpr uint64_t TrajectoryGravityZ = 0x111C;
	constexpr uint64_t BallisticCurve = 0x28;
	constexpr uint64_t FloatCurves = 0x30;
	constexpr uint64_t Keys = 0x60;
	constexpr uint64_t FiringAttachPoint = 0x8E0;		// 以 SDK 为准 / Per SDK
	constexpr uint64_t ScopingAttachPoint = 0xB18;
	constexpr uint64_t AttachedStaticComponentMap = 0x10F0;	// 以 SDK 为准 / Per SDK
	constexpr uint64_t AttachedItems = 0x878;
	constexpr uint64_t WeaponAttachmentData = 0x120;	// 以 SDK 为准 / Per SDK
	constexpr uint64_t ElapsedCookingTime = 0xC08;		// 以 SDK 为准 / Per SDK
	constexpr uint64_t SubInstances = 0xB28;
	constexpr uint64_t ThrowableConfig = 0xB28;			// 兼容旧引用，同 SubInstances / Legacy alias of SubInstances
	constexpr uint64_t ThrowableProj_MovementComp = 0x530;
	constexpr uint64_t TimeTillExplosion = 0x80C;
	constexpr uint64_t ExplodeState = 0x610;			// 以 SDK 为准 / Per SDK
	constexpr uint64_t TrajectoryGravityZAlt = 0x111C;

	// ===== 载具 / Vehicles =====
	constexpr uint64_t VehicleMovement = 0x478;
	constexpr uint64_t LastVehiclePawn = 0x180;			// 以 SDK 为准 / Per SDK
	constexpr uint64_t SeatIndex = 0x148;
	constexpr uint64_t Wheels = 0x240;
	constexpr uint64_t WheelLocation = 0xF8;
	constexpr uint64_t DampingRate = 0x4C;				// 以 SDK 为准 / Per SDK
	constexpr uint64_t ShapeRadius = 0x40;				// 以 SDK 为准 / Per SDK
	constexpr uint64_t VehicleCommonComponent = 0xAE8;
	constexpr uint64_t VehicleHealth = 0x200;			// 以 SDK 为准 / Per SDK
	constexpr uint64_t VehicleHealthMax = 0x204;		// 以 SDK 为准 / Per SDK
	constexpr uint64_t VehicleFuel = 0x208;				// 以 SDK 为准 / Per SDK
	constexpr uint64_t VehicleFuelMax = 0x20C;			// 以 SDK 为准 / Per SDK
	constexpr uint64_t VehicleSpeed = 0x12C;			// SDK 未列，保留实测 / Not in SDK, measured value kept
	constexpr uint64_t VehicleClassVtable = 0x7FF63C4C4738;

	// ===== 物资偏移 ===== DroppedItem 0x480、ItemTable 0xA8、ItemID 0x270；0x4B0 误读骨骼名索引 / Item offsets: DroppedItem 0x480, ItemTable 0xA8, ItemID 0x270; 0x4B0 misreads bone name indices
	constexpr uint64_t DroppedItem = 0x480;
	constexpr uint64_t DroppedItemGroup = 0x270;
	constexpr uint64_t DroppedItemGroupUItem = 0x6E0;
	constexpr uint64_t ItemPackageItems = 0x588;
	constexpr uint64_t ItemTable = 0xA8;
	constexpr uint64_t ItemID = 0x270;
	constexpr uint64_t Inventory = 0x420;
	constexpr uint64_t InventoryItems = 0x4F8;
	constexpr uint64_t InventoryItemCount = 0x500;
	constexpr uint64_t Equipment = 0x428;
	constexpr uint64_t ItemsArray = 0x4C8;
	constexpr uint32_t DroppedItemGroupEntryStride = 0x10;

	// ===== UMG / 小地图 / UMG and minimap =====
	constexpr uint64_t WidgetStateMap = 0x558;
	constexpr uint64_t TrainingMapGrid = 0x608;
	constexpr uint64_t MapGrid_Map = 0x4B8;
	constexpr uint64_t LayoutData = 0x38;
	constexpr uint64_t Visibility = 0xA1;
	constexpr uint64_t Slot = 0x30;
	constexpr uint64_t Offsets = 0x0;
	constexpr uint64_t Alignment = 0x20;
	constexpr uint64_t BlockInputWidgetList = 0x5D0;
	constexpr uint64_t SelectMinimapSizeIndex = 0x558;	// 以 SDK 为准 / Per SDK

	// ===== 安全区 / Safe zone =====
	constexpr uint64_t SafetyZonePosition = 0x48;		// 以 SDK 为准 / Per SDK
	constexpr uint64_t SafetyZoneRadius = 0x54;			// 以 SDK 为准 / Per SDK
	constexpr uint64_t BlueZonePosition = 0x58;			// 以 SDK 为准 / Per SDK
	constexpr uint64_t BlueZoneRadius = 0x64;			// 以 SDK 为准 / Per SDK
	constexpr uint64_t NumAliveTeams = 0x540;

	// ===== 静态网格插槽 / Static mesh slots =====
	constexpr uint64_t StaticSockets = 0xC0;			// 以 SDK 为准 / Per SDK
	constexpr uint64_t StaticSocketName = 0x28;			// 以 SDK 为准 / Per SDK
	constexpr uint64_t StaticSocketRelativeLocation = 0x30;
	constexpr uint64_t StaticSocketRelativeRotation = 0x3C;
	constexpr uint64_t StaticRelativeLocation = 0x30;	// 以 SDK 为准 / Per SDK
	constexpr uint64_t StaticRelativeRotation = 0x3C;	// 以 SDK 为准 / Per SDK
	constexpr uint64_t StaticRelativeScale = 0x48;		// 以 SDK 为准 / Per SDK

	// ===== 鼠标（本机输入，非 DMA） / Mouse (local input, not DMA) =====
	constexpr uint64_t MouseX = 0x54CF;
	constexpr uint64_t MouseY = 0x54D0;

	// ===== 血量读取映射 / Health read map =====
	constexpr uint32_t Health = HealthBlock;
	constexpr uint32_t bEncryptedHealth = bHealthBlockEncrypted;
	constexpr uint32_t EncryptedHealthOffset = HealthBlockIndex;
	constexpr uint32_t DecryptedHealthOffset = HealthBlockKeyIndex;
	constexpr uint32_t HealthExponent = 0x42000000;

	// ===== 反射链补充常量 / Reflection chain constants =====
	constexpr uint64_t GObjectsArray = 0x15E32908;
	constexpr uint64_t UClassVtableRVA = 0x12F99600;
	constexpr uint64_t UClassSuperStruct = 0x58;
	constexpr uint64_t UClassChildren = 0x50;
	constexpr uint64_t UClassDefaultObject = 0x1F0;
	constexpr uint64_t UFieldNextAlt = 0x28;
	constexpr uint64_t UPropertyArrayDimAlt = 0x48;
	constexpr uint64_t UPropertyElementSizeAlt = 0x6C;
	constexpr uint64_t UPropertyIndex = 0x70;
	constexpr uint64_t UPropertyPropertyClass = 0x80;
	constexpr uint64_t ClassDecXor1 = 0x38E940FF661B9582;
	constexpr uint64_t ClassDecXor2 = 0x1F1EA0D7CFE7612A;
	constexpr uint64_t ClassDecShl = 0x37;
	constexpr uint64_t ClassDecShr = 0x9;
	constexpr uint64_t ClassDecShrMask = 0x7FFFFF00000000;
	constexpr uint64_t ClassDecRor = 0x29;
	constexpr uint64_t UPropertyOffByte0 = 0x44;
	constexpr uint64_t UPropertyOffByte1 = 0x68;
	constexpr uint64_t UPropertyOffByte2 = 0x43;
	constexpr uint64_t UPropertyOffByte3 = 0x42;
	constexpr uint64_t UPropertyOffHashAdd = 0x40;
	constexpr uint64_t UPropertyOffHashMod = 0x32;
	constexpr uint64_t Position = 0x210;
	constexpr uint64_t CameraFOV = 0x300;

	constexpr uint64_t BlendTargetViewRotation = 0x1C04;
	constexpr uint64_t RemoteViewPitch = 0x41A;
	constexpr uint64_t RemoteViewPitchAlt1 = 0x419;
	constexpr uint64_t RemoteViewPitchAlt2 = 0x41B;
	constexpr uint64_t CapsuleHalfHeight = 0x7D0;
	constexpr uint64_t CapsuleRadius = 0x7D4;
	constexpr uint64_t Physics = 0x320;
	constexpr uint64_t ProjectileInitialSpeed = 0x160;
	constexpr uint64_t ProjectileGravityScale = 0x17C;
	constexpr uint64_t ProjMove_Bounciness = 0x184;
	constexpr uint64_t ProjMove_Friction = 0x188;
	constexpr uint64_t FloatingComponent = 0x508;
	constexpr uint64_t MapGrid = 0x4B8;

	inline void Init()
	{
		GameData.Offset["XenuineDecrypt"] = XenuineDecrypt;
		GameData.Offset["UWorld"] = UWorld;
		GameData.Offset["GObjects"] = GObjects;
		GameData.Offset["GObjectsCount"] = GObjectsCount;
		GameData.Offset["GObjectItemStride"] = GObjectItemStride;
		GameData.Offset["GNames"] = GNames;
		GameData.Offset["GNamesPtr"] = GNamesPtr;
		GameData.Offset["ChunkSize"] = ChunkSize;
		GameData.Offset["NameEntryTextOffset"] = NameEntryTextOffset;
		GameData.Offset["PhysxSDK"] = PhysxSDK;
		GameData.Offset["UnrealEngine"] = UnrealEngine;

		GameData.Offset["ObjID"] = ObjID;
		GameData.Offset["UObjectNameNumber"] = UObjectNameNumber;
		GameData.Offset["UObjectInternalIndex"] = UObjectInternalIndex;
		GameData.Offset["UObjectObjectFlags"] = UObjectObjectFlags;
		GameData.Offset["UObjectOuterPrivate"] = UObjectOuterPrivate;
		GameData.Offset["UObjectClassPrivate"] = UObjectClassPrivate;
		GameData.Offset["UFieldNext"] = UFieldNext;
		GameData.Offset["UStructChildren"] = UStructChildren;
		GameData.Offset["UStructSuperStruct"] = UStructSuperStruct;
		GameData.Offset["UStructPropertiesSize"] = UStructPropertiesSize;
		GameData.Offset["UPropertyElementSize"] = UPropertyElementSize;
		GameData.Offset["UPropertyPropertyFlags"] = UPropertyPropertyFlags;
		GameData.Offset["UPropertyArrayDim"] = UPropertyArrayDim;
		GameData.Offset["UPropertyInner"] = UPropertyInner;
		GameData.Offset["UFunctionFunctionFlags"] = UFunctionFunctionFlags;
		GameData.Offset["UFunctionFunc"] = UFunctionFunc;
		GameData.Offset["UEnumNames"] = UEnumNames;

		GameData.Offset["ClassXor1"] = ClassXor1;
		GameData.Offset["ClassRor"] = ClassRor;
		GameData.Offset["ClassAnd"] = ClassAnd;
		GameData.Offset["ClassShl"] = ClassShl;
		GameData.Offset["ClassXor2"] = ClassXor2;
		GameData.Offset["OuterXor1"] = OuterXor1;
		GameData.Offset["OuterRor"] = OuterRor;
		GameData.Offset["OuterShr"] = OuterShr;
		GameData.Offset["OuterShrMask"] = OuterShrMask;
		GameData.Offset["OuterShl"] = OuterShl;
		GameData.Offset["OuterXor2"] = OuterXor2;

		GameData.Offset["GameInstance"] = GameInstance;
		GameData.Offset["LocalPlayer"] = LocalPlayer;
		GameData.Offset["CurrentLevel"] = CurrentLevel;
		GameData.Offset["Levels"] = Levels;
		GameData.Offset["TimeSeconds"] = TimeSeconds;
		GameData.Offset["WorldToMap"] = WorldToMap;
		GameData.Offset["Actors"] = Actors;
		GameData.Offset["ActorArrayOffset"] = ActorArrayOffset;
		GameData.Offset["ActorsForGC"] = ActorsForGC;
		GameData.Offset["ActorsForGCOff"] = ActorsForGC;
		GameData.Offset["GameState"] = GameState;
		GameData.Offset["PlayerController"] = PlayerController;
		GameData.Offset["AcknowledgedPawn"] = AcknowledgedPawn;
		GameData.Offset["PawnController"] = PawnController;
		GameData.Offset["MyHUD"] = MyHUD;
		GameData.Offset["PlayerCameraManager"] = PlayerCameraManager;
		GameData.Offset["PlayerInput"] = PlayerInput;
		GameData.Offset["bShowMouseCursor"] = bShowMouseCursor;
		GameData.Offset["InputYawScale"] = InputYawScale;
		GameData.Offset["InputAxisProperties"] = InputAxisProperties;
		GameData.Offset["ControlRotation"] = ControlRotation;
		GameData.Offset["TargetViewRotation"] = TargetViewRotation;

		GameData.Offset["ViewTarget"] = ViewTarget;
		GameData.Offset["CameraCacheLocation"] = CameraCacheLocation;
		GameData.Offset["CameraCacheRotation"] = CameraCacheRotation;
		GameData.Offset["CameraCacheFOV"] = CameraCacheFOV;
		GameData.Offset["LastFrameCameraCacheLocation"] = LastFrameCameraCacheLocation;
		GameData.Offset["LastFrameCameraCacheRotation"] = LastFrameCameraCacheRotation;
		GameData.Offset["LastFrameCameraCacheFOV"] = LastFrameCameraCacheFOV;
		GameData.Offset["CameraDefaultFOV"] = CameraDefaultFOV;
		GameData.Offset["CameraViewPitchMin"] = CameraViewPitchMin;
		GameData.Offset["CameraViewPitchMax"] = CameraViewPitchMax;
		GameData.Offset["CameraFreeCamDistance"] = CameraFreeCamDistance;
		GameData.Offset["CameraCacheLocationAlt"] = CameraCacheLocation;
		GameData.Offset["CameraCacheRotationAlt"] = CameraCacheRotation;
		GameData.Offset["CameraCacheFOVAlt"] = CameraCacheFOV;

		GameData.Offset["RootComponent"] = RootComponent;
		GameData.Offset["ReplicatedMovement"] = ReplicatedMovement;
		GameData.Offset["RepMovementLocation"] = RepMovementLocation;
		GameData.Offset["RepMovementRotation"] = RepMovementRotation;
		GameData.Offset["Owner"] = Owner;
		GameData.Offset["ActorRole"] = ActorRole;
		GameData.Offset["bAlwaysCreatePhysicsState"] = bAlwaysCreatePhysicsState;
		GameData.Offset["Physics"] = Physics;

		GameData.Offset["ComponentToWorld"] = ComponentToWorld;
		GameData.Offset["ComponentLocation"] = ComponentLocation;
		GameData.Offset["RelativeLocation"] = RelativeLocation;
		GameData.Offset["RelativeRotation"] = RelativeRotation;
		GameData.Offset["AttachParent"] = AttachParent;
		GameData.Offset["ComponentVelocity"] = ComponentVelocity;
		GameData.Offset["StaticMesh"] = StaticMesh;

		GameData.Offset["PlayerState"] = PlayerState;
		GameData.Offset["Mesh"] = Mesh;
		GameData.Offset["CharacterMovement"] = CharacterMovement;
		GameData.Offset["CapsuleComponent"] = CapsuleComponent;
		GameData.Offset["CrouchedEyeHeight"] = CrouchedEyeHeight;
		GameData.Offset["Eyes"] = Eyes;
		GameData.Offset["LastUpdateVelocity"] = LastUpdateVelocity;
		GameData.Offset["SphereRadius"] = SphereRadius;
		GameData.Offset["SkeletalMesh"] = SkeletalMesh;
		GameData.Offset["SkeletalMeshAsset"] = SkeletalMeshAsset;
		GameData.Offset["AnimScriptInstance"] = AnimScriptInstance;
		GameData.Offset["Mesh3P"] = Mesh3P;

		GameData.Offset["CharacterName"] = CharacterName;
		GameData.Offset["Gender"] = Gender;
		GameData.Offset["DBNOHealth"] = DBNOHealth;
		GameData.Offset["DBNOHealthMax"] = DBNOHealthMax;
		GameData.Offset["GroggyHealth"] = GroggyHealth;
		GameData.Offset["WeaponProcessor"] = WeaponProcessor;
		GameData.Offset["InventoryFacade"] = InventoryFacade;
		GameData.Offset["VehicleRiderComponent"] = VehicleRiderComponent;
		GameData.Offset["AimOffsets"] = AimOffsets;
		GameData.Offset["FirstPersonCamera"] = FirstPersonCamera;
		GameData.Offset["ThirdPersonCamera"] = ThirdPersonCamera;
		GameData.Offset["ScopingCamera"] = ScopingCamera;
		GameData.Offset["UpdateCameraComponent"] = UpdateCameraComponent;
		GameData.Offset["PreEvalPawnState"] = PreEvalPawnState;
		GameData.Offset["CharacterState"] = CharacterState;
		GameData.Offset["LastTeamNum"] = LastTeamNum;
		GameData.Offset["SpectatedCount"] = SpectatedCount;
		GameData.Offset["DamageDealtOnEnemy"] = DamageDealtOnEnemy;
		GameData.Offset["PartnerLevel"] = PartnerLevel;
		GameData.Offset["TeamNumber"] = TeamNumber;
		GameData.Offset["SquadMemberIndex"] = SquadMemberIndex;
		GameData.Offset["PlayerStatusType"] = PlayerStatusType;
		GameData.Offset["SurvivalTier"] = SurvivalTier;
		GameData.Offset["SurvivalLevel"] = SurvivalLevel;
		GameData.Offset["CharacterClanInfo"] = CharacterClanInfo;
		GameData.Offset["AntiCheatCharacterSyncManager"] = AntiCheatCharacterSyncManager;
		GameData.Offset["AntiCtCharacterSyncManager"] = AntiCheatCharacterSyncManager;
		GameData.Offset["bIsDBNO_CP"] = bIsDBNO_CP;
		GameData.Offset["bIsActiveRagdoll_CP"] = bIsActiveRagdoll_CP;
		GameData.Offset["bIsScoping_CP"] = bIsScoping_CP;
		GameData.Offset["bIsReloading_CP"] = bIsReloading_CP;
		GameData.Offset["ControlRotation_CP"] = ControlRotation_CP;
		GameData.Offset["RecoilADSRotation_CP"] = RecoilADSRotation_CP;
		GameData.Offset["RecoilRollValue_CP"] = RecoilRollValue_CP;
		GameData.Offset["LeanLeftAlpha_CP"] = LeanLeftAlpha_CP;
		GameData.Offset["LeanRightAlpha_CP"] = LeanRightAlpha_CP;
		GameData.Offset["PubgIdData"] = PubgIdData;

		GameData.Offset["PlayerArray"] = PlayerArray;
		GameData.Offset["PlayerName"] = PlayerName;
		GameData.Offset["PlayerId"] = PlayerId;
		GameData.Offset["AccountId"] = AccountId;
		GameData.Offset["PlayerStatistics"] = PlayerStatistics;
		GameData.Offset["Ping"] = Ping;
		GameData.Offset["PlayerStateKilled"] = PlayerStateKilled;

		GameData.Offset["HeaFlag"] = HeaFlag;
		GameData.Offset["Health"] = Health;
		GameData.Offset["HealthBlock"] = HealthBlock;
		GameData.Offset["HealthBlockKeyIndex"] = HealthBlockKeyIndex;
		GameData.Offset["HealthBlockIndex"] = HealthBlockIndex;
		GameData.Offset["bHealthBlockEncrypted"] = bHealthBlockEncrypted;
		// 血量解密 XOR 键与密文采样字节，漏注册会退化成不异或 / Health decrypt XOR key and sample bytes; missing registration falls back to no XOR
		GameData.Offset["HealthBlockXorKey"] = HealthBlockXorKey;
		GameData.Offset["HealthBlockCipherByte"] = HealthBlockCipherByte;
		GameData.Offset["HealthBlockSize"] = HealthBlockSize;
		GameData.Offset["HealthMax"] = HealthMax;
		GameData.Offset["HealthMaxAlt"] = HealthMaxAlt;
		GameData.Offset["bEncryptedHealth"] = bEncryptedHealth;
		GameData.Offset["EncryptedHealthOffset"] = EncryptedHealthOffset;
		GameData.Offset["DecryptedHealthOffset"] = DecryptedHealthOffset;
		GameData.Offset["DBNOHealthBlock"] = DBNOHealthBlock;
		GameData.Offset["DBNOHealthBlockKeyIndex"] = DBNOHealthBlockKeyIndex;
		GameData.Offset["DBNOHealthBlockIndex"] = DBNOHealthBlockIndex;
		GameData.Offset["bDBNOHealthBlockEncrypted"] = bDBNOHealthBlockEncrypted;
		GameData.Offset["BitContainerNormalValue"] = BitContainerNormalValue;
		GameData.Offset["BitContainerSkipOwnerValue"] = BitContainerSkipOwnerValue;
		GameData.Offset["bIsDBNO1"] = bIsDBNO1;
		GameData.Offset["bIsDBNO2"] = bIsDBNO2;
		GameData.Offset["bIsDBNO0"] = bIsDBNO0;
		GameData.Offset["Health1"] = Health1;
		GameData.Offset["Health2"] = Health2;
		GameData.Offset["Health3"] = Health3;
		GameData.Offset["Health4"] = Health4;
		GameData.Offset["Health5"] = Health5;
		GameData.Offset["Health6"] = Health6;
		for (int i = 0; i < 16; i++)
			GameData.Offset["DecryptedHealthOffsets" + std::to_string(i)] = 0;

		GameData.Offset["BoneArray"] = BoneArray;
		GameData.Offset["BoneArrayBoneSpace"] = BoneArrayBoneSpace;
		GameData.Offset["BoneArrayCache"] = BoneArrayCache;
		GameData.Offset["BoneStride"] = BoneStride;
		GameData.Offset["BoneCount"] = BoneCount;
		GameData.Offset["BonePosOffset"] = BonePosOffset;
		GameData.Offset["Bones"] = Bones;

		GameData.Offset["CurrentAmmoData"] = CurrentAmmoData;
		GameData.Offset["CurrentWeaponIndex"] = CurrentWeaponIndex;
		GameData.Offset["EquippedWeapons"] = EquippedWeapons;
		GameData.Offset["WeaponTrajectoryData"] = WeaponTrajectoryData;
		GameData.Offset["WeaponConfig_WeaponClass"] = WeaponConfig_WeaponClass;
		GameData.Offset["Weapon"] = WeaponConfig_WeaponClass;
		GameData.Offset["TrajectoryConfig"] = TrajectoryConfig;
		GameData.Offset["TrajectoryGravityZ"] = TrajectoryGravityZ;
		GameData.Offset["BallisticCurve"] = BallisticCurve;
		GameData.Offset["FloatCurves"] = FloatCurves;
		GameData.Offset["Keys"] = Keys;
		GameData.Offset["FiringAttachPoint"] = FiringAttachPoint;
		GameData.Offset["ScopingAttachPoint"] = ScopingAttachPoint;
		GameData.Offset["AttachedStaticComponentMap"] = AttachedStaticComponentMap;
		GameData.Offset["AttachedItems"] = AttachedItems;
		GameData.Offset["WeaponAttachmentData"] = WeaponAttachmentData;
		GameData.Offset["ElapsedCookingTime"] = ElapsedCookingTime;
		GameData.Offset["SubInstances"] = SubInstances;
		GameData.Offset["ThrowableConfig"] = ThrowableConfig;
		GameData.Offset["ThrowableProj_MovementComp"] = ThrowableProj_MovementComp;
		GameData.Offset["TimeTillExplosion"] = TimeTillExplosion;
		GameData.Offset["ExplodeState"] = ExplodeState;

		GameData.Offset["VehicleMovement"] = VehicleMovement;
		GameData.Offset["LastVehiclePawn"] = LastVehiclePawn;
		GameData.Offset["SeatIndex"] = SeatIndex;
		GameData.Offset["Wheels"] = Wheels;
		GameData.Offset["WheelLocation"] = WheelLocation;
		GameData.Offset["DampingRate"] = DampingRate;
		GameData.Offset["ShapeRadius"] = ShapeRadius;
		GameData.Offset["VehicleCommonComponent"] = VehicleCommonComponent;
		GameData.Offset["VehicleHealth"] = VehicleHealth;
		GameData.Offset["VehicleHealthMax"] = VehicleHealthMax;
		GameData.Offset["VehicleFuel"] = VehicleFuel;
		GameData.Offset["VehicleFuelMax"] = VehicleFuelMax;
		GameData.Offset["VehicleSpeed"] = VehicleSpeed;

		GameData.Offset["DroppedItem"] = DroppedItem;
		GameData.Offset["DroppedItemGroup"] = DroppedItemGroup;
		GameData.Offset["DroppedItemGroupUItem"] = DroppedItemGroupUItem;
		GameData.Offset["ItemPackageItems"] = ItemPackageItems;
		GameData.Offset["ItemTable"] = ItemTable;
		GameData.Offset["ItemID"] = ItemID;
		GameData.Offset["Inventory"] = Inventory;
		GameData.Offset["InventoryItems"] = InventoryItems;
		GameData.Offset["InventoryItemCount"] = InventoryItemCount;
		GameData.Offset["Equipment"] = Equipment;
		GameData.Offset["ItemsArray"] = ItemsArray;
		GameData.Offset["DroppedItemGroupEntryStride"] = DroppedItemGroupEntryStride;

		GameData.Offset["WidgetStateMap"] = WidgetStateMap;
		GameData.Offset["TrainingMapGrid"] = TrainingMapGrid;
		GameData.Offset["MapGrid_Map"] = MapGrid_Map;
		GameData.Offset["LayoutData"] = LayoutData;
		GameData.Offset["Visibility"] = Visibility;
		GameData.Offset["Slot"] = Slot;
		GameData.Offset["Offsets"] = Offsets;
		GameData.Offset["Alignment"] = Alignment;
		GameData.Offset["BlockInputWidgetList"] = BlockInputWidgetList;
		GameData.Offset["SelectMinimapSizeIndex"] = SelectMinimapSizeIndex;

		GameData.Offset["SafetyZonePosition"] = SafetyZonePosition;
		GameData.Offset["SafetyZoneRadius"] = SafetyZoneRadius;
		GameData.Offset["BlueZonePosition"] = BlueZonePosition;
		GameData.Offset["BlueZoneRadius"] = BlueZoneRadius;
		GameData.Offset["NumAliveTeams"] = NumAliveTeams;

		GameData.Offset["StaticSockets"] = StaticSockets;
		GameData.Offset["StaticSocketName"] = StaticSocketName;
		GameData.Offset["StaticSocketRelativeLocation"] = StaticSocketRelativeLocation;
		GameData.Offset["StaticSocketRelativeRotation"] = StaticSocketRelativeRotation;
		GameData.Offset["StaticRelativeLocation"] = StaticRelativeLocation;
		GameData.Offset["StaticRelativeRotation"] = StaticRelativeRotation;
		GameData.Offset["StaticRelativeScale"] = StaticRelativeScale;

		GameData.Offset["MouseX"] = MouseX;
		GameData.Offset["MouseY"] = MouseY;

		GameData.Offset["GObjectsArray"] = GObjectsArray;
		GameData.Offset["UClassVtableRVA"] = UClassVtableRVA;
		GameData.Offset["UClassSuperStruct"] = UClassSuperStruct;
		GameData.Offset["UClassChildren"] = UClassChildren;
		GameData.Offset["UClassDefaultObject"] = UClassDefaultObject;
		GameData.Offset["UFieldNextAlt"] = UFieldNextAlt;
		GameData.Offset["UPropertyArrayDimAlt"] = UPropertyArrayDimAlt;
		GameData.Offset["UPropertyElementSizeAlt"] = UPropertyElementSizeAlt;
		GameData.Offset["UPropertyIndex"] = UPropertyIndex;
		GameData.Offset["UPropertyPropertyClass"] = UPropertyPropertyClass;
		GameData.Offset["ClassDecXor1"] = ClassDecXor1;
		GameData.Offset["ClassDecXor2"] = ClassDecXor2;
		GameData.Offset["ClassDecShl"] = ClassDecShl;
		GameData.Offset["ClassDecShr"] = ClassDecShr;
		GameData.Offset["ClassDecShrMask"] = ClassDecShrMask;
		GameData.Offset["ClassDecRor"] = ClassDecRor;
		GameData.Offset["UPropertyOffByte0"] = UPropertyOffByte0;
		GameData.Offset["UPropertyOffByte1"] = UPropertyOffByte1;
		GameData.Offset["UPropertyOffByte2"] = UPropertyOffByte2;
		GameData.Offset["UPropertyOffByte3"] = UPropertyOffByte3;
		GameData.Offset["UPropertyOffHashAdd"] = UPropertyOffHashAdd;
		GameData.Offset["UPropertyOffHashMod"] = UPropertyOffHashMod;
		GameData.Offset["Position"] = Position;
		GameData.Offset["CameraFOV"] = CameraFOV;

		GameData.Offset["BlendTargetViewRotation"] = BlendTargetViewRotation;
		GameData.Offset["RemoteViewPitch"] = RemoteViewPitch;
		GameData.Offset["RemoteViewPitchAlt1"] = RemoteViewPitchAlt1;
		GameData.Offset["RemoteViewPitchAlt2"] = RemoteViewPitchAlt2;
		GameData.Offset["CapsuleHalfHeight"] = CapsuleHalfHeight;
		GameData.Offset["CapsuleRadius"] = CapsuleRadius;
		GameData.Offset["ProjectileInitialSpeed"] = ProjectileInitialSpeed;
		GameData.Offset["ProjectileGravityScale"] = ProjectileGravityScale;
		GameData.Offset["ProjMove_Bounciness"] = ProjMove_Bounciness;
		GameData.Offset["ProjMove_Friction"] = ProjMove_Friction;
		GameData.Offset["FloatingComponent"] = FloatingComponent;
		GameData.Offset["MapGrid"] = MapGrid;

		GameData.Offset["Skeleton"] = 0x50;
		GameData.Offset["SkeletalSockets"] = 0x2C8;
		GameData.Offset["SkeletalSocketData"] = 0x30;
		GameData.Offset["SkeletalSocketName"] = 0x28;
		GameData.Offset["MaxSpace"] = 0x0;
		GameData.Offset["ActorChildren"] = 0x0;
		GameData.Offset["bVisible"] = 0x0;
		GameData.Offset["FogIndex"] = 0x0;
		GameData.Offset["WheelVelocity"] = 0x0;
		GameData.Offset["WheelOldLocation"] = 0x0;
		GameData.Offset["DormantCharacterClientList"] = 0x0;
	}

	// ===== 指针合法性判定 ===== 对象堆在低 4GB，模块与 vtable 在 0x7FF6 段 / Pointer validity: objects in low 4GB, modules and vtables in the 0x7FF6 range
	constexpr uint64_t PtrLo = 0x00010000ull;
	constexpr uint64_t PtrHi = 0x800000000000ull;

	inline bool IsValidPtr(uint64_t p)
	{
		return p != 0 && (p & 7ull) == 0 && p >= PtrLo && p < PtrHi;
	}

	inline bool IsInModule(uint64_t p, uint64_t base, uint64_t sizeOfImage)
	{
		return p >= base && p < base + sizeOfImage;
	}
}
