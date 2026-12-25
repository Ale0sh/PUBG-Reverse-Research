#include "ModelPreview.h"
#include "GlbModel.h"
#include <d3dcompiler.h>
#include <DirectXMath.h>
#include <cmath>
#include <cstring>
#include <string>

namespace
{
    constexpr int kMaxBones = 211;

    struct alignas(16) FrameCB
    {
        DirectX::XMFLOAT4X4 World;
        DirectX::XMFLOAT4X4 ViewProj;
        DirectX::XMFLOAT4 CamPos;
        DirectX::XMFLOAT4 Offset;
        DirectX::XMFLOAT4 MatParams;
        DirectX::XMFLOAT4 Light1;
        DirectX::XMFLOAT4 Light2;
    };

    struct alignas(16) BoneCB
    {
        DirectX::XMFLOAT4X4 Bones[kMaxBones];
    };

    const char kShaderSrc[] = R"HLSL(
cbuffer Frame : register(b0)
{
    row_major float4x4 gWorld;
    row_major float4x4 gViewProj;
    float4 gCamPos;
    float4 gOffset;
    float4 gMatParams;
    float4 gLight1;
    float4 gLight2;
};

cbuffer Bones : register(b1)
{
    row_major float4x4 gBones[211];
};

struct VSIn
{
    float3 Pos : POSITION;
    float3 Nrm : NORMAL;
    float4 Tan : TANGENT;
    float2 Uv : TEXCOORD0;
    uint4 Joints : JOINTS;
    float4 Weights : WEIGHTS;
};

struct VSOut
{
    float4 Pos : SV_POSITION;
    float3 WPos : TEXCOORD0;
    float3 Nrm : TEXCOORD1;
    float3 Tan : TEXCOORD2;
    float3 Bit : TEXCOORD3;
    float2 Uv : TEXCOORD4;
};

VSOut VSMain(VSIn I)
{
    VSOut O;
    float WSum = I.Weights.x + I.Weights.y + I.Weights.z + I.Weights.w;
    float4x4 Skin;
    if (WSum > 0.0001)
    {
        Skin = (gBones[I.Joints.x] * I.Weights.x + gBones[I.Joints.y] * I.Weights.y
              + gBones[I.Joints.z] * I.Weights.z + gBones[I.Joints.w] * I.Weights.w) / WSum;
    }
    else
    {
        Skin = float4x4(1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1);
    }
    float3 SkPos = mul(float4(I.Pos, 1.0), Skin).xyz;
    float3 SkNrm = mul(float4(I.Nrm, 0.0), Skin).xyz;
    float3 SkTan = mul(float4(I.Tan.xyz, 0.0), Skin).xyz;
    float4 Wp = mul(float4(SkPos, 1.0), gWorld);
    O.WPos = Wp.xyz;
    O.Nrm = normalize(mul(float4(SkNrm, 0.0), gWorld).xyz);
    O.Tan = normalize(mul(float4(SkTan, 0.0), gWorld).xyz);
    O.Bit = cross(O.Nrm, O.Tan) * I.Tan.w;
    O.Uv = I.Uv;
    float4 Cp = mul(Wp, gViewProj);
    Cp.x += gOffset.x * Cp.w;
    Cp.y += gOffset.y * Cp.w;
    O.Pos = Cp;
    return O;
}

Texture2D gBase : register(t0);
Texture2D gNormal : register(t1);
SamplerState gSmp : register(s0);

float4 PSMain(VSOut I) : SV_Target
{
    float4 Base = gBase.Sample(gSmp, I.Uv);
    Base.rgb *= gMatParams.x;
    if (gMatParams.w > 0.5 && Base.a < gMatParams.y)
        discard;
    float3 N = normalize(I.Nrm);
    float3 T = normalize(I.Tan - N * dot(N, I.Tan));
    float3 B = normalize(I.Bit);
    float3 Nt = gNormal.Sample(gSmp, I.Uv).xyz * 2.0 - 1.0;
    Nt.xy *= gMatParams.z;
    float3 Nw = normalize(T * Nt.x + B * Nt.y + N * Nt.z);
    float3 V = normalize(gCamPos.xyz - I.WPos);
    float3 L1 = normalize(gLight1.xyz);
    float3 L2 = normalize(gLight2.xyz);
    float D1 = saturate(dot(Nw, L1));
    float D2 = saturate(dot(Nw, L2));
    float3 H = normalize(L1 + V);
    float Spec = pow(saturate(dot(Nw, H)), 48.0) * 0.26 * gLight1.w;
    float Rim = pow(1.0 - saturate(dot(N, V)), 3.0) * 0.15;
    float3 Lit = Base.rgb * (0.40 + 0.95 * D1 * gLight1.w + 0.35 * D2) + Spec + Rim * float3(0.85, 0.78, 0.68);
    return float4(Lit, 1.0);
}
)HLSL";

    ID3D11Device* g_Dev = nullptr;
    ID3D11DeviceContext* g_Ctx = nullptr;
    int g_W = 0;
    int g_H = 0;
    int g_SampleCount = 1;

    ID3D11Texture2D* g_MsaaTex = nullptr;
    ID3D11RenderTargetView* g_Rtv = nullptr;
    ID3D11Texture2D* g_DsTex = nullptr;
    ID3D11DepthStencilView* g_Dsv = nullptr;
    ID3D11Texture2D* g_ResolveTex = nullptr;
    ID3D11ShaderResourceView* g_Srv = nullptr;

    ID3D11VertexShader* g_VS = nullptr;
    ID3D11PixelShader* g_PS = nullptr;
    ID3D11InputLayout* g_IL = nullptr;
    ID3D11Buffer* g_CB = nullptr;
    ID3D11Buffer* g_BoneCB = nullptr;
    ID3D11SamplerState* g_Smp = nullptr;
    ID3D11RasterizerState* g_Rast = nullptr;
    ID3D11DepthStencilState* g_Dss = nullptr;

    gfx::Model g_Models[2];
    BoneCB g_BoneData[2] = {};
    std::vector<DirectX::XMFLOAT3> g_JointPos[2];
    gfx::preview::PreviewOverlay g_Overlay;
    int g_Gender = 0;
    int g_PrevGender = 0;
    float g_Trans = 1.0f;
    float g_Yaw = 0.0f;
    bool g_Ready = false;

    bool CompileShader(const char* Entry, const char* Target, ID3DBlob** OutBlob)
    {
        ID3DBlob* Err = nullptr;
        const HRESULT Hr = D3DCompile(kShaderSrc, std::strlen(kShaderSrc), nullptr, nullptr, nullptr, Entry, Target, 0, 0, OutBlob, &Err);
        if (Err)
            Err->Release();
        return SUCCEEDED(Hr) && *OutBlob != nullptr;
    }

    // 站立姿态：上臂绕 Z 轴收拢，前臂绕 X 轴微屈 / Standing pose: upper arms fold around Z, forearms bend slightly around X
    void BuildPoseBones(gfx::Model& M, BoneCB& Out, std::vector<DirectX::XMFLOAT3>& JointPos)
    {
        using namespace DirectX;
        JointPos.clear();
        XMFLOAT4X4 Id;
        XMStoreFloat4x4(&Id, XMMatrixIdentity());
        for (int I = 0; I < kMaxBones; ++I)
            Out.Bones[I] = Id;
        const int N = static_cast<int>(M.NodeLocal.size());
        if (N <= 0 || M.JointCount <= 0 || M.NodeOrder.size() != static_cast<size_t>(N))
            return;

        std::vector<XMMATRIX> Ovr(static_cast<size_t>(N), XMMatrixIdentity());
        std::vector<uint8_t> Has(static_cast<size_t>(N), 0);
        auto SetOvr = [&](int Joint, FXMMATRIX R) {
            if (Joint < 0 || Joint >= M.JointCount)
                return;
            const int Nd = M.JointNodes[static_cast<size_t>(Joint)];
            if (Nd >= 0 && Nd < N)
            {
                Ovr[static_cast<size_t>(Nd)] = R;
                Has[static_cast<size_t>(Nd)] = 1;
            }
        };
        constexpr float kD2R = 3.14159265f / 180.0f;
        SetOvr(M.PoseUpperArm[0], XMMatrixRotationZ(31.0f * kD2R));
        SetOvr(M.PoseUpperArm[1], XMMatrixRotationZ(-31.0f * kD2R));
        SetOvr(M.PoseLowerArm[0], XMMatrixRotationX(-12.0f * kD2R));
        SetOvr(M.PoseLowerArm[1], XMMatrixRotationX(-12.0f * kD2R));

        std::vector<XMMATRIX> G(static_cast<size_t>(N), XMMatrixIdentity());
        for (int Idx = 0; Idx < N; ++Idx)
        {
            const int Nd = M.NodeOrder[static_cast<size_t>(Idx)];
            XMMATRIX Base = XMLoadFloat4x4(&M.NodeLocal[static_cast<size_t>(Nd)]);
            const int Par = M.NodeParent[static_cast<size_t>(Nd)];
            if (Par >= 0)
                Base = Base * G[static_cast<size_t>(Par)];
            if (Has[static_cast<size_t>(Nd)])
            {
                const XMVECTOR P3 = XMVectorSet(XMVectorGetX(Base.r[3]), XMVectorGetY(Base.r[3]), XMVectorGetZ(Base.r[3]), 0.0f);
                Base = Base * XMMatrixTranslationFromVector(XMVectorNegate(P3)) * Ovr[static_cast<size_t>(Nd)] * XMMatrixTranslationFromVector(P3);
            }
            G[static_cast<size_t>(Nd)] = Base;
        }
        const int Cnt = M.JointCount < kMaxBones ? M.JointCount : kMaxBones;
        JointPos.resize(static_cast<size_t>(M.JointCount));
        for (int J = 0; J < Cnt; ++J)
        {
            const int Nd = M.JointNodes[static_cast<size_t>(J)];
            if (Nd < 0 || Nd >= N)
                continue;
            const XMMATRIX Skin = XMLoadFloat4x4(&M.InverseBind[static_cast<size_t>(J)]) * G[static_cast<size_t>(Nd)];
            XMStoreFloat4x4(&Out.Bones[J], Skin);
            // 关节模型空间坐标（骨骼全局矩阵平移量） / Joint position in model space (translation of the global bone matrix)
            XMFLOAT3 Pos;
            XMStoreFloat3(&Pos, XMVectorSet(XMVectorGetX(G[static_cast<size_t>(Nd)].r[3]), XMVectorGetY(G[static_cast<size_t>(Nd)].r[3]), XMVectorGetZ(G[static_cast<size_t>(Nd)].r[3]), 0.0f));
            JointPos[static_cast<size_t>(J)] = Pos;
        }
    }

    // 按当前相机与旋转计算模型包围框与骨骼线段的屏幕投影 / Project model bounds and bone segments with the current camera and rotation
    void UpdateOverlay(const DirectX::XMMATRIX& VP, const DirectX::XMMATRIX& World, float NdcOffX, int ModelIdx)
    {
        using namespace DirectX;
        g_Overlay.Valid = false;
        g_Overlay.Segments.clear();
        if (ModelIdx < 0 || ModelIdx > 1)
            return;
        const gfx::Model& M = g_Models[ModelIdx];
        const std::vector<XMFLOAT3>& Jp = g_JointPos[ModelIdx];
        if (M.Primitives.empty() || Jp.empty())
            return;
        const XMMATRIX WVP = World * VP;
        auto Proj = [&](const XMFLOAT3& P, float& Ox, float& Oy) -> bool {
            const XMVECTOR Clip = XMVector4Transform(XMVectorSet(P.x, P.y, P.z, 1.0f), WVP);
            const float Wv = XMVectorGetW(Clip);
            if (Wv <= 0.0001f)
                return false;
            const float Nx = XMVectorGetX(Clip) / Wv + NdcOffX;
            const float Ny = XMVectorGetY(Clip) / Wv;
            Ox = (Nx * 0.5f + 0.5f) * static_cast<float>(g_W);
            Oy = (0.5f - Ny * 0.5f) * static_cast<float>(g_H);
            return true;
        };

        // 站立姿态下的模型包围盒 / Model bounding box in the standing pose
        const float Bx0 = -0.27f, Bx1 = 0.27f;
        const float By0 = 0.005f, By1 = 1.80f;
        const float Bz0 = -0.16f, Bz1 = 0.21f;
        float MinX = 1e9f, MinY = 1e9f, MaxX = -1e9f, MaxY = -1e9f;
        bool Any = false;
        for (int I = 0; I < 8; ++I)
        {
            const XMFLOAT3 Corner((I & 1) ? Bx1 : Bx0, (I & 2) ? By1 : By0, (I & 4) ? Bz1 : Bz0);
            float Sx = 0.0f, Sy = 0.0f;
            if (!Proj(Corner, Sx, Sy))
                continue;
            if (Sx < MinX) MinX = Sx;
            if (Sx > MaxX) MaxX = Sx;
            if (Sy < MinY) MinY = Sy;
            if (Sy > MaxY) MaxY = Sy;
            Any = true;
        }
        if (!Any)
            return;
        g_Overlay.Width = static_cast<float>(g_W);
        g_Overlay.Height = static_cast<float>(g_H);
        g_Overlay.BoxMinX = MinX;
        g_Overlay.BoxMinY = MinY;
        g_Overlay.BoxMaxX = MaxX;
        g_Overlay.BoxMaxY = MaxY;

        // 额头中心投影与模型正前方的屏幕投影方向，供杀意感知箭头使用 / Forehead projection and model-forward screen direction for the aimed-at indicator
        g_Overlay.HasEye = false;
        g_Overlay.HasAim = false;
        if (M.JHead >= 0 && static_cast<size_t>(M.JHead) < Jp.size())
        {
            const XMFLOAT3 Hp = Jp[static_cast<size_t>(M.JHead)];
            const XMFLOAT3 Fore(Hp.x, Hp.y + 0.16f, Hp.z + 0.03f);
            float Ex = 0.0f, Ey = 0.0f;
            if (Proj(Fore, Ex, Ey))
            {
                g_Overlay.EyeX = Ex;
                g_Overlay.EyeY = Ey;
                g_Overlay.HasEye = true;
            }
            // 模型正前方向 +Z 取一小段经 WVP 投影得到屏幕朝向（Proj 内部已乘 World） / Project a short +Z forward segment via WVP for screen direction (Proj includes World)
            const XMFLOAT3 Tip(Fore.x, Fore.y, Fore.z + 0.52f);
            float Tx = 0.0f, Ty = 0.0f;
            if (g_Overlay.HasEye && Proj(Tip, Tx, Ty))
            {
                const float Dx = Tx - Ex;
                const float Dy = Ty - Ey;
                const float Len = std::sqrt(Dx * Dx + Dy * Dy);
                if (Len > 0.0001f)
                {
                    g_Overlay.AimDx = Dx / Len;
                    g_Overlay.AimDy = Dy / Len;
                    g_Overlay.AimLen = Len;
                    g_Overlay.HasAim = true;
                }
            }
        }

        auto AddSeg = [&](int Ja, int Jb) {
            if (Ja < 0 || Jb < 0 || static_cast<size_t>(Ja) >= Jp.size() || static_cast<size_t>(Jb) >= Jp.size())
                return;
            float Ax = 0.0f, Ay = 0.0f, Bx = 0.0f, By = 0.0f;
            if (!Proj(Jp[static_cast<size_t>(Ja)], Ax, Ay) || !Proj(Jp[static_cast<size_t>(Jb)], Bx, By))
                return;
            gfx::preview::OverlaySegment Sg = { Ax, Ay, Bx, By };
            g_Overlay.Segments.push_back(Sg);
        };
        AddSeg(M.JNeck, M.JHead);
        AddSeg(M.JSpine3, M.JNeck);
        AddSeg(M.JSpine2, M.JSpine3);
        AddSeg(M.JSpine1, M.JSpine2);
        AddSeg(M.JPelvis, M.JSpine1);
        AddSeg(M.JSpine3, M.PoseUpperArm[0]);
        AddSeg(M.JSpine3, M.PoseUpperArm[1]);
        for (int S = 0; S < 2; ++S)
        {
            AddSeg(M.PoseUpperArm[S], M.PoseLowerArm[S]);
            AddSeg(M.PoseLowerArm[S], M.JHand[S]);
            AddSeg(M.JPelvis, M.JThigh[S]);
            AddSeg(M.JThigh[S], M.JCalf[S]);
            AddSeg(M.JCalf[S], M.JFoot[S]);
        }
        g_Overlay.Valid = true;
    }
}

