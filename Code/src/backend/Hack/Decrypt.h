#pragma once

#include <Windows.h>
#include <cstdint>

class Decrypt
{
public:
	// 解密 FName ComparisonIndex（SDK XE_INDEX） / Decrypt FName ComparisonIndex (SDK XE_INDEX)
	static DWORD CIndex(DWORD value);
	// 解密 UObject InternalIndex（SDK XE_INTERNAL_INDEX） / Decrypt UObject InternalIndex (SDK XE_INTERNAL_INDEX)
	static DWORD InternalIndex(DWORD value);
	// 解密 FName Number（SDK XE_FNAME_NUMBER） / Decrypt FName Number (SDK XE_FNAME_NUMBER)
	static DWORD FNameNumber(DWORD value);
	// Xenuine 指针本地解密，不回调远端 / Decrypt Xenuine pointer locally, no remote callback
	static uint64_t Xe(uint64_t addr);
	// 对象指针：严格 vtable 判据，明文优先，非法才 Xe / Object pointer: strict vtable check, plaintext first, Xe when invalid
	static uint64_t Obj(uint64_t enc);
	// 数组/数据指针：仅校验合法区间，明文优先 / Array/data pointer: range check only, plaintext first
	static uint64_t Arr(uint64_t enc);
	// 密文数组槽先 Xe，解不出合法地址才回落明文 / Cipher array slot: Xe first, fall back to plaintext on invalid address
	static uint64_t ArrCipher(uint64_t enc);
	// 兼容旧调用名，等价 Obj / Legacy alias equivalent to Obj
	static uint64_t Ptr(uint64_t enc);
	// 解密 UObject ClassPrivate（SDK XeDecryptClassPrivate） / Decrypt UObject ClassPrivate (SDK XeDecryptClassPrivate)
	static uint64_t Class(uint64_t enc);
	// 解密 UObject OuterPrivate（SDK XeDecryptOuterPrivate） / Decrypt UObject OuterPrivate (SDK XeDecryptOuterPrivate)
	static uint64_t Outer(uint64_t enc);
	// 解密血量密文首 8 字节，maxHealth 约束指数；无解返回 -1 / Decrypt first 8 health bytes; maxHealth bounds exponent; return -1 if unresolved
	static float Health(uint64_t cipher, float maxHealth = 100.0f);
	// 销毁解密上下文，无运行时状态 / Destroy decrypt context; no runtime state
	static void DestroyXe();
	// GameBase/PID 变化时强制重解 stub / Force stub reparse when GameBase/PID changes
	static void Invalidate();
	// 解析结果是否可用；false 时 Xe 恒返回 0 / Whether result is usable; Xe returns 0 when false
	static bool Ready();
	// 复核 UWorld 为模块内 vtable 对象，需 PID、GameSize 就绪后调用 / Verify UWorld has in-image vtable; call after PID and GameSize ready
	static bool Verify();
	// 检测 stub 字节变化，变则销毁缓存并提示重解 / Detect stub byte change; destroy cache and signal reparse
	static bool StubDrift();
};
