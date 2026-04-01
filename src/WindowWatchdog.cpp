#include "pch.h"
#include "Logger.h"
#include "WindowWatchdog.h"

struct EnumData
{
    const WatchTarget* target;
    bool               found;
};

static BOOL CALLBACK EnumWindowsProc(HWND hwnd, LPARAM lParam)
{
    auto* data = reinterpret_cast<EnumData*>(lParam);
    if (!IsWindowVisible(hwnd)) return TRUE;

    if (!data->target->className.empty())
    {
        wchar_t cls[256] = {};
        GetClassNameW(hwnd, cls, _countof(cls));

        // Convert wchar_t array to a narrow std::string
        std::wstring ws(cls);
        std::string sCls(ws.begin(), ws.end());

        //LOG_DEBUGF("Window opened with className: '" << sCls << "'");

        if (data->target->className != cls) return TRUE;
    }

    if (!data->target->title.empty())
    {
        wchar_t title[512] = {};
        GetWindowTextW(hwnd, title, _countof(title));

        // Convert wchar_t array to a narrow std::string
        std::wstring ws(title);
        std::string sTitle(ws.begin(), ws.end());

        //LOG_DEBUGF("Window opened with title: '" << sTitle << "'");

        if (std::wstring(title).find(data->target->title) == std::wstring::npos)
            return TRUE;
    }

    LOG_DEBUG("Window opened with correct className and title.");

    data->found = true;
    return FALSE;
}

static bool IsTargetVisible(const WatchTarget& target)
{
    EnumData data = { &target, false };
    EnumWindows(EnumWindowsProc, reinterpret_cast<LPARAM>(&data));
    return data.found;
}

WindowWatchdog::WindowWatchdog(HWND notifyHwnd, UINT appearedMsg, UINT vanishedMsg)
    : m_notify(notifyHwnd), m_appearedMsg(appearedMsg), m_vanishedMsg(vanishedMsg)
{
    LOG_DEBUG("WindowWatchdog created");
}

WindowWatchdog::~WindowWatchdog() { Stop(); }

void WindowWatchdog::SetTarget(const WatchTarget& target)
{
    m_target = target;
    LOG_INFOF("WindowWatchdog: target set — title='"
              << std::string(target.title.begin(),     target.title.end())     << "'"
              << "  class='"
              << std::string(target.className.begin(), target.className.end()) << "'");
}

void WindowWatchdog::Start(DWORD pollIntervalMs)
{
    m_interval = pollIntervalMs;
    m_running  = true;
    m_thread   = std::thread(&WindowWatchdog::ThreadProc, this);
    LOG_INFOF("WindowWatchdog: polling started (interval " << pollIntervalMs << " ms)");
}

void WindowWatchdog::Stop()
{
    if (!m_running) return;
    LOG_DEBUG("WindowWatchdog: stopping");
    m_running = false;
    if (m_thread.joinable()) m_thread.join();
    LOG_DEBUG("WindowWatchdog: stopped");
}

void WindowWatchdog::ThreadProc()
{
    LOG_DEBUG("WindowWatchdog: poll thread started");

    while (m_running)
    {
        bool now = IsTargetVisible(m_target);

        if (now && !m_wasVisible)
        {
            m_wasVisible = true;
            LOG_INFO("WindowWatchdog: target window APPEARED");
            PostMessageW(m_notify, m_appearedMsg, 0, 0);
        }
        else if (!now && m_wasVisible)
        {
            m_wasVisible = false;
            LOG_INFO("WindowWatchdog: target window VANISHED");
            PostMessageW(m_notify, m_vanishedMsg, 0, 0);
        }

        Sleep(m_interval);
    }

    LOG_DEBUG("WindowWatchdog: poll thread exiting");
}
