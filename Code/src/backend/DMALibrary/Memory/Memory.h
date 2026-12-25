#pragma once
#include "../pch.h"
#include "InputManager.h"
#include "Registry.h"
#include "Shellcode.h"
#include "../nt/structs.h"

class Memory
{
private:
	struct LibModules
	{
		HMODULE VMM = nullptr;
		HMODULE FTD3XX = nullptr;
		HMODULE LEECHCORE = nullptr;
	};

	static inline LibModules modules { };

	struct CurrentProcessInformation
	{
		int PID = 0;
		size_t base_address = 0;
		size_t base_size = 0;
		std::string process_name = "";
	};

	static inline CurrentProcessInformation current_process { };

	static inline BOOLEAN DMA_INITIALIZED = FALSE;
	static inline BOOLEAN PROCESS_INITIALIZED = FALSE;
	// 将物理内存页映射转储到临时目录文件 / Dump physical memory page map to a file in the temp folder
	bool DumpMemoryMap(bool debug = false);

	// 读取 FPGA 设备信息并清理自动写寄存器 / Read FPGA device info and clear the auto-write register
	bool SetFPGA();

	// 注册表、按键、Shellcode 成员对象 / Registry, key and shellcode member objects
	c_keys key;
	c_registry registry;
	c_shellcode shellcode;


public:
	// 构造函数：加载 DMA 相关动态库 / Constructor: load the DMA-related dynamic libraries
	Memory();
	~Memory();

	// 返回注册表对象 / Return the registry object
	c_registry GetRegistry() { return registry; }

	// 返回按键对象 / Return the key object
	c_keys GetKeyboard() { return key; }

	// 返回 Shellcode 对象 / Return the shellcode object
	c_shellcode GetShellcode() { return shellcode; }

	// 初始化 DMA 连接，可选择转储内存映射 / Initialize the DMA connection, optionally dumping the memory map
	bool Init(std::string process_name, bool memMap = true, bool debug = false);

	DWORD GetTslGamePID();

	DWORD GetDiscoveryPID();

	ULONG64 GetHookModuleBase();

	// 进程信息相关接口 / Process information interfaces

	// 按进程名获取 PID / Get the PID by process name
	DWORD GetPidFromName(std::string process_name);

	// 按进程名获取全部 PID 列表 / Get all PIDs matching the process name
	std::vector<int> GetPidListFromName(std::string process_name);

	// 获取进程模块名列表 / Get the process module name list
	std::vector<std::string> GetModuleList(std::string process_name);

	// 获取进程信息结构 / Get the process information structure
	VMMDLL_PROCESS_INFORMATION GetProcessInformation();

	// 获取进程 PEB / Get the process PEB
	PEB GetProcessPeb();

	// 获取指定模块基址 / Get the base address of a module
	size_t GetBaseDaddy(std::string module_name);
	size_t GetBaseDaddy(std::string module_name, int pid);

	// 模块表不可用时的退路：遍历 PEB 模块链表找基址 / Fallback when module map is unavailable: walk the PEB module list
	size_t WalkLdrForBase(int pid, uint64_t Peb, const std::string& ModuleName);

	// 获取指定模块镜像大小 / Get the image size of a module
	size_t GetBaseSize(std::string module_name);

	// 按模块导出名获取导出表地址 / Get an export address by export name within a module
	uintptr_t GetExportTableAddress(std::string import, std::string process, std::string module);

	// 按模块导入名获取导入表地址 / Get an import address by import name within a module
	uintptr_t GetImportTableAddress(std::string import, std::string process, std::string module);

	// 修正受保护进程的 DTB：遍历候选页表定位进程对应表 / Fix the protected process DTB: scan candidate page tables to locate the matching one
	bool FixCr3();

	// 转储指定 PE 头处的进程内存到文件 / Dump process memory at the given PE header to a file
	bool DumpMemory(uintptr_t address, std::string path);

