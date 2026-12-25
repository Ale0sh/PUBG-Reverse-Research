#include "SkeletonEsp.h"

#include <DMALibrary/Memory/Memory.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>

namespace skel
{
    namespace
    {
        constexpr int kCoreStart = 0;
        constexpr int kCoreCount = 16;
        constexpr int kArmLCount = 4;
        constexpr int kArmRCount = 4;
        constexpr int kLegLCount = 3;
        constexpr int kLegRCount = 3;

        struct LimbIndices
        {
            int32_t ArmL = 121;
            int32_t ArmR = 94;
            int32_t LegL = 185;
            int32_t LegR = 179;
            bool Ready = false;
        };

        struct CacheEntry
        {
            uint64_t BoneData = 0;
            int32_t BoneCount = 0;
            LimbIndices Limb;
            uint64_t LastSeenMs = 0;
            uint64_t LastDetectMs = 0;
        };

        std::unordered_map<uint64_t, CacheEntry> g_Cache;

        struct RawIO
        {
            uint8_t Core[kCoreCount * 0x30]{};
            uint8_t ArmL[kArmLCount * 0x30]{};
            uint8_t ArmR[kArmRCount * 0x30]{};
            uint8_t LegL[kLegLCount * 0x30]{};
            uint8_t LegR[kLegRCount * 0x30]{};
            bool Read = false;
            bool Limbs = false;
        };

        inline bool IsFinite3(const float V[3])
        {
            return std::isfinite(V[0]) && std::isfinite(V[1]) && std::isfinite(V[2]);
        }

        inline bool UserPtrOk(uint64_t P)
        {
            return P >= 0x10000ULL && P < 0x7FFFFFF00000ULL && (P & 7ULL) == 0;
        }

        // 四元数旋转（Q = x,y,z,w） / Quaternion rotation (Q = x,y,z,w)
        void RotateByQuat(const float Q[4], const float V[3], float Out[3])
        {
            const float Qx = Q[0], Qy = Q[1], Qz = Q[2], Qw = Q[3];
            const float Vx = V[0], Vy = V[1], Vz = V[2];
            const float Tx = 2.0f * (Qy * Vz - Qz * Vy);
            const float Ty = 2.0f * (Qz * Vx - Qx * Vz);
            const float Tz = 2.0f * (Qx * Vy - Qy * Vx);
            Out[0] = Vx + Qw * Tx + (Qy * Tz - Qz * Ty);
            Out[1] = Vy + Qw * Ty + (Qz * Tx - Qx * Tz);
            Out[2] = Vz + Qw * Tz + (Qx * Ty - Qy * Tx);
        }

