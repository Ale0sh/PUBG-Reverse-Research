#pragma once
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>

namespace ui::log
{
    enum class Level : uint8_t
    {
        Info,   // 普通信息 / Info
        Action, // 用户操作：点击、切换、开关 / User action: click, switch, toggle
        Warn,   // 警告 / Warning
        Error,  // 错误 / Error
    };

    struct Entry
    {
        uint64_t Seq = 0;
        Level Lvl = Level::Info;
        char Time[12] = {};
        std::string Text;
    };

    void Write(Level Lvl, const char* Fmt, ...);
    void InitFile(const std::wstring& Path);
    void CloseFile();
    void Info(const char* Fmt, ...);
    void Action(const char* Fmt, ...);
    void Warn(const char* Fmt, ...);
    void Error(const char* Fmt, ...);

    // 加锁读取日志快照 / Locked log snapshot for the panel
    std::mutex& Mutex();
    const std::deque<Entry>& Entries();
}