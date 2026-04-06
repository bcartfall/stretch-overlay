#include "pch.h"
#include "Logger.h"
#include "OverlayWindow.h"

static const wchar_t* kClassName = L"StretchOverlayClass";
static const wchar_t* kPanelClassName = L"StretchOverlayPanel";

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
    // m_hwndPanel is a child and will be destroyed with m_hwnd, but guard anyway
    if (m_hwndPanel && IsWindow(m_hwndPanel)) DestroyWindow(m_hwndPanel);
    if (m_hwnd && IsWindow(m_hwnd)) DestroyWindow(m_hwnd);
}

HRESULT OverlayWindow::Create(HINSTANCE hInst, StretchLibrary* pLibrary)
{
    m_library = pLibrary;

    // --- Register main overlay window class ---
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = OverlayWindow::WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = kClassName;
    RegisterClassExW(&wc);

    // --- Register child panel class ---
    WNDCLASSEXW wcp = {};
    wcp.cbSize = sizeof(wcp);
    wcp.lpfnWndProc = OverlayWindow::PanelWndProc;
    wcp.hInstance = hInst;
    wcp.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wcp.hbrBackground = nullptr;  // painted manually
    wcp.lpszClassName = kPanelClassName;
    RegisterClassExW(&wcp);

    DWORD style = WS_POPUP | WS_CLIPCHILDREN;
    DWORD exStyle = WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_LAYERED;

    m_hwnd = CreateWindowExW(exStyle, kClassName, L"Stretch Overlay",
        style, 0, 0, WIDTH, HEIGHT,
        nullptr, nullptr, hInst, this);
    if (!m_hwnd)
    {
        LOG_ERRORF("OverlayWindow: CreateWindowExW failed (GLE " << GetLastError() << ")");
        return HRESULT_FROM_WIN32(GetLastError());
    }

    SetLayeredWindowAttributes(m_hwnd, 0, 255, LWA_ALPHA);
    DWM_WINDOW_CORNER_PREFERENCE pref = DWMWCP_DONOTROUND;
    DwmSetWindowAttribute(m_hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &pref, sizeof(pref));

    CenterOnPrimaryMonitor();
    LOG_DEBUG("OverlayWindow: window created and centered");

    // --- Create child panel window ---
    // Positioned at the bottom of the overlay; sits above the video surface in Z-order
    // because child windows are composited by DWM on top of the parent's HW surface.
    m_hwndPanel = CreateWindowExW(
        WS_EX_NOACTIVATE,
        kPanelClassName, nullptr,
        WS_CHILD | WS_VISIBLE,
        0, HEIGHT - BAR_H, WIDTH, BAR_H,
        m_hwnd, nullptr, hInst, this);

    if (!m_hwndPanel)
    {
        LOG_ERRORF("OverlayWindow: panel CreateWindowExW failed (GLE " << GetLastError() << ")");
        return HRESULT_FROM_WIN32(GetLastError());
    }

    LOG_DEBUG("OverlayWindow: panel child window created");

    // --- Initialize video player ---
    m_player = std::make_unique<VideoPlayer>();
    HRESULT hr = m_player->Initialize(m_hwnd);
    if (FAILED(hr))
    {
        LOG_ERRORF("OverlayWindow: VideoPlayer::Initialize failed (0x" << std::hex << hr << ")");
        return hr;
    }

    m_player->SetEndedCallback([this]() {
        if (m_hwnd && IsWindow(m_hwnd))
            PostMessageW(m_hwnd, WM_APP_PLAYBACK_END, 0, 0);
        });

    LOG_INFO("OverlayWindow: created successfully");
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
    LOG_DEBUGF("OverlayWindow: centered at (" << x << "," << y << ") on primary monitor");
}

void OverlayWindow::Show()
{
    if (m_library->Count() == 0)
    {
        LOG_WARN("OverlayWindow::Show() — library empty, nothing to show");
        return;
    }
    LOG_INFO("OverlayWindow: showing");
    CenterOnPrimaryMonitor();
    ShowWindow(m_hwnd, SW_SHOWNOACTIVATE);
    m_visible = true;
    m_videosPlayed = 0;
    PlayNext();
}

void OverlayWindow::Hide()
{
    LOG_INFO("OverlayWindow: hiding");
    KillTimer(m_hwnd, kVideoSwitchTimerId);
    if (m_player) m_player->Stop();
    ShowWindow(m_hwnd, SW_HIDE);
    m_visible = false;
    m_current = nullptr;
    m_videosPlayed = 0;
}

void OverlayWindow::PlayNext()
{
    if (!m_library) return;

    // Stop if we've already played the allowed number of videos this break
    if (m_videosPlayed >= kVideosPerBreak)
    {
        LOG_INFO("OverlayWindow::PlayNext() — reached video limit");
        return;
    }

    m_current = m_library->Next();
    if (!m_current)
    {
        LOG_WARN("OverlayWindow::PlayNext() — no entry returned from library");
        return;
    }

    ++m_videosPlayed;
    LOG_INFOF("OverlayWindow: playing video " << m_videosPlayed << "/" << kVideosPerBreak
        << " '" << std::string(m_current->title.begin(), m_current->title.end()) << "'");

    if (m_player)
    {
        m_player->Stop();
        HRESULT hr = m_player->OpenFile(m_current->videoPath);
        if (FAILED(hr))
            LOG_ERRORF("OverlayWindow: OpenFile failed (0x" << std::hex << hr << ") for '"
                << std::string(m_current->videoPath.begin(), m_current->videoPath.end()) << "'");
    }

    // (Re)start the 30-second switch timer
    KillTimer(m_hwnd, kVideoSwitchTimerId);
    SetTimer(m_hwnd, kVideoSwitchTimerId, kVideoSwitchMs, nullptr);

    // Invalidate the panel child window to trigger a repaint of the info bar
    if (m_hwndPanel && IsWindow(m_hwndPanel))
        InvalidateRect(m_hwndPanel, nullptr, FALSE);
}

