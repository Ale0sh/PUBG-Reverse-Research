#include "Decrypt.h"
#include <DMALibrary/Memory/Memory.h>
#include "common/Data.h"
#include "common/Offset.h"
#include <cstring>
#include <vector>

// 动态解析 stub 算子表，不依赖固定偏移 / Parse stub op table dynamically; no fixed offsets assumed
namespace
{
	enum XeKind : uint8_t { XeLeaSub = 0, XeAdd, XeSub, XeXor, XeRol8, XeRor8, XeRol64, XeRor64 };

	struct XeOp
	{
		uint8_t  Kind;
		uint64_t Arg;
	};

	struct XeParam
	{
		bool     Built = false;
		bool     Valid = false;
		uint64_t Lea = 0;
		std::vector<XeOp> Ops;
	};

	XeParam GXe;

	// 解析失败留存 stub 槽地址与原始字节供转储 / On parse failure keep stub slot address and raw bytes for dump
	uint64_t GDbgSlot = 0;
	uint8_t  GDbgCode[0x40] = {};

	inline uint64_t Rol64(uint64_t v, unsigned n)
	{
		n &= 63u;
		if (n == 0)
			return v;
		return (v << n) | (v >> (64u - n));
	}

	inline uint32_t Rol32(uint32_t v, int n)
	{
		n &= 31;
		if (n == 0)
			return v;
		return (v << n) | (v >> (32 - n));
	}

	inline uint64_t Ror64(uint64_t v, unsigned n)
	{
		n &= 63u;
		if (n == 0)
			return v;
		return (v >> n) | (v << (64u - n));
	}

	// 仅旋转最低字节，对应 rol cl / ror cl / Rotate low byte only, matching rol cl / ror cl
	inline uint64_t Rol8LowByte(uint64_t v, unsigned n)
	{
		n &= 7u;
		if (n == 0)
			return v;
		const uint8_t b = static_cast<uint8_t>(v & 0xFF);
		const uint8_t r = static_cast<uint8_t>((b << n) | (b >> (8u - n)));
		return (v & ~0xFFull) | static_cast<uint64_t>(r);
	}

	// imm32 按 x86-64 符号扩展 / Sign-extend imm32 per x86-64 semantics
	inline uint64_t Sext32(uint32_t v)
	{
		return (v & 0x80000000u) ? (static_cast<uint64_t>(v) | 0xFFFFFFFF00000000ull)
			: static_cast<uint64_t>(v);
	}

	bool FindLea(const uint8_t* code, size_t n, size_t& at, int64_t& disp)
	{
		for (size_t i = 0; i + 7 <= n; ++i)
		{
			if (code[i] != 0x48 && code[i] != 0x4C)
				continue;
			if (code[i + 1] != 0x8D || (code[i + 2] & 0xC7) != 0x05)
				continue;

			int32_t d = 0;
			std::memcpy(&d, code + i + 3, 4);
			at = i;
			disp = d;
			return true;
		}
		return false;
	}

