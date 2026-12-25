#include "GameRuntime.h"

#include <windows.h>
#include <atomic>
#include <thread>

// 日志面板桥接：把后端状态同步到界面日志 / Log bridge: mirror backend state into the UI log
#include "../ui/DebugLog.h"

// 后端入口：Hack.h 带入全部模块，这里只启动 ESP 所需线程 / Backend entry: Hack.h brings in all modules; only ESP read threads start here
#include <Hack/Hack.h>

// 后端全局数据 / Backend global data
FGameData GameData;

namespace
{
    std::atomic<bool> g_Started{ false };
    std::atomic<bool> g_BackendReady{ false };
    std::atomic<int> g_ScreenW{ 1920 };
    std::atomic<int> g_ScreenH{ 1080 };
    CameraData g_SyncCamera;
    float g_SyncTimeSeconds = 0.0f;

    void QueryPrimaryMonitor(int& W, int& H)
    {
        MONITORINFO Mi = {};
        Mi.cbSize = sizeof(Mi);
        const HMONITOR Mon = MonitorFromPoint(POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
        if (GetMonitorInfoW(Mon, &Mi))
        {
            W = Mi.rcMonitor.right - Mi.rcMonitor.left;
            H = Mi.rcMonitor.bottom - Mi.rcMonitor.top;
        }
        if (W <= 0 || H <= 0)
        {
            W = GetSystemMetrics(SM_CXSCREEN);
            H = GetSystemMetrics(SM_CYSCREEN);
        }
        if (W <= 0 || H <= 0)
        {
            W = 1920;
            H = 1080;
        }
    }
}

namespace runtime
{
    void SetScreenSize(int W, int H)
    {
        if (W <= 0 || H <= 0)
            return;
        g_ScreenW.store(W, std::memory_order_relaxed);
        g_ScreenH.store(H, std::memory_order_relaxed);
        GameData.Config.Overlay.ScreenWidth = W;
        GameData.Config.Overlay.ScreenHeight = H;
    }

    void GetScreenSize(int& W, int& H)
    {
        W = g_ScreenW.load(std::memory_order_relaxed);
        H = g_ScreenH.load(std::memory_order_relaxed);
    }

    void Start()
    {
        if (g_Started.exchange(true))
            return;

        // 投影以覆盖层尺寸为中心，先对齐屏幕尺寸 / Align screen size first; projection centers on the overlay size
        int W = 0, H = 0;
        QueryPrimaryMonitor(W, H);
        SetScreenSize(W, H);

        // 无控制台窗口，日志只保留错误级 / No console: keep error-level logging only
        Utils::LogVerbose.store(false, std::memory_order_relaxed);

        // 无条件放行登录门禁 / Bypass the login gate
        GameData.Config.Window.IsLogin = true;

        // 相机不开线程，由渲染线程每帧经 SyncCamera 读取，避免跨线程撕裂 / Camera is read on the render thread via SyncCamera to avoid tearing
        GameData.Config.Overlay.UseThread = false;
        GameData.Config.Overlay.UseLastFrameCameraCache = false;

        GameData.Config.Item.Enable = true;
        GameData.Config.Vehicle.Enable = true;
        GameData.Config.Project.Enable = false;
        GameData.Config.AirDrop.Enable = true;
        GameData.Config.DeadBox.Enable = true;

        // 初始化偏移表与实体名称表，顺序与 Hack::Init 一致 / Init offset table and entity names in the same order as Hack::Init
        Offset::Init();
        EntityInit();
        Data::SetGNameLists(EntityLists);
        Data::SetGNameListsByID({});


        // DMA 初始化放在后台线程，避免卡住界面 / DMA init runs on a background thread so the UI stays responsive
        std::thread([]()
        {
            bool FailLogged = false;
            while (!mem.Init("TslGame.exe", false, false))
            {
                if (!FailLogged)
                {
                    FailLogged = true;
                    ui::log::Warn("DMA 初始化失败，3 秒后重试（检查 FT601 USB / FPGA 供电与 FTDI 驱动）");
                }
                Sleep(3000);
            }

            ui::log::Info("DMA 测试通过：后端初始化成功");
            g_BackendReady.store(true, std::memory_order_release);

            // 启动 ESP 所需读取线程；相机改由 SyncCamera 在渲染线程读取 / Start the read threads ESP needs; camera is read by SyncCamera on the render thread
            std::thread(Hack::UpdatePID).detach();
            std::thread(Hack::Update).detach();
            std::thread(Actors::Update).detach();
            std::thread(Players::Update).detach();
            // 物资、载具、空投与死亡盒 / Items, vehicles, airdrops and death boxes
            std::thread(Items::Update).detach();
            std::thread(Vehicles::Update).detach();

            // 看门狗：仅在 PID、基址、场景、玩家表有无变化时写日志 / Watchdog: log only when PID, base, scene or player presence changes
            std::thread([]()
            {
                DWORD LastPid = 0;
                uint64_t LastBase = 0;
                Scene LastScene = Scene::FindProcess;
                size_t LastCount = 0;
                bool First = true;
                while (true)
                {
                    Sleep(300);
                    const DWORD Pid = GameData.PID;
                    const uint64_t Base = GameData.GameBase;
                    const Scene Sc = GameData.Scene;

                    if (First || Pid != LastPid || (Pid != 0 && Base != LastBase))
                    {
                        if (Pid == 0)
                        {
                            if (!First)
                                ui::log::Info("游戏进程已退出，等待 TslGame.exe");
                        }
                        else
                        {
                            ui::log::Info("游戏PID：%lu   BASE：0x%llX", static_cast<unsigned long>(Pid),
                                static_cast<unsigned long long>(Base));
                        }
                        LastPid = Pid;
                        LastBase = Base;
                    }

                    if (First || Sc != LastScene)
                    {
                        if (Sc == Scene::Gaming)
                        {
                            const bool LobbyName = GameData.MapName.find("Lobby") != std::string::npos;
                            if (LobbyName)
                                ui::log::Info("游戏进程已连接，当前在大厅（等待进入对局）");
                            else
                                ui::log::Info("已进入对局场景（Gaming）%s%s", GameData.MapName.empty() ? "" : "  地图：", GameData.MapName.c_str());
                        }
                        else if (Sc == Scene::Lobby)
                        {
                            ui::log::Info("当前在大厅（Lobby）");
                        }
                        LastScene = Sc;
                    }

                    // 玩家表有无仅在切换时记一条 / Log player-list presence only when it changes
                    size_t Count = 0;
                    Data::WithPlayers([&Count](const std::unordered_map<uint64_t, Player>& Players) { Count = Players.size(); });
                    if ((Count > 0) != (LastCount > 0))
                    {
                        if (Count > 0)
                            ui::log::Info("玩家列表已就绪：%zu 个实体", Count);
                        else
                            ui::log::Info("玩家列表已清空");
                    }
                    LastCount = Count;

                    First = false;
                }
            }).detach();
        }).detach();
    }

