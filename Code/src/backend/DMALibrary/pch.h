// 预编译头文件 / Precompiled header file

#ifndef PCH_H
#define PCH_H

// DMA 内存访问库头文件 / DMA memory access library header
#include "libs/vmmdll.h"
// 在此加入需预编译的头文件 / Add headers to pre-compile here
#include "framework.h"
#include <Windows.h>
#include <cstdio>
#include <sstream>
#include <fstream>
#include <filesystem>


#define LOG(fmt, ...) std::printf(fmt, ##__VA_ARGS__)
#define LOGW(fmt, ...) std::wprintf(fmt, ##__VA_ARGS__)


#endif // 包含防护结束 / End of include guard
