#pragma once

// 骨骼读取：骨骼数组在 Mesh + 0x8C8，步长 0x30（quat 16B + 局部平移 12B + 填充）；世界坐标 = CTW.Q 旋转局部平移加 CTW.T；四肢索引按骨链长度逐角色识别并缓存，BoneData 变化才重识别 / Bone read: array at Mesh+0x8C8, stride 0x30 (quat 16B + translation 12B + pad); world = CTW.Q rot(local) + CTW.T; limb indices detected per player by chain length and cached, redetected on BoneData change

#include <Common/Data.h>

#include <cstdint>
#include <vector>

namespace skel
{
    constexpr int kNumSlots = 22;

    // 骨骼槽位：0 Root, 1 Pelvis, 2..4 Spine, 5 Neck, 6 Head, 7 HeadTop(raw15)；8..11 左臂，12..15 右臂，16..18 左腿，19..21 右腿 / Bone slots: 0 Root, 1 Pelvis, 2..4 spine, 5 Neck, 6 Head, 7 HeadTop; 8..11 left arm, 12..15 right arm, 16..18 left leg, 19..21 right leg
    constexpr int kSlotRoot = 0;
    constexpr int kSlotPelvis = 1;
    constexpr int kSlotNeck = 5;
    constexpr int kSlotHead = 6;
    constexpr int kSlotHeadTop = 7;
    constexpr int kSlotLArm = 8;
    constexpr int kSlotRArm = 12;
    constexpr int kSlotLLeg = 16;
    constexpr int kSlotRLeg = 19;

    struct Result
    {
        FVector World[kNumSlots]{};
        bool Valid[kNumSlots]{};
    };

    struct Request
    {
        uint64_t Key = 0;               // 角色唯一键 / Player unique key
        uint64_t BoneData = 0;          // 骨骼数组指针（StaticMesh 字段，已校验有效性） / Bone array pointer (StaticMesh field, validity checked)
        int32_t BoneCount = 0;          // 骨骼计数备用字段 / Alternate bone count field
        const FTransform* Ctw = nullptr; // 指向 Player.ComponentToWorld（Mesh 组件到世界变换） / Points to Player.ComponentToWorld (mesh component-to-world transform)
        FVector FallbackLoc{};          // CTW 非法时的位置兜底 / Position fallback when CTW is invalid
    };

    // 每帧一次 scatter 批量读取核心骨与四肢骨块，未识别四肢前只读核心骨 / One scatter batch per frame for core and limb bones; core only before limbs detected
    void ReadBatch(const std::vector<Request>& Reqs, std::vector<Result>& Out, uint64_t NowMs);

    // 清理长时间未出现的角色缓存 / Evict player caches absent for a long time
    void Prune(uint64_t NowMs);
}