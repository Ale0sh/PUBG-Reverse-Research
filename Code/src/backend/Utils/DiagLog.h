#pragma once
// 诊断日志按调用开闭句柄并追加到 exe 同目录文件 / Diag log appended beside exe, handle opened and closed per call
#include <windows.h>
#include <cstdio>
#include <cstdarg>
#include <string>

namespace Diag
{
	inline void Line(const char* Fmt, ...)
	{
		char Path[MAX_PATH] = {};
		DWORD N = GetModuleFileNameA(nullptr, Path, MAX_PATH);
		if (N == 0 || N >= MAX_PATH)
			return;
		char* Slash = std::strrchr(Path, '\\');
		if (Slash) *(Slash + 1) = 0;
		const std::string Full = std::string(Path) + "SceneDiag.log";

		FILE* Fp = nullptr;
		fopen_s(&Fp, Full.c_str(), "ab");
		if (!Fp)
			return;
		va_list Ap;
		va_start(Ap, Fmt);
		std::vfprintf(Fp, Fmt, Ap);
		va_end(Ap);
		std::fputc('\n', Fp);
		std::fclose(Fp);
	}
}