bool gfx::preview::Init(ID3D11Device* Device, const wchar_t* AssetDir, int Width, int Height)
{
    Shutdown();
    if (Device == nullptr || AssetDir == nullptr || Width <= 0 || Height <= 0)
        return false;
    g_Dev = Device;
    g_Dev->AddRef();
    g_Dev->GetImmediateContext(&g_Ctx);
    if (g_Ctx == nullptr)
    {
        Shutdown();
        return false;
    }
    g_W = Width;
    g_H = Height;

    ID3DBlob* VSBlob = nullptr;
    ID3DBlob* PSBlob = nullptr;
    bool Ok = false;
    do
    {
        if (!CompileShader("VSMain", "vs_4_0", &VSBlob))
            break;
        if (FAILED(Device->CreateVertexShader(VSBlob->GetBufferPointer(), VSBlob->GetBufferSize(), nullptr, &g_VS)))
            break;
        if (!CompileShader("PSMain", "ps_4_0", &PSBlob))
            break;
        if (FAILED(Device->CreatePixelShader(PSBlob->GetBufferPointer(), PSBlob->GetBufferSize(), nullptr, &g_PS)))
            break;

        const D3D11_INPUT_ELEMENT_DESC IlDesc[] = {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "TANGENT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 40, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "JOINTS", 0, DXGI_FORMAT_R16G16B16A16_UINT, 0, 48, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "WEIGHTS", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 56, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        };
        if (FAILED(Device->CreateInputLayout(IlDesc, 6, VSBlob->GetBufferPointer(), VSBlob->GetBufferSize(), &g_IL)))
            break;

        D3D11_BUFFER_DESC Cbd = {};
        Cbd.ByteWidth = sizeof(FrameCB);
        Cbd.Usage = D3D11_USAGE_DYNAMIC;
        Cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        Cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(Device->CreateBuffer(&Cbd, nullptr, &g_CB)))
            break;

        D3D11_BUFFER_DESC Bbd = {};
        Bbd.ByteWidth = sizeof(BoneCB);
        Bbd.Usage = D3D11_USAGE_DYNAMIC;
        Bbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        Bbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(Device->CreateBuffer(&Bbd, nullptr, &g_BoneCB)))
            break;

        D3D11_SAMPLER_DESC Sd = {};
        Sd.Filter = D3D11_FILTER_ANISOTROPIC;
        Sd.MaxAnisotropy = 4;
        Sd.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
        Sd.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
        Sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        Sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
        Sd.MaxLOD = D3D11_FLOAT32_MAX;
        if (FAILED(Device->CreateSamplerState(&Sd, &g_Smp)))
            break;

        D3D11_RASTERIZER_DESC Rd = {};
        Rd.FillMode = D3D11_FILL_SOLID;
        Rd.CullMode = D3D11_CULL_NONE;
        Rd.FrontCounterClockwise = FALSE;
        Rd.DepthClipEnable = TRUE;
        if (FAILED(Device->CreateRasterizerState(&Rd, &g_Rast)))
            break;

        D3D11_DEPTH_STENCIL_DESC Dsd = {};
        Dsd.DepthEnable = TRUE;
        Dsd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
        Dsd.DepthFunc = D3D11_COMPARISON_LESS;
        if (FAILED(Device->CreateDepthStencilState(&Dsd, &g_Dss)))
            break;

        UINT Q = 0;
        if (SUCCEEDED(Device->CheckMultisampleQualityLevels(DXGI_FORMAT_R8G8B8A8_UNORM, 4, &Q)) && Q > 0)
            g_SampleCount = 4;
        else
            g_SampleCount = 1;

        D3D11_TEXTURE2D_DESC Td = {};
        Td.Width = static_cast<UINT>(Width);
        Td.Height = static_cast<UINT>(Height);
        Td.MipLevels = 1;
        Td.ArraySize = 1;
        Td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        Td.SampleDesc.Count = static_cast<UINT>(g_SampleCount);
        Td.Usage = D3D11_USAGE_DEFAULT;
        Td.BindFlags = D3D11_BIND_RENDER_TARGET | (g_SampleCount == 1 ? D3D11_BIND_SHADER_RESOURCE : 0u);
        if (FAILED(Device->CreateTexture2D(&Td, nullptr, &g_MsaaTex)))
            break;
        if (FAILED(Device->CreateRenderTargetView(g_MsaaTex, nullptr, &g_Rtv)))
            break;
        if (g_SampleCount > 1)
        {
            D3D11_TEXTURE2D_DESC Rtd = Td;
            Rtd.SampleDesc.Count = 1;
            Rtd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            if (FAILED(Device->CreateTexture2D(&Rtd, nullptr, &g_ResolveTex)))
                break;
            if (FAILED(Device->CreateShaderResourceView(g_ResolveTex, nullptr, &g_Srv)))
                break;
        }
        else
        {
            if (FAILED(Device->CreateShaderResourceView(g_MsaaTex, nullptr, &g_Srv)))
                break;
        }

        D3D11_TEXTURE2D_DESC Dd = {};
        Dd.Width = static_cast<UINT>(Width);
        Dd.Height = static_cast<UINT>(Height);
        Dd.MipLevels = 1;
        Dd.ArraySize = 1;
        Dd.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
        Dd.SampleDesc.Count = static_cast<UINT>(g_SampleCount);
        Dd.Usage = D3D11_USAGE_DEFAULT;
        Dd.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        if (FAILED(Device->CreateTexture2D(&Dd, nullptr, &g_DsTex)))
            break;
        if (FAILED(Device->CreateDepthStencilView(g_DsTex, nullptr, &g_Dsv)))
            break;

        // 资源外置：可执行文件目录 assets 下的男女模型 / External assets: male and female mannequin under the executable's assets folder
        std::wstring Base(AssetDir);
        if (Base.empty() || (Base.back() != L'\\' && Base.back() != L'/'))
            Base.push_back(L'\\');
        gfx::LoadGlb(Device, (Base + L"M_Mannequin_01.glb").c_str(), g_Models[0]);
        gfx::LoadGlb(Device, (Base + L"F_Mannequin_01.glb").c_str(), g_Models[1]);
        BuildPoseBones(g_Models[0], g_BoneData[0], g_JointPos[0]);
        BuildPoseBones(g_Models[1], g_BoneData[1], g_JointPos[1]);
        g_Gender = 0;
        g_PrevGender = 0;
        g_Trans = 1.0f;
        g_Yaw = 0.0f;
        g_Ready = true;
        Ok = true;
    } while (false);

    if (VSBlob)
        VSBlob->Release();
    if (PSBlob)
        PSBlob->Release();
    if (!Ok)
    {
        Shutdown();
        return false;
    }
    return true;
}

