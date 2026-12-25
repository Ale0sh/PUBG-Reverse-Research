#include "Application.h"
#include "../ui/Menu.h"
#include "../ui/Overlay.h"
#include "../ui/Theme.h"
#include <windows.h>
#include <windowsx.h>
#include <d3d11.h>
#include <dxgi.h>
#include <dwmapi.h>
#include <imgui/imgui.h>
#include <imgui/imgui_impl_win32.h>
#include <imgui/imgui_impl_dx11.h>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace
{
    ID3D11Device* g_Device = nullptr;
    ID3D11DeviceContext* g_Context = nullptr;
    IDXGISwapChain* g_SwapChain = nullptr;
    ID3D11RenderTargetView* g_Rtv = nullptr;
    ID3D11Texture2D* g_BackBuffer = nullptr;

    LRESULT CALLBACK WndProc(HWND Hwnd, UINT Msg, WPARAM WParam, LPARAM LParam)
    {
        if (ImGui_ImplWin32_WndProcHandler(Hwnd, Msg, WParam, LParam))
            return true;

        switch (Msg)
        {
        case WM_NCHITTEST:
        {
            POINT Pt{ GET_X_LPARAM(LParam), GET_Y_LPARAM(LParam) };
            ScreenToClient(Hwnd, &Pt);
            RECT Rc;
            GetClientRect(Hwnd, &Rc);
            if (ui::IsDragZone((float)Pt.x, (float)Pt.y, (float)(Rc.right - Rc.left), (float)(Rc.bottom - Rc.top)))
                return HTCAPTION;
            return HTCLIENT;
        }
        case WM_NCLBUTTONDBLCLK:
            return 0; // 无边框窗口禁止双击标题区最大化 / Borderless window: block title-bar double-click maximize
        case WM_ERASEBKGND:
            return 1;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(Hwnd, Msg, WParam, LParam);
    }

    bool CreateDevice(HWND Hwnd)
    {
        DXGI_SWAP_CHAIN_DESC Sd = {};
        Sd.BufferCount = 2;
        Sd.BufferDesc.Width = 0;
        Sd.BufferDesc.Height = 0;
        Sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        Sd.BufferDesc.RefreshRate.Numerator = 60;
        Sd.BufferDesc.RefreshRate.Denominator = 1;
        Sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
        Sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        Sd.OutputWindow = Hwnd;
        Sd.SampleDesc.Count = 1;
        Sd.Windowed = TRUE;
        Sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

        const D3D_FEATURE_LEVEL Levels[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
        D3D_FEATURE_LEVEL Level;
        HRESULT Hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, Levels, 2, D3D11_SDK_VERSION, &Sd, &g_SwapChain, &g_Device, &Level, &g_Context);
        if (Hr == DXGI_ERROR_UNSUPPORTED)
            Hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, Levels, 2, D3D11_SDK_VERSION, &Sd, &g_SwapChain, &g_Device, &Level, &g_Context);
        if (FAILED(Hr))
            return false;

        if (SUCCEEDED(g_SwapChain->GetBuffer(0, IID_PPV_ARGS(&g_BackBuffer))) && g_BackBuffer != nullptr)
            g_Device->CreateRenderTargetView(g_BackBuffer, nullptr, &g_Rtv);
        return g_Rtv != nullptr;
    }

    void CleanupDevice()
    {
        if (g_Rtv) { g_Rtv->Release(); g_Rtv = nullptr; }
        if (g_BackBuffer) { g_BackBuffer->Release(); g_BackBuffer = nullptr; }
        if (g_SwapChain) { g_SwapChain->Release(); g_SwapChain = nullptr; }
        if (g_Context) { g_Context->Release(); g_Context = nullptr; }
        if (g_Device) { g_Device->Release(); g_Device = nullptr; }
    }
}