    void SyncCamera()
    {
        if (!g_Started.load(std::memory_order_relaxed) || !g_BackendReady.load(std::memory_order_acquire))
            return;
        if (GameData.Scene != Scene::Gaming || GameData.PlayerCameraManager == 0 || GameData.UWorld == 0)
            return;

        // 常驻 scatter 句柄，仅 PID 变化时重建 / Persistent scatter handle, rebuilt only when the PID changes
        static VMMDLL_SCATTER_HANDLE hScatter = nullptr;
        static DWORD hScatterPid = 0;
        if (hScatter == nullptr || hScatterPid != GameData.PID)
        {
            if (hScatter != nullptr)
                mem.CloseScatterHandle(hScatter);
            hScatter = mem.CreateScatterHandle();
            hScatterPid = GameData.PID;
            if (hScatter == nullptr)
                return;
        }
        mem.AddScatterRead(hScatter, GameData.PlayerCameraManager + GameData.Offset["CameraCacheLocation"], &g_SyncCamera.Location);
        mem.AddScatterRead(hScatter, GameData.PlayerCameraManager + GameData.Offset["CameraCacheRotation"], &g_SyncCamera.Rotation);
        mem.AddScatterRead(hScatter, GameData.PlayerCameraManager + GameData.Offset["CameraCacheFOV"], &g_SyncCamera.FOV);
        mem.AddScatterRead(hScatter, GameData.UWorld + GameData.Offset["TimeSeconds"], &g_SyncTimeSeconds);
        mem.ExecuteReadScatter(hScatter);

        GameData.Camera = g_SyncCamera;
        GameData.WorldTimeSeconds = g_SyncTimeSeconds;
        // 刷新数据版本号供覆盖层重绘 / Bump the data version for overlay redraw
        Data::BumpEspVersion();
    }

    void Stop()
    {
        // 读取线程无停止标志，随进程退出回收 / Read threads have no stop flag and exit with the process
        g_Started.store(false);
    }

    bool InGame()
    {
        return GameData.Scene == Scene::Gaming;
    }

    const char* SceneName()
    {
        switch (GameData.Scene)
        {
        case Scene::Gaming: return "Gaming";
        case Scene::Lobby: return "Lobby";
        default: return "FindProcess";
        }
    }
}