#include <DMALibrary/pch.h>
#include "Memory.h"
#include <Common/Data.h>
#include <Common/Offset.h>
#include <Utils/Utils.h>
#include <Utils/DiagLog.h>
#include <Hack/Decrypt.h>
#include <iostream>
#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

Memory::Memory()
{
	(void)LOG("loading libraries...\n");
	modules.VMM = LoadLibraryA("vmm.dll");
	modules.FTD3XX = LoadLibraryA("FTD3XX.dll");
	modules.LEECHCORE = LoadLibraryA("leechcore.dll");

	if (!modules.VMM || !modules.FTD3XX || !modules.LEECHCORE)
	{
		(void)LOG("vmm: %p\n", modules.VMM);
		(void)LOG("ftd: %p\n", modules.FTD3XX);
		(void)LOG("leech: %p\n", modules.LEECHCORE);
	}
	(void)LOG("Successfully loaded libraries!\n");
}

Memory::~Memory()
{
	VMMDLL_Close(this->vHandle);
	DMA_INITIALIZED = false;
	PROCESS_INITIALIZED = false;
}

bool Memory::DumpMemoryMap(bool debug)
{
	LPSTR args[] = {(LPSTR)"", (LPSTR)"-device", (LPSTR)"fpga://algo=0", (LPSTR)"", (LPSTR)""};
	int argc = 3;
	if (debug)
	{
		args[argc++] = (LPSTR)"-v";
		args[argc++] = (LPSTR)"-printf";
	}
	VMM_HANDLE handle = VMMDLL_Initialize(argc, args);
	if (!handle)
	{
		(void)LOG("[!] Failed to open a VMM Handle\n");
		return false;
	}
	PVMMDLL_MAP_PHYSMEM pPhysMemMap = NULL;
	if (VMMDLL_Map_GetPhysMem(handle, &pPhysMemMap))
	{
		if (pPhysMemMap->dwVersion != VMMDLL_MAP_PHYSMEM_VERSION)
		{
			(void)LOG("[!] Invalid VMM Map Version\n");
			VMMDLL_MemFree(pPhysMemMap);
			VMMDLL_Close(handle);
			return false;
		}

		if (pPhysMemMap->cMap == 0)
		{
			printf("[!] Failed to get physical memory map\n");
			VMMDLL_MemFree(pPhysMemMap);
			VMMDLL_Close(handle);
			return false;
		}
		// 将物理内存映射写入文件 / Dump the physical memory map to a file
		std::stringstream sb;
		for (DWORD i = 0; i < pPhysMemMap->cMap; i++)
		{
			sb << std::setfill('0') << std::setw(4) << i << "  " << std::hex << pPhysMemMap->pMap[i].pa << "  -  " << (pPhysMemMap->pMap[i].pa + pPhysMemMap->pMap[i].cb - 1) << "  ->  " << pPhysMemMap->pMap[i].pa << std::endl;
		}
		auto temp_path = std::filesystem::temp_directory_path();
		std::ofstream nFile(temp_path.string() + "\\mmap.txt");
		nFile << sb.str();
		nFile.close();

		VMMDLL_MemFree(pPhysMemMap);
		(void)LOG("Successfully dumped memory map to file!\n");
		// 等待文件落盘 / Wait briefly for the file to finish writing
		Sleep(3000);
	}
	VMMDLL_Close(handle);
	return true;
}

unsigned char abort2[4] = {0x10, 0x00, 0x10, 0x00};

bool Memory::SetFPGA()
{
	// 未使用返回值占位 / Unused return-value placeholder
	ULONG64 qwID, qwVersionMajor, qwVersionMinor;
	if (VMMDLL_ConfigGet(this->vHandle, LC_OPT_FPGA_FPGA_ID, &qwID) && VMMDLL_ConfigGet(this->vHandle, LC_OPT_FPGA_VERSION_MAJOR, &qwVersionMajor) && VMMDLL_ConfigGet(this->vHandle, LC_OPT_FPGA_VERSION_MINOR, &qwVersionMinor))
	{
		(void)LOG("[+] VMMDLL_ConfigGet");
		(void)LOG(" ID = %lli", qwID);
		(void)LOG(" VERSION = %lli.%lli\n", qwVersionMajor, qwVersionMinor);

		if ((qwVersionMajor >= 4) && ((qwVersionMajor >= 5) || (qwVersionMinor >= 7)))
		{
			HANDLE handle;
			LC_CONFIG config = {.dwVersion = LC_CONFIG_VERSION, .szDevice = "existing"};
			handle = LcCreate(&config);
			if (handle)
			{
				LcCommand(handle, LC_CMD_FPGA_CFGREGPCIE_MARKWR | 0x002, 4, (PBYTE)&abort2, NULL, NULL);
				(void)LOG("[-] Register auto cleared\n");
				LcClose(handle);
			}
		}
	}
	else
	{
		(void)LOG("[!] Failed to lookup FPGA device, Attempting to proceed\n\n");
		return false;
	}
	return true;
}

void Memory::RefreshTLB()
{
	VMMDLL_ConfigSet(this->vHandle, VMMDLL_OPT_REFRESH_FREQ_TLB, NULL);
}

static uint32_t g_LastPrintedPid = 0;	// 按 PID 去重打印，避免轮询刷屏 / Dedup output by PID to avoid polling spam

void Memory::RefreshAll()
{
	// 未命中时清除已打印记录，下次命中重新打印 / Clear the printed record so it prints again on the next hit
	g_LastPrintedPid = 0;
	VMMDLL_ConfigSet(this->vHandle, VMMDLL_OPT_REFRESH_ALL, NULL);
}

