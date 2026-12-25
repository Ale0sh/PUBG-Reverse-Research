#include "Overlay.h"
#include "OverlayPlayerEsp.h"
#include "OverlayWorldEsp.h"
#include "Theme.h"
#include "DebugLog.h"
#include "../core/Settings.h"
#include "../backend/GameRuntime.h"
#include <imgui/imgui.h>
#include <imgui/imgui_impl_dx11.h>

#include <windows.h>
#include <dwmapi.h>
#include <dxgi.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <thread>

// 线程本地 ImGui 上下文：各线程持有独立上下文 / Per-thread local ImGui context, one independent context per thread
thread_local ImGuiContext* MediaImGuiTls = nullptr;

namespace ui::overlay
{
    namespace
    {
        HWND g_Hwnd = nullptr;
        ID3D11Device* g_Device = nullptr;
        ID3D11DeviceContext* g_Context = nullptr;
        IDXGISwapChain* g_Sc = nullptr;
        ID3D11RenderTargetView* g_Rtv = nullptr;
        int g_Width = 0;
        int g_Height = 0;
        int g_MonX = 0;
        int g_MonY = 0;
        ATOM g_ClassAtom = 0;
        ImGuiContext* g_MainCtx = nullptr;
        ImGuiContext* g_Ctx = nullptr;
        ImFont* g_Font = nullptr;
        bool g_Ready = false;
        double g_LastFrameSec = 0.0;
        std::thread g_RenderThread;
        std::atomic<bool> g_RenderStop = false;
        bool g_OwnDevice = false;

        double NowSec()
        {
            using namespace std::chrono;
            return duration<double>(steady_clock::now().time_since_epoch()).count();
        }

        LRESULT CALLBACK OverlayProc(HWND Hwnd, UINT Msg, WPARAM WParam, LPARAM LParam)
        {
            switch (Msg)
            {
            case WM_NCHITTEST:
                return HTTRANSPARENT;
            case WM_ERASEBKGND:
                return 1;
            case WM_MOUSEACTIVATE:
                return MA_NOACTIVATE;
            default:
                return DefWindowProcW(Hwnd, Msg, WParam, LParam);
            }
        }

        bool CreateOverlaySwapChain()
        {
            IDXGIDevice* DxgiDevice = nullptr;
            if (FAILED(g_Device->QueryInterface(__uuidof(IDXGIDevice), reinterpret_cast<void**>(&DxgiDevice))) || DxgiDevice == nullptr)
                return false;
            IDXGIAdapter* Adapter = nullptr;
            HRESULT Hr = DxgiDevice->GetAdapter(&Adapter);
            IDXGIFactory* Factory = nullptr;
            if (SUCCEEDED(Hr) && Adapter != nullptr)
                Hr = Adapter->GetParent(IID_PPV_ARGS(&Factory));
            if (Adapter != nullptr)
                Adapter->Release();
            DxgiDevice->Release();
            if (FAILED(Hr) || Factory == nullptr)
                return false;

            DXGI_SWAP_CHAIN_DESC Sd = {};
            Sd.BufferCount = 1;
            Sd.BufferDesc.Width = static_cast<UINT>(g_Width);
            Sd.BufferDesc.Height = static_cast<UINT>(g_Height);
            Sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            Sd.BufferDesc.RefreshRate.Numerator = 60;
            Sd.BufferDesc.RefreshRate.Denominator = 1;
            Sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
            Sd.OutputWindow = g_Hwnd;
            Sd.SampleDesc.Count = 1;
            Sd.SampleDesc.Quality = 0;
            Sd.Windowed = TRUE;
            Sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
            Sd.Flags = 0;

            Hr = Factory->CreateSwapChain(g_Device, &Sd, &g_Sc);
            Factory->Release();
            if (FAILED(Hr) || g_Sc == nullptr)
                return false;

            ID3D11Texture2D* BackBuffer = nullptr;
            Hr = g_Sc->GetBuffer(0, IID_PPV_ARGS(&BackBuffer));
            if (FAILED(Hr) || BackBuffer == nullptr)
                return false;
            Hr = g_Device->CreateRenderTargetView(BackBuffer, nullptr, &g_Rtv);
            BackBuffer->Release();
            return SUCCEEDED(Hr) && g_Rtv != nullptr;
        }

