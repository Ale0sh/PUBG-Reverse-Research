#pragma once
#include <wchar.h>
#include <cstdint>
#include <vector>
#include <string>
#include <iostream>
#include <locale>
#include <basetsd.h>
#include <intrin.h>
#include <DMALibrary/Memory/Memory.h>
#include <Utils/ue4math/ue4math.h>

enum class CharacterState {
	Dead,
	Alive,
	Groggy
};

enum class EGender {
	Male,
	Female,
	EGender_MAX,
};

enum class WheelState {
	Normal,
	FlatTire = 1
};

enum class EWeaponClass : uint8_t {
	Class_None,
	Class_Pistol,
	Class_SMG,
	Class_Rifle,
	Class_Carbine,
	Class_Shotgun,
	Class_Sniper,
	Class_DMR,
	Class_LMG,
	Class_Melee,
	Class_Throwable,
	Class_Shield,
	Class_Crossbow,
	Class_Launcher,
	Class_GrenadeLauncher,
	Class_Mortar,
	EWeaponClass_MAX,
};

struct FText
{
	char buffer[256];
};

struct TArrayData
{
	uint64_t data;
	int count;
};

enum EPartnerLevel : uint8_t {
	None,
	Normal,
	Lead,
	EPartnerLevel_MAX,
};

enum ECharacterState : uint8_t
{
	Unk,
	Fire, // 开枪 / Fired
	Wounded, // 掉血 / Took damage
	BeHit, // 倒地 / Downed
	Offline, // 掉线 / Disconnected
};

enum class ECharacterIconType : uint8_t {
	Normal,
	Vehicle,
	Parachute,
	Die,
	Groggy,
	Quitter,
	Observer,
	Aircraft,
	EmergencyPickup,
	ECharacterIconType_MAX,
};

enum class EAnimPawnState : uint8_t {
	PS_OnFoot,
	PS_VehicleDriver,
	PS_VehiclePassenger,
	PS_SecondaryLocomotion,
	PS_MortarDriver,
	PS_MAX,
};

enum class ECastAnim : uint8_t {
	None,
	Bandage,
	FirstAid,
	Medkit,
	EnergyDrink,
	Painkiller,
	Adrenaline,
	Door,
	Battery,
	Crafting,
	SuperDrink,
	Key,
	EmergencyPickup,
	SelfRevive,
	MortarInstall,
	BicycleDeploy,
	BulletproofShield,
	VehicleSkin,
	UnlockDoor,
	Custom,
	VehicleRepair,
	ArmorRepair,
	BlueChipTower,
	RevivalTransmitter,
	OpenBox,
	PlantedBomb,
	DefusingBomb,
	BattleReadyKit,
	OpenStrongBox,
	ECastAnim_MAX,
};

enum class ESlateVisibility : uint8_t
{
	Visible = 0,
	Collapsed = 1,
	Hidden = 2,
	HitTestInvisible = 3,
	SelfHitTestInvisible = 4,
	ESlateVisibility_MAX = 5
};

enum class EProjectileExplodeState : uint8_t {
	NotExplode,
	ImpactExplode,
	TimerExplode,
	EProjectileExplodeState_MAX,
};

enum class EProjectileExplosionStartType : uint8_t {
	NotStart,
	Impact,
	Delay,
	ImpactOrDelay,
	EProjectileExplosionStartType_MAX,
};

enum ERelativeTransformSpace : uint8_t
{
	RTS_World,
	RTS_Actor,
	RTS_Component,
	RTS_ParentBoneSpace,
};

enum EWeaponAttachmentSlotID : uint8_t {
	Nones,
	Muzzle,
	LowerRail,
	UpperRail,
	Magazine,
	Stock,
	Angled
};

struct FTslPlayerStatisticsForOwner {
	float TotalMovedDistanceMeter;
	float TotalGivenDamages;
	float LongestDistanceKill;
	int32_t HeadShots;
};

template<class T>
class TArray {
private:
	T* Data;
	int32_t Count;
	int32_t Max;