        // 按骨链几何长度逐角色识别四肢起始索引 / Detect limb start indices per player by bone-chain geometric length
        bool DetectLimbIndices(uint64_t BoneData, int32_t BoneCount, LimbIndices& Out)
        {
            Out = LimbIndices{};
            const int N = (std::min)(BoneCount, 320);
            if (BoneData == 0 || N < 190)
                return false;
            std::vector<uint8_t> Raw(static_cast<size_t>(BoneData ? std::min<int32_t>(BoneCount, 512) : 0) * 0x30u, 0);
            if (Raw.size() < static_cast<size_t>(N) * 0x30u)
                Raw.resize(static_cast<size_t>(N) * 0x30u, 0);
            if (!mem.Read(BoneData, Raw.data(), static_cast<DWORD>(Raw.size())))
                return false;

            float PX[320] = {}, PY[320] = {}, PZ[320] = {};
            bool Ok[320] = {};
            for (int I = 0; I < N; ++I)
            {
                const uint8_t* P = Raw.data() + static_cast<size_t>(I) * 0x30u;
                float BP[3] = {};
                std::memcpy(BP, P + 16, 12);
                if (IsFinite3(BP) &&
                    std::fabs(BP[0]) + std::fabs(BP[1]) + std::fabs(BP[2]) > 1.0e-3f &&
                    std::fabs(BP[0]) < 500.0f && std::fabs(BP[1]) < 500.0f && std::fabs(BP[2]) < 500.0f)
                {
                    PX[I] = BP[0]; PY[I] = BP[1]; PZ[I] = BP[2];
                    Ok[I] = true;
                }
            }
            auto D = [&](int A, int B) -> float
            {
                const float Dx = PX[A] - PX[B], Dy = PY[A] - PY[B], Dz = PZ[A] - PZ[B];
                return std::sqrt(Dx * Dx + Dy * Dy + Dz * Dz);
            };
            if (!Ok[1] || !Ok[5] || !Ok[6])
                return false;

            int BestArmR = -1, BestArmL = -1, BestLegR = -1, BestLegL = -1;
            float BestAScore = 1.0e9f, BestLScore = 1.0e9f;

            for (int S = 7; S + 30 < N; ++S)
            {
                if (!Ok[S] || !Ok[S + 1] || !Ok[S + 2] || !Ok[S + 3] || !Ok[S + 27] || !Ok[S + 28] || !Ok[S + 29] || !Ok[S + 30])
                    continue;
                const float D0R = D(S, 5), D0L = D(S + 27, 5);
                if (D0R < 1.5f || D0R > 14.0f || D0L < 1.5f || D0L > 14.0f)
                    continue;
                if (PX[S + 1] < 3.0f || PX[S + 28] > -3.0f)
                    continue;
                const float D1R = D(S, S + 1), D2R = D(S + 1, S + 2), D3R = D(S + 2, S + 3);
                const float D1L = D(S + 27, S + 28), D2L = D(S + 28, S + 29), D3L = D(S + 29, S + 30);
                if (D1R < 8.0f || D1R > 23.0f || D2R < 14.0f || D2R > 31.0f || D3R < 15.0f || D3R > 33.0f ||
                    D1L < 8.0f || D1L > 23.0f || D2L < 14.0f || D2L > 31.0f || D3L < 15.0f || D3L > 33.0f)
                    continue;
                if (std::fabs(D1R - D1L) > 5.0f || std::fabs(D2R - D2L) > 5.0f || std::fabs(D3R - D3L) > 5.0f)
                    continue;
                const float Score = std::fabs(D1R - 14.0f) + std::fabs(D2R - 21.0f) + std::fabs(D3R - 24.0f) +
                    std::fabs(D1L - 14.0f) + std::fabs(D2L - 21.0f) + std::fabs(D3L - 24.0f) +
                    std::fabs(D0R - 5.0f) + std::fabs(D0L - 5.0f);
                if (Score < BestAScore)
                {
                    BestAScore = Score;
                    BestArmR = S; BestArmL = S + 27;
                }
            }
            for (int S = 7; S + 8 < N; ++S)
            {
                if (!Ok[S] || !Ok[S + 1] || !Ok[S + 2] || !Ok[S + 6] || !Ok[S + 7] || !Ok[S + 8])
                    continue;
                const float H0R = D(S, 1), H0L = D(S + 6, 1);
                if (H0R < 2.0f || H0R > 16.0f || H0L < 2.0f || H0L > 16.0f)
                    continue;
                const float D1R = D(S, S + 1), D2R = D(S + 1, S + 2);
                const float D1L = D(S + 6, S + 7), D2L = D(S + 7, S + 8);
                if (D1R < 30.0f || D1R > 58.0f || D2R < 28.0f || D2R > 56.0f ||
                    D1L < 30.0f || D1L > 58.0f || D2L < 28.0f || D2L > 56.0f)
                    continue;
                if (std::fabs(D1R - D1L) > 6.0f || std::fabs(D2R - D2L) > 6.0f)
                    continue;
                const float AvxR = (PX[S] + PX[S + 1] + PX[S + 2]) / 3.0f;
                const float AvxL = (PX[S + 6] + PX[S + 7] + PX[S + 8]) / 3.0f;
                if (AvxR < 2.0f || AvxL > -2.0f)
                    continue;
                const float Score = std::fabs(D1R - 45.0f) + std::fabs(D2R - 42.0f) +
                    std::fabs(D1L - 45.0f) + std::fabs(D2L - 42.0f);
                if (Score < BestLScore)
                {
                    BestLScore = Score;
                    BestLegR = S; BestLegL = S + 6;
                }
            }
            if (BestArmR < 0 && BestLegR >= 0 && BestLegL >= 0)
            {
                const int DerR = BestLegR - 85;
                const int DerL = BestLegL - 64;
                if (DerR >= 7 && DerL >= 27 && DerR + 3 < N && DerL + 3 < N)
                {
                    BestArmR = DerR;
                    BestArmL = DerL;
                }
            }
            if (BestArmR >= 0 && BestArmL >= 0 && BestLegR < 0)
            {
                const int DerR = BestArmR + 85;
                const int DerL = BestArmL + 64;
                if (DerR + 2 < N && DerL + 2 < N)
                {
                    BestLegR = DerR;
                    BestLegL = DerL;
                }
            }
            Out.Ready = BestArmR >= 0 && BestArmL >= 0 && BestLegR >= 0 && BestLegL >= 0;
            if (BestArmR >= 0) Out.ArmR = BestArmR;
            if (BestArmL >= 0) Out.ArmL = BestArmL;
            if (BestLegR >= 0) Out.LegR = BestLegR;
            if (BestLegL >= 0) Out.LegL = BestLegL;
            return Out.Ready;
        }