        bool CreateOverlayWindow()
        {
            const HINSTANCE Inst = GetModuleHandleW(nullptr);
            WNDCLASSEXW Wc = {};
            Wc.cbSize = sizeof(Wc);
            Wc.style = CS_CLASSDC;
            Wc.lpfnWndProc = OverlayProc;
            Wc.hInstance = Inst;
            Wc.hbrBackground = nullptr;
            Wc.lpszClassName = L"MediaEspOverlay";
            g_ClassAtom = RegisterClassExW(&Wc);
            if (g_ClassAtom == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
                return false;

            MONITORINFO Mi = {};
            Mi.cbSize = sizeof(Mi);
            const HMONITOR Mon = MonitorFromPoint(POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
            if (GetMonitorInfoW(Mon, &Mi))
            {
                g_MonX = Mi.rcMonitor.left;
                g_MonY = Mi.rcMonitor.top;
                g_Width = Mi.rcMonitor.right - Mi.rcMonitor.left;
                g_Height = Mi.rcMonitor.bottom - Mi.rcMonitor.top;
            }
            if (g_Width <= 0 || g_Height <= 0)
            {
                g_MonX = 0;
                g_MonY = 0;
                g_Width = GetSystemMetrics(SM_CXSCREEN);
                g_Height = GetSystemMetrics(SM_CYSCREEN);
            }
            if (g_Width <= 0 || g_Height <= 0)
                return false;

            const DWORD ExStyle = WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT;
            g_Hwnd = CreateWindowExW(ExStyle, Wc.lpszClassName, L"MEDIA_ESP", WS_POPUP, g_MonX, g_MonY, g_Width, g_Height,
                nullptr, nullptr, Inst, nullptr);
            if (g_Hwnd == nullptr)
                return false;

            const MARGINS Margins = { -1, -1, -1, -1 };
            DwmExtendFrameIntoClientArea(g_Hwnd, &Margins);
            return true;
        }

        void ShowOverlayNoActivate()
        {
            if (g_Hwnd == nullptr)
                return;
            SetWindowPos(g_Hwnd, HWND_TOPMOST, g_MonX, g_MonY, g_Width, g_Height,
                SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_FRAMECHANGED | SWP_NOSENDCHANGING);
            ShowWindow(g_Hwnd, SW_SHOWNOACTIVATE);
            // 窗口先以普通透明窗显示，再补 WS_EX_LAYERED 实现鼠标穿透；创建即分层会隐藏 D3D 内容 / Show as plain transparent window first, then add WS_EX_LAYERED click-through; layering at creation hides D3D content
            const LONG_PTR Ex = GetWindowLongPtrW(g_Hwnd, GWL_EXSTYLE) | WS_EX_TRANSPARENT | WS_EX_LAYERED;
            SetWindowLongPtrW(g_Hwnd, GWL_EXSTYLE, Ex);
            SetWindowPos(g_Hwnd, HWND_TOPMOST, g_MonX, g_MonY, g_Width, g_Height,
                SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_FRAMECHANGED);
        }

        bool RenderThreadFrame()
        {
            if (!g_Ready || g_Ctx == nullptr || g_Sc == nullptr || g_Rtv == nullptr)
                return false;
            ImGuiContext* PrevCtx = ImGui::GetCurrentContext();
            ImGui::SetCurrentContext(g_Ctx);

            const double Now = NowSec();
            float Dt = static_cast<float>(Now - g_LastFrameSec);
            g_LastFrameSec = Now;
            if (!std::isfinite(Dt) || Dt < 0.0f)
                Dt = 1.0f / 60.0f;
            if (Dt > 0.1f)
                Dt = 0.1f;
            ImGuiIO& Oio = ImGui::GetIO();
            Oio.DisplaySize = ImVec2(static_cast<float>(g_Width), static_cast<float>(g_Height));
            Oio.DeltaTime = Dt;

            ImGui_ImplDX11_NewFrame();
            ImGui::NewFrame();

            const ImGuiWindowFlags Flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBringToFrontOnFocus |
                ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
            ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
            ImGui::SetNextWindowSize(ImVec2(static_cast<float>(g_Width), static_cast<float>(g_Height)));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
            ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
            ImGui::Begin("##media_esp_overlay", nullptr, Flags);
            ImGui::PopStyleColor();
            ImGui::PopStyleVar(2);

            // 每帧绘制前先同步相机再投影，避免跨线程相机撕裂 / Sync the camera before projection per frame to avoid cross-thread tearing
            if (runtime::InGame())
            {
                runtime::SyncCamera();
                ui::overlay_player::Draw(g_Width, g_Height);
                ui::overlay_world::Draw(g_Width, g_Height);
            }

            ImGui::End();
            ImGui::Render();

            const float Clear[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
            g_Context->OMSetRenderTargets(1, &g_Rtv, nullptr);
            D3D11_VIEWPORT Vp = {};
            Vp.TopLeftX = 0.0f;
            Vp.TopLeftY = 0.0f;
            Vp.Width = static_cast<float>(g_Width);
            Vp.Height = static_cast<float>(g_Height);
            Vp.MinDepth = 0.0f;
            Vp.MaxDepth = 1.0f;
            g_Context->RSSetViewports(1, &Vp);
            g_Context->ClearRenderTargetView(g_Rtv, Clear);
            ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
            const HRESULT PresentHr = g_Sc->Present(g_OwnDevice ? 1u : 0u, 0);
            static bool PresentLogged = false;
            if (!PresentLogged)
            {
                PresentLogged = true;
                ui::log::Info("Overlay：首帧 Present=0x%08lX", static_cast<unsigned long>(PresentHr));
            }
            ImGui::SetCurrentContext(PrevCtx);
            if (FAILED(PresentHr) && PresentHr != DXGI_ERROR_WAS_STILL_DRAWING)
                return false;
            return true;
        }
    }

    bool Init(ID3D11Device* Device, ID3D11DeviceContext* Context)
    {
        if (g_Ready)
            return true;
        if (Device == nullptr || Context == nullptr)
            return false;
        g_MainCtx = ImGui::GetCurrentContext();
        if (g_MainCtx == nullptr)
            return false;

        // 优先创建独立 D3D11 设备与渲染线程，透视绘制脱离主界面帧率 / Prefer a dedicated D3D11 device and render thread so ESP drawing stays independent of UI frame rate
        ID3D11Device* OwnDev = nullptr;
        ID3D11DeviceContext* OwnCtx = nullptr;
        const HRESULT DevHr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
            D3D11_SDK_VERSION, &OwnDev, nullptr, &OwnCtx);
        if (SUCCEEDED(DevHr) && OwnDev != nullptr && OwnCtx != nullptr)
        {
            g_Device = OwnDev;
            g_Context = OwnCtx;
            g_OwnDevice = true;
        }
        else
        {
            // 兜底：退回与主界面共用设备，在主线程绘制 / Fallback: share the UI device and draw on the main thread
            if (OwnDev != nullptr) OwnDev->Release();
            if (OwnCtx != nullptr) OwnCtx->Release();
            g_Device = Device;
            g_Context = Context;
            g_OwnDevice = false;
        }

        if (!CreateOverlayWindow())
        {
            ui::log::Warn("Overlay：创建覆盖层窗口失败（err=%lu）", GetLastError());
            return false;
        }
        if (!CreateOverlaySwapChain())
        {
            ui::log::Warn("Overlay：创建覆盖层 SwapChain 失败");
            return false;
        }

        // 按覆盖层实际尺寸同步屏幕尺寸，供世界坐标投影 / Sync screen size to overlay dimensions for world-space projection
        runtime::SetScreenSize(g_Width, g_Height);

        g_Ctx = ImGui::CreateContext();
        ImGui::SetCurrentContext(g_Ctx);
        ImGuiIO& Oio = ImGui::GetIO();
        Oio.IniFilename = nullptr;
        Oio.LogFilename = nullptr;
        Oio.DisplaySize = ImVec2(static_cast<float>(g_Width), static_cast<float>(g_Height));
        Oio.DeltaTime = 1.0f / 60.0f;
        Oio.ConfigFlags = 0;
        if (!ImGui_ImplDX11_Init(g_Device, g_Context))
        {
            ui::log::Warn("Overlay：初始化覆盖层渲染器失败");
            ImGui::DestroyContext(g_Ctx);
            g_Ctx = nullptr;
            ImGui::SetCurrentContext(g_MainCtx);
            return false;
        }
        ImFontConfig Cfg;
        Cfg.OversampleH = 1;
        Cfg.OversampleV = 1;
        Cfg.PixelSnapH = true;
        const ImWchar* Ranges = Oio.Fonts->GetGlyphRangesChineseFull();
        const char* FontPaths[] = { "C:\\Windows\\Fonts\\msyh.ttc", "C:\\Windows\\Fonts\\simhei.ttf", "C:\\Windows\\Fonts\\simsun.ttc" };
        for (const char* Path : FontPaths)
        {
            if (GetFileAttributesA(Path) == INVALID_FILE_ATTRIBUTES)
                continue;
            g_Font = Oio.Fonts->AddFontFromFileTTF(Path, 16.0f * (ui::S > 0.01f ? ui::S : 1.0f), &Cfg, Ranges);
            if (g_Font != nullptr)
                break;
        }
        if (g_Font == nullptr)
            g_Font = Oio.Fonts->AddFontDefault();
        ImGui::SetCurrentContext(g_MainCtx);

        {
            wchar_t ExePath[MAX_PATH] = {};
            GetModuleFileNameW(nullptr, ExePath, MAX_PATH);
            std::wstring IconsDir(ExePath);
            const size_t Slash = IconsDir.find_last_of(L"\\/");
            if (Slash != std::wstring::npos)
                IconsDir.erase(Slash + 1);
            IconsDir += L"Icons\\";
            ui::overlay_world::Init(g_Device, g_Context, IconsDir);
        }

        g_LastFrameSec = NowSec();
        g_Ready = true;
        ShowOverlayNoActivate();
        if (g_OwnDevice)
        {
            g_RenderStop.store(false);
            g_RenderThread = std::thread([]()
            {
                while (!g_RenderStop.load())
                {
                    if (!g_Ready)
                        break;
                    if (!RenderThreadFrame())
                    {
                        ui::log::Warn("Overlay：渲染线程异常退出（Present 失败）");
                        break;
                    }
                }
            });
        }
        ui::log::Info("Overlay：透明覆盖层已就绪（%dx%d @ %d,%d，字体=%s，独立线程=%s）", g_Width, g_Height, g_MonX, g_MonY,
            g_Font != nullptr ? "OK" : "Default", g_OwnDevice ? "ON" : "OFF");
        return true;
    }

    void Shutdown()
    {
        g_RenderStop.store(true);
        if (g_RenderThread.joinable())
            g_RenderThread.join();
        if (!g_Ready && g_Ctx == nullptr)
            return;
        if (g_Ctx != nullptr)
        {
            ImGui::SetCurrentContext(g_Ctx);
            ImGui_ImplDX11_Shutdown();
            ImGui::DestroyContext(g_Ctx);
            g_Ctx = nullptr;
        }
        if (g_MainCtx != nullptr)
            ImGui::SetCurrentContext(g_MainCtx);
        g_Ready = false;
        g_Font = nullptr;
        ui::overlay_world::Shutdown();
        if (g_Rtv != nullptr) { g_Rtv->Release(); g_Rtv = nullptr; }
        if (g_Sc != nullptr) { g_Sc->Release(); g_Sc = nullptr; }
        if (g_Hwnd != nullptr) { DestroyWindow(g_Hwnd); g_Hwnd = nullptr; }
        if (g_ClassAtom != 0)
        {
            UnregisterClassW(reinterpret_cast<LPCWSTR>(MAKEINTATOM(g_ClassAtom)), GetModuleHandleW(nullptr));
            g_ClassAtom = 0;
        }
        if (g_OwnDevice)
        {
            if (g_Context != nullptr) { g_Context->Release(); g_Context = nullptr; }
            if (g_Device != nullptr) { g_Device->Release(); g_Device = nullptr; }
        }
        else
        {
            g_Device = nullptr;
            g_Context = nullptr;
        }
    }

    void Render()
    {
        // 独立渲染线程自驱动；共用设备兜底时由主循环调用 / Driven by its own render thread; main loop calls it only in shared-device fallback
        if (!g_OwnDevice)
            RenderThreadFrame();
    }
}