#include "pch.h"
#include "Logger.h"
#include "OverlayWindow.h"
#include "WindowWatchdog.h"
#include "StretchLibrary.h"
#include "Config.h"
#include "resource.h"

#define WM_APP_TARGET_APPEARED  (WM_APP + 10)
#define WM_APP_TARGET_VANISHED  (WM_APP + 11)
#define WM_APP_TRAY             (WM_APP + 20)
#define ID_TRAY_SETTINGS        201
#define ID_TRAY_SHOW_STRETCH    202
#define ID_TRAY_EXIT            203

struct AppState
{
    HINSTANCE           hInst   = nullptr;
    HWND                hHost   = nullptr;
    NOTIFYICONDATAW     nid     = {};
    AppConfig                       config;
    std::wstring                    iniPath;
    std::unique_ptr<StretchLibrary> library;
    std::unique_ptr<OverlayWindow>  overlay;
    std::unique_ptr<WindowWatchdog> watchdog;
};

static AppState* g_app = nullptr;

static void AddTrayIcon(AppState* app)
{
    NOTIFYICONDATAW& nid = app->nid;
    nid.cbSize = sizeof(nid);
    nid.hWnd = app->hHost;
    nid.uID = 1;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid.uCallbackMessage = WM_APP_TRAY;

    // CHANGE: Load IDI_APP_ICON from the current instance
    nid.hIcon = LoadIconW(app->hInst, MAKEINTRESOURCEW(IDI_APP_ICON));

    wcscpy_s(nid.szTip, L"Stretch Overlay");
    Shell_NotifyIconW(NIM_ADD, &nid);
    LOG_INFO("Tray icon added");
}

static void RemoveTrayIcon(AppState* app)
{
    Shell_NotifyIconW(NIM_DELETE, &app->nid);
    LOG_INFO("Tray icon removed");
}

static void ShowTrayMenu(AppState* app)
{
    LOG_DEBUG("Showing tray context menu");
    HMENU hMenu = CreatePopupMenu();
    AppendMenuW(hMenu, MF_STRING, ID_TRAY_SETTINGS, L"Settings");
    AppendMenuW(hMenu, MF_STRING, ID_TRAY_SHOW_STRETCH, L"Show Stetch");
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING, ID_TRAY_EXIT, L"Exit");
    POINT pt; GetCursorPos(&pt);
    SetForegroundWindow(app->hHost);
    TrackPopupMenu(hMenu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, app->hHost, nullptr);
    DestroyMenu(hMenu);
}

static void ApplyConfig(AppState* app)
{
    LOG_INFO("Applying configuration");
    LOG_INFOF("  Watch title:    '" << std::string(app->config.watchTitle.begin(),     app->config.watchTitle.end())     << "'");
    LOG_INFOF("  Watch class:    '" << std::string(app->config.watchClassName.begin(), app->config.watchClassName.end()) << "'");
    LOG_INFOF("  Stretch folder: '" << std::string(app->config.stretchFolder.begin(),  app->config.stretchFolder.end())  << "'");
    LOG_INFOF("  Poll interval:  "  << app->config.pollIntervalMs << " ms");

    if (app->watchdog) { LOG_DEBUG("Stopping existing watchdog"); app->watchdog->Stop(); }
    if (app->overlay && app->overlay->IsVisible()) { LOG_DEBUG("Hiding overlay before reload"); app->overlay->Hide(); }

    LOG_DEBUG("Loading stretch library");
    app->library = std::make_unique<StretchLibrary>(app->config.stretchFolder);
    LOG_INFOF("Stretch library loaded: " << app->library->Count() << " entries");
    if (app->library->Count() == 0)
        LOG_WARN("Stretch library is empty — no videos will play");

    LOG_DEBUG("Creating overlay window");
    app->overlay = std::make_unique<OverlayWindow>();
    HRESULT hr = app->overlay->Create(app->hInst, app->library.get());
    if (FAILED(hr))
    {
        LOG_ERRORF("Failed to create overlay window (HRESULT 0x" << std::hex << hr << ")");
        MessageBoxW(nullptr, L"Failed to initialize video player.\nCheck Media Foundation is installed.",
                    L"Stretch Overlay Error", MB_ICONERROR);
        return;
    }
    LOG_INFO("Overlay window created");

    WatchTarget target;
    target.title     = app->config.watchTitle;
    target.className = app->config.watchClassName;

    app->watchdog = std::make_unique<WindowWatchdog>(app->hHost, WM_APP_TARGET_APPEARED, WM_APP_TARGET_VANISHED);
    app->watchdog->SetTarget(target);
    app->watchdog->Start(app->config.pollIntervalMs);
    LOG_INFO("Watchdog started");
}

