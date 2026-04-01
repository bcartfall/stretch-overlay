#pragma once
#include "pch.h"
#include <fstream>
#include <mutex>
#include <chrono>
#include <iomanip>
#include <sstream>
#include <string>

enum class LogLevel { Debug, Info, Warn, Error };

class Logger
{
public:
    static Logger& Instance();

    void Open(const std::wstring& path);   // Call once at startup
    void SetMinLevel(LogLevel level) { m_minLevel = level; }

    void Log(LogLevel level, const char* file, int line, const std::string& msg);
    void Log(LogLevel level, const char* file, int line, const std::wstring& msg);

    // Convenience: flush and close (called at shutdown)
    void Close();

private:
    Logger() = default;
    ~Logger() { Close(); }

    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    std::ofstream   m_file;             // Changed to narrow stream for UTF-8 compatibility
    std::mutex      m_mutex;
    LogLevel        m_minLevel = LogLevel::Debug;

    static const wchar_t* LevelStr(LogLevel l);
    static std::wstring   Timestamp();
    static std::wstring   ShortFile(const char* path);
};

// ── Macros ────────────────────────────────────────────────────────────────────

#define LOG_DEBUG(msg) Logger::Instance().Log(LogLevel::Debug, __FILE__, __LINE__, msg)
#define LOG_INFO(msg)  Logger::Instance().Log(LogLevel::Info,  __FILE__, __LINE__, msg)
#define LOG_WARN(msg)  Logger::Instance().Log(LogLevel::Warn,  __FILE__, __LINE__, msg)
#define LOG_ERROR(msg) Logger::Instance().Log(LogLevel::Error, __FILE__, __LINE__, msg)

#define LOG_DEBUGF(expr) do { std::ostringstream _ss; _ss << expr; LOG_DEBUG(_ss.str()); } while(0)
#define LOG_INFOF(expr)  do { std::ostringstream _ss; _ss << expr; LOG_INFO (_ss.str()); } while(0)
#define LOG_WARNF(expr)  do { std::ostringstream _ss; _ss << expr; LOG_WARN (_ss.str()); } while(0)
#define LOG_ERRORF(expr) do { std::ostringstream _ss; _ss << expr; LOG_ERROR(_ss.str()); } while(0)