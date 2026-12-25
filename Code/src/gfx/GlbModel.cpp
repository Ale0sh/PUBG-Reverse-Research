#include "GlbModel.h"
#include <wincodec.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <string>
#include <utility>

namespace
{
    // 极简 JSON 值，仅覆盖 glTF 所需类型 / Minimal JSON value, covering only glTF-needed types
    struct JVal
    {
        enum class T { Null, Bool, Num, Str, Arr, Obj };
        T Type = T::Null;
        bool B = false;
        double N = 0.0;
        std::string S;
        std::vector<JVal> A;
        std::vector<std::pair<std::string, JVal>> O;

        const JVal* Find(const char* Key) const
        {
            if (Type != T::Obj)
                return nullptr;
            for (const auto& Kv : O)
                if (Kv.first == Key)
                    return &Kv.second;
            return nullptr;
        }
        const JVal* At(size_t Index) const
        {
            if (Type != T::Arr || Index >= A.size())
                return nullptr;
            return &A[Index];
        }
        int Int(int Def = 0) const
        {
            return Type == T::Num ? static_cast<int>(N) : Def;
        }
        double Num(double Def = 0.0) const
        {
            return Type == T::Num ? N : Def;
        }
    };

    class JParser
    {
    public:
        JParser(const char* Data, size_t Len) : P(Data), End(Data + Len) {}
        bool Parse(JVal& Out)
        {
            Skip();
            return ParseValue(Out);
        }

    private:
        const char* P;
        const char* End;

        void Skip()
        {
            while (P < End && (*P == ' ' || *P == '\n' || *P == '\r' || *P == '\t'))
                ++P;
        }
        bool ParseString(std::string& S)
        {
            if (P >= End || *P != '"')
                return false;
            ++P;
            while (P < End)
            {
                const char C = *P++;
                if (C == '"')
                    return true;
                if (C != '\\')
                {
                    S.push_back(C);
                    continue;
                }
                if (P >= End)
                    return false;
                const char E = *P++;
                switch (E)
                {
                case '"': S.push_back('"'); break;
                case '\\': S.push_back('\\'); break;
                case '/': S.push_back('/'); break;
                case 'b': S.push_back('\b'); break;
                case 'f': S.push_back('\f'); break;
                case 'n': S.push_back('\n'); break;
                case 'r': S.push_back('\r'); break;
                case 't': S.push_back('\t'); break;
                case 'u':
                    if (P + 4 <= End)
                    {
                        P += 4;
                        S.push_back('?');
                    }
                    break;
                default: S.push_back(E); break;
                }
            }
            return false;
        }
        bool ParseValue(JVal& V)
        {
            Skip();
            if (P >= End)
                return false;
            const char C = *P;
            if (C == '{')
            {
                ++P;
                V.Type = JVal::T::Obj;
                Skip();
                if (P < End && *P == '}')
                {
                    ++P;
                    return true;
                }
                while (true)
                {
                    Skip();
                    std::string Key;
                    if (!ParseString(Key))
                        return false;
                    Skip();
                    if (P >= End || *P != ':')
                        return false;
                    ++P;
                    JVal Val;
                    if (!ParseValue(Val))
                        return false;
                    V.O.emplace_back(std::move(Key), std::move(Val));
                    Skip();
                    if (P >= End)
                        return false;
                    if (*P == ',')
                    {
                        ++P;
                        continue;
                    }
                    if (*P == '}')
                    {
                        ++P;
                        return true;
                    }
                    return false;
                }
            }
            if (C == '[')
            {
                ++P;
                V.Type = JVal::T::Arr;
                Skip();
                if (P < End && *P == ']')
                {
                    ++P;
                    return true;
                }
                while (true)
                {
                    JVal Item;
                    if (!ParseValue(Item))
                        return false;
                    V.A.push_back(std::move(Item));
                    Skip();
                    if (P >= End)
                        return false;
                    if (*P == ',')
                    {
                        ++P;
                        continue;
                    }
                    if (*P == ']')
                    {
                        ++P;
                        return true;
                    }
                    return false;
                }
            }
            if (C == '"')
            {
                V.Type = JVal::T::Str;
                return ParseString(V.S);
            }
            if (C == 't' && End - P >= 4)
            {
                V.Type = JVal::T::Bool;
                V.B = true;
                P += 4;
                return true;
            }
            if (C == 'f' && End - P >= 5)
            {
                V.Type = JVal::T::Bool;
                V.B = false;
                P += 5;
                return true;
            }
            if (C == 'n' && End - P >= 4)
            {
                V.Type = JVal::T::Null;
                P += 4;
                return true;
            }
            char Buf[64];
            size_t Len = static_cast<size_t>(End - P);
            if (Len > 63)
                Len = 63;
            std::memcpy(Buf, P, Len);
            Buf[Len] = 0;
            char* EndPtr = nullptr;
            const double D = std::strtod(Buf, &EndPtr);
            if (EndPtr == Buf)
                return false;
            P += (EndPtr - Buf);
            V.Type = JVal::T::Num;
            V.N = D;
            return true;
        }
    };

