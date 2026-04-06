#pragma once
#include "pch.h"
#include "VideoPlayer.h"
#include "StretchLibrary.h"

#define WM_APP_PLAYBACK_END  (WM_APP + 2)

static constexpr UINT_PTR kVideoSwitchTimerId = 1;
static constexpr UINT     kVideoSwitchMs = 30000;  // 30 seconds
static constexpr int      kVideosPerBreak = 2;

class OverlayWindow
{
public:
    OverlayWindow();
    ~OverlayWindow();

    HRESULT Create(HINSTANCE hInst, StretchLibrary* pLibrary);
    void    Show();
    void    Hide();
    bool    IsVisible() const { return m_visible; }

    HWND    Hwnd() const { return m_hwnd; }

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static LRESULT CALLBACK PanelWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

private:
    void    PlayNext();
    void    OnPlaybackEnded();
    void    CenterOnPrimaryMonitor();
    void    DrawInfoPanel(HDC hdc);

    HWND            m_hwnd = nullptr;
    HWND            m_hwndPanel = nullptr;  // child window for info panel (sits above video)
    bool            m_visible = false;
    StretchLibrary* m_library = nullptr;

    std::unique_ptr<VideoPlayer>    m_player;
    const StretchEntry* m_current = nullptr;
    int                             m_videosPlayed = 0;   // resets each Show()

    static constexpr int WIDTH = 1280;
    static constexpr int HEIGHT = 720;
    static constexpr int BAR_H = 110;

    // Info panel text rendering
    HFONT   m_fontTitle = nullptr;
    HFONT   m_fontDesc = nullptr;
};