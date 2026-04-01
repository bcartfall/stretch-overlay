#pragma once
#include "pch.h"
#include "VideoPlayer.h"
#include "StretchLibrary.h"

#define WM_APP_PLAYBACK_END  (WM_APP + 2)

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
    static LRESULT CALLBACK PanelWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp); // New procedure

private:
    void    PlayNext();
    void    OnPlaybackEnded();
    void    CenterOnPrimaryMonitor();
    void    DrawInfoPanel(HDC hdc); // Simplified signature

    HWND            m_hwnd = nullptr;
    HWND            m_hwndPanel = nullptr; // New child window handle
    bool            m_visible = false;
    StretchLibrary* m_library = nullptr;

    std::unique_ptr<VideoPlayer>    m_player;
    const StretchEntry* m_current = nullptr;

    static constexpr int WIDTH = 1280;
    static constexpr int HEIGHT = 720;
    static constexpr int PANEL_HEIGHT = 90; // Moved from local constant

    HFONT   m_fontTitle = nullptr;
    HFONT   m_fontDesc = nullptr;
};