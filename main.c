/* ColorFolder - program entry, CLI dispatch, main window and message loop.
 * Custom EntryPoint bypasses the CRT.
 */
#include "main.h"
#include <commctrl.h>
#include "config.h"
#include "ui.h"
#include "grid.h"
#include "theme.h"
#include "folder.h"
#include "shell.h"
#include "about.h"
#include "util.h"
#include "lang.h"

App g_app;

#define SINGLE_INSTANCE_MUTEX L"Local\\ColorFolderSingleInstance"
static HANDLE g_singleMutex = NULL;

/* Hold a named mutex for the lifetime of the interactive UI process. */
static BOOL AcquireSingleInstance(void)
{
    HANDLE h = CreateMutexW(NULL, FALSE, SINGLE_INSTANCE_MUTEX);
    if (h == NULL) return FALSE;
    if (WaitForSingleObject(h, 0) != WAIT_OBJECT_0)
    {
        CloseHandle(h);
        return FALSE;
    }
    g_singleMutex = h;
    return TRUE;
}

typedef void (WINAPI *PFN_SwitchToThisWindow)(HWND, BOOL);

/* Restore and bring the running window to the foreground. Attaching the
 * foreground thread's input bypasses Windows' foreground lock when this
 * second instance was launched from Explorer or a terminal. */
static void ActivateExistingWindow(HWND hwnd)
{
    HWND fg;
    DWORD fgTid, curTid, tgtTid;
    BOOL attachFg = FALSE, attachTgt = FALSE;

    if (hwnd == NULL) return;
    if (IsIconic(hwnd))
        ShowWindow(hwnd, SW_RESTORE);
    else
        ShowWindow(hwnd, SW_SHOW);

    fg = GetForegroundWindow();
    curTid = GetCurrentThreadId();
    tgtTid = GetWindowThreadProcessId(hwnd, NULL);
    fgTid = (fg != NULL) ? GetWindowThreadProcessId(fg, NULL) : 0;
    if (fgTid != 0 && fgTid != curTid)
        attachFg = AttachThreadInput(curTid, fgTid, TRUE);
    if (tgtTid != 0 && tgtTid != curTid)
        attachTgt = AttachThreadInput(curTid, tgtTid, TRUE);

    BringWindowToTop(hwnd);
    SetForegroundWindow(hwnd);
    SetFocus(hwnd);

    if (attachTgt) AttachThreadInput(curTid, tgtTid, FALSE);
    if (attachFg) AttachThreadInput(curTid, fgTid, FALSE);

    /* Last resort when another process holds a higher-integrity foreground
     * window (e.g. a VM console): SwitchToThisWindow bypasses the lock, and
     * a transient TOPMOST -> NOTOPMOST pair lifts the window in Z-order. */
    if (GetForegroundWindow() != hwnd)
    {
        HMODULE user32 = GetModuleHandleW(L"user32.dll");
        PFN_SwitchToThisWindow sw = (user32 != NULL)
            ? (PFN_SwitchToThisWindow)GetProcAddress(user32, "SwitchToThisWindow")
            : NULL;
        if (sw != NULL) sw(hwnd, TRUE);
        if (GetForegroundWindow() != hwnd)
        {
            SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
            SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        }
    }
}

/* Forward an optional --folder=<path> to the running instance so the
 * right-click "Launch ColorFolder" entry still targets the clicked folder. */
static void SendFolderToExistingWindow(HWND hwnd, const WCHAR *folder)
{
    COPYDATASTRUCT cds;
    int chars;
    if (hwnd == NULL || folder == NULL || folder[0] == 0) return;
    chars = WcsLen(folder) + 1;
    if (chars > MAX_PATH) return;
    cds.dwData = 1;
    cds.cbData = (DWORD)chars * sizeof(WCHAR);
    cds.lpData = (PVOID)folder;
    SendMessageTimeoutW(hwnd, WM_COPYDATA, 0, (LPARAM)&cds,
                        SMTO_ABORTIFHUNG, 2000, NULL);
}

