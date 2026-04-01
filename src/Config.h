#pragma once
#include "pch.h"

struct AppConfig
{
    std::wstring watchTitle;      // Window title substring to watch
    std::wstring watchClassName;  // Window class name to watch
    std::wstring stretchFolder;   // Path to stretches folder
    DWORD        pollIntervalMs = 500;
};

// Loads/saves config from an INI file next to the EXE
class ConfigManager
{
public:
    static AppConfig Load(const std::wstring& iniPath);
    static void      Save(const std::wstring& iniPath, const AppConfig& cfg);

    static std::wstring GetDefaultIniPath();
};

// Simple modal settings dialog
class SettingsDialog
{
public:
    // Returns true if user pressed OK
    static bool Show(HWND parent, AppConfig& cfg, HINSTANCE hInst);
};