	// 顺序解码；lea 仅定位，减数取 GXe.Lea / Sequential decode; lea marks position, subtrahend from GXe.Lea
	bool ParseOps(const uint8_t* code, size_t n)
	{
		GXe.Ops.clear();

		size_t i = 0;
		while (i < n)
		{
			const uint8_t b = code[i];

			if (b == 0xC3)	// ret 指令终止解码 / ret instruction ends decode
				break;

			// 48/4C 8D /r disp32：lea 指令 / 48/4C 8D /r disp32: lea instruction
			if ((b == 0x48 || b == 0x4C) && i + 7 <= n && code[i + 1] == 0x8D && (code[i + 2] & 0xC7) == 0x05)
			{
				i += 7;
				continue;
			}

			// 48 8B/48 89 /r：寄存器搬运，无副作用 / 48 8B/48 89 /r: register move, side-effect free
			if (b == 0x48 && i + 3 <= n && (code[i + 1] == 0x8B || code[i + 1] == 0x89))
			{
				i += 3;
				continue;
			}

			// 48 81 /r imm32 指令取满 7 字节，避免 imm 错位 / 48 81 /r imm32: consume full 7 bytes to avoid immediate desync
			if (b == 0x48 && i + 7 <= n && code[i + 1] == 0x81)
			{
				const uint8_t ModRm = code[i + 2];
				if (ModRm == 0xF1 || ModRm == 0xC1 || ModRm == 0xE9)
				{
					uint32_t imm = 0;
					std::memcpy(&imm, code + i + 3, 4);

					if (ModRm == 0xF1)
						GXe.Ops.push_back({ XeXor, Sext32(imm) });
					else if (ModRm == 0xC1)
						GXe.Ops.push_back({ XeAdd, Sext32(imm) });
					else
						GXe.Ops.push_back({ XeSub, Sext32(imm) });
				}
				i += 7;
				continue;
			}

			// 48 29 C1 / 48 2B C8：sub 指令 / 48 29 C1 / 48 2B C8: sub instruction
			if (b == 0x48 && i + 3 <= n
				&& ((code[i + 1] == 0x29 && code[i + 2] == 0xC1) || (code[i + 1] == 0x2B && code[i + 2] == 0xC8)))
			{
				GXe.Ops.push_back({ XeLeaSub, 0 });
				i += 3;
				continue;
			}

			// C0 C1/C9 ib 指令：rol/ror cl / C0 C1/C9 ib instruction: rol/ror cl
			if (b == 0xC0 && i + 3 <= n && (code[i + 1] == 0xC1 || code[i + 1] == 0xC9))
			{
				GXe.Ops.push_back({ code[i + 1] == 0xC1 ? XeRol8 : XeRor8,
					static_cast<uint64_t>(code[i + 2] & 7u) });
				i += 3;
				continue;
			}

			// 48 C1 C1/C9 ib 指令：rol/ror rcx / 48 C1 C1/C9 ib instruction: rol/ror rcx
			if (b == 0x48 && i + 4 <= n && code[i + 1] == 0xC1 && (code[i + 2] == 0xC1 || code[i + 2] == 0xC9))
			{
				GXe.Ops.push_back({ code[i + 2] == 0xC1 ? XeRol64 : XeRor64,
					static_cast<uint64_t>(code[i + 3] & 63u) });
				i += 4;
				continue;
			}

			i++;
		}

		// 结构判据：一次位旋转加一个 32 位立即数，不强制 lea / Structural check: one rotation and a 32-bit immediate; lea optional
		bool HasRot = false, HasImm = false;
		for (const XeOp& op : GXe.Ops)
		{
			if (op.Kind == XeRol8 || op.Kind == XeRor8 || op.Kind == XeRol64 || op.Kind == XeRor64) HasRot = true;
			if (op.Kind == XeXor || op.Kind == XeAdd || op.Kind == XeSub) HasImm = true;
		}

		return HasRot && HasImm;
	}

	// 自检：结果为堆上 UObject 且 vtable 在模块映像；PID、GameSize 就绪后调用 / Self-check: heap UObject with in-image vtable; call after PID and GameSize ready
	bool SelfCheck()
	{
		// 明文对象指针不走解码，不再要求 GXe.Valid / Plaintext object pointer skips decode; GXe.Valid not required
		if (!GameData.GameBase || !GameData.GameSize)
			return false;

		if (!GameData.Offset.count("UWorld"))
			return false;

		const uint64_t Raw = mem.Read<uint64_t>(GameData.GameBase + GameData.Offset["UWorld"]);
		if (Raw == 0)
			return false;

		// UObject 判据：地址合法且 vtable 在模块映像内 / UObject check: valid address and vtable inside module image
		auto VtblInModule = [](uint64_t p) -> bool
		{
			if (p == 0 || (p & 7ull) != 0 || p < 0x10000ull || p >= 0x800000000000ull)
				return false;
			uint64_t Vtbl = 0;
			if (!mem.Read(p, &Vtbl, sizeof(Vtbl)))
				return false;
			return Vtbl >= GameData.GameBase && Vtbl < GameData.GameBase + GameData.GameSize;
		};

		// 槽位可为明文对象指针，直接放行不做 Xe 解码 / Slot may hold plaintext object pointer; pass without Xe decode
		if (VtblInModule(Raw))
			return true;

		// 密文路径：Xe 内部按需构建算子表 / Cipher path: Xe builds op table on demand internally
		return VtblInModule(Decrypt::Xe(Raw));
	}

	// 解析失败仅记录摘要并转储 stub，避免刷屏 / On failure log summary and dump stub only, no flooding
	void DumpStub(const char* Why)
	{
		static uint64_t LastSlot = 0;
		if (GDbgSlot != 0 && GDbgSlot == LastSlot)
			return;
		LastSlot = GDbgSlot;

		std::printf("[XE] %s slot=0x%llX lea=0x%llX ops=%d (bytes -> XeStub.bin)\n",
			Why, static_cast<unsigned long long>(GDbgSlot), static_cast<unsigned long long>(GXe.Lea),
			static_cast<int>(GXe.Ops.size()));
		std::fflush(stdout);

		FILE* Fp = nullptr;
		if (fopen_s(&Fp, "XeStub.bin", "wb") == 0 && Fp != nullptr)
		{
			fwrite(GDbgCode, 1, sizeof(GDbgCode), Fp);
			fclose(Fp);
		}
	}