typedef struct
{
    WCHAR folder[MAX_PATH];
    WCHAR custom[MAX_PATH];
    WCHAR infotip[512];
    int index;
    int iconIndex;
    BOOL hasInfotip;
    BOOL hasReset;
    BOOL hasInstall;
    BOOL hasUninstall;
    BOOL hasRefresh;
    BOOL hasCustom;
    BOOL hasCustomPath;
    BOOL hasAction;
    BOOL noElevate;
} CliArgs;

static int WcsToInt(const WCHAR *s)
{
    int v = 0, neg = 0;
    if (*s == L'-') { neg = 1; s++; }
    while (*s >= L'0' && *s <= L'9')
    {
        v = v * 10 + (*s - L'0');
        s++;
    }
    return neg ? -v : v;
}

static int WcsCmpN(const WCHAR *a, const WCHAR *b, int n)
{
    while (n > 0 && *a != 0 && *a == *b) { a++; b++; n--; }
    return (n > 0) ? (int)(*a - *b) : 0;
}

static void CopyLimited(WCHAR *out, int outLen, const WCHAR *src)
{
    int m;
    if (outLen <= 0) return;
    m = WcsLen(src);
    if (m >= outLen) m = outLen - 1;
    RtlMoveMemory(out, src, (SIZE_T)m * sizeof(WCHAR));
    out[m] = 0;
}

/* Accepts both --key=value and --key value forms. */
static BOOL TakeValue(const WCHAR *arg, const WCHAR *eqPrefix,
                      const WCHAR *exact, const WCHAR *next,
                      WCHAR *out, int outLen, BOOL *usedNext)
{
    int n = WcsLen(eqPrefix);
    *usedNext = FALSE;
    if (WcsCmpN(arg, eqPrefix, n) == 0)
    {
        CopyLimited(out, outLen, arg + n);
        return TRUE;
    }
    if (WcsCmp(arg, exact) == 0 && next != NULL && next[0] != 0 && next[0] != L'-')
    {
        CopyLimited(out, outLen, next);
        *usedNext = TRUE;
        return TRUE;
    }
    return FALSE;
}

static void NormalizeFolder(WCHAR *path)
{
    WCHAR tmp[MAX_PATH];
    WcsTrim(path);
    if (path[0] == 0) return;
    if (GetFullPathNameW(path, MAX_PATH, tmp, NULL) > 0)
    {
        int n = WcsLen(tmp);
        while (n > 3 && (tmp[n - 1] == L'\\' || tmp[n - 1] == L'/'))
            tmp[--n] = 0;
        WcsCpy(path, tmp);
    }
}

static void ParseCli(LPWSTR *argv, int argc, CliArgs *args)
{
    int i;
    ZeroStruct(args, sizeof(*args));
    args->index = -1;
    args->iconIndex = 0;
    for (i = 1; i < argc; i++)
    {
        const WCHAR *arg = argv[i];
        const WCHAR *next = (i + 1 < argc) ? argv[i + 1] : NULL;
        BOOL usedNext = FALSE;
        WCHAR val[MAX_PATH];
        val[0] = 0;

        if (TakeValue(arg, L"--folder=", L"--folder", next, val, MAX_PATH, &usedNext))
        {
            WcsCpy(args->folder, val);
            if (usedNext) i++;
        }
        else if (TakeValue(arg, L"--custom=", L"--custom", next, val, MAX_PATH, &usedNext))
        {
            WcsCpy(args->custom, val);
            args->hasCustom = TRUE;
            args->hasCustomPath = (val[0] != 0);
            args->hasAction = TRUE;
            if (usedNext) i++;
        }
        else if (TakeValue(arg, L"--index=", L"--index", next, val, MAX_PATH, &usedNext))
        {
            args->index = WcsToInt(val);
            args->hasAction = TRUE;
            if (usedNext) i++;
        }
        else if (TakeValue(arg, L"--icon-index=", L"--icon-index", next, val, MAX_PATH, &usedNext))
        {
            args->iconIndex = WcsToInt(val);
            if (args->iconIndex < 0) args->iconIndex = 0;
            if (usedNext) i++;
        }
        else if (TakeValue(arg, L"--infotip=", L"--infotip", next, val, MAX_PATH, &usedNext))
        {
            WcsCpy(args->infotip, val);
            args->hasInfotip = TRUE;
            args->hasAction = TRUE;
            if (usedNext) i++;
        }
        else if (WcsCmp(arg, L"--reset") == 0)
        {
            args->hasReset = TRUE;
            args->hasAction = TRUE;
        }
        else if (WcsCmp(arg, L"--install") == 0)
        {
            args->hasInstall = TRUE;
            args->hasAction = TRUE;
        }
        else if (WcsCmp(arg, L"--uninstall") == 0)
        {
            args->hasUninstall = TRUE;
            args->hasAction = TRUE;
        }
        else if (WcsCmp(arg, L"--refresh") == 0)
        {
            args->hasRefresh = TRUE;
            args->hasAction = TRUE;
        }
        else if (WcsCmp(arg, L"--no-elevate") == 0)
        {
            args->noElevate = TRUE;
        }
        else if (IsDirExists(arg))
        {
            WcsCpy(args->folder, arg);
        }
    }
    NormalizeFolder(args->folder);
}