        // 解析一根 raw 骨骼（0x30：quat@0 + 局部平移@0x10），输出世界坐标 / Parse one raw bone (0x30: quat@0 + local translation@0x10) to world coordinates
        bool ParseBoneRaw(const uint8_t* P, const float Q[4], const float T[3], FVector& Out)
        {
            float BP[3] = {};
            std::memcpy(BP, P + 16, 12);
            if (!IsFinite3(BP))
                return false;
            if (std::fabs(BP[0]) > 1.0e5f || std::fabs(BP[1]) > 1.0e5f || std::fabs(BP[2]) > 1.0e5f)
                return false;
            float R[3] = {};
            RotateByQuat(Q, BP, R);
            Out.X = R[0] + T[0];
            Out.Y = R[1] + T[1];
            Out.Z = R[2] + T[2];
            return std::isfinite(Out.X) && std::isfinite(Out.Y) && std::isfinite(Out.Z) &&
                std::fabs(Out.X) < 1.0e6f && std::fabs(Out.Y) < 1.0e6f && std::fabs(Out.Z) < 1.0e6f;
        }

        void ParseChunk(const uint8_t* Raw, int Count, int SlotBase, bool CoreChunk, const float Q[4], const float T[3], Result& Res)
        {
            for (int I = 0; I < Count; ++I)
            {
                int Slot = -1;
                if (CoreChunk)
                {
                    if (I <= 6)
                        Slot = I;
                    else if (I == 15)
                        Slot = kSlotHeadTop; // 槽位 slot7 对应 raw 15 HeadTop / Slot7 maps to raw 15 HeadTop
                    else
                        continue;
                }
                else
                {
                    Slot = SlotBase + I;
                }
                if (Slot < 0 || Slot >= kNumSlots)
                    continue;
                const uint8_t* RawBone = Raw + static_cast<size_t>(I) * 0x30u;
                // 解析块：raw 索引 0 允许平移为 0；其余骨骼空平移或未更新不算有效骨 / Parse chunk: raw index 0 may have zero translation; others with empty or stale translation are invalid
                if (!(CoreChunk && I == 0))
                {
                    float RP[3] = {};
                    std::memcpy(RP, RawBone + 16, 12);
                    if (!IsFinite3(RP) || std::fabs(RP[0]) + std::fabs(RP[1]) + std::fabs(RP[2]) < 1.0e-4f)
                        continue;
                }
                FVector W{};
                if (ParseBoneRaw(RawBone, Q, T, W))
                {
                    Res.World[Slot] = W;
                    Res.Valid[Slot] = true;
                }
            }
        }
    }