    // WIC 解码内存 PNG 为 BGRA 纹理 / Decode in-memory PNG to BGRA texture via WIC
    bool DecodePng(ID3D11Device* Device, const uint8_t* Data, size_t Size, ID3D11ShaderResourceView** OutSrv)
    {
        *OutSrv = nullptr;
        static bool s_ComInit = false;
        if (!s_ComInit)
        {
            CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            s_ComInit = true;
        }
        IWICImagingFactory* Factory = nullptr;
        IWICStream* Stream = nullptr;
        IWICBitmapDecoder* Decoder = nullptr;
        IWICBitmapFrameDecode* Frame = nullptr;
        IWICFormatConverter* Conv = nullptr;
        ID3D11Texture2D* Tex = nullptr;
        ID3D11ShaderResourceView* Srv = nullptr;
        bool Ok = false;
        do
        {
            if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&Factory))))
                break;
            if (FAILED(Factory->CreateStream(&Stream)))
                break;
            if (FAILED(Stream->InitializeFromMemory(const_cast<BYTE*>(Data), static_cast<DWORD>(Size))))
                break;
            if (FAILED(Factory->CreateDecoderFromStream(Stream, nullptr, WICDecodeMetadataCacheOnDemand, &Decoder)))
                break;
            if (FAILED(Decoder->GetFrame(0, &Frame)))
                break;
            if (FAILED(Factory->CreateFormatConverter(&Conv)))
                break;
            if (FAILED(Conv->Initialize(Frame, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
                break;
            UINT W = 0, H = 0;
            if (FAILED(Conv->GetSize(&W, &H)) || W == 0 || H == 0)
                break;
            std::vector<BYTE> Pixels(static_cast<size_t>(W) * H * 4);
            if (FAILED(Conv->CopyPixels(nullptr, W * 4, static_cast<UINT>(Pixels.size()), Pixels.data())))
                break;
            D3D11_TEXTURE2D_DESC Td = {};
            Td.Width = W;
            Td.Height = H;
            Td.MipLevels = 1;
            Td.ArraySize = 1;
            Td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            Td.SampleDesc.Count = 1;
            Td.Usage = D3D11_USAGE_IMMUTABLE;
            Td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            D3D11_SUBRESOURCE_DATA Init = {};
            Init.pSysMem = Pixels.data();
            Init.SysMemPitch = W * 4;
            if (FAILED(Device->CreateTexture2D(&Td, &Init, &Tex)))
                break;
            if (FAILED(Device->CreateShaderResourceView(Tex, nullptr, &Srv)))
                break;
            Ok = true;
        } while (false);
        if (Tex)
            Tex->Release();
        if (Conv)
            Conv->Release();
        if (Frame)
            Frame->Release();
        if (Decoder)
            Decoder->Release();
        if (Stream)
            Stream->Release();
        if (Factory)
            Factory->Release();
        if (Ok)
            *OutSrv = Srv;
        else if (Srv)
            Srv->Release();
        return Ok;
    }

    struct AccView
    {
        const uint8_t* Ptr = nullptr;
        size_t Stride = 0;
        int Comp = 0;
        int Count = 0;
        int Num = 0;
        bool Norm = false;
    };

    float ReadCompF(const AccView& V, int Index, int Comp)
    {
        const uint8_t* E = V.Ptr + static_cast<size_t>(Index) * V.Stride;
        if (V.Comp == 5126)
        {
            float F;
            std::memcpy(&F, E + Comp * 4, 4);
            return F;
        }
        if (V.Comp == 5123)
        {
            uint16_t U;
            std::memcpy(&U, E + Comp * 2, 2);
            return V.Norm ? static_cast<float>(U) / 65535.0f : static_cast<float>(U);
        }
        if (V.Comp == 5121)
            return V.Norm ? static_cast<float>(E[Comp]) / 255.0f : static_cast<float>(E[Comp]);
        if (V.Comp == 5122)
        {
            int16_t S;
            std::memcpy(&S, E + Comp * 2, 2);
            const float F = static_cast<float>(S) / 32767.0f;
            return V.Norm ? (F < -1.0f ? -1.0f : F) : static_cast<float>(S);
        }
        return 0.0f;
    }

    uint32_t ReadIndex(const AccView& V, int Index)
    {
        const uint8_t* E = V.Ptr + static_cast<size_t>(Index) * V.Stride;
        if (V.Comp == 5125)
        {
            uint32_t U;
            std::memcpy(&U, E, 4);
            return U;
        }
        if (V.Comp == 5123)
        {
            uint16_t U;
            std::memcpy(&U, E, 2);
            return U;
        }
        return E[0];
    }

    // 读取整数分量（骨骼索引） / Read integer component (bone indices)
    uint32_t ReadCompU(const AccView& V, int Index, int Comp)
    {
        const uint8_t* E = V.Ptr + static_cast<size_t>(Index) * V.Stride;
        if (V.Comp == 5125)
        {
            uint32_t U;
            std::memcpy(&U, E + Comp * 4, 4);
            return U;
        }
        if (V.Comp == 5123)
        {
            uint16_t U;
            std::memcpy(&U, E + Comp * 2, 2);
            return U;
        }
        return E[Comp];
    }

    // glTF 列主序矩阵转为行向量矩阵 / Convert glTF column-major matrix to row-major
    void ReadMat4Row(const JVal* MatJ, DirectX::XMFLOAT4X4& Out)
    {
        float Mf[16] = {};
        if (MatJ && MatJ->Type == JVal::T::Arr && MatJ->A.size() == 16)
        {
            for (int K = 0; K < 16; ++K)
                Mf[K] = static_cast<float>(MatJ->A[static_cast<size_t>(K)].Num());
        }
        for (int I = 0; I < 16; ++I)
            (&Out._11)[I] = Mf[I];
    }
}

