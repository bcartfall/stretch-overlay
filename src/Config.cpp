#include "pch.h"
#include "Config.h"
#include "resource.h"

// ─── Helpers ────────────────────────────────────────────────────────────────

static std::wstring ReadIni(const std::wstring& path, const wchar_t* sec, const wchar_t* key,
                            const wchar_t* def = L"")
{
    wchar_t buf[1024] = {};
    GetPrivateProfileStringW(sec, key, def, buf, _countof(buf), path.c_str());
    return buf;
}

static void WriteIni(const std::wstring& path, const wchar_t* sec, const wchar_t* key,
                     const std::wstring& val)
{
    WritePrivateProfileStringW(sec, key, val.c_str(), path.c_str());
}

// ─── ConfigManager ──────────────────────────────────────────────────────────

std::wstring ConfigManager::GetDefaultIniPath()
{
    wchar_t exePath[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    PathRemoveFileSpecW(exePath);
    return std::wstring(exePath) + L"\\StretchOverlay.ini";
}

AppConfig ConfigManager::Load(const std::wstring& iniPath)
{
    AppConfig cfg;
    cfg.watchTitle     = ReadIni(iniPath, L"Watch", L"Title",        L"");
    cfg.watchClassName = ReadIni(iniPath, L"Watch", L"ClassName",    L"");
    cfg.stretchFolder  = ReadIni(iniPath, L"Paths", L"StretchFolder", L"");
    cfg.pollIntervalMs = (DWORD)_wtoi(ReadIni(iniPath, L"Watch", L"PollMs", L"500").c_str());
    if (cfg.pollIntervalMs < 100) cfg.pollIntervalMs = 100;
    return cfg;
}

void ConfigManager::Save(const std::wstring& iniPath, const AppConfig& cfg)
{
    WriteIni(iniPath, L"Watch", L"Title",        cfg.watchTitle);
    WriteIni(iniPath, L"Watch", L"ClassName",    cfg.watchClassName);
    WriteIni(iniPath, L"Watch", L"PollMs",       std::to_wstring(cfg.pollIntervalMs));
    WriteIni(iniPath, L"Paths", L"StretchFolder", cfg.stretchFolder);
}

// ─── SettingsDialog ─────────────────────────────────────────────────────────

// We build the dialog procedurally to avoid needing a .rc dependency at this stage
struct DlgCtx { AppConfig* cfg; };

static INT_PTR CALLBACK SettingsDlgProc(HWND hDlg, UINT msg, WPARAM wp, LPARAM lp)
{
    auto* ctx = reinterpret_cast<DlgCtx*>(GetWindowLongPtrW(hDlg, GWLP_USERDATA));

    switch (msg)
    {
    case WM_INITDIALOG:
    {
        ctx = reinterpret_cast<DlgCtx*>(lp);
        SetWindowLongPtrW(hDlg, GWLP_USERDATA, (LONG_PTR)ctx);

        SetDlgItemTextW(hDlg, 101, ctx->cfg->watchTitle.c_str());
        SetDlgItemTextW(hDlg, 102, ctx->cfg->watchClassName.c_str());
        SetDlgItemTextW(hDlg, 103, ctx->cfg->stretchFolder.c_str());
        SetDlgItemInt  (hDlg, 104, ctx->cfg->pollIntervalMs, FALSE);
        return TRUE;
    }
    case WM_COMMAND:
    {
        int id = LOWORD(wp);
        if (id == 105) // Browse folder
        {
            // Use SHBrowseForFolder
            BROWSEINFOW bi = {};
            bi.hwndOwner = hDlg;
            bi.lpszTitle = L"Select Stretches Folder";
            bi.ulFlags   = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
            PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
            if (pidl)
            {
                wchar_t path[MAX_PATH] = {};
                SHGetPathFromIDListW(pidl, path);
                CoTaskMemFree(pidl);
                SetDlgItemTextW(hDlg, 103, path);
            }
            return TRUE;
        }
        if (id == IDOK)
        {
            wchar_t buf[512] = {};
            GetDlgItemTextW(hDlg, 101, buf, _countof(buf)); ctx->cfg->watchTitle     = buf;
            GetDlgItemTextW(hDlg, 102, buf, _countof(buf)); ctx->cfg->watchClassName = buf;
            GetDlgItemTextW(hDlg, 103, buf, _countof(buf)); ctx->cfg->stretchFolder  = buf;

            BOOL ok;
            DWORD ms = GetDlgItemInt(hDlg, 104, &ok, FALSE);
            if (ok && ms >= 100) ctx->cfg->pollIntervalMs = ms;

            EndDialog(hDlg, IDOK);
            return TRUE;
        }
        if (id == IDCANCEL)
        {
            EndDialog(hDlg, IDCANCEL);
            return TRUE;
        }
        break;
    }
    }
    return FALSE;
}

// Build a dialog template in memory
static std::vector<WORD> BuildDialogTemplate()
{
    // DLGTEMPLATE + items packed manually
    // We'll use CreateDialogIndirectParam with a hand-crafted template
    std::vector<WORD> tpl;

    auto push = [&](WORD w) { tpl.push_back(w); };
    auto pushDW = [&](DWORD dw) { push(LOWORD(dw)); push(HIWORD(dw)); };
    auto pushStr = [&](const wchar_t* s) {
        while (*s) push((WORD)*s++);
        push(0);
    };
    auto align = [&]() { if (tpl.size() % 2 != 0) push(0); };

    // DLGTEMPLATE
    pushDW(DS_SETFONT | DS_MODALFRAME | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU);
    push(0); push(0);   // extended style
    WORD numItems = 11;
    push(numItems);
    push(0); push(0); push(420); push(180); // x,y,cx,cy
    push(0);            // menu
    push(0);            // window class
    pushStr(L"Stretch Overlay Settings");
    // font
    push(9);
    pushStr(L"Segoe UI");
    align();

    auto item = [&](DWORD style, DWORD exStyle, short x, short y, short w, short h,
                    WORD id, const wchar_t* cls, const wchar_t* text)
    {
        align();
        pushDW(style | WS_VISIBLE | WS_CHILD);
        pushDW(exStyle);
        push((WORD)x); push((WORD)y); push((WORD)w); push((WORD)h);
        push(id);
        pushStr(cls);
        pushStr(text);
        push(0); // extra data
    };

    // Label: Watch Title
    item(SS_LEFT, 0, 10, 14, 100, 12, 0xFFFF, L"STATIC", L"Watch Window Title:");
    item(WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, 115, 12, 290, 14, 101, L"EDIT", L"");

    // Label: Class Name
    item(SS_LEFT, 0, 10, 34, 100, 12, 0xFFFF, L"STATIC", L"Window Class Name:");
    item(WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, 115, 32, 290, 14, 102, L"EDIT", L"");

    // Label: Folder
    item(SS_LEFT, 0, 10, 54, 100, 12, 0xFFFF, L"STATIC", L"Stretches Folder:");
    item(WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, 115, 52, 255, 14, 103, L"EDIT", L"");
    item(WS_TABSTOP | BS_PUSHBUTTON, 0, 374, 51, 30, 16, 105, L"BUTTON", L"...");

    // Label: Poll Interval
    item(SS_LEFT, 0, 10, 74, 110, 12, 0xFFFF, L"STATIC", L"Poll Interval (ms):");
    item(WS_BORDER | WS_TABSTOP | ES_NUMBER, WS_EX_CLIENTEDGE, 115, 72, 60, 14, 104, L"EDIT", L"");

    // OK / Cancel
    item(BS_DEFPUSHBUTTON | WS_TABSTOP, 0, 250, 155, 70, 16, IDOK,     L"BUTTON", L"OK");
    item(BS_PUSHBUTTON     | WS_TABSTOP, 0, 330, 155, 70, 16, IDCANCEL, L"BUTTON", L"Cancel");

    return tpl;
}

bool SettingsDialog::Show(HWND parent, AppConfig& cfg, HINSTANCE hInst)
{
    // We need to include shellapi for SHBrowseForFolder
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    DlgCtx ctx = { &cfg };
    auto tpl = BuildDialogTemplate();

    INT_PTR result = DialogBoxIndirectParamW(
        hInst,
        reinterpret_cast<LPCDLGTEMPLATEW>(tpl.data()),
        parent,
        SettingsDlgProc,
        reinterpret_cast<LPARAM>(&ctx));

    CoUninitialize();
    return result == IDOK;
}