static BOOL RunCliActions(const CliArgs *args)
{
    WCHAR err[512];
    BOOL folderAction = FALSE;

    if (args->hasInstall)
        Shell_InstallMenu(err, 512);
    if (args->hasUninstall)
        Shell_UninstallMenu(err, 512);
    if (args->hasRefresh)
        Shell_RefreshIcons();

    if (args->folder[0] != 0)
    {
        if (args->hasReset)
        {
            Folder_Reset(args->folder, err, 256);
            folderAction = TRUE;
        }
        if (args->index >= 0 && args->index < ICON_COUNT)
        {
            UI_ApplyBuiltin(args->index, args->folder);
            folderAction = TRUE;
        }
        if (args->hasCustomPath)
        {
            UI_ApplyCustom(args->custom, args->folder);
            folderAction = TRUE;
        }
        if (args->hasInfotip)
        {
            Folder_SetInfoTip(args->folder,
                              args->infotip[0] ? args->infotip : NULL,
                              err, 256);
            folderAction = TRUE;
        }
    }
    return folderAction;
}

static LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    (void)wp; (void)lp;
    switch (msg)
    {
    case WM_DESTROY:
        Config_Save();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static BOOL RegisterMainClass(HINSTANCE hInst)
{
    WNDCLASSW wc;
    ZeroStruct(&wc, sizeof(wc));
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = MainWndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.lpszClassName = APP_CLASS;
    return RegisterClassW(&wc) != 0;
}

/* Return the argument portion of the raw command line (skip the exe path). */
static const WCHAR *SkipExeArg(const WCHAR *p)
{
    BOOL quoted = FALSE;
    if (*p == L'"') { quoted = TRUE; p++; }
    while (*p != 0)
    {
        if (quoted && *p == L'"') { p++; break; }
        if (!quoted && (*p == L' ' || *p == L'\t')) break;
        p++;
    }
    while (*p == L' ' || *p == L'\t') p++;
    return p;
}

#ifdef CF_WIN2000
/* Windows 2000 ships shell32 5.0, which does not export CommandLineToArgvW
 * (added in XP's shell32 6.0). Parse the command line into a static buffer
 * so the x86 build has no XP-only import at all. */
#define CF_MAX_ARGV 64
static LPWSTR g_argv[CF_MAX_ARGV];
static WCHAR g_argvBuf[4096];

static int ParseCommandLineArgv(LPWSTR *out, int max, WCHAR *buf, int bufLen)
{
    const WCHAR *p = GetCommandLineW();
    int argc = 0, pos = 0, inQuotes = 0;
    while (*p != 0 && argc < max)
    {
        while (*p == L' ' || *p == L'\t') p++;
        if (*p == 0) break;
        out[argc++] = buf + pos;
        while (*p != 0)
        {
            if (!inQuotes && (*p == L' ' || *p == L'\t')) break;
            if (*p == L'"') { inQuotes = !inQuotes; p++; continue; }
            if (pos >= bufLen - 2) break;
            buf[pos++] = *p++;
        }
        if (pos >= bufLen - 1) break;
        buf[pos++] = 0;
    }
    return argc;
}
#endif

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrev, LPSTR cmd, int show)
{
    MSG msg;
    LPWSTR *argv;
    int argc = 0;
    CliArgs args;

    (void)hPrev; (void)cmd; (void)show;

    ZeroStruct(&g_app, sizeof(g_app));
    g_app.statusKey = -1;
    g_app.hInst = hInstance;
    g_app.running = TRUE;
    Config_Init();
    Config_Load();

#ifdef CF_WIN2000
    argc = ParseCommandLineArgv(g_argv, CF_MAX_ARGV, g_argvBuf, 4096);
    argv = g_argv;
#else
    argv = CommandLineToArgvW(GetCommandLineW(), &argc);
#endif
    ParseCli(argv, argc, &args);
#ifndef CF_WIN2000
    if (argv != NULL) LocalFree(argv);
#endif
    g_app.noElevate = args.noElevate;
    g_app.iconIndex = args.iconIndex;

    /* Interactive UI is single-instance. One-shot CLI / shell-menu actions
     * bypass the mutex so right-click shortcuts still work while the UI is
     * open, and never claim ownership themselves. */
    if (!args.hasAction)
    {
        if (!AcquireSingleInstance())
        {
            HWND existing = FindWindowW(APP_UI_CLASS, NULL);
            SendFolderToExistingWindow(existing, args.folder);
            ActivateExistingWindow(existing);
            return 0;
        }
    }

    if (!RegisterMainClass(hInstance))
        return 1;
    Theme_Init(hInstance);
    Grid_RegisterClass(hInstance);
    UI_RegisterClass(hInstance);
    g_app.hwndMain = CreateWindowExW(0, APP_CLASS, APP_TITLE, WS_POPUP,
                                     0, 0, 1, 1, NULL, NULL, hInstance, NULL);
    if (g_app.hwndMain == NULL)
        return 1;

    /* Folcolor runs elevated (requireAdministrator) so Explorer applies
     * desktop.ini changes immediately. Re-launch elevated for one-shot
     * folder modifications when the current token is not elevated. */
    if (!g_app.noElevate && !Shell_IsAdmin() && args.folder[0] != 0 &&
        (args.hasReset || args.index >= 0 || args.hasCustomPath ||
         args.hasInfotip))
    {
        if (Shell_RunElevatedArgs(SkipExeArg(GetCommandLineW())))
            return 0;
    }

    RunCliActions(&args);
    if (args.folder[0] != 0)
        UI_SetTarget(args.folder);

    if (args.hasAction && !(args.hasCustom && !args.hasCustomPath))
    {
        /* One-shot CLI / shell-menu action: exit as soon as it completes. */
        PostMessageW(g_app.hwndMain, WM_CLOSE, 0, 0);
    }
    else
    {
        UI_Show(NULL);
        if (args.hasCustom && !args.hasCustomPath && g_app.hwndUI != NULL)
            SendMessageW(g_app.hwndUI, WM_COMMAND,
                         MAKEWPARAM(IDC_BTN_BROWSE_ICON, 0), 0);
    }

    while (GetMessageW(&msg, NULL, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}

typedef BOOL (WINAPI *PFN_SetProcessDPIAware)(void);

/* System DPI awareness keeps the custom-drawn layout 1:1 on mixed-DPI
 * desktops; PerMonitorV2 caused Windows to rescale this non-scaled window. */
static void InitDpiAwareness(void)
{
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    PFN_SetProcessDPIAware pAware;
    if (user32 == NULL) return;
    pAware = (PFN_SetProcessDPIAware)GetProcAddress(user32, "SetProcessDPIAware");
    if (pAware != NULL)
        pAware();
}

void EntryPoint(void)
{
    STARTUPINFOW si;
    HINSTANCE hInstance;
    int nCmdShow;
    int result;

    {
        INITCOMMONCONTROLSEX icc;
        icc.dwSize = sizeof(icc);
        icc.dwICC = ICC_STANDARD_CLASSES;
        InitCommonControlsEx(&icc);
    }
    InitDpiAwareness();
    GetStartupInfoW(&si);
    hInstance = GetModuleHandleW(NULL);
    nCmdShow = (si.dwFlags & STARTF_USESHOWWINDOW) ? si.wShowWindow : SW_SHOWDEFAULT;
    result = WinMain(hInstance, NULL, NULL, nCmdShow);
    ExitProcess((UINT)result);
}