void gfx::preview::Shutdown()
{
    for (auto& M : g_Models)
        M.Release();
    g_JointPos[0].clear();
    g_JointPos[1].clear();
    g_Overlay.Segments.clear();
    g_Overlay.Valid = false;
    if (g_Dss) { g_Dss->Release(); g_Dss = nullptr; }
    if (g_Rast) { g_Rast->Release(); g_Rast = nullptr; }
    if (g_Smp) { g_Smp->Release(); g_Smp = nullptr; }
    if (g_BoneCB) { g_BoneCB->Release(); g_BoneCB = nullptr; }
    if (g_CB) { g_CB->Release(); g_CB = nullptr; }
    if (g_IL) { g_IL->Release(); g_IL = nullptr; }
    if (g_PS) { g_PS->Release(); g_PS = nullptr; }
    if (g_VS) { g_VS->Release(); g_VS = nullptr; }
    if (g_Srv) { g_Srv->Release(); g_Srv = nullptr; }
    if (g_Dsv) { g_Dsv->Release(); g_Dsv = nullptr; }
    if (g_DsTex) { g_DsTex->Release(); g_DsTex = nullptr; }
    if (g_Rtv) { g_Rtv->Release(); g_Rtv = nullptr; }
    if (g_MsaaTex) { g_MsaaTex->Release(); g_MsaaTex = nullptr; }
    if (g_ResolveTex) { g_ResolveTex->Release(); g_ResolveTex = nullptr; }
    if (g_Ctx) { g_Ctx->Release(); g_Ctx = nullptr; }
    if (g_Dev) { g_Dev->Release(); g_Dev = nullptr; }
    g_Ready = false;
    g_W = 0;
    g_H = 0;
    g_SampleCount = 1;
}

