#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <windowsx.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mferror.h>
#include <mfreadwrite.h>
#include <evr.h>
#include <d3d9.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <shlobj.h>       // BROWSEINFOW, SHBrowseForFolderW, SHGetPathFromIDListW
#include <commctrl.h>
#include <dwmapi.h>
#include <propvarutil.h>  // PropVariantInit / PropVariantClear

#include <string>
#include <vector>
#include <memory>
#include <random>
#include <algorithm>
#include <numeric>        // std::iota
#include <filesystem>
#include <fstream>
#include <functional>
#include <thread>         // std::thread
#include <atomic>         // std::atomic
#include <cassert>
#include <stdexcept>
#include <sstream>

// nlohmann/json (single-header, bundled)
#include "json.hpp"

using json = nlohmann::json;
namespace fs = std::filesystem;

#pragma comment(lib, "mf.lib")
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "evr.lib")
#pragma comment(lib, "d3d9.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "msimg32.lib")
#pragma comment(lib, "strmiids.lib")