	bool BuildXe()
	{
		GXe.Valid = false;
		GDbgSlot = 0;
		std::memset(GDbgCode, 0, sizeof(GDbgCode));

		if (!GameData.GameBase || !GameData.Offset.count("XenuineDecrypt"))
			return false;

		const uint64_t Slot = mem.Read<uint64_t>(GameData.GameBase + GameData.Offset["XenuineDecrypt"]);
		if (Slot == 0)
			return false;

		GDbgSlot = Slot;

		if (!mem.Read(Slot, GDbgCode, sizeof(GDbgCode)))
			return false;

		// lea 仅提供减数；无 lea 布局合法，Lea 保持 0 / lea supplies subtrahend only; lea-less layouts valid, Lea stays 0
		size_t At = 0;
		int64_t Disp = 0;
		if (FindLea(GDbgCode, sizeof(GDbgCode), At, Disp))
			GXe.Lea = Slot + At + 7 + static_cast<uint64_t>(Disp);
		else
			GXe.Lea = 0;

		if (!ParseOps(GDbgCode, sizeof(GDbgCode)))
		{
			DumpStub("no ops");
			return false;
		}

		GXe.Valid = true;

		// 布局判据在 ParseOps 完成，值复核由上层 Verify 调用 / Layout check in ParseOps; value revalidation via upper-layer Verify
		return true;
	}
}

// SDK XE_INDEX 对应 FName ComparisonIndex / SDK XE_INDEX: FName ComparisonIndex
DWORD Decrypt::CIndex(DWORD value)
{
	const uint32_t a = Rol32(value, 27);
	const uint32_t b = Rol32(value, 11) & 0xFFFF0000u;
	return static_cast<DWORD>(a ^ b ^ 0xB147BD90u);
}

// SDK XE_INTERNAL_INDEX 对应 UObject InternalIndex / SDK XE_INTERNAL_INDEX: UObject InternalIndex
DWORD Decrypt::InternalIndex(DWORD value)
{
	const uint32_t a = Rol32(value, 3);
	const uint32_t b = Rol32(value, 19) & 0xFFFF0000u;
	return static_cast<DWORD>(a ^ b ^ 0x474E413Fu);
}

// SDK XE_FNAME_NUMBER 对应 FName Number / SDK XE_FNAME_NUMBER: FName Number
DWORD Decrypt::FNameNumber(DWORD value)
{
	const uint32_t a = Rol32(value, 5);
	const uint32_t b = Rol32(value, 21) & 0xFFFF0000u;
	return static_cast<DWORD>(a ^ b ^ 0xD7F60D2Bu);
}

// stub 随进程与模块实例变化，切进程后需重解 / Stub varies by process and module instance; reparse after switch
void Decrypt::DestroyXe()
{
	GXe.Built = false;
	GXe.Valid = false;
	GXe.Lea = 0;
	GXe.Ops.clear();
}

// 供上层在 GameBase/PID 变化时强制重解 / Force reparse from upper layer on GameBase/PID change
void Decrypt::Invalidate()
{
	DestroyXe();
}

// 解析结果是否可用，不可用时等待下一轮 / Whether result is usable; wait next round otherwise
bool Decrypt::Ready()
{
	return GXe.Valid;
}

// 复核 UWorld 为模块内 vtable 对象；PID、GameSize 就绪后调用 / Verify UWorld has in-image vtable; call after PID and GameSize ready
bool Decrypt::StubDrift()
{
	try
	{
		if (!GXe.Built || GDbgSlot == 0)
			return false;

		uint8_t Cur[sizeof(GDbgCode)] = {};
		if (!mem.Read(GDbgSlot, Cur, sizeof(Cur)))
			return false;

		if (std::memcmp(Cur, GDbgCode, sizeof(Cur)) != 0)
		{
			DestroyXe();
			return true;
		}
		return false;
	}
	catch (...)
	{
		return false;
	}
}

bool Decrypt::Verify()
{
	try
	{
		if (!SelfCheck())
		{
			DumpStub("verify failed");
			return false;
		}

		return true;
	}
	catch (...)
	{
		return false;
	}
}

uint64_t Decrypt::Xe(uint64_t addr)
{
	try
	{
		if (!GXe.Built)
		{
			if (BuildXe())
				GXe.Built = true;
			else
				return 0;
		}

		// 解析未就绪（!Valid）时返回 0，等待下一轮重解 / Return 0 while invalid; wait for next round's parse
		if (!GXe.Valid)
			return 0;

		uint64_t r = addr;
		for (const XeOp& op : GXe.Ops)
		{
			switch (op.Kind)
			{
			case XeLeaSub: r -= GXe.Lea; break;
			case XeAdd: r += op.Arg; break;
			case XeSub: r -= op.Arg; break;
			case XeXor: r ^= op.Arg; break;
			case XeRol8: r = Rol8LowByte(r, static_cast<unsigned>(op.Arg)); break;
			case XeRor8: r = Rol8LowByte(r, (8u - static_cast<unsigned>(op.Arg)) & 7u); break;
			case XeRol64: r = Rol64(r, static_cast<unsigned>(op.Arg)); break;
			case XeRor64: r = Ror64(r, static_cast<unsigned>(op.Arg)); break;
			default: break;
			}
		}
		return r;
	}
	catch (...)
	{
		return 0;
	}
}