bool Memory::Init(std::string process_name, bool memMap, bool debug)
{
	if (!DMA_INITIALIZED)
	{
		(void)LOG("inizializing...\n");
		// 禁用自动刷新参数 / Disable auto-refresh flag
		LPSTR args[] = {(LPSTR)"", (LPSTR)"-device", (LPSTR)"fpga", (LPSTR)"-norefresh", (LPSTR)"", (LPSTR)"", (LPSTR)""};
		DWORD argc = 4;
		if (debug)
		{
			args[argc++] = (LPSTR)"-v";
			args[argc++] = (LPSTR)"-printf";
		}

		if (memMap)
		{
			(void)LOG("dumping memory map to file...\n");
			if (!this->DumpMemoryMap(debug))
			{
				(void)LOG("[!] ERROR: Could not dump memory map!\n");
				(void)LOG("Defaulting to no memory map!\n");
			}
			else
			{
				(void)LOG("Dumped memory map!\n");
				auto temp_path = std::filesystem::temp_directory_path();
				auto path = (temp_path.string() + "\\mmap.txt");

				// 将内存映射加入参数并递增参数计数 / Append the memory map to arguments and bump arg count
				args[argc++] = (LPSTR)"-memmap";
				args[argc++] = (LPSTR)path.c_str();
			}
		}
		this->vHandle = VMMDLL_Initialize(argc, args);
		if (!this->vHandle)
		{
			(void)LOG("[!] Initialization failed! Is the DMA in use or disconnected?\n");
			return false;
		}

		ULONG64 FPGA_ID, DEVICE_ID;

		VMMDLL_ConfigGet(this->vHandle, LC_OPT_FPGA_FPGA_ID, &FPGA_ID);
		VMMDLL_ConfigGet(this->vHandle, LC_OPT_FPGA_DEVICE_ID, &DEVICE_ID);

		(void)LOG("FPGA ID: %llu\n", FPGA_ID);
		(void)LOG("DEVICE ID: %llu\n", DEVICE_ID);
		(void)LOG("success!\n");

		if (!this->SetFPGA())
		{
			(void)LOG("[!] Could not set FPGA!\n");
			VMMDLL_Close(this->vHandle);
			return false;
		}

		DMA_INITIALIZED = TRUE;
	}
	else
		(void)LOG("DMA already initialized!\n");
	return true;
}

ULONG64 Memory::GetHookModuleBase()
{
	return VMMDLL_ProcessGetModuleBaseU(this->vHandle, GameData.PID, (LPSTR)"XINPUT1_3.dll");
}

DWORD Memory::GetDiscoveryPID()
{
	std::string process_name = "TslGame.exe";
	PVMMDLL_PROCESS_INFORMATION process_info = NULL;
	DWORD total_processes = 0;
	std::vector<int> list = { };
	bool result = VMMDLL_ProcessGetInformationAll(this->vHandle, &process_info, &total_processes);
	DWORD PID = 0;
	
	for (size_t i = 0; i < total_processes; i++)
	{
		auto process = process_info[i];
		if (strstr(process.szNameLong, process_name.c_str()))
		{
			this->current_process.PID = process.dwPID;
			this->current_process.base_address = GetBaseDaddy(process_name);
			this->current_process.base_size = GetBaseSize(process_name);
			this->current_process.process_name = process_name;

			uint64_t UWorld = mem.Read<uint64_t>(this->current_process.base_address);
			if (UWorld > 0)
			{
				GameData.GameBase = this->current_process.base_address;
				GameData.GameSize = this->current_process.base_size;
				GameData.PID = this->current_process.PID;
				PID = this->current_process.PID;
				PROCESS_INITIALIZED = true;
				break;
			}
		}
	}

	return PID;
}

