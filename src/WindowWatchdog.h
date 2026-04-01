#pragma once
#include "pch.h"
#include <thread>
#include <atomic>

// Callback signatures
using WindowAppearedCallback = std::function<void()>;
using WindowVanishedCallback = std::function<void()>;

struct WatchTarget
{
    std::wstring title;      // Substring match (empty = ignore)
    std::wstring className;  // Exact match (empty = ignore)
};

// Polls in a background thread for a window matching the target.
// Fires appeared/vanished callbacks on the main message queue.
class WindowWatchdog
{
public:
    WindowWatchdog(HWND notifyHwnd, UINT appearedMsg, UINT vanishedMsg);
    ~WindowWatchdog();

    void SetTarget(const WatchTarget& target);
    void Start(DWORD pollIntervalMs = 300);
    void Stop();

private:
    void ThreadProc();

    HWND    m_notify;
    UINT    m_appearedMsg;
    UINT    m_vanishedMsg;

    WatchTarget         m_target;
    std::thread         m_thread;
    std::atomic<bool>   m_running{ false };
    std::atomic<bool>   m_wasVisible{ false };
    DWORD               m_interval = 300;
};