// 对象判据要求 vtable；明文 0 密文形态单看区间会误判 / Object check needs vtable; plaintext-zero ciphertext passes range alone
static inline bool IsObjectPtr(uint64_t p)
{
	if (!Offset::IsValidPtr(p))
		return false;

	if (!GameData.GameBase || !GameData.GameSize)
		return true;

	uint64_t Vtbl = 0;
	if (!mem.Read(p, &Vtbl, sizeof(Vtbl)))
		return false;

	return Vtbl >= GameData.GameBase && Vtbl < GameData.GameBase + GameData.GameSize;
}

uint64_t Decrypt::Obj(uint64_t enc)
{
	try
	{
		if (enc == 0)
			return 0;

		if (IsObjectPtr(enc))
			return enc;

		const uint64_t Decoded = Xe(enc);
		return IsObjectPtr(Decoded) ? Decoded : 0;
	}
	catch (...)
	{
		return 0;
	}
}

// 数组/数据指针仅校验区间；Wheels 等明文槽优先，先解码会污染几何判据 / Array/data pointers range-only; plaintext slots like Wheels first, decoding first corrupts geometry
uint64_t Decrypt::Arr(uint64_t enc)
{
	try
	{
		if (enc == 0)
			return 0;

		if (Offset::IsValidPtr(enc))
			return enc;

		const uint64_t Decoded = Xe(enc);
		return Offset::IsValidPtr(Decoded) ? Decoded : 0;
	}
	catch (...)
	{
		return 0;
	}
}

// 已知密文槽先解码，失败回落明文，避免误读密文头 / Known cipher slots decode first, fall back to plaintext; avoid misreading cipher header
uint64_t Decrypt::ArrCipher(uint64_t enc)
{
	try
	{
		if (enc == 0)
			return 0;

		const uint64_t Decoded = Xe(enc);
		if (Offset::IsValidPtr(Decoded))
			return Decoded;

		return Offset::IsValidPtr(enc) ? enc : 0;
	}
	catch (...)
	{
		return 0;
	}
}

uint64_t Decrypt::Ptr(uint64_t enc)
{
	return Obj(enc);
}

// 解密 UObject ClassPrivate，对应 SDK 接口 / Decrypt UObject ClassPrivate per SDK
uint64_t Decrypt::Class(uint64_t enc)
{
	try
	{
		const uint64_t v = enc ^ 0xA204C0C32A08DA9CULL;
		return Ror64(v, 3) ^ (((v & 0xFFFFFFFFFFFFFFF8ULL) << 29) ^ 0xF00C06E6B1F93EB4ULL);
	}
	catch (...)
	{
		return 0;
	}
}

// 解密 UObject OuterPrivate，对应 SDK 接口 / Decrypt UObject OuterPrivate per SDK
uint64_t Decrypt::Outer(uint64_t enc)
{
	try
	{
		const uint64_t v = enc ^ 0x38E940FF661B9582ULL;
		const uint64_t sh = ((v >> 9) & 0x7FFFFF00000000ULL) | (v << 55);
		return Ror64(v, 41) ^ (sh ^ 0x1F1EA0D7CFE7612AULL);
	}
	catch (...)
	{
		return 0;
	}
}

// 血量解出 float 字节 2，指数缺失；以上限约束从 0x42 向下试解 / Health yields float byte 2; exponent missing, tried down from 0x42 bounded by max
float Decrypt::Health(uint64_t cipher, float maxHealth)
{
	try
	{
		const uint8_t ct3 = static_cast<uint8_t>((cipher >> 24) & 0xFF);
		const uint32_t pt2 = static_cast<uint32_t>(ct3 ^ static_cast<uint8_t>(Offset::HealthBlockXorKey));

		const float Max = (std::isfinite(maxHealth) && maxHealth >= 1.0f && maxHealth <= 1000.0f) ? maxHealth : 100.0f;

		const uint32_t Exponents[] = { 0x42000000u, 0x41000000u, 0x43000000u, 0x40000000u };

		for (uint32_t exponent : Exponents)
		{
			const uint32_t bits = exponent | (pt2 << 16);

			float value = 0.0f;
			std::memcpy(&value, &bits, sizeof(value));

			if (std::isfinite(value) && value >= 0.0f && value <= Max + 1.0f)
				return value;
		}

		return -1.0f;	// 指数均不合理时沿用上次有效值 / Reuse last valid value when no exponent is plausible
	}
	catch (...)
	{
		return -1.0f;
	}
}