void OverlayWindow::OnPlaybackEnded()
{
    LOG_DEBUG("OverlayWindow: playback ended — advancing to next video");
    if (!m_visible) return;

    // Video finished before timer — restart it
    m_player->Restart();
}

// DrawInfoPanel paints into the child panel's own HDC.
// Coordinates are relative to the panel (origin 0,0), not the main window.
void OverlayWindow::DrawInfoPanel(HDC hdc)
{
    if (!m_current) return;

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBmp = CreateCompatibleBitmap(hdc, WIDTH, BAR_H);
    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, memBmp);

    RECT fillRc = { 0, 0, WIDTH, BAR_H };
    HBRUSH darkBrush = CreateSolidBrush(RGB(10, 10, 10));
    FillRect(memDC, &fillRc, darkBrush);
    DeleteObject(darkBrush);

    SetBkMode(memDC, TRANSPARENT);
    SetTextColor(memDC, RGB(255, 255, 255));
    HFONT oldFont = (HFONT)SelectObject(memDC, m_fontTitle);
    RECT titleRc = { 20, 0, WIDTH - 20, BAR_H / 2 + 4 };
    DrawTextW(memDC, m_current->title.c_str(), -1, &titleRc,
        DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    SetTextColor(memDC, RGB(190, 190, 190));
    SelectObject(memDC, m_fontDesc);
    
    TEXTMETRIC tm;
    GetTextMetrics(memDC, &tm);

    // Calculate line height: Height includes the character + the space above it
    long lineHeight = tm.tmHeight;
    long twoLineHeight = lineHeight * 2;

    // Set the RECT. We set the bottom based on our calculated height.
    RECT descRc;
    descRc.left = 20;
    descRc.top = BAR_H / 2 - 6;
    descRc.right = WIDTH - 20;
    descRc.bottom = descRc.top + twoLineHeight;

    // Draw with multi-line flags
    DrawTextW(memDC, m_current->description.c_str(), -1, &descRc,
        DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS | DT_EDITCONTROL);

    SelectObject(memDC, oldFont);

    BLENDFUNCTION bf = {};
    bf.BlendOp = AC_SRC_OVER;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = 0;
    // Destination y=0: panel's own origin is already at HEIGHT-BAR_H in parent coords
    AlphaBlend(hdc, 0, 0, WIDTH, BAR_H, memDC, 0, 0, WIDTH, BAR_H, bf);

    SelectObject(memDC, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(memDC);
}

// ----------------------------------------------------------------------------
// Panel child window proc — handles painting the info bar
// ----------------------------------------------------------------------------
LRESULT CALLBACK OverlayWindow::PanelWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    OverlayWindow* self = reinterpret_cast<OverlayWindow*>(
        GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    if (msg == WM_NCCREATE)
    {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = reinterpret_cast<OverlayWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }

    if (!self) return DefWindowProcW(hwnd, msg, wp, lp);

    switch (msg)
    {
    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        self->DrawInfoPanel(hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }

    // Forward input to the parent so Escape and clicks still work
    case WM_KEYDOWN:
        PostMessageW(GetParent(hwnd), WM_KEYDOWN, wp, lp);
        return 0;

    case WM_LBUTTONDOWN:
        PostMessageW(GetParent(hwnd), WM_LBUTTONDOWN, wp, lp);
        return 0;
    }

    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ----------------------------------------------------------------------------
// Main overlay window proc
// ----------------------------------------------------------------------------
LRESULT CALLBACK OverlayWindow::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    OverlayWindow* self = nullptr;

    if (msg == WM_NCCREATE)
    {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = reinterpret_cast<OverlayWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->m_hwnd = hwnd;
    }
    else
    {
        self = reinterpret_cast<OverlayWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (!self) return DefWindowProcW(hwnd, msg, wp, lp);

    switch (msg)
    {
    case WM_SIZE:
        if (self->m_player) self->m_player->ResizeVideo(LOWORD(lp), HIWORD(lp));
        // Keep panel pinned to the bottom edge
        if (self->m_hwndPanel && IsWindow(self->m_hwndPanel))
        {
            int w = LOWORD(lp);
            int h = HIWORD(lp);
            SetWindowPos(self->m_hwndPanel, HWND_TOP,
                0, h - BAR_H, w, BAR_H,
                SWP_NOACTIVATE);
        }
        return 0;

    case WM_TIMER:
        if (wp == kVideoSwitchTimerId)
        {
            LOG_DEBUG("OverlayWindow: 30-second timer fired — switching video");
            KillTimer(hwnd, kVideoSwitchTimerId);
            self->PlayNext();
        }
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc; GetClientRect(hwnd, &rc);
        HBRUSH br = CreateSolidBrush(RGB(0, 0, 0));
        FillRect(hdc, &rc, br);
        DeleteObject(br);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_KEYDOWN:
        if (wp == VK_ESCAPE)
        {
            LOG_INFO("OverlayWindow: Escape pressed — hiding");
            self->Hide();
        }
        return 0;

    case WM_APP_PLAYBACK_END:
        self->OnPlaybackEnded();
        return 0;

    case WM_LBUTTONDOWN:
        LOG_INFO("OverlayWindow: Mouse click detected — hiding");
        self->Hide();
        return 0;

    case WM_DESTROY:
        return 0;
    }

    return DefWindowProcW(hwnd, msg, wp, lp);
}