	friend struct FString;
public:
	size_t size(size_t MaxSize = 0x2000) const {
		return Count < MaxSize ? Count : MaxSize;
	}

	bool GetValue(int i, T& value) const {
		if (i < 0 || i >= size(0x2000)) return false;
		return mem.Read(reinterpret_cast<uintptr_t>((Data + sizeof(T) * i)), &value, sizeof(T));
	}

	bool GetValues(T& value, size_t MaxSize = 0x2000) const {
		return mem.Read(reinterpret_cast<uintptr_t>(Data), &value, static_cast<DWORD>(sizeof(T) * size(MaxSize)));
	}

	std::vector<T> GetVector(size_t MaxSize = 0x2000) const {
		std::vector<T> v(size(MaxSize));
		if (!GetValues(v[0], MaxSize))
			v.clear();

		return v;
	}

	operator std::vector<T>() const { return GetVector(); }

	T operator [](int i) const {
		T Value;
		if (!GetValue(i, Value))
			ZeroMemory(&Value, sizeof(Value));
		return Value;
	}
};

template<class TEnum>
class TEnumAsByte
{
public:
	typedef TEnum EnumType;
	TEnumAsByte() = default;
	TEnumAsByte(const TEnumAsByte&) = default;
	TEnumAsByte& operator=(const TEnumAsByte&) = default;
	FORCEINLINE TEnumAsByte(TEnum InValue) : Value(static_cast<uint8_t>(InValue)) {}
	explicit FORCEINLINE TEnumAsByte(int32_t InValue) : Value(static_cast<uint8_t>(InValue)) {}
	explicit FORCEINLINE TEnumAsByte(uint8_t InValue) : Value(InValue) {}
	bool operator==(TEnum InValue) const { return static_cast<TEnum>(Value) == InValue; }
	bool operator==(TEnumAsByte InValue) const { return Value == InValue.Value; }
	operator TEnum() const { return (TEnum)Value; }
	TEnum GetValue() const { return (TEnum)Value; }
private:
	uint8_t Value;
};

template<class T>
struct TSetElement {
	T Value;
	int HashNextId;
	int HashIndex;
};

template<class T>
class TSet : public TArray<TSetElement<T>> {};

template<class KeyType, class ValueType>
struct TPair {
	KeyType Key;
	ValueType Value;
};

template<class KeyType, class ValueType>
class TMap : public TSet<TPair<KeyType, ValueType>> {
public:
	bool GetValue(const KeyType& Key, ValueType& Value) const {

		for (const auto& Elem : this->GetVector()) {
			if (Elem.Value.Key == Key) {
				Value = Elem.Value.Value;
				return true;
			}
		}
		return false;
	}
};

struct FString : public TArray<wchar_t>
{
	FString() = default;

	explicit FString(const wchar_t* other)
	{
		Max = Count = *other ? static_cast<int32_t>(std::wcslen(other) + 1) : 0;

		if (Count)
		{
			Data = const_cast<wchar_t*>(other);
		}
	};

	inline bool IsValid() const
	{
		return Data != nullptr;
	}

	inline const wchar_t* cw_str() const
	{
		return Data;
	}

	inline const char* c_str() const
	{
		return (const char*)Data;
	}

	std::string ToString() const
	{
		size_t length = std::wcslen(Data);
		std::string str(length, '\0');
		std::use_facet<std::ctype<wchar_t>>(std::locale()).narrow(Data, Data + length, '?', &str[0]);

		return str;
	}

	std::wstring ToWString() const
	{
		std::wstring str(Data);
		return str;
	}
};

struct FTslWidgetStateOld
{
	unsigned char Pad[0x30];
	uint64_t WidgetClass;
	unsigned char                                      UnknownData00[0x8];
	uint64_t Widget;
	unsigned char                                      UnknownData01[0x18];
};

