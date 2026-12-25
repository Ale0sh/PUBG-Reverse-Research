#pragma once

// 先于 <windows.h> 包含，使 winsock2 优先生效 / Include before <windows.h> so winsock2 wins
#include <winsock2.h>
#include <ws2tcpip.h>

struct ImGuiContext;
extern thread_local ImGuiContext* MediaImGuiTls;