static LRESULT CALLBACK HostWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    AppState* app = reinterpret_cast<AppState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    switch (msg)
    {
    case WM_APP_TARGET_APPEARED:
        LOG_INFO("Target window appeared — showing overlay");
        if (app && app->overlay && app->library->Count() > 0)
            app->overlay->Show();
        else if (app && app->library->Count() == 0)
            LOG_WARN("Target appeared but stretch library is empty");
        return 0;

    case WM_APP_TARGET_VANISHED:
        LOG_INFO("Target window vanished — hiding overlay");
        if (app && app->overlay) app->overlay->Hide();
        return 0;

    case WM_APP_TRAY:
        if (LOWORD(lp) == WM_RBUTTONUP || LOWORD(lp) == WM_LBUTTONUP)
            ShowTrayMenu(app);
        return 0;

    case WM_COMMAND:
        switch (LOWORD(wp))
        {
        case ID_TRAY_SETTINGS:
            LOG_INFO("Settings dialog opened");
            if (app) {
                AppConfig tmp = app->config;
                if (SettingsDialog::Show(hwnd, tmp, app->hInst)) {
                    LOG_INFO("Settings saved — reapplying");
                    app->config = tmp;
                    ConfigManager::Save(app->iniPath, app->config);
                    ApplyConfig(app);
                } else {
                    LOG_DEBUG("Settings dialog cancelled");
                }
            }
            break;
        case ID_TRAY_SHOW_STRETCH:
            LOG_INFO("Show stretch from system tray");
            if (app && app->overlay && app->library->Count() > 0)
                app->overlay->Show();
            else if (app && app->library->Count() == 0)
                LOG_WARN("Stretch library is empty");
            break;
        case ID_TRAY_EXIT:
            LOG_INFO("Exit via tray menu");
            DestroyWindow(hwnd);
            break;
        }
        return 0;

    case WM_DESTROY:
        LOG_INFO("Host window destroyed");
        RemoveTrayIcon(app);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int)
{
    // Ensure only one instance of the app is running
    HANDLE hMutex = CreateMutexW(nullptr, TRUE, L"StretchOverlaySingletonMutex");
    if (GetLastError() == ERROR_ALREADY_EXISTS)
    {
        MessageBoxW(nullptr, L"Stretch Overlay is already running.", L"Stretch Overlay", MB_ICONINFORMATION);
        return 0;
    }

    // Open log next to EXE
    {
        wchar_t exePath[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        PathRemoveFileSpecW(exePath);
        Logger::Instance().Open(std::wstring(exePath) + L"\\StretchOverlay.log");
    }

    LOG_INFO("StretchOverlay starting up");

    // Initialize COM for the main thread
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(hr)) {
        LOG_ERRORF("CoInitializeEx failed (0x" << std::hex << hr << ")");
        return 1;
    }
    LOG_DEBUG("COM initialized");

    // Start Media Foundation
    hr = MFStartup(MF_VERSION);
    if (FAILED(hr)) {
        LOG_ERRORF("MFStartup failed (0x" << std::hex << hr << ")");
        CoUninitialize();
        return 1;
    }
    LOG_DEBUG("Media Foundation initialized");

    // Initialize Common Controls (for Settings dialog, etc.)
    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_WIN95_CLASSES };
    InitCommonControlsEx(&icc);

    AppState app;
    app.hInst = hInst;
    app.iniPath = ConfigManager::GetDefaultIniPath();
    app.config = ConfigManager::Load(app.iniPath);
    g_app = &app;
    LOG_INFOF("Config loaded from: " << std::string(app.iniPath.begin(), app.iniPath.end()));

    // Determine if this is the first time the app is running
    bool firstRun = app.config.stretchFolder.empty() &&
        app.config.watchTitle.empty() &&
        app.config.watchClassName.empty();
    if (firstRun)
    {
        LOG_INFO("First run — using default paths");
        wchar_t exeDir[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exeDir, MAX_PATH);
        PathRemoveFileSpecW(exeDir);
        app.config.stretchFolder = std::wstring(exeDir) + L"\\stretches";
    }

    // Register the Host Window Class
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = HostWndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"StretchOverlayHost";

    // Set the application icon
    wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(IDI_APP_ICON));
    wc.hIconSm = LoadIconW(hInst, MAKEINTRESOURCEW(IDI_APP_ICON));

    RegisterClassExW(&wc);

    // Create a message-only window to handle tray and watchdog events
    app.hHost = CreateWindowExW(0, L"StretchOverlayHost", L"", 0,
        0, 0, 0, 0, HWND_MESSAGE, nullptr, hInst, nullptr);

    // Store AppState pointer in the window for retrieval in WndProc
    SetWindowLongPtrW(app.hHost, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&app));
    LOG_DEBUG("Host message window created");

    // Initialize System Tray icon
    AddTrayIcon(&app);

    // Prompt user for settings if folder/target is not yet configured
    if (firstRun)
    {
        LOG_INFO("Showing first-run settings dialog");
        if (SettingsDialog::Show(app.hHost, app.config, hInst))
        {
            ConfigManager::Save(app.iniPath, app.config);
            LOG_INFO("First-run settings saved");
        }
    }

    // Load library, create overlay window, and start watchdog
    ApplyConfig(&app);

    LOG_INFO("Entering message loop");
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    LOG_INFO("Shutting down");

    // Cleanup resources in reverse order
    if (app.watchdog) app.watchdog->Stop();
    if (app.overlay)  app.overlay->Hide();

    app.overlay.reset();
    app.library.reset();
    app.watchdog.reset();

    MFShutdown();
    CoUninitialize();

    ReleaseMutex(hMutex);
    CloseHandle(hMutex);

    LOG_INFO("Shutdown complete");
    Logger::Instance().Close();

    return (int)msg.wParam;
}