struct FTslWidgetState
{
	unsigned char Pad[0x30];
	unsigned char WidgetClass[0x8];
	unsigned char pad_38[0x8];
	ULONG64 Widget;
	unsigned char pad_48[0x20];
};

struct FMargin
{
	float                                              Left;
	float                                              Top;
	float                                              Right;
	float                                              Bottom;
};

struct FWeaponTrajectoryConfig3
{
	float                                              InitialSpeed;
	float                                               HitDamage;
	float                                              LowerClampDamage;
	unsigned long long                                 BallisticCurve;
	float                                              RangeModifier;
	float                                              ReferenceDistance;
	float                                              TravelDistanceMax;
	unsigned char                                      bUseMaxDamageDistance : 1;
	float                                              SimulationSubstepTime;
	float                                              VDragCoefficient;
	float                                              BDS;
	unsigned char                                      bUseAdvancedBallistics : 1;
	unsigned char                                      bCanProduceCrackSound : 1;
	unsigned char                                      IsPenetrable : 1;
	unsigned long long                                 DamageType;
	unsigned char                                      bIsTrajectoryReplicationEnabled : 1;
};

struct FName
{
	int ComparisonIndex = 0;
	int Number = 0;
	bool operator == (const FName& rhs) const { return ComparisonIndex == rhs.ComparisonIndex && Number == rhs.Number; }
	bool operator != (const FName& rhs) const { return !(*this == rhs); }
};

struct FInputAxisProperties {


	float DEADZONE;
	float OuterDeadZone;
	float Sensitivity;
	float Exponent;
	char bInvert : 1;
	char pad_10_1 : 7;
	char pad_11[0x7];
	struct UCurveFloat* MultiplierAxisValueCurve;





};

struct FInputAxisConfigEntry {
	struct FName AxisKeyName;
	struct FInputAxisProperties AxisProperties;
};

struct FWeaponTrajectoryConfig
{
	float                                              InitialSpeed;
	float                                              HitDamage;
	float                                              pad_AAA;
	char                                               pad_C[0x4];
	char                                               pad_47[0x10];
	float                                              VehicleDamageScalar;
	float                                              LowerClampDamage;
	ULONG64	 										   BallisticCurve;
	float                                              RangeModifier;
	float                                              ReferenceDistance;
	float                                              TravelDistanceMax;
	bool                                               bUseMaxDamageDistance;
	unsigned char                                      UnknownData00[0x4];
	float                                              SimulationSubstepTime;
	float                                              VDragCoefficient;
	float                                              BDS;
	bool                                               bUseAdvancedBallistics;
	char                                               pad_4C[0x1];
	bool                                               bCanProduceCrackSound;
	bool                                               IsPenetrable;
	unsigned char                                      UnknownData01[0x1];
	ULONG64											   DamageType;
	unsigned char                                      bIsTrajectoryReplicationEnabled : 1;
	unsigned char                                      pad_50_1 : 7;
	unsigned char                                      UnknownData02[0x3];
	float                                              WeaponSpread;
};



struct FKeyHandleMap
{
	unsigned char                                      UnknownData00[0x50];
};
struct FIndexedCurve
{
	unsigned char                                      UnknownData00[0x8];
	struct FKeyHandleMap                               KeyHandlesToIndices;
};
struct FRichCurve : public FIndexedCurve
{
	BYTE		                                       PreInfinityExtrap;
	BYTE		                                       PostInfinityExtrap;
	BYTE		                                       UnknownData00[0x2];
	float                                              DefaultValue;
	ULONG64						                       Keys;
};
struct FRichCurveKey
{
	BYTE		                                       InterpMode;
	BYTE		                                       TangentMode;
	BYTE		                                       TangentWeightMode;
	BYTE		                                       UnknownData00[0x1];
	float                                              Time;
	float                                              Value;
	float                                              ArriveTangent;
	float                                              ArriveTangentWeight;
	float                                              LeaveTangent;
	float                                              LeaveTangentWeight;
};