    void ReadBatch(const std::vector<Request>& Reqs, std::vector<Result>& Out, uint64_t NowMs)
    {
        Out.assign(Reqs.size(), Result{});
        if (Reqs.empty())
            return;

        // 复用 IO 缓冲，避免每帧分配、清零与释放 / Reuse IO buffers to avoid per-frame allocation, clearing and free
        static std::vector<RawIO> IO;
        IO.assign(Reqs.size(), RawIO{});
        // 常驻 scatter handle；PID 变化才重建 / Persistent scatter handle; rebuilt only when PID changes
        static VMMDLL_SCATTER_HANDLE H = nullptr;
        static DWORD HPid = 0;
        if (H == nullptr || HPid != GameData.PID)
        {
            if (H != nullptr)
                mem.CloseScatterHandle(H);
            H = mem.CreateScatterHandle();
            HPid = GameData.PID;
        }
        if (!H)
            return;
        bool AnyAdded = false;

        for (size_t I = 0; I < Reqs.size(); ++I)
        {
            const Request& R = Reqs[I];
            if (R.Key == 0 || !R.Ctw)
                continue;
            if (!UserPtrOk(R.BoneData) || R.BoneCount < 64 || R.BoneCount > 512)
                continue;

            CacheEntry& C = g_Cache[R.Key];
            if (C.BoneData != R.BoneData || C.BoneCount != R.BoneCount)
            {
                C = CacheEntry{};
                C.BoneData = R.BoneData;
                C.BoneCount = R.BoneCount;
                C.LastDetectMs = 0;
            }
            C.LastSeenMs = NowMs;
            if (!C.Limb.Ready && (C.LastDetectMs == 0 || NowMs - C.LastDetectMs >= 1500))
            {
                C.LastDetectMs = NowMs;
                DetectLimbIndices(R.BoneData, R.BoneCount, C.Limb);
            }

            RawIO& Io = IO[I];
            Io.Read = true;
            mem.AddScatterReadRequest(H, R.BoneData + static_cast<uint64_t>(kCoreStart) * 0x30u, Io.Core, sizeof(Io.Core));
            AnyAdded = true;
            const LimbIndices& L = C.Limb;
            if (L.Ready &&
                L.ArmL >= 0 && L.ArmL + kArmLCount <= R.BoneCount &&
                L.ArmR >= 0 && L.ArmR + kArmRCount <= R.BoneCount &&
                L.LegL >= 0 && L.LegL + kLegLCount <= R.BoneCount &&
                L.LegR >= 0 && L.LegR + kLegRCount <= R.BoneCount)
            {
                Io.Limbs = true;
                mem.AddScatterReadRequest(H, R.BoneData + static_cast<uint64_t>(L.ArmL) * 0x30u, Io.ArmL, sizeof(Io.ArmL));
                mem.AddScatterReadRequest(H, R.BoneData + static_cast<uint64_t>(L.ArmR) * 0x30u, Io.ArmR, sizeof(Io.ArmR));
                mem.AddScatterReadRequest(H, R.BoneData + static_cast<uint64_t>(L.LegL) * 0x30u, Io.LegL, sizeof(Io.LegL));
                mem.AddScatterReadRequest(H, R.BoneData + static_cast<uint64_t>(L.LegR) * 0x30u, Io.LegR, sizeof(Io.LegR));
            }
        }

        if (AnyAdded)
            mem.ExecuteReadScatter(H);
        if (!AnyAdded)
            return;

        for (size_t I = 0; I < Reqs.size(); ++I)
        {
            const Request& R = Reqs[I];
            const RawIO& Io = IO[I];
            if (!Io.Read)
                continue;

            // ComponentToWorld 布局 0x1C：Q(x,y,z,w)@0 + T@0x10 / ComponentToWorld layout 0x1C: Q(x,y,z,w)@0 + T@0x10
            const FTransform* Cw = R.Ctw;
            float Q[4] = { Cw->Rotation.X, Cw->Rotation.Y, Cw->Rotation.Z, Cw->Rotation.W };
            float T[3] = { Cw->Translation.X, Cw->Translation.Y, Cw->Translation.Z };
            const float QN = Q[0] * Q[0] + Q[1] * Q[1] + Q[2] * Q[2] + Q[3] * Q[3];
            if (!(QN > 0.9f && QN < 1.1f))
            {
                Q[0] = Q[1] = Q[2] = 0.0f;
                Q[3] = 1.0f;
            }
            else
            {
                const float Inv = 1.0f / std::sqrt(QN);
                Q[0] *= Inv; Q[1] *= Inv; Q[2] *= Inv; Q[3] *= Inv;
            }
            if (!IsFinite3(T) || std::fabs(T[0]) > 1.0e6f || std::fabs(T[1]) > 1.0e6f || std::fabs(T[2]) > 1.0e6f)
            {
                T[0] = R.FallbackLoc.X;
                T[1] = R.FallbackLoc.Y;
                T[2] = R.FallbackLoc.Z;
            }

            Result& Res = Out[I];
            ParseChunk(Io.Core, kCoreCount, 0, true, Q, T, Res);
            if (Io.Limbs)
            {
                ParseChunk(Io.ArmL, kArmLCount, kSlotLArm, false, Q, T, Res);
                ParseChunk(Io.ArmR, kArmRCount, kSlotRArm, false, Q, T, Res);
                ParseChunk(Io.LegL, kLegLCount, kSlotLLeg, false, Q, T, Res);
                ParseChunk(Io.LegR, kLegRCount, kSlotRLeg, false, Q, T, Res);
            }
        }
    }

    void Prune(uint64_t NowMs)
    {
        for (auto It = g_Cache.begin(); It != g_Cache.end();)
        {
            if (NowMs > It->second.LastSeenMs && NowMs - It->second.LastSeenMs > 10000)
                It = g_Cache.erase(It);
            else
                ++It;
        }
    }
}