void gfx::Model::Release()
{
    for (auto& P : Primitives)
    {
        if (P.VB)
            P.VB->Release();
        if (P.IB)
            P.IB->Release();
    }
    Primitives.clear();
    Materials.clear();
    for (auto* T : OwnedTextures)
        if (T)
            T->Release();
    OwnedTextures.clear();
    JointCount = 0;
    JointNodes.clear();
    NodeLocal.clear();
    NodeParent.clear();
    NodeOrder.clear();
    InverseBind.clear();
    PoseUpperArm[0] = PoseUpperArm[1] = -1;
    PoseLowerArm[0] = PoseLowerArm[1] = -1;
    JHead = JNeck = JSpine1 = JSpine2 = JSpine3 = JPelvis = -1;
    JHand[0] = JHand[1] = -1;
    JThigh[0] = JThigh[1] = -1;
    JCalf[0] = JCalf[1] = -1;
    JFoot[0] = JFoot[1] = -1;
}

bool gfx::LoadGlb(ID3D11Device* Device, const wchar_t* Path, Model& Out)
{
    Out.Release();
    FILE* Fp = nullptr;
    if (_wfopen_s(&Fp, Path, L"rb") != 0 || Fp == nullptr)
        return false;
    std::fseek(Fp, 0, SEEK_END);
    const long Sz = std::ftell(Fp);
    std::fseek(Fp, 0, SEEK_SET);
    if (Sz <= 20)
    {
        std::fclose(Fp);
        return false;
    }
    std::vector<uint8_t> File(static_cast<size_t>(Sz));
    const bool ReadOk = std::fread(File.data(), 1, File.size(), Fp) == File.size();
    std::fclose(Fp);
    if (!ReadOk)
        return false;

    uint32_t Magic = 0, Ver = 0;
    std::memcpy(&Magic, &File[0], 4);
    std::memcpy(&Ver, &File[4], 4);
    if (Magic != 0x46546C67u || Ver != 2)
        return false;

    const uint8_t* JsonPtr = nullptr;
    size_t JsonLen = 0;
    const uint8_t* BinPtr = nullptr;
    size_t BinLen = 0;
    size_t Off = 12;
    while (Off + 8 <= File.size())
    {
        uint32_t CLen = 0, CType = 0;
        std::memcpy(&CLen, &File[Off], 4);
        std::memcpy(&CType, &File[Off + 4], 4);
        Off += 8;
        if (Off + CLen > File.size())
            break;
        if (CType == 0x4E4F534Au)
        {
            JsonPtr = &File[Off];
            JsonLen = CLen;
        }
        else if (CType == 0x004E4942u)
        {
            BinPtr = &File[Off];
            BinLen = CLen;
        }
        Off += CLen;
    }
    if (JsonPtr == nullptr || BinPtr == nullptr)
        return false;

    JVal Root;
    JParser Parser(reinterpret_cast<const char*>(JsonPtr), JsonLen);
    if (!Parser.Parse(Root) || Root.Type != JVal::T::Obj)
        return false;

    const JVal* Bvs = Root.Find("bufferViews");
    const JVal* Accs = Root.Find("accessors");
    const JVal* Texts = Root.Find("textures");
    const JVal* Images = Root.Find("images");
    if (Bvs == nullptr || Accs == nullptr)
        return false;

    auto GetBv = [&](int Idx, const uint8_t*& Ptr, size_t& Len) -> bool {
        const JVal* Bv = Bvs->At(static_cast<size_t>(Idx));
        if (Bv == nullptr)
            return false;
        const JVal* BOff = Bv->Find("byteOffset");
        const JVal* BLen = Bv->Find("byteLength");
        const size_t O = BOff ? static_cast<size_t>(BOff->Num()) : 0;
        const size_t L = BLen ? static_cast<size_t>(BLen->Num()) : 0;
        if (O + L > BinLen)
            return false;
        Ptr = BinPtr + O;
        Len = L;
        return true;
    };

    auto GetAcc = [&](int Idx, AccView& V) -> bool {
        const JVal* A = Accs->At(static_cast<size_t>(Idx));
        if (A == nullptr)
            return false;
        const JVal* BvI = A->Find("bufferView");
        if (BvI == nullptr)
            return false;
        const int BvIdx = BvI->Int();
        const uint8_t* Bp = nullptr;
        size_t Bl = 0;
        if (!GetBv(BvIdx, Bp, Bl))
            return false;
        const JVal* Bv = Bvs->At(static_cast<size_t>(BvIdx));
        const JVal* StrideJ = Bv ? Bv->Find("byteStride") : nullptr;
        const JVal* CompJ = A->Find("componentType");
        const JVal* TypeJ = A->Find("type");
        const JVal* CountJ = A->Find("count");
        const JVal* OffJ = A->Find("byteOffset");
        V.Comp = CompJ ? CompJ->Int() : 0;
        const char* Ty = (TypeJ && TypeJ->Type == JVal::T::Str) ? TypeJ->S.c_str() : "";
        int Num = 1;
        if (std::strcmp(Ty, "VEC2") == 0)
            Num = 2;
        else if (std::strcmp(Ty, "VEC3") == 0)
            Num = 3;
        else if (std::strcmp(Ty, "VEC4") == 0)
            Num = 4;
        else if (std::strcmp(Ty, "MAT4") == 0)
            Num = 16;
        int CompSize = 4;
        if (V.Comp == 5120 || V.Comp == 5121)
            CompSize = 1;
        else if (V.Comp == 5122 || V.Comp == 5123)
            CompSize = 2;
        V.Stride = StrideJ ? static_cast<size_t>(StrideJ->Num()) : static_cast<size_t>(Num) * CompSize;
        V.Ptr = Bp + (OffJ ? static_cast<size_t>(OffJ->Num()) : 0);
        V.Count = CountJ ? CountJ->Int() : 0;
        V.Num = Num;
        const JVal* NormJ = A->Find("normalized");
        V.Norm = NormJ && NormJ->Type == JVal::T::Bool && NormJ->B;
        return V.Count > 0 && V.Stride > 0;
    };

    bool Ok = false;
    do
    {
        // 贴图：解码所有内嵌图片 / Textures: decode all embedded images
        if (Images && Texts)
        {
            for (size_t I = 0; I < Images->A.size(); ++I)
            {
                ID3D11ShaderResourceView* Srv = nullptr;
                const JVal* Img = Images->At(I);
                const JVal* BvI = Img ? Img->Find("bufferView") : nullptr;
                const uint8_t* Ptr = nullptr;
                size_t Len = 0;
                if (BvI && GetBv(BvI->Int(), Ptr, Len))
                {
                    if (!DecodePng(Device, Ptr, Len, &Srv))
                        Srv = nullptr;
                }
                Out.OwnedTextures.push_back(Srv);
            }
        }

        auto TexToSrv = [&](int TexIdx) -> ID3D11ShaderResourceView* {
            if (!Texts)
                return nullptr;
            const JVal* T = Texts->At(static_cast<size_t>(TexIdx));
            const JVal* Src = T ? T->Find("source") : nullptr;
            if (Src == nullptr)
                return nullptr;
            const int ImgIdx = Src->Int();
            if (ImgIdx < 0 || static_cast<size_t>(ImgIdx) >= Out.OwnedTextures.size())
                return nullptr;
            return Out.OwnedTextures[static_cast<size_t>(ImgIdx)];
        };

        // 材质 / Materials
        const JVal* Mats = Root.Find("materials");
        if (Mats)
        {
            for (size_t I = 0; I < Mats->A.size(); ++I)
            {
                const JVal* Mj = Mats->At(I);
                ModelMaterial Mat;
                if (Mj)
                {
                    const JVal* AlphaMode = Mj->Find("alphaMode");
                    if (AlphaMode && AlphaMode->Type == JVal::T::Str && AlphaMode->S == "MASK")
                    {
                        Mat.Masked = true;
                        const JVal* Cut = Mj->Find("alphaCutoff");
                        Mat.AlphaCutoff = Cut ? static_cast<float>(Cut->Num(0.5)) : 0.5f;
                    }
                    const JVal* Nt = Mj->Find("normalTexture");
                    const JVal* NtIdx = Nt ? Nt->Find("index") : nullptr;
                    if (NtIdx)
                        Mat.NormalTex = TexToSrv(NtIdx->Int());
                    const JVal* Pbr = Mj->Find("pbrMetallicRoughness");
                    const JVal* Bct = Pbr ? Pbr->Find("baseColorTexture") : nullptr;
                    const JVal* BctIdx = Bct ? Bct->Find("index") : nullptr;
                    if (BctIdx)
                        Mat.BaseTex = TexToSrv(BctIdx->Int());
                }
                Out.Materials.push_back(Mat);
            }
        }

        // 网格 / Meshes
        const JVal* Meshes = Root.Find("meshes");
        if (Meshes == nullptr)
            break;
        for (size_t Mi = 0; Mi < Meshes->A.size(); ++Mi)
        {
            const JVal* Mesh = Meshes->At(Mi);
            const JVal* Prims = Mesh ? Mesh->Find("primitives") : nullptr;
            if (Prims == nullptr)
                continue;
            for (size_t Pi = 0; Pi < Prims->A.size(); ++Pi)
            {
                const JVal* Prim = Prims->At(Pi);
                const JVal* Attr = Prim ? Prim->Find("attributes") : nullptr;
                const JVal* PosJ = Attr ? Attr->Find("POSITION") : nullptr;
                if (PosJ == nullptr)
                    continue;
                AccView PosV;
                if (!GetAcc(PosJ->Int(), PosV))
                    continue;

                AccView NrmV, TanV, UvV;
                bool HasNrm = false, HasTan = false, HasUv = false;
                if (const JVal* J = Attr->Find("NORMAL"))
                    HasNrm = GetAcc(J->Int(), NrmV);
                if (const JVal* J = Attr->Find("TANGENT"))
                    HasTan = GetAcc(J->Int(), TanV);
                if (const JVal* J = Attr->Find("TEXCOORD_0"))
                    HasUv = GetAcc(J->Int(), UvV);
                AccView JntV, WgtV;
                bool HasJnt = false, HasWgt = false;
                if (const JVal* J = Attr->Find("JOINTS_0"))
                    HasJnt = GetAcc(J->Int(), JntV);
                if (const JVal* J = Attr->Find("WEIGHTS_0"))
                    HasWgt = GetAcc(J->Int(), WgtV);

                const int VCount = PosV.Count;
                std::vector<ModelVertex> Verts(static_cast<size_t>(VCount));
                float MinY = 1e30f, MaxY = -1e30f;
                for (int I = 0; I < VCount; ++I)
                {
                    ModelVertex V = {};
                    V.Px = ReadCompF(PosV, I, 0);
                    V.Py = ReadCompF(PosV, I, 1);
                    V.Pz = ReadCompF(PosV, I, 2);
                    if (V.Py < MinY)
                        MinY = V.Py;
                    if (V.Py > MaxY)
                        MaxY = V.Py;
                    if (HasNrm)
                    {
                        V.Nx = ReadCompF(NrmV, I, 0);
                        V.Ny = ReadCompF(NrmV, I, 1);
                        V.Nz = ReadCompF(NrmV, I, 2);
                    }
                    else
                    {
                        V.Ny = 1.0f;
                    }
                    if (HasTan)
                    {
                        V.Tx = ReadCompF(TanV, I, 0);
                        V.Ty = ReadCompF(TanV, I, 1);
                        V.Tz = ReadCompF(TanV, I, 2);
                        V.Tw = ReadCompF(TanV, I, 3);
                    }
                    else
                    {
                        V.Tx = 1.0f;
                        V.Tw = 1.0f;
                    }
                    if (HasUv)
                    {
                        V.U = ReadCompF(UvV, I, 0);
                        V.V = ReadCompF(UvV, I, 1);
                    }
                    if (HasJnt && JntV.Num >= 4 && JntV.Count > I)
                    {
                        V.J0 = static_cast<uint16_t>(ReadCompU(JntV, I, 0));
                        V.J1 = static_cast<uint16_t>(ReadCompU(JntV, I, 1));
                        V.J2 = static_cast<uint16_t>(ReadCompU(JntV, I, 2));
                        V.J3 = static_cast<uint16_t>(ReadCompU(JntV, I, 3));
                    }
                    if (HasWgt && WgtV.Num >= 4 && WgtV.Count > I)
                    {
                        V.W0 = ReadCompF(WgtV, I, 0);
                        V.W1 = ReadCompF(WgtV, I, 1);
                        V.W2 = ReadCompF(WgtV, I, 2);
                        V.W3 = ReadCompF(WgtV, I, 3);
                    }
                    Verts[static_cast<size_t>(I)] = V;
                }

                const JVal* IndJ = Prim->Find("indices");
                if (IndJ == nullptr)
                    continue;
                AccView IndV;
                if (!GetAcc(IndJ->Int(), IndV))
                    continue;
                std::vector<uint32_t> Idx(static_cast<size_t>(IndV.Count));
                for (int I = 0; I < IndV.Count; ++I)
                {
                    const uint32_t V = ReadIndex(IndV, I);
                    Idx[static_cast<size_t>(I)] = V < static_cast<uint32_t>(VCount) ? V : 0u;
                }

                ModelPrimitive Mp;
                D3D11_BUFFER_DESC Vbd = {};
                Vbd.ByteWidth = static_cast<UINT>(Verts.size() * sizeof(ModelVertex));
                Vbd.Usage = D3D11_USAGE_IMMUTABLE;
                Vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
                D3D11_SUBRESOURCE_DATA Vinit = {};
                Vinit.pSysMem = Verts.data();
                if (FAILED(Device->CreateBuffer(&Vbd, &Vinit, &Mp.VB)))
                    continue;

                D3D11_BUFFER_DESC Ibd = {};
                Ibd.ByteWidth = static_cast<UINT>(Idx.size() * sizeof(uint32_t));
                Ibd.Usage = D3D11_USAGE_IMMUTABLE;
                Ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
                D3D11_SUBRESOURCE_DATA Iinit = {};
                Iinit.pSysMem = Idx.data();
                if (FAILED(Device->CreateBuffer(&Ibd, &Iinit, &Mp.IB)))
                {
                    Mp.VB->Release();
                    continue;
                }
                Mp.IndexCount = static_cast<UINT>(Idx.size());
                const JVal* MatJ = Prim->Find("material");
                Mp.Material = MatJ ? MatJ->Int(-1) : -1;
                Out.Primitives.push_back(Mp);
                if (Out.Primitives.size() == 1)
                {
                    Out.MinY = MinY;
                    Out.MaxY = MaxY;
                }
                else
                {
                    if (MinY < Out.MinY)
                        Out.MinY = MinY;
                    if (MaxY > Out.MaxY)
                        Out.MaxY = MaxY;
                }
            }
        }

        // 全部节点局部矩阵与父子关系 / All node local matrices and parent-child relations
        const JVal* Nodes = Root.Find("nodes");
        int NodeNum = Nodes ? static_cast<int>(Nodes->A.size()) : 0;
        Out.NodeLocal.resize(static_cast<size_t>(NodeNum));
        Out.NodeParent.assign(static_cast<size_t>(NodeNum), -1);
        if (Nodes && NodeNum > 0)
        {
            using namespace DirectX;
            for (int I = 0; I < NodeNum; ++I)
            {
                const JVal* Nd = Nodes->At(static_cast<size_t>(I));
                XMFLOAT4X4 Lm;
                XMStoreFloat4x4(&Lm, XMMatrixIdentity());
                if (Nd)
                {
                    const JVal* MatJ = Nd->Find("matrix");
                    if (MatJ && MatJ->Type == JVal::T::Arr && MatJ->A.size() == 16)
                    {
                        ReadMat4Row(MatJ, Lm);
                    }
                    else
                    {
                        XMFLOAT3 T3(0.0f, 0.0f, 0.0f);
                        XMFLOAT4 Q4(0.0f, 0.0f, 0.0f, 1.0f);
                        XMFLOAT3 S3(1.0f, 1.0f, 1.0f);
                        if (const JVal* J = Nd->Find("translation"))
                            if (J->Type == JVal::T::Arr && J->A.size() == 3)
                                T3 = XMFLOAT3(static_cast<float>(J->A[0].Num()), static_cast<float>(J->A[1].Num()), static_cast<float>(J->A[2].Num()));
                        if (const JVal* J = Nd->Find("rotation"))
                            if (J->Type == JVal::T::Arr && J->A.size() == 4)
                                Q4 = XMFLOAT4(static_cast<float>(J->A[0].Num()), static_cast<float>(J->A[1].Num()), static_cast<float>(J->A[2].Num()), static_cast<float>(J->A[3].Num()));
                        if (const JVal* J = Nd->Find("scale"))
                            if (J->Type == JVal::T::Arr && J->A.size() == 3)
                                S3 = XMFLOAT3(static_cast<float>(J->A[0].Num()), static_cast<float>(J->A[1].Num()), static_cast<float>(J->A[2].Num()));
                        const XMMATRIX M = XMMatrixScaling(S3.x, S3.y, S3.z) * XMMatrixRotationQuaternion(XMVectorSet(Q4.x, Q4.y, Q4.z, Q4.w)) * XMMatrixTranslation(T3.x, T3.y, T3.z);
                        XMStoreFloat4x4(&Lm, M);
                    }
                    const JVal* Ch = Nd->Find("children");
                    if (Ch && Ch->Type == JVal::T::Arr)
                    {
                        for (const auto& Cj : Ch->A)
                        {
                            const int Ci = Cj.Int(-1);
                            if (Ci >= 0 && Ci < NodeNum)
                                Out.NodeParent[static_cast<size_t>(Ci)] = I;
                        }
                    }
                }
                Out.NodeLocal[static_cast<size_t>(I)] = Lm;
            }
            // 按深度排序得到父先子后顺序 / Depth-sorted parent-before-child order
            std::vector<int> Depth(static_cast<size_t>(NodeNum), 0);
            for (int I = 0; I < NodeNum; ++I)
            {
                int Cur = I;
                int Step = 0;
                while (Cur >= 0 && Step < NodeNum)
                {
                    Cur = Out.NodeParent[static_cast<size_t>(Cur)];
                    ++Step;
                }
                Depth[static_cast<size_t>(I)] = Step;
            }
            Out.NodeOrder.resize(static_cast<size_t>(NodeNum));
            for (int I = 0; I < NodeNum; ++I)
                Out.NodeOrder[static_cast<size_t>(I)] = I;
            std::stable_sort(Out.NodeOrder.begin(), Out.NodeOrder.end(), [&](int A, int B) {
                return Depth[static_cast<size_t>(A)] < Depth[static_cast<size_t>(B)];
            });
        }

        // 骨骼：关节列表、逆绑定矩阵、姿态目标骨骼 / Skeleton: joints, inverse bind matrices, pose target bones
        const JVal* SkinJ = Root.Find("skins");
        const JVal* Skin0 = SkinJ ? SkinJ->At(0) : nullptr;
        if (Skin0 && Nodes && NodeNum > 0)
        {
            const JVal* Jnts = Skin0->Find("joints");
            const JVal* IbmAccJ = Skin0->Find("inverseBindMatrices");
            const int JCount = Jnts ? static_cast<int>(Jnts->A.size()) : 0;
            AccView IbmV;
            if (JCount > 0 && IbmAccJ && GetAcc(IbmAccJ->Int(), IbmV) && IbmV.Num == 16)
            {
                Out.JointCount = JCount;
                Out.JointNodes.resize(static_cast<size_t>(JCount));
                Out.InverseBind.resize(static_cast<size_t>(JCount));
                for (int J = 0; J < JCount; ++J)
                {
                    const int Nd = Jnts->At(static_cast<size_t>(J)) ? Jnts->At(static_cast<size_t>(J))->Int(-1) : -1;
                    Out.JointNodes[static_cast<size_t>(J)] = Nd;
                    const uint8_t* E = IbmV.Ptr + static_cast<size_t>(J) * IbmV.Stride;
                    DirectX::XMFLOAT4X4 M;
                    for (int K = 0; K < 16; ++K)
                    {
                        float F;
                        std::memcpy(&F, E + K * 4, 4);
                        (&M._11)[K] = F;
                    }
                    Out.InverseBind[static_cast<size_t>(J)] = M;
                    if (Nd >= 0 && Nd < NodeNum)
                    {
                        const JVal* NdJ = Nodes->At(static_cast<size_t>(Nd));
                        const JVal* NameJ = NdJ ? NdJ->Find("name") : nullptr;
                        if (NameJ && NameJ->Type == JVal::T::Str)
                        {
                            if (NameJ->S == "upperarm_r")
                                Out.PoseUpperArm[0] = J;
                            else if (NameJ->S == "upperarm_l")
                                Out.PoseUpperArm[1] = J;
                            else if (NameJ->S == "lowerarm_r")
                                Out.PoseLowerArm[0] = J;
                            else if (NameJ->S == "lowerarm_l")
                                Out.PoseLowerArm[1] = J;
                            else if (NameJ->S == "head")
                                Out.JHead = J;
                            else if (NameJ->S == "neck_01")
                                Out.JNeck = J;
                            else if (NameJ->S == "spine_01")
                                Out.JSpine1 = J;
                            else if (NameJ->S == "spine_02")
                                Out.JSpine2 = J;
                            else if (NameJ->S == "spine_03")
                                Out.JSpine3 = J;
                            else if (NameJ->S == "pelvis")
                                Out.JPelvis = J;
                            else if (NameJ->S == "hand_r")
                                Out.JHand[0] = J;
                            else if (NameJ->S == "hand_l")
                                Out.JHand[1] = J;
                            else if (NameJ->S == "thigh_r")
                                Out.JThigh[0] = J;
                            else if (NameJ->S == "thigh_l")
                                Out.JThigh[1] = J;
                            else if (NameJ->S == "calf_r")
                                Out.JCalf[0] = J;
                            else if (NameJ->S == "calf_l")
                                Out.JCalf[1] = J;
                            else if (NameJ->S == "foot_r")
                                Out.JFoot[0] = J;
                            else if (NameJ->S == "foot_l")
                                Out.JFoot[1] = J;
                        }
                    }
                }
            }
        }

        Ok = !Out.Primitives.empty();
    } while (false);

    if (!Ok)
        Out.Release();
    return Ok;
}