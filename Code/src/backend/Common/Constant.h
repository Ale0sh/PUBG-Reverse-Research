#pragma once

#include <iostream>
#include <map>
#include <utils/utils.h>
#include <Utils/FNVHash.h>

enum class EntityType
{
	Unknown = 0,// 未知 / Unknown
	Player = 1, // 玩家 / Player
	AI = 2, // 人机 / AI
	DroppedItem, // 掉落物品 / Dropped item
	DroppedItemGroup, // 刷新物品 / Spawned item group
	Item, // 普通物品 / Plain item
	Vehicle, // 汽车 / Vehicle
	Drug, // 药物 / Healing item
	Armor, // 防具 / Armor
	Accessories, // 配件 / Attachment
	Attached, // 装备配件 / Equipped attachment
	Weapon, // 手持武器 / Held weapon
	AirDrop,// 空投 / Airdrop
	DeadBox, // 死亡盒子 / Death box
	Grenade, // 投掷物品 / Throwable item
	Project, // 投掷物 / Projectile
	Widget,
	Map,
	Other,
	Wheel
};

enum class WeaponType
{
	AR = 0, // 步枪 / Rifle
	DMR = 1, // 连狙 / DMR rifle
	SR = 2, // 栓狙 / Bolt-action sniper
	SG = 3, // 散弹枪 / Shotgun
	SMG = 4, // 冲锋枪 / SMG
	LMG = 5, // 机枪 / Machine gun
	HG = 6, // 手枪 / Pistol

	Drug = 7, // 药品 / Healing item

	Armor = 8, // 防具 / Armor

	Muzzle = 9, // 枪口 / Muzzle
	Grip = 10, // 握把 / Grip
	Magazine = 11, // 弹匣 / Magazine
	GunButt = 12, // 枪托 / Gun stock
	Sight = 13, // 瞄具 / Sight
	Bullet = 14, // 子弹 / Ammo

	Grenade = 15, // 投掷物 / Throwable

	Other = 16 // 其它 / Other
};

inline std::unordered_map<WeaponType, std::string> WeaponTypeToString = {
	{WeaponType::AR, "AR"},
	{WeaponType::DMR, "DMR"},
	{WeaponType::SR, "SR"},
	{WeaponType::SG, "SG"},
	{WeaponType::SMG, "SMG"},
	{WeaponType::LMG, "LMG"},
	{WeaponType::HG, "HG"},
	{WeaponType::Other, "Other"},
};

struct FMapSize
{
	float Size;
	float ImageSize;
};

inline std::unordered_map<std::string, FMapSize, FnvHash> MapsSize = {
	{"Tiger_Main", {408000.f, 816000.f}},
	{"Kiki_Main", {408000.f, 816000.f}},
	{"Desert_Main", {408000.f, 816000.f}},
	{"Range_Main", {101175.f, 204000.f}},
	{"Summerland_Main", {101175.f, 204000.f}},
	{"Italy_Main", {101175.f, 102000.f}},
	{"Baltic_Main", {406387.5f, 816000.f}},
	{"Neon_Main", {408000.f, 816000.f}},
	{"Heaven_Main", {51420.f, 102000.f}},
	{"Savage_Main", {202387.5f, 408000.f}},
	{"DihorOtok_Main", {408000.f, 816000.f}},
	{"Chimera_Main", {152950.f, 306000.f}},
	{ "Erangel_Main", {101175.f, 204000.f}}
};

inline std::unordered_map<std::string, std::string, FnvHash> RankTierToChinese = {
	{"Unranked", U8("未定级")},
	{"Bronze", U8("青铜")},
	{"Silver", U8("白银")},
	{"Gold", U8("黄金")},
	{"Platinum", U8("铂金")},
	{"Diamond", U8("钻石")},
	{"Master", U8("大师")},
	{"-", U8("-")},
};

inline std::unordered_map<std::string, std::string, FnvHash> RankTierToLChinese = {
	{"Unranked", "未定级"},
	{"Bronze", "青铜"},
	{"Silver", "白银"},
	{"Gold", "黄金"},
	{"Platinum", "铂金"},
	{"Diamond", "钻石"},
	{"Master", "大师"},
	{"-", "-"},
};

enum class Scene
{
	FindProcess = 0,
	Lobby = 1,
	Gaming = 2,
};

enum class TextAlignment {
	Left,
	Center,
	Right
};

