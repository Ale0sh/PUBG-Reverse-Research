#pragma once

#include <d3d11.h>
#include <string>

namespace ui::overlay_world
{
    // 覆盖层渲染线程初始化；图标纹理建在覆盖层 D3D11 设备上 / Overlay render-thread init; icon textures live on the overlay D3D11 device
    void Init(ID3D11Device* Device, ID3D11DeviceContext* Context, const std::wstring& IconsRoot);
    void Shutdown();

    // 物资、世界（死亡盒、空投）、车辆透视 / Loot, world (death box, airdrop) and vehicle ESP
    void Draw(int W, int H);

    // 返回与界面一致的物资、载具中文名，供外部查询共用 / Return UI-consistent Chinese loot/vehicle names for shared external queries
    std::string ResolveLootLabel(const std::string& DisplayName, const std::string& RawName, int* OutGroup);
    std::string ResolveVehicleLabel(const std::string& ClassName, const std::string& DisplayName);

    // 与界面同口径的勾选过滤（物资、车辆），供外部查询共用 / UI-consistent enabled-item filter (loot, vehicle) shared by external queries
    bool AnyLootSelected();
    bool IsLootSelected(const std::string& DisplayName, const std::string& RawName);
    bool IsVehicleSelected(const std::string& ClassName, const std::string& DisplayName);
}