DWORD Memory::GetTslGamePID()
{
	std::string process_name = "TslGame.exe";
	auto pid_list = GetPidListFromName(process_name);
	std::string DiagSum;
	for (auto pid : pid_list)
	{
		// 进程启动初期模块枚举可能为空，此时裸 RVA 读取必然失败 / Module enumeration can be empty early on, so raw RVA reads fail
		const uint64_t CandBase = GetBaseDaddy(process_name, pid);
		if (!CandBase)
		{
			DiagSum += "[" + std::to_string(pid) + ":nobase]";
			continue;
		}

		const uint64_t RawUw = Read<uint64_t>(CandBase + GameData.Offset["UWorld"], pid);
		if (!RawUw)
		{
			DiagSum += "[" + std::to_string(pid) + ":raw=0]";
			continue;
		}

		// 解密前须同时更新 GameBase 与候选 PID：stub 由 GameBase 推导，读取使用 PID / Before decryption, update both GameBase and PID: stub derives from GameBase, read uses PID
		const bool BaseChanged = (GameData.GameBase != CandBase);
		GameData.GameBase = CandBase;
		this->current_process.PID = pid;
		if (BaseChanged)
			Decrypt::DestroyXe();

		// 密文非零只是必要条件；未换入页返回 PTE 类内容，需校验 UWorld 在堆区且 vtable 合法 / Nonzero ciphertext is necessary but not enough: swapped-out pages return PTE-like data; verify UWorld in heap with a valid vtable
		const uint64_t UWorld = Decrypt::Ptr(RawUw);
		if (!UWorld)
		{
			char Buf[160];
			std::snprintf(Buf, sizeof(Buf), ":dec=0(rawUw=0x%llX xe=%d)", static_cast<unsigned long long>(RawUw), Decrypt::Ready() ? 1 : 0);
			DiagSum += "[" + std::to_string(pid) + Buf + "]";
			continue;
		}

		{
			this->current_process.PID = pid;
			this->current_process.base_address = CandBase;
			this->current_process.base_size = GetBaseSize(process_name);
			this->current_process.process_name = process_name;

			GameData.GameBase = this->current_process.base_address;
			GameData.GameSize = this->current_process.base_size;
			GameData.PID = this->current_process.PID;
			PROCESS_INITIALIZED = true;

			// PID 与 GameSize 就绪后复核解密结果：UWorld 须带模块内 vtable，否则判本次识别失败 / Verify decryption once PID and GameSize are ready: UWorld needs an in-module vtable, else treat detection as failed
			if (!Decrypt::Verify())
			{
				char VBuf[96];
				std::snprintf(VBuf, sizeof(VBuf), ":verify=0(rawUw=0x%llX,ptr=0x%llX)", static_cast<unsigned long long>(RawUw), static_cast<unsigned long long>(UWorld));
				DiagSum += "[" + std::to_string(pid) + VBuf + "]";
				GameData.GameBase = 0;
				GameData.GameSize = 0;
				GameData.PID = 0;
				PROCESS_INITIALIZED = false;
				continue;
			}

			// 按 PID 去重打印，避免周期轮询刷满控制台 / Dedup output by PID to keep the periodic poll from flooding the console
			if (g_LastPrintedPid == static_cast<uint32_t>(pid))
				return pid;

			ULONG64 CR3 = 0;
			ULONG64 CR3User = 0;
			PVMMDLL_PROCESS_INFORMATION Info = NULL;
			DWORD InfoCount = 0;
			if (VMMDLL_ProcessGetInformationAll(this->vHandle, &Info, &InfoCount))
			{
				for (DWORD i = 0; i < InfoCount; i++)
				{
					if (Info[i].dwPID != static_cast<DWORD>(pid))
						continue;
					CR3 = Info[i].paDTB;
					CR3User = Info[i].paDTB_UserOpt;
					break;
				}
				VMMDLL_MemFree(Info);
			}

			std::printf("\n");
			std::printf("================ GAME FOUND ================\n");
			std::printf("GamePID : %d\n", static_cast<int>(pid));
			std::printf("CR3     : 0x%llX\n", static_cast<unsigned long long>(CR3));
			std::printf("CR3User : 0x%llX\n", static_cast<unsigned long long>(CR3User));
			std::printf("Base    : 0x%llX\n", static_cast<unsigned long long>(this->current_process.base_address));
			std::printf("Size    : 0x%llX\n", static_cast<unsigned long long>(this->current_process.base_size));
			std::printf("UWorld  : 0x%llX\n", static_cast<unsigned long long>(UWorld));
			std::printf("===========================================\n\n");
			std::fflush(stdout);

			g_LastPrintedPid = static_cast<uint32_t>(pid);
			return pid;
		}
	}
	if (pid_list.empty())
		DiagSum = "[nopid]";
	else if (DiagSum.empty())
		DiagSum = "[empty-summary]";
	{
		static std::string LastSum;
		static unsigned long long LastTick = 0;
		const unsigned long long T = static_cast<unsigned long long>(GetTickCount64());
		if (DiagSum != LastSum || T - LastTick >= 10000ull)
		{
			LastSum = DiagSum;
			LastTick = T;
			Diag::Line("t=%llu GetTslGamePID=0 %s", T, DiagSum.c_str());
		}
	}
	return 0;
}

DWORD Memory::GetPidFromName(std::string process_name)
{
	DWORD pid = 0;
	VMMDLL_PidGetFromName(this->vHandle, (LPSTR)process_name.c_str(), &pid);
	return pid;
}

