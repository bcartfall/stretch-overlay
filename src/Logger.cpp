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

void Logger::Open(const std::wstring& path)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_file.open(path, std::ios::out | std::ios::app);
    if (m_file.is_open())
    {
        // Wrap headers in WideToUTF8 to preserve box-drawing characters
        m_file << "\n";
        m_file << WideToUTF8(L"════════════════════════════════════════════════════════════\n");
        m_file << WideToUTF8(L"  StretchOverlay  started  " + Timestamp() + L"\n");
        m_file << WideToUTF8(L"════════════════════════════════════════════════════════════\n");
        m_file.flush();
    }
    OutputDebugStringW(L"[StretchOverlay] Logger opened\n");
}

void Logger::Close()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_file.is_open())
    {
        m_file << WideToUTF8(L"────────────────────────────────────────────────────────────\n");
        m_file << WideToUTF8(L"  StretchOverlay  stopped  " + Timestamp() + L"\n");
        m_file << WideToUTF8(L"────────────────────────────────────────────────────────────\n");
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
            // Convert the final wide-string line to UTF-8 before writing to file
            m_file << WideToUTF8(line_wstr);

            if (level >= LogLevel::Warn)
                m_file.flush();
        }
    }

    // Mirroring to debug console still uses Wide
    OutputDebugStringW(line_wstr.c_str());
}