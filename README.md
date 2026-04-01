# StretchOverlay

A Windows native (C++ / Win32) application that automatically shows a **borderless 1280×720 video overlay** on your primary monitor whenever a specific application window appears — and hides it when that window closes. Videos are selected randomly from a folder without repeating until the full list has been shown, and the same stretch is never shown twice in a row across reshuffles.

---

## How It Works

```
Target window appears  →  overlay shown   →  random stretch video plays (loops through queue)
Target window closes   →  overlay hidden  →  video stops
```

- Videos are picked from a **shuffled queue**. Once every video has played once, the list reshuffles — guaranteeing no repeat until the whole catalogue is exhausted.
- The last video played is remembered across reshuffles so it is never immediately repeated.
- The overlay is **borderless, undecorated, always-on-top**, centered on the **primary monitor** at exactly **1280×720**.
- A **semi-transparent info bar** at the bottom shows the stretch title and description from the `.json` metadata.
- Pressing **Escape** dismisses the overlay manually.
- The app lives in the **system tray** and has no taskbar presence.

---

## Requirements

| Requirement | Version |
|---|---|
| Windows | 10 or 11 (x64) |
| Visual Studio | 2022 (v143 toolset) |
| Windows SDK | 10.0 (any recent build) |
| C++ Standard | C++20 |
| Media Foundation | Included with Windows 10/11 |

> **No third-party runtime dependencies.** Media Foundation (`mf.lib`, `mfplat.lib`, `evr.lib`) ships with Windows. No VLC, DirectShow filters, or codec packs needed for standard H.264 MP4 files.

---

## Building

1. Open **`StretchOverlay.sln`** in Visual Studio 2022.
2. Select **Release | x64** (or Debug | x64).
3. Press **Ctrl+Shift+B** to build.
4. Output lands in `x64\Release\StretchOverlay.exe`.

### What gets compiled

| File | Purpose |
|---|---|
| `src/main.cpp` | Entry point, tray icon, message loop, wires everything together |
| `src/OverlayWindow.cpp/.h` | Borderless 1280×720 overlay window + info panel rendering |
| `src/VideoPlayer.cpp/.h` | Media Foundation session + EVR presenter (actual video playback) |
| `src/StretchLibrary.cpp/.h` | Scans the stretches folder, manages the anti-repeat shuffle queue |
| `src/WindowWatchdog.cpp/.h` | Background thread polling `EnumWindows` for the target window |
| `src/Config.cpp/.h` | INI-based config load/save + in-memory settings dialog |
| `src/json.hpp` | Minimal JSON parser (subset of nlohmann/json API) |
| `src/pch.h/.cpp` | Precompiled header (Win32, MF, STL) |

---

## Configuration

On **first launch** the Settings dialog opens automatically. Settings are saved to `StretchOverlay.ini` next to the `.exe`.

| Setting | Description |
|---|---|
| **Watch Window Title** | Substring of the target window's title bar text. Leave empty to match any title. |
| **Window Class Name** | Exact Win32 class name of the target window. Leave empty to match any class. |
| **Stretches Folder** | Folder containing your `.mp4` + `.json` pairs. |
| **Poll Interval (ms)** | How often (milliseconds) to check for the target window. Default: 500. |

You can reopen Settings at any time via the **system tray icon → right-click → Settings...**.

### Finding a Window's Title and Class Name

Run this in PowerShell while your target app is open:

```powershell
Add-Type @"
using System;
using System.Runtime.InteropServices;
using System.Text;
public class WinHelper {
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
}
"@
$hwnd = [WinHelper]::GetForegroundWindow()
$title = New-Object System.Text.StringBuilder 256
$class = New-Object System.Text.StringBuilder 256
[WinHelper]::GetWindowText($hwnd, $title, 256) | Out-Null
[WinHelper]::GetClassName($hwnd, $class, 256) | Out-Null
Write-Host "Title: $title"
Write-Host "Class: $class"
```

Click on your target window first, then run the script.

**Common examples:**

| Application | Title (substring) | Class Name |
|---|---|---|
| Microsoft Teams (new) | `Microsoft Teams` | `TeamsWebView` |
| Zoom Meeting | `Zoom Meeting` | `ZPContentViewWndClass` |
| Any Teams call | `Teams` | *(leave empty)* |
| Discord | `Discord` | `Chrome_WidgetWin_1` |

---

## Adding Stretches

Place pairs of files in your configured stretches folder:

```
stretches/
  neck_rolls.json
  neck_rolls.mp4
  shoulder_shrugs.json
  shoulder_shrugs.mp4
  wrist_flexor.json
  wrist_flexor.mp4
  ...
```

