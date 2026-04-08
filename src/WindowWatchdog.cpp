#include "pch.h"
#include "Logger.h"
#include "WindowWatchdog.h"

// ─── Phase 1: find a visible window matching class name only ─────────────────

struct ClassEnumData
{
    const WatchTarget* target;
    HWND               found;   // first matching HWND, or nullptr
};

static BOOL CALLBACK ClassEnumProc(HWND hwnd, LPARAM lParam)
{
    auto* data = reinterpret_cast<ClassEnumData*>(lParam);
    if (!IsWindowVisible(hwnd)) return TRUE;

    if (!data->target->className.empty())
    {
        wchar_t cls[256] = {};
        GetClassNameW(hwnd, cls, _countof(cls));
        if (data->target->className != cls) return TRUE;
    }

    data->found = hwnd;
    return FALSE;   // stop enumeration
}

// ─── Phase 2: check whether a specific HWND now has the right title ──────────

static bool TitleMatches(HWND hwnd, const std::wstring& title)
{
    if (title.empty()) return true;
    wchar_t buf[512] = {};
    GetWindowTextW(hwnd, buf, _countof(buf));
    return std::wstring(buf).find(title) != std::wstring::npos;
}

// ─── Main visibility check ───────────────────────────────────────────────────
//
// Strategy:
//   1. Find a visible window whose class matches (fast, single pass).
//   2. If a title filter is also set, poll that specific HWND for up to
//      kTitleWaitMs in kTitlePollMs increments — this handles the race where
//      Workrave opens with class "Workrave" but renames itself "Rest Break"
//      ~10 ms later.
//   3. Return true only when both class AND title match.

static constexpr DWORD kTitleWaitMs = 100;  // max time to wait for title change
static constexpr DWORD kTitlePollMs = 10;   // polling granularity

static bool IsTargetVisible(const WatchTarget& target)
{
    // Phase 1 — find by class (or any visible window if no class filter)
    ClassEnumData classData = { &target, nullptr };
    EnumWindows(ClassEnumProc, reinterpret_cast<LPARAM>(&classData));

    if (!classData.found)
        return false;   // no window with matching class exists

    // If there's no title filter we're done
    if (target.title.empty())
    {
        LOG_DEBUG("WindowWatchdog: class-only match found");
        return true;
    }

    // Phase 2 — wait up to kTitleWaitMs for the title to settle
    HWND hwnd = classData.found;
    DWORD elapsed = 0;

    while (true)
    {
        if (TitleMatches(hwnd, target.title))
        {
            if (elapsed > 0)
                LOG_DEBUGF("WindowWatchdog: title matched after " << elapsed << " ms wait");
            else
                LOG_DEBUG("WindowWatchdog: class and title matched immediately");
            return true;
        }

        if (elapsed >= kTitleWaitMs)
            break;

        Sleep(kTitlePollMs);
        elapsed += kTitlePollMs;

        // Re-check the HWND is still alive and visible
        if (!IsWindow(hwnd) || !IsWindowVisible(hwnd))
        {
            LOG_DEBUG("WindowWatchdog: candidate window disappeared while waiting for title");
            return false;
        }
    }

    LOG_DEBUGF("WindowWatchdog: class matched but title did not appear within "
               << kTitleWaitMs << " ms");
    return false;
}

// ─── WindowWatchdog ──────────────────────────────────────────────────────────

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