	// 内存读写操作接口 / Memory read and write operations

	// 在地址范围内扫描特征码并返回匹配地址 / Scan the address range for a signature and return the match address
	uint64_t FindSignature(const char* signature, uint64_t range_start, uint64_t range_end, int PID = 0);

	ULONG64 PatternScan(const char* pattern, const std::string& mask, bool returnCSOffset = true);


	// 向进程写入指定大小缓冲区 / Write a buffer of the given size to the process
	bool Write(uintptr_t address, void* buffer, size_t size) const;
	bool Write(uintptr_t address, void* buffer, size_t size, int pid) const;

	// 按类型模板写入值 / Write a typed value via template
	template <typename T>
	void Write(void* address, T value)
	{
		Write(address, &value, sizeof(T));
	}

	template <typename T>
	void Write(uintptr_t address, T value)
	{
		Write(address, &value, sizeof(T));
	}

	void RefreshTLB();

	void RefreshAll();

	// 从进程读取指定大小缓冲区 / Read a buffer of the given size from the process
	bool Read(uintptr_t address, void* buffer, DWORD size) const;
	bool Read(uintptr_t address, void* buffer, DWORD size, int pid) const;

	// 按类型模板读取值 / Read a typed value via template
	template <typename T>
	T Read(void* address)
	{
		T buffer { };
		memset(&buffer, 0, sizeof(T));
		Read(reinterpret_cast<uint64_t>(address), reinterpret_cast<void*>(&buffer), sizeof(T));

		return buffer;
	}

	template <typename T>
	T Read(uint64_t address)
	{
		return Read<T>(reinterpret_cast<void*>(address));
	}

	// 指定 PID 按类型模板读取值 / Read a typed value via template with the given PID
	template <typename T>
	T Read(void* address, int pid)
	{
		T buffer { };
		memset(&buffer, 0, sizeof(T));
		Read(reinterpret_cast<uint64_t>(address), reinterpret_cast<void*>(&buffer), sizeof(T), pid);

		return buffer;
	}

	template <typename T>
	T Read(uint64_t address, int pid)
	{
		return Read<T>(reinterpret_cast<void*>(address), pid);
	}

	// 创建 scatter 句柄，用于批量读写请求 / Create a scatter handle for batched read/write requests
	VMMDLL_SCATTER_HANDLE CreateScatterHandle();
	VMMDLL_SCATTER_HANDLE CreateScatterHandle(int pid);

	// 关闭 scatter 句柄 / Close the scatter handle
	void CloseScatterHandle(VMMDLL_SCATTER_HANDLE handle);

	// 向句柄添加一条 scatter 读写请求 / Add one scatter read/write request to the handle
	void AddScatterReadRequest(VMMDLL_SCATTER_HANDLE handle, uint64_t address, void* buffer, size_t size);
	void AddScatterWriteRequest(VMMDLL_SCATTER_HANDLE handle, uint64_t address, void* buffer, size_t size);

	template <typename T>
	void AddScatterRead(VMMDLL_SCATTER_HANDLE handle, uint64_t address, T* buffer) {
		AddScatterReadRequest(handle, address, static_cast<void*>(buffer), sizeof(T));
	}

	template<typename T>
	void AddScatterWrite(VMMDLL_SCATTER_HANDLE handle, uint64_t address, const T& buffer) {
		AddScatterWriteRequest(handle, address, (void*)&buffer, sizeof(T));
	}

	// 执行句柄上已准备的请求，并在完成后清理 scatter / Execute prepared handle requests, then clear the scatter
	void ExecuteReadScatter(VMMDLL_SCATTER_HANDLE handle, int pid = 0);
	void ExecuteWriteScatter(VMMDLL_SCATTER_HANDLE handle, int pid = 0);

	// DMA 设备句柄 / DMA device handle
	VMM_HANDLE vHandle;
};

inline Memory mem;
