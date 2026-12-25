#pragma once
#include <d3d11.h>

namespace gfx
{
    // 从模块资源（RT_GROUP_ICON，ResourceId 为 app.rc 编号）加载图标并生成纹理，失败返回 nullptr / Load RT_GROUP_ICON by resource ID into a texture; nullptr on failure
    ID3D11ShaderResourceView* CreateFromIconResource(ID3D11Device* Device, int ResourceId, int Size);
}