void gfx::preview::SetGender(int Gender)
{
    if (Gender < 0 || Gender > 1 || Gender == g_Gender)
        return;
    g_PrevGender = g_Gender;
    g_Gender = Gender;
    g_Trans = 0.0f;
}

int gfx::preview::GetGender()
{
    return g_Gender;
}

void gfx::preview::Rotate(float DeltaYaw)
{
    g_Yaw += DeltaYaw;
    while (g_Yaw > 3.14159265f)
        g_Yaw -= 6.2831853f;
    while (g_Yaw < -3.14159265f)
        g_Yaw += 6.2831853f;
}

bool gfx::preview::Ready()
{
    return g_Ready;
}

ID3D11ShaderResourceView* gfx::preview::Texture()
{
    return g_Srv;
}

const gfx::preview::PreviewOverlay& gfx::preview::Overlay()
{
    return g_Overlay;
}

void gfx::preview::Render(float Dt)
{
    if (!g_Ready || g_Ctx == nullptr)
        return;
    const float D = Dt < 0.0f ? 0.0f : (Dt > 0.1f ? 0.1f : Dt);
    if (g_Trans < 1.0f)
    {
        g_Trans += D / 0.30f;
        if (g_Trans > 1.0f)
            g_Trans = 1.0f;
    }

    ID3D11RenderTargetView* Rtv = g_Rtv;
    g_Ctx->OMSetRenderTargets(1, &Rtv, g_Dsv);
    D3D11_VIEWPORT Vp = {};
    Vp.Width = static_cast<float>(g_W);
    Vp.Height = static_cast<float>(g_H);
    Vp.MaxDepth = 1.0f;
    g_Ctx->RSSetViewports(1, &Vp);
    const float Clear[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    g_Ctx->ClearRenderTargetView(g_Rtv, Clear);
    g_Ctx->ClearDepthStencilView(g_Dsv, D3D11_CLEAR_DEPTH, 1.0f, 0);
    g_Ctx->IASetInputLayout(g_IL);
    g_Ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    g_Ctx->VSSetShader(g_VS, nullptr, 0);
    g_Ctx->PSSetShader(g_PS, nullptr, 0);
    g_Ctx->RSSetState(g_Rast);
    g_Ctx->OMSetDepthStencilState(g_Dss, 0);
    g_Ctx->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFFu);
    g_Ctx->PSSetSamplers(0, 1, &g_Smp);
    g_Ctx->VSSetConstantBuffers(0, 1, &g_CB);
    g_Ctx->PSSetConstantBuffers(0, 1, &g_CB);
    g_Ctx->VSSetConstantBuffers(1, 1, &g_BoneCB);

    const DirectX::XMVECTOR Eye = DirectX::XMVectorSet(0.0f, 0.92f, 5.0f, 1.0f);
    const DirectX::XMVECTOR Target = DirectX::XMVectorSet(0.0f, 0.92f, 0.0f, 1.0f);
    const DirectX::XMVECTOR Up = DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
    const DirectX::XMMATRIX View = DirectX::XMMatrixLookAtLH(Eye, Target, Up);
    const DirectX::XMMATRIX Proj = DirectX::XMMatrixPerspectiveFovLH(26.0f * (3.14159265f / 180.0f), static_cast<float>(g_W) / static_cast<float>(g_H), 0.1f, 30.0f);
    const DirectX::XMMATRIX VP = View * Proj;
    const DirectX::XMMATRIX World = DirectX::XMMatrixRotationY(g_Yaw);

    // 当前展示模型（切换中取新模型及其滑动偏移） / Model being displayed (new model plus slide offset while switching)
    float CurOffX = 0.0f;
    const bool Sliding = (g_Trans < 1.0f && g_PrevGender != g_Gender);
    if (Sliding)
    {
        const float U = 1.0f - g_Trans;
        const float E = 1.0f - U * U * U;
        CurOffX = 2.0f * (1.0f - E);
    }
    UpdateOverlay(VP, World, CurOffX, g_Gender);

    auto DrawOne = [&](int ModelIdx, float NdcOffX)
    {
        gfx::Model& M = g_Models[ModelIdx];
        if (M.Primitives.empty())
            return;
        D3D11_MAPPED_SUBRESOURCE Bm = {};
        if (FAILED(g_Ctx->Map(g_BoneCB, 0, D3D11_MAP_WRITE_DISCARD, 0, &Bm)))
            return;
        std::memcpy(Bm.pData, &g_BoneData[ModelIdx], sizeof(BoneCB));
        g_Ctx->Unmap(g_BoneCB, 0);

        for (const auto& Prim : M.Primitives)
        {
            if (Prim.VB == nullptr || Prim.IB == nullptr)
                continue;
            const gfx::ModelMaterial* Mat = (Prim.Material >= 0 && static_cast<size_t>(Prim.Material) < M.Materials.size())
                ? &M.Materials[static_cast<size_t>(Prim.Material)]
                : nullptr;
            if (Mat == nullptr || Mat->BaseTex == nullptr || Mat->NormalTex == nullptr)
                continue;
            FrameCB Cb = {};
            DirectX::XMStoreFloat4x4(&Cb.World, World);
            DirectX::XMStoreFloat4x4(&Cb.ViewProj, VP);
            Cb.CamPos = { 0.0f, 0.92f, 5.0f, 1.0f };
            Cb.Offset = { NdcOffX, 0.0f, 0.0f, 0.0f };
            // 贴图灰度偏暗，BaseMul 柔和提亮 / Textures are dark; BaseMul lifts brightness softly
            Cb.MatParams = { 1.85f, Mat->AlphaCutoff, 1.0f, Mat->Masked ? 1.0f : 0.0f };
            Cb.Light1 = { 0.42f, 0.72f, 0.55f, 1.0f };
            Cb.Light2 = { -0.65f, 0.25f, 0.35f, 1.0f };
            D3D11_MAPPED_SUBRESOURCE Map = {};
            if (FAILED(g_Ctx->Map(g_CB, 0, D3D11_MAP_WRITE_DISCARD, 0, &Map)))
                continue;
            std::memcpy(Map.pData, &Cb, sizeof(Cb));
            g_Ctx->Unmap(g_CB, 0);
            UINT Stride = sizeof(gfx::ModelVertex);
            UINT VOff = 0;
            g_Ctx->IASetVertexBuffers(0, 1, &Prim.VB, &Stride, &VOff);
            g_Ctx->IASetIndexBuffer(Prim.IB, DXGI_FORMAT_R32_UINT, 0);
            ID3D11ShaderResourceView* Srvs[2] = { Mat->BaseTex, Mat->NormalTex };
            g_Ctx->PSSetShaderResources(0, 2, Srvs);
            g_Ctx->DrawIndexed(Prim.IndexCount, 0, 0);
        }
    };

    // 男女切换：旧模型左滑出，新模型右滑入 / Gender switch: old model slides out left, new slides in right
    if (Sliding)
    {
        const float U = 1.0f - g_Trans;
        const float E = 1.0f - U * U * U;
        DrawOne(g_PrevGender, -2.0f * E);
        DrawOne(g_Gender, 2.0f * (1.0f - E));
    }
    else
    {
        DrawOne(g_Gender, 0.0f);
    }

    ID3D11ShaderResourceView* Nulls[2] = { nullptr, nullptr };
    g_Ctx->PSSetShaderResources(0, 2, Nulls);

    if (g_SampleCount > 1 && g_ResolveTex)
        g_Ctx->ResolveSubresource(g_ResolveTex, 0, g_MsaaTex, 0, DXGI_FORMAT_R8G8B8A8_UNORM);
}