#pragma once
#include <d3d11.h>
#include <DirectXMath.h>
#include <cstdint>
#include <vector>

namespace gfx
{
    // 顶点布局与着色器输入一致（含蒙皮索引与权重） / Vertex layout matches shader input (skin indices and weights)
    struct ModelVertex
    {
        float Px, Py, Pz;
        float Nx, Ny, Nz;
        float Tx, Ty, Tz, Tw;
        float U, V;
        uint16_t J0, J1, J2, J3;
        float W0, W1, W2, W3;
    };

    struct ModelPrimitive
    {
        ID3D11Buffer* VB = nullptr;
        ID3D11Buffer* IB = nullptr;
        UINT IndexCount = 0;
        int Material = -1;
    };

    struct ModelMaterial
    {
        ID3D11ShaderResourceView* BaseTex = nullptr;
        ID3D11ShaderResourceView* NormalTex = nullptr;
        float AlphaCutoff = 0.0f;
        bool Masked = false;
    };

    struct Model
    {
        std::vector<ModelPrimitive> Primitives;
        std::vector<ModelMaterial> Materials;
        std::vector<ID3D11ShaderResourceView*> OwnedTextures; // 统一释放贴图 / Release textures together
        float MinY = 0.0f;
        float MaxY = 0.0f;

        // 骨骼与节点（行向量约定，平移在矩阵第 4 行） / Bones and nodes (row-major, translation in matrix row 4)
        int JointCount = 0;
        std::vector<int> JointNodes;                // 关节槽到节点索引 / Joint slot to node index
        std::vector<DirectX::XMFLOAT4X4> NodeLocal; // 各节点局部矩阵 / Per-node local matrices
        std::vector<int> NodeParent;                // 父节点，-1 为根 / Parent node; -1 means root
        std::vector<int> NodeOrder;                 // 父先子后的拓扑顺序 / Parent-before-child topology order
        std::vector<DirectX::XMFLOAT4X4> InverseBind;
        int PoseUpperArm[2] = { -1, -1 };           // 0 右 1 左（关节槽） / 0 right, 1 left (joint slot)
        int PoseLowerArm[2] = { -1, -1 };
        int JHead = -1, JNeck = -1, JSpine1 = -1, JSpine2 = -1, JSpine3 = -1, JPelvis = -1;
        int JHand[2] = { -1, -1 };
        int JThigh[2] = { -1, -1 };
        int JCalf[2] = { -1, -1 };
        int JFoot[2] = { -1, -1 };
        void Release();
    };

    // 解析 GLB：顶点、法线、切线、UV、蒙皮、骨骼节点、索引、内嵌 PNG、基础材质 / Parse GLB: vertices, normals, tangents, UV, skin, bone nodes, indices, embedded PNG, base materials
    bool LoadGlb(ID3D11Device* Device, const wchar_t* Path, Model& Out);
}