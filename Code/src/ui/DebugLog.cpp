#include "DebugLog.h"
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <windows.h>

namespace
{
    std::mutex g_Mutex;
    std::deque<ui::log::Entry> g_Entries;
    std::ofstream g_File;
    uint64_t g_NextSeq = 1;
    constexpr size_t kMaxEntries = 400;

    const char* LevelTag(ui::log::Level Lvl)
    {
        switch (Lvl)
        {
        case ui::log::Level::Action: return "ACT";
        case ui::log::Level::Warn: return "WARN";
        case ui::log::Level::Error: return "ERR";
        default: return "INFO";
        }
    }

    void WriteV(ui::log::Level Lvl, const char* Fmt, va_list Args)
    {
        char Text[480];
        vsnprintf(Text, sizeof(Text), Fmt, Args);
        if (Text[0] == '\0')
            return;

        SYSTEMTIME St;
        GetLocalTime(&St);

        ui::log::Entry E;
        E.Seq = g_NextSeq++;
        E.Lvl = Lvl;
        std::snprintf(E.Time, sizeof(E.Time), "%02u:%02u:%02u", St.wHour, St.wMinute, St.wSecond);
        E.Text = Text;

        std::lock_guard<std::mutex> Lock(g_Mutex);
        g_Entries.push_back(std::move(E));
        while (g_Entries.size() > kMaxEntries)
            g_Entries.pop_front();

        if (g_File.is_open())
        {
            char Line[640];
            std::snprintf(Line, sizeof(Line), "[%04u-%02u-%02u %02u:%02u:%02u][%s] %s\r\n",
                St.wYear, St.wMonth, St.wDay, St.wHour, St.wMinute, St.wSecond, LevelTag(Lvl), Text);
            g_File.write(Line, static_cast<std::streamsize>(std::strlen(Line)));
            g_File.flush();
        }
    }
}

void ui::log::Write(Level Lvl, const char* Fmt, ...)
{
    va_list Args;
    va_start(Args, Fmt);
    WriteV(Lvl, Fmt, Args);
    va_end(Args);
}

void ui::log::Info(const char* Fmt, ...)
{
    va_list Args;
    va_start(Args, Fmt);
    WriteV(Level::Info, Fmt, Args);
    va_end(Args);
}

void ui::log::Action(const char* Fmt, ...)
{
    va_list Args;
    va_start(Args, Fmt);
    WriteV(Level::Action, Fmt, Args);
    va_end(Args);
}

void ui::log::Warn(const char* Fmt, ...)
{
    va_list Args;
    va_start(Args, Fmt);
    WriteV(Level::Warn, Fmt, Args);
    va_end(Args);
}

void ui::log::Error(const char* Fmt, ...)
{
    va_list Args;
    va_start(Args, Fmt);
    WriteV(Level::Error, Fmt, Args);
    va_end(Args);
}

std::mutex& ui::log::Mutex() { return g_Mutex; }

const std::deque<ui::log::Entry>& ui::log::Entries() { return g_Entries; }

void ui::log::InitFile(const std::wstring& Path)
{
    std::lock_guard<std::mutex> Lock(g_Mutex);
    if (g_File.is_open())
        g_File.close();
    std::error_code Ec;
    const bool Fresh = !std::filesystem::exists(Path, Ec) || std::filesystem::file_size(Path, Ec) == 0;
    g_File.open(std::filesystem::path(Path), std::ios::binary | std::ios::app);
    if (!g_File.is_open())
        return;
    if (Fresh)
        g_File.write("\xEF\xBB\xBF", 3);

    SYSTEMTIME St;
    GetLocalTime(&St);
    char Head[96];
    std::snprintf(Head, sizeof(Head), "[%04u-%02u-%02u %02u:%02u:%02u][INFO] ===== Session Start =====\r\n",
        St.wYear, St.wMonth, St.wDay, St.wHour, St.wMinute, St.wSecond);
    g_File.write(Head, static_cast<std::streamsize>(std::strlen(Head)));
    g_File.flush();
}

void ui::log::CloseFile()
{
    std::lock_guard<std::mutex> Lock(g_Mutex);
    if (g_File.is_open())
    {
        g_File.flush();
        g_File.close();
    }
}