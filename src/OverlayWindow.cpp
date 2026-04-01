#include "pch.h"
#include "Logger.h"
#include "OverlayWindow.h"

static const wchar_t* kClassName = L"StretchOverlayClass";
static const wchar_t* kPanelClassName = L"StretchOverlayPanelClass"; // New class

OverlayWindow::OverlayWindow()
{
    m_fontTitle = CreateFontW(-28, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    m_fontDesc = CreateFontW(-16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    LOG_DEBUG("OverlayWindow: fonts created");
}

OverlayWindow::~OverlayWindow()
{
    LOG_DEBUG("OverlayWindow: destructor");
    if (m_player) m_player->Shutdown();
    if (m_fontTitle) DeleteObject(m_fontTitle);
    if (m_fontDesc)  DeleteObject(m_fontDesc);
    if (m_hwndPanel) DestroyWindow(m_hwndPanel); // Cleanup
    if (m_hwnd && IsWindow(m_hwnd)) DestroyWindow(m_hwnd);
}

HRESULT OverlayWindow::Create(HINSTANCE hInst, StretchLibrary* pLibrary)
{
    m_library = pLibrary;

    // 1. Register Main Window Class
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = OverlayWindow::WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = kClassName;
    RegisterClassExW(&wc);

    // 2. Register Panel Child Class
    WNDCLASSEXW pc = wc;
    pc.lpfnWndProc = OverlayWindow::PanelWndProc;
    pc.lpszClassName = kPanelClassName;
    pc.hbrBackground = (HBRUSH)GetStockObject(NULL_BRUSH); // Transparent
    RegisterClassExW(&pc);

    // 3. Create Main Window
    DWORD style = WS_POPUP | WS_CLIPCHILDREN;
    DWORD exStyle = WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_LAYERED;

    m_hwnd = CreateWindowExW(exStyle, kClassName, L"Stretch Overlay",
        style, 0, 0, WIDTH, HEIGHT,
        nullptr, nullptr, hInst, this);
    if (!m_hwnd) return HRESULT_FROM_WIN32(GetLastError());

    SetLayeredWindowAttributes(m_hwnd, 0, 255, LWA_ALPHA);

    // 4. Create UI Panel Child (Always on top of video)
    m_hwndPanel = CreateWindowExW(WS_EX_TRANSPARENT, kPanelClassName, nullptr,
        WS_CHILD | WS_VISIBLE,
        0, HEIGHT - PANEL_HEIGHT, WIDTH, PANEL_HEIGHT,
        m_hwnd, nullptr, hInst, this);

    CenterOnPrimaryMonitor();

    m_player = std::make_unique<VideoPlayer>();
    HRESULT hr = m_player->Initialize(m_hwnd);
    if (FAILED(hr)) return hr;

    m_player->SetEndedCallback([this]() {
        if (m_hwnd && IsWindow(m_hwnd))
            PostMessageW(m_hwnd, WM_APP_PLAYBACK_END, 0, 0);
        });

    return S_OK;
}

void OverlayWindow::CenterOnPrimaryMonitor()
{
    HMONITOR hMon = MonitorFromPoint({ 0, 0 }, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi = { sizeof(mi) };
    GetMonitorInfoW(hMon, &mi);
    int x = mi.rcWork.left + (mi.rcWork.right - mi.rcWork.left - WIDTH) / 2;
    int y = mi.rcWork.top + (mi.rcWork.bottom - mi.rcWork.top - HEIGHT) / 2;
    SetWindowPos(m_hwnd, HWND_TOPMOST, x, y, WIDTH, HEIGHT, SWP_NOACTIVATE | SWP_NOZORDER);
}

void OverlayWindow::Show()
{
    if (m_library->Count() == 0) return;
    CenterOnPrimaryMonitor();
    ShowWindow(m_hwnd, SW_SHOWNOACTIVATE);
    m_visible = true;
    PlayNext();
}

void OverlayWindow::Hide()
{
    if (m_player) m_player->Stop();
    ShowWindow(m_hwnd, SW_HIDE);
    m_visible = false;
    m_current = nullptr;
}

void OverlayWindow::PlayNext()
{
    if (!m_library) return;
    m_current = m_library->Next();
    if (!m_current) return;

    if (m_player)
    {
        m_player->Stop();
        m_player->OpenFile(m_current->videoPath);
    }

    // Update the panel text
    InvalidateRect(m_hwndPanel, nullptr, TRUE);
}

void OverlayWindow::OnPlaybackEnded()
{
    if (!m_visible) return;
    PlayNext();
}

void OverlayWindow::DrawInfoPanel(HDC hdc)
{
    if (!m_current) return;

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBmp = CreateCompatibleBitmap(hdc, WIDTH, PANEL_HEIGHT);
    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, memBmp);

    RECT fillRc = { 0, 0, WIDTH, PANEL_HEIGHT };
    HBRUSH darkBrush = CreateSolidBrush(RGB(10, 10, 10));
    FillRect(memDC, &fillRc, darkBrush);
    DeleteObject(darkBrush);

    SetBkMode(memDC, TRANSPARENT);
    SetTextColor(memDC, RGB(255, 255, 255));
    HFONT oldFont = (HFONT)SelectObject(memDC, m_fontTitle);
    RECT titleRc = { 20, 8, WIDTH - 20, PANEL_HEIGHT / 2 + 4 };
    DrawTextW(memDC, m_current->title.c_str(), -1, &titleRc,
        DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    SetTextColor(memDC, RGB(190, 190, 190));
    SelectObject(memDC, m_fontDesc);
    RECT descRc = { 20, PANEL_HEIGHT / 2 + 6, WIDTH - 20, PANEL_HEIGHT - 8 };
    DrawTextW(memDC, m_current->description.c_str(), -1, &descRc,
        DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    SelectObject(memDC, oldFont);

    BLENDFUNCTION bf = { AC_SRC_OVER, 0, 200, 0 };
    AlphaBlend(hdc, 0, 0, WIDTH, PANEL_HEIGHT, memDC, 0, 0, WIDTH, PANEL_HEIGHT, bf);

    SelectObject(memDC, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDC);
}

LRESULT CALLBACK OverlayWindow::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    OverlayWindow* self = (OverlayWindow*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (msg == WM_NCCREATE)
    {
        self = (OverlayWindow*)((CREATESTRUCTW*)lp)->lpCreateParams;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)self);
    }

    if (!self) return DefWindowProcW(hwnd, msg, wp, lp);

    switch (msg)
    {
    case WM_SIZE:
        if (self->m_player) self->m_player->ResizeVideo(LOWORD(lp), HIWORD(lp));
        if (self->m_hwndPanel) SetWindowPos(self->m_hwndPanel, nullptr, 0, HIWORD(lp) - PANEL_HEIGHT, LOWORD(lp), PANEL_HEIGHT, SWP_NOZORDER);
        return 0;

    case WM_ERASEBKGND: return 1;
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc; GetClientRect(hwnd, &rc);
        FillRect(hdc, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH)); // Background behind video
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) self->Hide();
        return 0;
    case WM_APP_PLAYBACK_END:
        self->OnPlaybackEnded();
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK OverlayWindow::PanelWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    // The panel shares the same OverlayWindow instance via GWLP_USERDATA
    OverlayWindow* self = (OverlayWindow*)GetWindowLongPtrW(GetParent(hwnd), GWLP_USERDATA);

    switch (msg)
    {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        if (self) self->DrawInfoPanel(hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}