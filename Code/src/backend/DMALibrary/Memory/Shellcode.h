#pragma once
#include "../pch.h"

class c_shellcode
{
private:

public:
	c_shellcode() = default;

	~c_shellcode() = default;

	// 查找满足函数大小且具备读写执行权限的代码洞 / Find an RWX code cave large enough for the function
	uint64_t find_codecave(size_t function_size, std::string process_name, std::string module);

	// 查找目标进程中全部可用代码洞 / Find all usable code caves in the target process
	std::vector<uint64_t> find_all_codecave(size_t function_size, std::string process_name);

	// 挂钩目标函数以调用指定函数 / Hook the target function to invoke the given function
	bool call_function(void* hook, void* function, std::string process_name);

};