### JSON Format

```json
{
    "title": "Neck Rolls",
    "description": "Gently roll your head in slow circles to release neck tension."
}
```

| Field | Required | Description |
|---|---|---|
| `title` | Yes | Displayed in the overlay's info bar (bold, large) |
| `description` | No | Subtitle shown below the title |

- The filename stem must match exactly: `neck_rolls.json` ↔ `neck_rolls.mp4`
- Supported video format: **H.264 MP4** (natively decoded by Windows Media Foundation, no codec install needed)
- Recommended resolution: **1280×720** (the overlay is exactly this size; video will fill it)
- If a `.json` file has no matching `.mp4`, that entry is silently skipped

---

## Shuffle / Anti-Repeat Logic

```
Library = [A, B, C, D, E]

Queue 1 (shuffled): [C, A, E, B, D]   → plays in this order
Queue 2 (reshuffled): cannot start with D → e.g. [B, E, C, A, D]
Queue 3: cannot start with D → ...
```

- All videos play before any repeats.
- When the queue exhausts and reshuffles, the **first item of the new queue is guaranteed not to be the same as the last item played**.
- This is enforced with a simple swap after shuffling if needed.

---

## Overlay Controls

| Key / Action | Effect |
|---|---|
| **Esc** | Dismiss overlay (re-appears next time target window is detected) |
| Tray icon → right-click | Open menu (Settings / Exit) |

The overlay has `WS_EX_NOACTIVATE` so it **never steals focus** from your active window.

---

## Architecture Notes

### Video Playback (Media Foundation + EVR)
`VideoPlayer` uses:
- **`IMFMediaSession`** — manages the pipeline
- **`IMFSourceResolver`** — creates the source from a file path  
- **`MFCreateVideoRendererActivate`** — creates the Enhanced Video Renderer (EVR) output node
- **`IMFVideoDisplayControl`** — resize callback when the window changes size
- A dedicated **event thread** calls `IMFMediaSession::GetEvent` in a blocking loop and fires `WM_APP_PLAYBACK_END` to the main thread when the video ends

### Window Detection (WindowWatchdog)
- A background thread calls `EnumWindows` every N ms
- Matches are done by **class name (exact)** and/or **title (substring)**
- State changes post `WM_APP_TARGET_APPEARED` / `WM_APP_TARGET_VANISHED` to the host HWND — all UI updates happen on the main thread

### No-flicker Rendering
- `WS_EX_NOACTIVATE` prevents focus theft
- `WM_ERASEBKGND` returns 1 (suppressed) — EVR owns the client area
- The info panel is alpha-blended using `AlphaBlend()` into a memory DC, then blitted — no GDI flicker

---

## Troubleshooting

| Problem | Likely Cause | Fix |
|---|---|---|
| Overlay never appears | Wrong title/class | Use PowerShell snippet above to find exact values |
| Black window, no video | Codec issue | Ensure video is H.264 MP4 (re-encode with HandBrake if needed) |
| Video plays but no audio | SAR not initialized | Check Windows audio device is set as default |
| "Failed to initialize video player" | MF not available | Rare on Windows 10/11; run Windows Update |
| Overlay appears on wrong monitor | Multi-monitor setup | App always uses `MONITOR_DEFAULTTOPRIMARY` — ensure primary monitor is set correctly in Display Settings |
| Stretches folder not loading | Path mismatch | Open Settings, re-browse to the folder, click OK |

---

## Project Structure

```
StretchOverlay/
├── StretchOverlay.sln          ← Open this in Visual Studio 2022
├── StretchOverlay.vcxproj      ← Project file (x64, C++20, v143)
├── stretches/                  ← Put your .mp4 + .json pairs here
│   ├── neck_rolls.json
│   ├── neck_rolls.mp4          ← (add your own MP4s)
│   ├── shoulder_shrugs.json
│   └── ...
└── src/
    ├── pch.h / pch.cpp         ← Precompiled header
    ├── main.cpp                ← WinMain, tray, message loop
    ├── OverlayWindow.h/.cpp    ← Borderless overlay + info bar
    ├── VideoPlayer.h/.cpp      ← MF + EVR video player
    ├── StretchLibrary.h/.cpp   ← Folder scan + shuffle queue
    ├── WindowWatchdog.h/.cpp   ← Background EnumWindows poller
    ├── Config.h/.cpp           ← INI config + settings dialog
    ├── resource.h              ← Resource ID constants
    └── json.hpp                ← Minimal JSON parser
```

---

## License

MIT — do whatever you want with it.
