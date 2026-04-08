#include "pch.h"
#include "Logger.h"
#include <mutex>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <windows.h> // Required for WideCharToMultiByte

// Helper: Converts Wide string (UTF-16) to Narrow string (UTF-8)
std::string WideToUTF8(const std::wstring& wstr)
{
    if (wstr.empty()) return std::string();
    int size = WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), (int)wstr.size(), nullptr, 0, nullptr, nullptr);
    std::string result(size, 0);
    WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), (int)wstr.size(), &result[0], size, nullptr, nullptr);
    return result;
}

Logger& Logger::Instance()
{
    static Logger s_instance;
    return s_instance;
}

// ─── Log rotation ─────────────────────────────────────────────────────────────
//
// Given a base path like "C:\foo\StretchOverlay.log", produce numbered siblings:
//   StretchOverlay-00.log  (most recent)
//   StretchOverlay-01.log
//   ...
//   StretchOverlay-13.log  (oldest kept)
//
// On each startup:
//   1. Delete slot (kMaxLogs-1) if it exists, so we never exceed the limit.
//   2. Shift every existing numbered log up by one slot (12→13, 11→12, … 00→01).
//   3. Open a fresh StretchOverlay-00.log for this session.

static constexpr int kMaxLogs = 14;

// Build "C:\foo\StretchOverlay-07.log" from base path "C:\foo\StretchOverlay.log"
static std::wstring NumberedPath(const std::wstring& basePath, int index)
{
    // Split at the last '.' to insert the index before the extension.
    size_t dot = basePath.rfind(L'.');
    std::wstring stem = (dot != std::wstring::npos) ? basePath.substr(0, dot) : basePath;
    std::wstring ext = (dot != std::wstring::npos) ? basePath.substr(dot) : L"";

    wchar_t suffix[8];
    swprintf_s(suffix, L"-%02d", index);

    return stem + suffix + ext;
}

static void RotateLogs(const std::wstring& basePath)
{
    // Step 1: delete the oldest slot so the shift below never overflows
    std::wstring oldest = NumberedPath(basePath, kMaxLogs - 1);
    if (fs::exists(oldest))
        fs::remove(oldest);

    // Step 2: shift 12→13, 11→12, … 00→01
    for (int i = kMaxLogs - 2; i >= 0; --i)
    {
        std::wstring src = NumberedPath(basePath, i);
        std::wstring dst = NumberedPath(basePath, i + 1);
        if (fs::exists(src))
            fs::rename(src, dst);
    }
}

// ─── Logger public API ────────────────────────────────────────────────────────

void Logger::Open(const std::wstring& basePath)
{
    std::lock_guard<std::mutex> lock(m_mutex);

    RotateLogs(basePath);

    std::wstring activePath = NumberedPath(basePath, 0);
    m_file.open(activePath, std::ios::out | std::ios::trunc);
    if (m_file.is_open())
    {
        m_file << WideToUTF8(L"============================================================\n");
        m_file << WideToUTF8(L"  StretchOverlay  started  " + Timestamp() + L"\n");
        m_file << WideToUTF8(L"============================================================\n");
        m_file.flush();
    }
    OutputDebugStringW((L"[StretchOverlay] Logger opened: " + activePath + L"\n").c_str());
}

void Logger::Close()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_file.is_open())
    {
        m_file << WideToUTF8(L"============================================================\n");
        m_file << WideToUTF8(L"  StretchOverlay  stopped  " + Timestamp() + L"\n");
        m_file << WideToUTF8(L"============================================================\n");
        m_file.close();
    }
}

const wchar_t* Logger::LevelStr(LogLevel l)
{
    switch (l)
    {
    case LogLevel::Debug: return L"DBG";
    case LogLevel::Info:  return L"INF";
    case LogLevel::Warn:  return L"WRN";
    case LogLevel::Error: return L"ERR";
    default:              return L"???";
    }
}

std::wstring Logger::Timestamp()
{
    auto now = std::chrono::system_clock::now();
    auto time = std::chrono::system_clock::to_time_t(now);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()) % 1000;

    std::tm tm_buf{};
    localtime_s(&tm_buf, &time);

    std::wostringstream ss;
    ss << std::put_time(&tm_buf, L"%Y-%m-%d %H:%M:%S")
        << L'.' << std::setfill(L'0') << std::setw(3) << ms.count();
    return ss.str();
}

std::wstring Logger::ShortFile(const char* path)
{
    std::string p(path);
    size_t slash = p.find_last_of("/\\");
    std::string name = (slash != std::string::npos) ? p.substr(slash + 1) : p;
    return std::wstring(name.begin(), name.end());
}

void Logger::Log(LogLevel level, const char* file, int line, const std::string& msg)
{
    if (msg.empty()) { Log(level, file, line, L""); return; }

    // Convert UTF-8 input string to Wide for internal processing
    int len = MultiByteToWideChar(CP_UTF8, 0, msg.c_str(), (int)msg.length(), nullptr, 0);
    std::wstring wmsg(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, msg.c_str(), (int)msg.length(), wmsg.data(), len);

    Log(level, file, line, wmsg);
}

void Logger::Log(LogLevel level, const char* file, int line, const std::wstring& msg)
{
    if (level < m_minLevel) return;

    std::wstring ts = Timestamp();
    std::wstring srcFile = ShortFile(file);

    std::wostringstream entry;
    entry << ts
        << L"  " << LevelStr(level)
        << L"  [" << srcFile << L":" << line << L"]  "
        << msg << L"\n";

    std::wstring line_wstr = entry.str();

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_file.is_open())
        {
            m_file << WideToUTF8(line_wstr);

            if (level >= LogLevel::Warn)
                m_file.flush();
        }
    }

    // Mirroring to debug console still uses Wide
    OutputDebugStringW(line_wstr.c_str());
}