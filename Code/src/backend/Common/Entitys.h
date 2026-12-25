#pragma once

#include <unordered_map>
#include <string>
#include "common/Constant.h"
#include <Utils/FNVHash.h>

struct EntityInfo {
    std::string DisplayName = "Unknown";
    EntityType Type = EntityType::Unknown;
    int ID = 0;
    WeaponType WeaponType = WeaponType::Other;
    std::string Name;
};

EntityInfo findEntityInfoByID(int id);
bool hasEntityWithIDZero();
void EntityInit();

// 类名兜底分类与显示名清洗：EntityLists 精确匹配之外的新类名按前缀归类 / Fallback classification and display-name cleanup: names absent from exact-match EntityLists are grouped by prefix
EntityInfo ClassifyEntityByName(const std::string& RawName);
std::string CleanEntityDisplayName(const std::string& RawName);

extern std::unordered_map<std::string, EntityInfo, FnvHash> EntityLists;