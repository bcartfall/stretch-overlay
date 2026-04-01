#pragma once
#include "pch.h"
#include <thread>
#include <atomic>

// Callback fired when video playback ends
using PlaybackEndedCallback = std::function<void()>;

class VideoPlayer
{
public:
    VideoPlayer();
    ~VideoPlayer();

    HRESULT Initialize(HWND hwndVideo);
    HRESULT OpenFile(const std::wstring& path);
    HRESULT Play();
    HRESULT Stop();
    HRESULT Restart();
    HRESULT Shutdown();

    void    SetEndedCallback(PlaybackEndedCallback cb) { m_endedCb = cb; }

    // Must be called from the window that owns the EVR presenter
    void    HandleSessionEvent(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

    // Resize the EVR presenter to match the window
    void    ResizeVideo(UINT width, UINT height);

    bool    IsPlaying() const { return m_isPlaying; }

private:
    HRESULT CreateSession();
    HRESULT CreateTopology(const std::wstring& path);
    HRESULT AddSourceNode(IMFTopology* pTopology, IMFMediaSource* pSource,
                          IMFPresentationDescriptor* pPD, IMFStreamDescriptor* pSD,
                          IMFTopologyNode** ppNode);
    HRESULT AddOutputNode(IMFTopology* pTopology, IMFActivate* pActivate,
                          DWORD dwId, IMFTopologyNode** ppNode);
    void    TearDownSession();

    HWND                        m_hwndVideo = nullptr;
    IMFMediaSession*            m_pSession  = nullptr;
    IMFMediaSource*             m_pSource   = nullptr;
    IMFVideoDisplayControl*     m_pVideoDisplay = nullptr;
    HANDLE                      m_hAsyncEvent   = nullptr;

    std::thread                 m_eventThread;
    std::atomic<bool>           m_running{ false };
    std::atomic<bool>           m_isPlaying{ false };

    PlaybackEndedCallback       m_endedCb;

    void EventLoop();
};