std::vector<int> Memory::GetPidListFromName(std::string name)
{
	PVMMDLL_PROCESS_INFORMATION process_info = NULL;
	DWORD total_processes = 0;
	std::vector<int> list = { };
	bool result = VMMDLL_ProcessGetInformationAll(this->vHandle, &process_info, &total_processes);

	if (!result || process_info == NULL)
	{
		(void)LOG("[!] Failed to get process list\n");
		return list;
	}

	// 名称匹配不区分大小写，szName 或 szNameLong 任一命中即可；仅靠 szNameLong 可能漏匹配 / Match case-insensitively against either szName or szNameLong; szNameLong alone can miss
	std::string Want = name;
	std::transform(Want.begin(), Want.end(), Want.begin(),
		[](unsigned char c) { return static_cast<char>(std::tolower(c)); });

	for (size_t i = 0; i < total_processes; i++)
	{
		auto& process = process_info[i];

		auto Hit = [&Want](const char* Raw) -> bool {
			if (Raw == nullptr || Raw[0] == '\0')
				return false;
			std::string s(Raw);
			std::transform(s.begin(), s.end(), s.begin(),
				[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return s.find(Want) != std::string::npos;
		};

		if (Hit(process.szNameLong) || Hit(process.szName))
			list.push_back(process.dwPID);
	}

	VMMDLL_MemFree(process_info);

	return list;
}

std::vector<std::string> Memory::GetModuleList(std::string process_name)
{
	std::vector<std::string> list = { };
	PVMMDLL_MAP_MODULE module_info;
	auto bResult = VMMDLL_Map_GetModuleU(this->vHandle, this->current_process.PID, &module_info, VMMDLL_MODULE_FLAG_NORMAL);
	if (!bResult)
	{
		(void)LOG("[!] Failed to get module list\n");
		return list;
	}

	for (size_t i = 0; i < module_info->cMap; i++)
	{
		auto module = module_info->pMap[i];
		list.push_back(module.uszText);
	}

	return list;
}

VMMDLL_PROCESS_INFORMATION Memory::GetProcessInformation()
{
	VMMDLL_PROCESS_INFORMATION info;
	SIZE_T process_information = sizeof(VMMDLL_PROCESS_INFORMATION);
	ZeroMemory(&info, sizeof(VMMDLL_PROCESS_INFORMATION));
	info.magic = VMMDLL_PROCESS_INFORMATION_MAGIC;
	info.wVersion = VMMDLL_PROCESS_INFORMATION_VERSION;

	bool result = VMMDLL_ProcessGetInformation(this->vHandle, this->current_process.PID, &info, &process_information);
	if (result)
	{
		(void)LOG("[+] Found process information\n");
		return info;
	}
	(void)LOG("[!] Failed to find process information\n");
	return { };
}

PEB Memory::GetProcessPeb()
{
	auto info = GetProcessInformation();
	if (info.win.vaPEB)
	{
		(void)LOG("[+] Found process PEB ptr at 0x%llX\n", (unsigned long long)info.win.vaPEB);
		return Read<PEB>(info.win.vaPEB);
	}
	(void)LOG("[!] Failed to find the processes PEB\n");
	return { };
}

size_t Memory::GetBaseDaddy(std::string module_name)
{
	return GetBaseDaddy(module_name, this->current_process.PID);
}

size_t Memory::GetBaseDaddy(std::string module_name, int pid)
{
	if (pid == 0)
		return 0;

	// 优先 VMMDLL 模块表：速度快，但依赖内部缓存，刚连接时可能为空 / Prefer the VMMDLL module map: fast but cached, may be empty right after connect
	std::wstring str(module_name.begin(), module_name.end());

	PVMMDLL_MAP_MODULEENTRY module_info = nullptr;
	if (VMMDLL_Map_GetModuleFromNameW(this->vHandle, pid, (LPWSTR)str.c_str(), &module_info, VMMDLL_MODULE_FLAG_NORMAL) && module_info)
	{
		const size_t Base = static_cast<size_t>(module_info->vaBase);
		VMMDLL_MemFree(module_info);
		if (Base != 0)
			return Base;
	}

	// 退路：从 PEB 模块链表取基址，不依赖模块缓存，枚举为空时仍可工作 / Fallback: walk the PEB module list for the base, independent of module cache
	PVMMDLL_PROCESS_INFORMATION pInfo = nullptr;
	DWORD Count = 0;
	if (!VMMDLL_ProcessGetInformationAll(this->vHandle, &pInfo, &Count) || pInfo == nullptr)
		return 0;

	size_t Base = 0;
	for (DWORD i = 0; i < Count; ++i)
	{
		if (pInfo[i].dwPID != static_cast<DWORD>(pid))
			continue;

		const uint64_t Peb = pInfo[i].win.vaPEB ? pInfo[i].win.vaPEB : pInfo[i].win.vaPEB32;
		if (Peb)
			Base = WalkLdrForBase(pid, Peb, module_name);
		break;
	}
	VMMDLL_MemFree(pInfo);

	return Base;
}

// 按名称在 PEB->Ldr 加载顺序链表查找模块基址，偏移相对 ListEntry 计算 / Find module base by name in the PEB->Ldr load-order list; offsets are relative to ListEntry
size_t Memory::WalkLdrForBase(int pid, uint64_t Peb, const std::string& ModuleName)
{
	const bool Is64 = (Peb > 0xFFFFFFFFull);

	// PEB->Ldr 偏移：x64 +0x18，x86 +0x0C / PEB->Ldr offset: x64 +0x18, x86 +0x0C
	const uint64_t Ldr = Read<uint64_t>(Peb + (Is64 ? 0x18 : 0x0C), pid);
	if (Ldr == 0)
		return 0;

	// InLoadOrderLinks 偏移：x64 +0x10，x86 +0x0C / InLoadOrderLinks offset: x64 +0x10, x86 +0x0C
	const uint64_t Head = Ldr + (Is64 ? 0x10 : 0x0C);

	// 相对 ListEntry 的字段偏移 / Field offsets relative to ListEntry
	const uint64_t OffDllBase = Is64 ? 0x30 : 0x18;
	const uint64_t OffBaseDllName = Is64 ? 0x58 : 0x2C;
	const int MaxEntries = 512;		// 条目上限，链表异常时防止死循环 / Entry cap to avoid infinite loops on a corrupted list

	uint64_t Entry = Read<uint64_t>(Head, pid);
	if (Entry == 0)
		return 0;

	for (int Guard = 0; Guard < MaxEntries; ++Guard)
	{
		if (Entry == 0 || Entry == Head)
			break;

		const uint64_t DllBase = Read<uint64_t>(Entry + OffDllBase, pid);

		// UNICODE_STRING 布局：Length(2) MaximumLength(2) 填充(4) Buffer(8 或 4) / UNICODE_STRING layout: Length(2) MaximumLength(2) pad(4) Buffer(8 or 4)
		uint8_t Us[16] = {};
		if (Read(Entry + OffBaseDllName, Us, Is64 ? 16 : 12, pid))
		{
			uint16_t Len = 0;
			std::memcpy(&Len, Us + 0, 2);

			uint64_t NameBuf = 0;
			if (Is64)
				std::memcpy(&NameBuf, Us + 8, 8);
			else
			{
				uint32_t B32 = 0;
				std::memcpy(&B32, Us + 4, 4);
				NameBuf = B32;
			}

			if (Len > 0 && Len < 512 && NameBuf != 0)
			{
				wchar_t Buf[260] = {};
				const uint16_t MaxCopy = static_cast<uint16_t>(sizeof(Buf) - sizeof(wchar_t));
				const uint16_t Copy = (Len < MaxCopy) ? Len : MaxCopy;

				if (Read(NameBuf, Buf, Copy, pid))
				{
					std::wstring Full(Buf, Copy / sizeof(wchar_t));
					std::wstring Want(ModuleName.begin(), ModuleName.end());

					// 仅比较文件名，忽略目录路径 / Compare file name only, ignore directory path
					const size_t Slash = Full.find_last_of(L"\\/");
					const std::wstring Leaf = (Slash == std::wstring::npos) ? Full : Full.substr(Slash + 1);

					if (_wcsicmp(Leaf.c_str(), Want.c_str()) == 0 && DllBase != 0)
						return static_cast<size_t>(DllBase);
				}
			}
		}

		Entry = Read<uint64_t>(Entry, pid);		// 链表后继 Flink / List forward link
	}

	return 0;
}

size_t Memory::GetBaseSize(std::string module_name)
{
	std::wstring str(module_name.begin(), module_name.end());

	PVMMDLL_MAP_MODULEENTRY module_info;
	auto bResult = VMMDLL_Map_GetModuleFromNameW(this->vHandle, this->current_process.PID, (LPWSTR)str.c_str(), &module_info, VMMDLL_MODULE_FLAG_NORMAL);
	if (bResult)
	{
		return module_info->cbImageSize;
	}
	return 0;
}

uintptr_t Memory::GetExportTableAddress(std::string import, std::string process, std::string module)
{
	PVMMDLL_MAP_EAT eat_map = NULL;
	PVMMDLL_MAP_EATENTRY export_entry;
	bool result = VMMDLL_Map_GetEATU(mem.vHandle, mem.GetPidFromName(process) , (LPSTR)module.c_str(), &eat_map);
	if (!result)
	{
		(void)LOG("[!] Failed to get Export Table\n");
		return 0;
	}
	if (eat_map->dwVersion != VMMDLL_MAP_EAT_VERSION)
	{
		VMMDLL_MemFree(eat_map);
		eat_map = NULL;
		(void)LOG("[!] Invalid VMM Map Version\n");
		return 0;
	}

	uintptr_t addr = 0;
	for (DWORD i = 0; i < eat_map->cMap; i++)
	{
		export_entry = eat_map->pMap + i;
		if (strcmp(export_entry->uszFunction, import.c_str()) == 0)
		{
			addr = export_entry->vaFunction;
			break;
		}
	}

	VMMDLL_MemFree(eat_map);
	eat_map = NULL;

	return addr;
}

uintptr_t Memory::GetImportTableAddress(std::string import, std::string process, std::string module)
{
	PVMMDLL_MAP_IAT iat_map = NULL;
	PVMMDLL_MAP_IATENTRY import_entry;
	bool result = VMMDLL_Map_GetIATU(mem.vHandle, mem.GetPidFromName(process) , (LPSTR)module.c_str(), &iat_map);
	if (!result)
	{
		(void)LOG("[!] Failed to get Import Table\n");
		return 0;
	}

	if (iat_map->dwVersion != VMMDLL_MAP_IAT_VERSION)
	{
		VMMDLL_MemFree(iat_map);
		iat_map = NULL;
		(void)LOG("[!] Invalid VMM Map Version\n");
		return 0;
	}

	uintptr_t addr = 0;
	for (DWORD i = 0; i < iat_map->cMap; i++)
	{
		import_entry = iat_map->pMap + i;
		if (strcmp(import_entry->uszFunction, import.c_str()) == 0)
		{
			addr = import_entry->vaFunction;
			break;
		}
	}

	VMMDLL_MemFree(iat_map);
	iat_map = NULL;

	return addr;
}

uint64_t cbSize = 0x80000;
// VfsFileListU 的文件列表回调 / File-list callback for VfsFileListU
VOID cbAddFile(_Inout_ HANDLE h, _In_ LPSTR uszName, _In_ ULONG64 cb, _In_opt_ PVMMDLL_VFS_FILELIST_EXINFO pExInfo)
{
	if (strcmp(uszName, "dtb.txt") == 0)
		cbSize = cb;
}

struct Info
{
	uint32_t index;
	uint32_t process_id;
	uint64_t dtb;
	uint64_t kernelAddr;
	std::string name;
};

bool Memory::FixCr3()
{
	PVMMDLL_MAP_MODULEENTRY module_entry;
	bool result = VMMDLL_Map_GetModuleFromNameU(this->vHandle, this->current_process.PID, (LPSTR)this->current_process.process_name.c_str(), &module_entry, NULL);
	if (result)
		return true; // 模块已存在，无需修补 / Module already present, no patch needed

	if (!VMMDLL_InitializePlugins(this->vHandle))
	{
		(void)LOG("[-] Failed VMMDLL_InitializePlugins call\n");
		return false;
	}

	// 等待插件初始化完成，避免提前读文件 / Wait for plugin init to finish before reading files
	std::this_thread::sleep_for(std::chrono::milliseconds(500));

	while (true)
	{
		BYTE bytes[4] = {0};
		DWORD i = 0;
		auto nt = VMMDLL_VfsReadW(this->vHandle, (LPWSTR)L"\\misc\\procinfo\\progress_percent.txt", bytes, 3, &i, 0);
		if (nt == VMMDLL_STATUS_SUCCESS && atoi((LPSTR)bytes) == 100)
			break;

		std::this_thread::sleep_for(std::chrono::milliseconds(100));
	}

	VMMDLL_VFS_FILELIST2 VfsFileList;
	VfsFileList.dwVersion = VMMDLL_VFS_FILELIST_VERSION;
	VfsFileList.h = 0;
	VfsFileList.pfnAddDirectory = 0;
	VfsFileList.pfnAddFile = cbAddFile; // 回调记录 dtb.txt 大小 / Callback records the dtb.txt size

	result = VMMDLL_VfsListU(this->vHandle, (LPSTR)"\\misc\\procinfo\\", &VfsFileList);
	if (!result)
		return false;

	// 读取并解析 dtb.txt 内容 / Read and parse the dtb.txt content
	const size_t buffer_size = cbSize;
	std::unique_ptr<BYTE[]> bytes(new BYTE[buffer_size]);
	DWORD j = 0;
	auto nt = VMMDLL_VfsReadW(this->vHandle, (LPWSTR)L"\\misc\\procinfo\\dtb.txt", bytes.get(), static_cast<DWORD>(buffer_size - 1), &j, 0);
	if (nt != VMMDLL_STATUS_SUCCESS)
		return false;

	std::vector<uint64_t> possible_dtbs;
	std::string lines(reinterpret_cast<char*>(bytes.get()));
	std::istringstream iss(lines);
	std::string line;

	while (std::getline(iss, line))
	{
		Info info = { };

		std::istringstream info_ss(line);
		if (info_ss >> std::hex >> info.index >> std::dec >> info.process_id >> std::hex >> info.dtb >> info.kernelAddr >> info.name)
		{
			if (info.process_id == 0) // PID 为 0 的条目作为候选 DTB / Entries with PID 0 are candidate DTBs
				possible_dtbs.push_back(info.dtb);
			if (this->current_process.process_name.find(info.name) != std::string::npos)
				possible_dtbs.push_back(info.dtb);
		}
	}

	// 依次尝试候选 DTB，直到定位正确的进程页表 / Try candidate DTBs in order until the correct process table is found
	for (size_t i = 0; i < possible_dtbs.size(); i++)
	{
		auto dtb = possible_dtbs[i];
		VMMDLL_ConfigSet(this->vHandle, VMMDLL_OPT_PROCESS_DTB | this->current_process.PID, dtb);
		result = VMMDLL_Map_GetModuleFromNameU(this->vHandle, this->current_process.PID, (LPSTR)this->current_process.process_name.c_str(), &module_entry, NULL);
		if (result)
		{
			(void)LOG("[+] Patched DTB\n");
			return true;
		}
	}

	(void)LOG("[-] Failed to patch module\n");
	return false;
}

bool Memory::DumpMemory(uintptr_t address, std::string path)
{
	(void)LOG("[!] Memory dumping currently does not rebuild the IAT table, imports will be missing from the dump.\n");
	IMAGE_DOS_HEADER dos;
	Read(address, &dos, sizeof(IMAGE_DOS_HEADER));

	// 检查内存是否为 PE 映像 / Check whether memory holds a PE image
	if (dos.e_magic != 0x5A4D) // 校验 MZ 头 / Verify MZ signature
	{
		(void)LOG("[-] Invalid PE Header\n");
		return false;
	}

	IMAGE_NT_HEADERS64 nt;
	Read(address + dos.e_lfanew, &nt, sizeof(IMAGE_NT_HEADERS64));

	// NT 头完整性校验 / Validate NT headers
	if (nt.Signature != IMAGE_NT_SIGNATURE || nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC)
	{
		(void)LOG("[-] Failed signature check\n");
		return false;
	}
	// 镜像大小运行期不变，声明为常量 / Image size never changes, so keep it const
	const size_t targetSize = nt.OptionalHeader.SizeOfImage;
	// 用指针持有缓冲区，避免栈上分配过大 / Hold the buffer via pointer to avoid a large stack allocation
	auto target = std::unique_ptr<uint8_t[]>(new uint8_t[targetSize]);

	// 读取模块全部内存 / Read the module's entire memory image
	Read(address, target.get(), static_cast<DWORD>(targetSize));
	auto ntHeader = (PIMAGE_NT_HEADERS64)(target.get() + dos.e_lfanew);
	auto sections = (PIMAGE_SECTION_HEADER)(target.get() + dos.e_lfanew + FIELD_OFFSET(IMAGE_NT_HEADERS, OptionalHeader) + nt.FileHeader.SizeOfOptionalHeader);

	for (size_t i = 0; i < nt.FileHeader.NumberOfSections; i++)
	{
		auto section = sections[i];

		// 将文件偏移改写为虚拟地址 / Rewrite file offsets to virtual addresses
		(void)LOG("[!] Rewriting file offsets at 0x%X size 0x%X\n", (unsigned)section.VirtualAddress, (unsigned)section.Misc.VirtualSize);
		// 将基址重定位指向 .reloc 段 / Point base relocations at the .reloc section
		if (!memcmp(section.Name, ".reloc\0\0", 8))
		{
			(void)LOG("[!] Rewriting base relocations at 0x%X size 0x%X to .reloc section\n", (unsigned)section.VirtualAddress, (unsigned)section.Misc.VirtualSize);
			ntHeader->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC] = {
				section.VirtualAddress,
				section.Misc.VirtualSize,
			};
		}
	}

	// 修正文件对齐粒度 / Fix file alignment granularity
	ntHeader->OptionalHeader.FileAlignment = 0x200;

	// 枚举进程所用模块（当前未启用） / Enumerate modules used by the process (currently disabled)



	// 导入表重建流程（当前未启用） / Import table rebuild flow (currently disabled)




	// 将转储内容写入文件 / Write the dumped image to file
	bool result = false;
	const auto DumpedFile = CreateFileW(std::wstring(path.begin(), path.end()).c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_COMPRESSED, NULL);
	if (DumpedFile != INVALID_HANDLE_VALUE)
	{
		if (!WriteFile(DumpedFile, target.get(), static_cast<DWORD>(targetSize), NULL, NULL))
		{
			(void)LOG("[!] Failed writing file: %i\n", GetLastError());
		}
		else
		{
			(void)LOG("[+] Successfully dumped memory at %s\n", path.c_str());
			result = true;
		}
		CloseHandle(DumpedFile);
	}
	else
	{
		(void)LOG("[!] Failed creating file: %i\n", GetLastError());
	}
	return result;
}

static const char* hexdigits =
	"\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000"
	"\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000"
	"\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000"
	"\000\001\002\003\004\005\006\007\010\011\000\000\000\000\000\000"
	"\000\012\013\014\015\016\017\000\000\000\000\000\000\000\000\000"
	"\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000"
	"\000\012\013\014\015\016\017\000\000\000\000\000\000\000\000\000"
	"\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000"
	"\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000"
	"\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000"
	"\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000"
	"\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000"
	"\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000"
	"\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000"
	"\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000"
	"\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000";

static uint8_t GetByte(const char* hex)
{
	return (uint8_t)((hexdigits[hex[0]] << 4) | (hexdigits[hex[1]]));
}

uint64_t Memory::FindSignature(const char* signature, uint64_t range_start, uint64_t range_end, int PID)
{
	if (!signature || signature[0] == '\0' || range_start >= range_end)
		return 0;

	if (PID == 0)
		PID = this->current_process.PID;

	std::vector<uint8_t> buffer(range_end - range_start);
	if (!VMMDLL_MemReadEx(this->vHandle, PID, range_start, buffer.data(), static_cast<DWORD>(buffer.size()), 0, VMMDLL_FLAG_NOCACHE | VMMDLL_FLAG_NOPAGING_IO))
		return 0;

	const char* pat = signature;
	uint64_t first_match = 0;
	for (uint64_t i = range_start; i < range_end; i++)
	{
		if (*pat == '?' || buffer[i - range_start] == GetByte(pat))
		{
			if (!first_match)
				first_match = i;

			if (!pat[2])
				break;

			pat += (*pat == '?') ? 2 : 3;
		}
		else
		{
			pat = signature;
			first_match = 0;
		}
	}

	return first_match;
}

ULONG64 Memory::PatternScan(const char* pattern, const std::string& mask, bool returnCSOffset)
{
	// 缓存仅按模式指针去重，未区分 RVA 偏移结果；当前无两种结果并存的场景 / Cache keys on pattern pointer only, ignoring RVA-flag variants; no case needs both
	static std::unordered_map<const char*, uint64_t> patternMap{};

	static std::vector<IMAGE_SECTION_HEADER> sectionHeaders;
	static char* textBuff = nullptr;
	static bool init = false;
	static DWORD virtualSize = 0;
	static uint64_t vaStart = 0;

	auto CheckMask = [](const char* Base, const char* Pattern, const char* Mask) {
		for (; *Mask; ++Base, ++Pattern, ++Mask) {
			if (*Mask == 'x' && *Base != *Pattern) {
				return false;
			}
		}
		return true;
	};

	if (patternMap.contains(pattern))
		return patternMap[pattern];

	if (!init)
	{
		init = true;

		static IMAGE_DOS_HEADER dosHeader;
		static IMAGE_NT_HEADERS ntHeaders;

		dosHeader = mem.Read<IMAGE_DOS_HEADER>(GameData.GameBase);

		if (dosHeader.e_magic != IMAGE_DOS_SIGNATURE)
			throw std::runtime_error("dosHeader.e_magic invalid!");

		ntHeaders = mem.Read<IMAGE_NT_HEADERS>(GameData.GameBase + dosHeader.e_lfanew);

		if (ntHeaders.Signature != IMAGE_NT_SIGNATURE)
			throw std::runtime_error("ntHeaders.Signature invalid!");

		const DWORD sectionHeadersSize = ntHeaders.FileHeader.NumberOfSections * sizeof(IMAGE_SECTION_HEADER);
		sectionHeaders.resize(ntHeaders.FileHeader.NumberOfSections);

		mem.Read(GameData.GameBase + dosHeader.e_lfanew + sizeof(DWORD) + sizeof(IMAGE_FILE_HEADER), sectionHeaders.data(), sectionHeadersSize);


		for (const auto& section : sectionHeaders) {
			std::string sectionName(reinterpret_cast<const char*>(section.Name));
			if (sectionName == ".text") {
				textBuff = static_cast<char*>(calloc(section.Misc.VirtualSize, 1));
				mem.Read(GameData.GameBase + section.VirtualAddress, textBuff, section.Misc.VirtualSize);
				virtualSize = section.Misc.VirtualSize;
				vaStart = GameData.GameBase + section.VirtualAddress;
			}
		}
	}


	const int length = static_cast<int>(virtualSize - mask.length());

	for (int i = 0; i <= length; ++i)
	{
		char* addr = &textBuff[i];

		if (!CheckMask(addr, pattern, mask.c_str()))
			continue;

		const uint64_t uAddr = reinterpret_cast<uint64_t>(addr);

		if (returnCSOffset)
		{
			const auto res = vaStart + i + *reinterpret_cast<int*>(uAddr + 3) + 7;
			patternMap.insert(std::pair(pattern, res));
			return res;
		}

		const auto res = vaStart + i;
		patternMap.insert(std::pair(pattern, res));
		return res;
	}
	return 0;
}

bool Memory::Write(uintptr_t address, void* buffer, size_t size) const
{
	if (!VMMDLL_MemWrite(this->vHandle, this->current_process.PID, address, (PBYTE)buffer, static_cast<DWORD>(size)))
	{
		(void)LOG("[!] Failed to write Memory at 0x%llX\n", (unsigned long long)address);
		return false;
	}
	return true;
}

bool Memory::Write(uintptr_t address, void* buffer, size_t size, int pid) const
{
	if (!VMMDLL_MemWrite(this->vHandle, pid, address, (PBYTE)buffer, static_cast<DWORD>(size)))
	{
		(void)LOG("[!] Failed to write Memory at 0x%llX\n", (unsigned long long)address);
		return false;
	}
	return true;
}

bool Memory::Read(uintptr_t address, void* buffer, DWORD size) const
{
	if (!VMMDLL_MemReadEx(this->vHandle, this->current_process.PID, address, (PBYTE)buffer, (DWORD)size, NULL, VMMDLL_FLAG_NOCACHE | VMMDLL_FLAG_NOPAGING_IO))
	{
		(void)LOG("[!] Failed to read Memory at 0x%llX\n", (unsigned long long)address);
		return false;
	}
	return true;
}

bool Memory::Read(uintptr_t address, void* buffer, DWORD size, int pid) const
{
	if (!VMMDLL_MemReadEx(this->vHandle, pid, address, (PBYTE)buffer, size, NULL, VMMDLL_FLAG_NOCACHE | VMMDLL_FLAG_NOPAGING_IO))
	{
		(void)LOG("[!] Failed to read Memory at 0x%llX\n", (unsigned long long)address);
		return false;
	}
	return true;
}

VMMDLL_SCATTER_HANDLE Memory::CreateScatterHandle()
{
	VMMDLL_SCATTER_HANDLE ScatterHandle = VMMDLL_Scatter_Initialize(this->vHandle, this->current_process.PID, VMMDLL_FLAG_NOCACHE | VMMDLL_FLAG_NOPAGING_IO);
	if (!ScatterHandle)
		(void)LOG("[!] Failed to create scatter handle\n");
	return ScatterHandle;
}

VMMDLL_SCATTER_HANDLE Memory::CreateScatterHandle(int pid)
{
	VMMDLL_SCATTER_HANDLE ScatterHandle = VMMDLL_Scatter_Initialize(this->vHandle, pid, VMMDLL_FLAG_NOCACHE | VMMDLL_FLAG_NOPAGING_IO);
	if (!ScatterHandle)
		(void)LOG("[!] Failed to create scatter handle\n");
	return ScatterHandle;
}

void Memory::CloseScatterHandle(VMMDLL_SCATTER_HANDLE handle)
{
	VMMDLL_Scatter_CloseHandle(handle);
}

void Memory::AddScatterReadRequest(VMMDLL_SCATTER_HANDLE handle, uint64_t address, void* buffer, size_t size)
{
	DWORD memoryPrepared = NULL;
	if (!VMMDLL_Scatter_PrepareEx(handle, address, static_cast<DWORD>(size), (PBYTE)buffer, &memoryPrepared))
	{
		(void)LOG("[!] Failed to prepare scatter read at 0x%llX\n", (unsigned long long)address);
	}
}

void Memory::AddScatterWriteRequest(VMMDLL_SCATTER_HANDLE handle, uint64_t address, void* buffer, size_t size)
{
	if (!VMMDLL_Scatter_PrepareWrite(handle, address, (PBYTE)buffer, static_cast<DWORD>(size)))
	{
		(void)LOG("[!] Failed to prepare scatter write at 0x%llX\n", (unsigned long long)address);
	}
}

void Memory::ExecuteReadScatter(VMMDLL_SCATTER_HANDLE handle, int pid)
{
	if (pid == 0)
		pid = this->current_process.PID;

	if (!VMMDLL_Scatter_ExecuteRead(handle))
	{
	}
	// 使用后清理 scatter 句柄 / Clear the scatter handle after use
	if (!VMMDLL_Scatter_Clear(handle, pid, VMMDLL_FLAG_NOCACHE | VMMDLL_FLAG_NOPAGING_IO))
	{
	}
}

void Memory::ExecuteWriteScatter(VMMDLL_SCATTER_HANDLE handle, int pid)
{
	if (pid == 0)
		pid = this->current_process.PID;

	if (!VMMDLL_Scatter_Execute(handle))
	{
		(void)LOG("[-] Failed to Execute Scatter Read\n");
	}
	// 使用后清理 scatter 句柄 / Clear the scatter handle after use
	if (!VMMDLL_Scatter_Clear(handle, pid, NULL))
	{
		(void)LOG("[-] Failed to clear Scatter\n");
	}
}