int Application::Run()
{
    // 单实例：已有实例运行时直接退出 / Single instance: exit if already running
    struct InstanceGuard
    {
        HANDLE Handle = nullptr;
        ~InstanceGuard()
        {
            if (Handle != nullptr)
                CloseHandle(Handle);
        }
    };
    InstanceGuard Guard;
    Guard.Handle = CreateMutexW(nullptr, TRUE, L"Local\\Media_SingleInstance");
    if (Guard.Handle == nullptr || GetLastError() == ERROR_ALREADY_EXISTS)
        return 0;

    ImGui_ImplWin32_EnableDpiAwareness();

    const HINSTANCE Inst = GetModuleHandleW(nullptr);
    WNDCLASSEXW Wc = { sizeof(Wc), CS_CLASSDC, WndProc, 0, 0, Inst, nullptr, nullptr, nullptr, nullptr, L"MediaMain", nullptr };
    // 应用图标：资源 ID 101（app.rc） / App icon: resource ID 101 (app.rc)
    Wc.hIcon = LoadIconW(Inst, MAKEINTRESOURCEW(101));
    Wc.hIconSm = static_cast<HICON>(LoadImageW(Inst, MAKEINTRESOURCEW(101), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
    if (!RegisterClassExW(&Wc))
        return 1;

    ui::S = static_cast<float>(GetDpiForSystem()) / 96.0f;
    const int WinW = (int)ui::D(ui::kDesignWidth);
    const int WinH = (int)ui::D(ui::kDesignHeight);

    RECT Work = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &Work, 0);
    const int PosX = Work.left + ((Work.right - Work.left) - WinW) / 2;
    const int PosY = Work.top + ((Work.bottom - Work.top) - WinH) / 2;

    HWND Hwnd = CreateWindowExW(WS_EX_APPWINDOW, Wc.lpszClassName, L"MEDIA", WS_POPUP, PosX, PosY, WinW, WinH, nullptr, nullptr, Inst, nullptr);
    if (Hwnd == nullptr)
        return 1;

    // Win10 无 DWM 圆角属性，用窗口区域裁出圆角 / Win10 has no DWM corner attribute: clip corners via window region
    HRGN Region = CreateRoundRectRgn(0, 0, WinW + 1, WinH + 1, (int)ui::D(20.0f), (int)ui::D(20.0f));
    if (Region != nullptr)
        SetWindowRgn(Hwnd, Region, TRUE);

    if (!CreateDevice(Hwnd))
    {
        DestroyWindow(Hwnd);
        return 1;
    }

    ShowWindow(Hwnd, SW_SHOW);
    UpdateWindow(Hwnd);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& Io = ImGui::GetIO();
    Io.IniFilename = nullptr;
    Io.LogFilename = nullptr;
    Io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    ImGuiStyle& Style = ImGui::GetStyle();
    ImGui::StyleColorsDark();
    Style.AntiAliasedLines = true;
    Style.AntiAliasedLinesUseTex = true;
    Style.AntiAliasedFill = true;
    Style.CurveTessellationTol = 1.25f;

    ImGui_ImplWin32_Init(Hwnd);
    ImGui_ImplDX11_Init(g_Device, g_Context);

    if (!ui::Init(g_Device, WinW, WinH))
    {
        ui::Shutdown();
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        CleanupDevice();
        DestroyWindow(Hwnd);
        UnregisterClassW(Wc.lpszClassName, Inst);
        return 2;
    }

    ui::overlay::Init(g_Device, g_Context);

    bool Done = false;
    while (!Done)
    {
        MSG Msg;
        while (PeekMessageW(&Msg, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&Msg);
            DispatchMessageW(&Msg);
            if (Msg.message == WM_QUIT)
                Done = true;
        }
        if (Done)
            break;

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        ui::Draw(Hwnd);

        ImGui::Render();
        const float Clear[4] = { 11.0f / 255.0f, 11.0f / 255.0f, 13.0f / 255.0f, 1.0f };
        g_Context->OMSetRenderTargets(1, &g_Rtv, nullptr);
        g_Context->ClearRenderTargetView(g_Rtv, Clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        ui::CaptureFrame(g_Context, g_BackBuffer, Hwnd);
        g_SwapChain->Present(1, 0);
        ui::overlay::Render();
    }

    ui::overlay::Shutdown();
    ui::Shutdown();
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    CleanupDevice();
    DestroyWindow(Hwnd);
    UnregisterClassW(Wc.lpszClassName, Inst);
    return 0;
}