struct FWuPubgIdData
{
	FString                                      AccountId;
	FString                                      Nickname;
	int                                                SurvivalTier;
	int                                                SurvivalLevel;
	int                                                ReputationLevel;
	unsigned char                                      UnknownData00[0x4];
	FString                                      NameplateId;
	FString                                      EmblemId;
	FString                                      MedalOne;
	FString                                      MedalTwo;
	FString                                      ClanTag;
	FString                                      ClanplateId;
};

struct FWuCharacterClanInfo
{
	FString                                            ClanId;
	FString                                            ClanName;
	FString											   ClanTag;
	int                                                ClanLevel;
};

struct FMeshBoneInfo
{
	FName Name;
	int32_t ParentIndex;
	int32_t pad;
};

enum class ESight
{
	Iron,
	RedDot,
	Holo,
	X2,
	X3,
	X4,
	X6,
	X8,
	X15
};

enum ERichCurveExtrapolation : uint8_t
{
	RCCE_Cycle = 0,
	RCCE_CycleWithOffset = 1,
	RCCE_Oscillate = 2,
	RCCE_Linear = 3,
	RCCE_Constant = 4,
	RCCE_None = 5,
	RCCE_MAX = 6
};

enum ERichCurveInterpMode : uint8_t
{
	RCIM_Linear = 0,
	RCIM_Constant = 1,
	RCIM_Cubic = 2,
	RCIM_None = 3,
	RCIM_MAX = 4
};

typedef  int	 		int32;		// 32 位有符号 / 32-bit signed
__forceinline int32 FloorToInt(float F)
{
	return _mm_cvt_ss2si(_mm_set_ss(F + F - 0.5f)) >> 1;
}

template< class T >
constexpr __forceinline T Abs(const T A)
{
	return (A >= (T)0) ? A : -A;
}

struct FHitResult
{
	unsigned char                                      _0x000000[0x88];
};

enum ETraceTypeQuery
{
	TraceTypeQuery1 = 0,
	TraceTypeQuery2 = 1,
	TraceTypeQuery3 = 2,
	TraceTypeQuery4 = 3,
	TraceTypeQuery5 = 4,
	TraceTypeQuery6 = 5,
	TraceTypeQuery7 = 6,
	TraceTypeQuery8 = 7,
	TraceTypeQuery9 = 8,
	TraceTypeQuery10 = 9,
	TraceTypeQuery11 = 10,
	TraceTypeQuery12 = 11,
	TraceTypeQuery13 = 12,
	TraceTypeQuery14 = 13,
	TraceTypeQuery15 = 14,
	TraceTypeQuery16 = 15,
	TraceTypeQuery17 = 16,
	TraceTypeQuery18 = 17,
	TraceTypeQuery19 = 18,
	TraceTypeQuery20 = 19,
	TraceTypeQuery21 = 20,
	TraceTypeQuery22 = 21,
	TraceTypeQuery23 = 22,
	TraceTypeQuery24 = 23,
	TraceTypeQuery25 = 24,
	TraceTypeQuery26 = 25,
	TraceTypeQuery27 = 26,
	TraceTypeQuery28 = 27,
	TraceTypeQuery29 = 28,
	TraceTypeQuery30 = 29,
	TraceTypeQuery31 = 30,
	TraceTypeQuery32 = 31,
	TraceTypeQuery_MAX = 32,
	ETraceTypeQuery_MAX = 33
};

enum EDrawDebugTrace
{
	EDrawDebugTrace__None = 0,
	EDrawDebugTrace__ForOneFrame = 1,
	EDrawDebugTrace__ForDuration = 2,
	EDrawDebugTrace__Persistent = 3,
	EDrawDebugTrace__EDrawDebugTrace_MAX = 4
};

struct FLinearColor
{
	float                                              R;
	float                                              G;
	float                                              B;
	float                                              A;

	inline FLinearColor()
		: R(0), G(0), B(0), A(0)
	{ }

	inline FLinearColor(float r, float g, float b, float a)
		: R(r),
		G(g),
		B(b),
		A(a)
	{ }

};
