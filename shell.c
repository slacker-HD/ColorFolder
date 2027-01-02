/* Explorer context menu integration (HKLM\Software\Classes\Directory).
 * No CRT.
 *
 * Win7+ uses an HKLM static cascade menu (the same hive as Folcolor) because
 * Windows 11's new context menu does not expand HKCU legacy cascade menus.
 * Win2000/XP/Vista cannot render static cascades, so they register the
 * embedded IContextMenu extension DLL instead (see shellex.c).
 *
 * Install / uninstall auto-elevates via ShellExecuteEx("runas") on XP+ when
 * needed; Win2000 has no UAC and requires an administrator login.
 */
#include "main.h"
#include "shell.h"
#include "config.h"
#include "util.h"
#include "lang.h"
#include "shellext.h"
#include <shlobj.h>
#include <shlwapi.h>
#include <sddl.h>

#define MENU_SHELL L"Software\\Classes\\Directory\\shell"
#define MENU_ROOT  MENU_SHELL L"\\ColorFolder"
#ifdef CF_WIN2000
/* Windows 2000 has no WOW64: KEY_WOW64_64KEY (0x0100) is not a valid access
 * bit there and makes RegCreateKeyExW fail with ERROR_ACCESS_DENIED instead
 * of ERROR_INVALID_PARAMETER. Decide at runtime so one x86 binary works on
 * both Win2000 (no flag) and XP+ x64 (64-bit registry view). */
#define REG_64KEY  (Util_IsWin2000() ? 0 : (REGSAM)KEY_WOW64_64KEY)
#else
#define REG_64KEY  KEY_WOW64_64KEY
#endif
/* EXPCMDFLAGS: ECF_SEPARATORBEFORE draws one separator above the item. */
#define ECF_SEP_BEFORE 0x20

static DWORD g_lastRegErr = ERROR_SUCCESS;

/* ----------------------------------------------------------------------- */
/* Registry helpers (WOW64 flag handled per OS; errors fall back to native) */
/* ----------------------------------------------------------------------- */

static LONG OpenShellKey(HKEY parent, const WCHAR *sub, REGSAM access,
                         BOOL create, HKEY *hk)
{
    LONG rc = create
        ? RegCreateKeyExW(parent, sub, 0, NULL, 0, access | REG_64KEY, NULL, hk, NULL)
        : RegOpenKeyExW(parent, sub, 0, access | REG_64KEY, hk);
    if (rc == ERROR_INVALID_PARAMETER || rc == ERROR_INVALID_FLAGS)
        rc = create
            ? RegCreateKeyExW(parent, sub, 0, NULL, 0, access, NULL, hk, NULL)
            : RegOpenKeyExW(parent, sub, 0, access, hk);
    return rc;
}

static BOOL SetRegStr(HKEY parent, const WCHAR *sub, const WCHAR *value, const WCHAR *data)
{
    HKEY hk;
    LONG rc = OpenShellKey(parent, sub, KEY_WRITE, TRUE, &hk);
    BOOL ok = FALSE;
    if (rc == ERROR_SUCCESS)
    {
        if (data != NULL)
            rc = RegSetValueExW(hk, value, 0, REG_SZ,
                                (const BYTE *)data,
                                (DWORD)(WcsLen(data) + 1) * sizeof(WCHAR));
        else
            rc = RegDeleteValueW(hk, value);
        ok = (rc == ERROR_SUCCESS || (data == NULL && rc == ERROR_FILE_NOT_FOUND));
        RegCloseKey(hk);
    }
    if (!ok) g_lastRegErr = (DWORD)rc;
    return ok;
}

static BOOL SetRegDefault(HKEY parent, const WCHAR *sub, const WCHAR *data)
{
    return SetRegStr(parent, sub, NULL, data);
}

static BOOL SetRegDword(HKEY parent, const WCHAR *sub, const WCHAR *value, DWORD data)
{
    HKEY hk;
    LONG rc = OpenShellKey(parent, sub, KEY_WRITE, TRUE, &hk);
    if (rc != ERROR_SUCCESS)
    {
        g_lastRegErr = (DWORD)rc;
        return FALSE;
    }
    rc = RegSetValueExW(hk, value, 0, REG_DWORD, (const BYTE *)&data, sizeof(data));
    RegCloseKey(hk);
    if (rc != ERROR_SUCCESS) g_lastRegErr = (DWORD)rc;
    return rc == ERROR_SUCCESS;
}

static BOOL RegKeyExists(HKEY parent, const WCHAR *sub)
{
    HKEY hk;
    LONG rc = OpenShellKey(parent, sub, KEY_READ, FALSE, &hk);
    if (rc != ERROR_SUCCESS) return FALSE;
    RegCloseKey(hk);
    return TRUE;
}

/* ----------------------------------------------------------------------- */
/* OS version and privilege helpers                                         */
/* ----------------------------------------------------------------------- */

/* Reliable administrator check: write access to a shell key can be
 * granted to standard users (or redirected by WOW64), so check the token. */
static BOOL IsAdmin(void)
{
    SID_IDENTIFIER_AUTHORITY nt = SECURITY_NT_AUTHORITY;
    PSID sid = NULL;
    BOOL admin = FALSE;
    if (AllocateAndInitializeSid(&nt, 2, SECURITY_BUILTIN_DOMAIN_RID,
                                 DOMAIN_ALIAS_RID_ADMINS,
                                 0, 0, 0, 0, 0, 0, &sid))
    {
#ifdef CF_WIN2000
        /* Resolve CheckTokenMembership dynamically: it is missing on Win2000,
         * so fall back to inspecting the process token's group SIDs there. */
        typedef BOOL (WINAPI *PFN_CheckTokenMembership)(HANDLE, PSID, PBOOL);
        HMODULE advapi = GetModuleHandleW(L"advapi32.dll");
        PFN_CheckTokenMembership fn = (advapi != NULL)
            ? (PFN_CheckTokenMembership)GetProcAddress(advapi, "CheckTokenMembership")
            : NULL;
        if (fn != NULL)
        {
            fn(NULL, sid, &admin);
        }
        else
        {
            HANDLE token = NULL;
            if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
            {
                DWORD len = 0;
                GetTokenInformation(token, TokenGroups, NULL, 0, &len);
                if (len > 0)
                {
                    BYTE *buf = (BYTE *)HeapAlloc(GetProcessHeap(), 0, len);
                    if (buf != NULL)
                    {
                        if (GetTokenInformation(token, TokenGroups, buf, len, &len))
                        {
                            TOKEN_GROUPS *groups = (TOKEN_GROUPS *)buf;
                            DWORD i;
                            for (i = 0; i < groups->GroupCount; i++)
                            {
                                if ((groups->Groups[i].Attributes & SE_GROUP_ENABLED) &&
                                    EqualSid(groups->Groups[i].Sid, sid))
                                {
                                    admin = TRUE;
                                    break;
                                }
                            }
                        }
                        HeapFree(GetProcessHeap(), 0, buf);
                    }
                }
                CloseHandle(token);
            }
        }
#else
        CheckTokenMembership(NULL, sid, &admin);
#endif
        FreeSid(sid);
    }
    return admin;
}

BOOL Shell_IsAdmin(void)
{
    return IsAdmin();
}

/* Re-launch this exe elevated via UAC with the supplied command line.
 * --no-elevate prevents the elevated child from recursing into UAC again. */
BOOL Shell_RunElevatedArgs(const WCHAR *args)
{
    WCHAR exe[MAX_PATH], params[2048];
    SHELLEXECUTEINFOW sei;
    DWORD wait;
    DWORD n;
#ifdef CF_WIN2000
    /* Win2000 has neither UAC nor the "runas" verb; continue with the
     * current token and let the actual operation report an access error. */
    if (Util_IsWin2000()) return FALSE;
#endif
    n = GetModuleFileNameW(NULL, exe, MAX_PATH);
    if (n == 0 || n >= MAX_PATH || args == NULL) return FALSE;
    wsprintfW(params, L"%s --no-elevate", args);
    ZeroStruct(&sei, sizeof(sei));
    sei.cbSize = sizeof(sei);
    sei.lpVerb = L"runas";
    sei.lpFile = exe;
    sei.lpParameters = params;
    sei.nShow = SW_HIDE;
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    if (!ShellExecuteExW(&sei))
        return FALSE;
    if (sei.hProcess != NULL)
    {
        wait = WaitForSingleObject(sei.hProcess, 60000);
        CloseHandle(sei.hProcess);
        return wait == WAIT_OBJECT_0;
    }
    return TRUE;
}

static BOOL RunElevated(const WCHAR *arg)
{
    WCHAR params[64];
    wsprintfW(params, L"--%s", arg);
    return Shell_RunElevatedArgs(params);
}

/* ----------------------------------------------------------------------- */
/* Win7+ static cascade menu                                                */
/* ----------------------------------------------------------------------- */

/* Vista+ Explorer reads MUIVerb (Folcolor uses MUIVerb only); Win2000/XP
 * read the default value. Write only the one each OS needs. */
static BOOL SetMenuLabel(const WCHAR *sub, const WCHAR *label, const WCHAR *icon)
{
    if (Util_IsVistaPlus())
    {
        if (!SetRegStr(HKEY_LOCAL_MACHINE, sub, L"MUIVerb", label))
            return FALSE;
    }
    else
    {
        if (!SetRegDefault(HKEY_LOCAL_MACHINE, sub, label))
            return FALSE;
    }
    return icon == NULL || SetRegStr(HKEY_LOCAL_MACHINE, sub, L"Icon", icon);
}

/* A cascade parent must declare SubCommands="" (and an icon) so Windows 11's
 * new context menu actually expands it and shows the arrow + icon. */
static BOOL SetCascade(const WCHAR *sub, const WCHAR *label, const WCHAR *icon)
{
    return SetMenuLabel(sub, label, icon) &&
           SetRegStr(HKEY_LOCAL_MACHINE, sub, L"SubCommands", L"");
}

/* Register one executable context-menu leaf (label + optional icon + command). */
static BOOL SetLeaf(const WCHAR *sub, const WCHAR *label,
                    const WCHAR *icon, const WCHAR *cmd)
{
    WCHAR subCmd[512];
    if (WcsLen(sub) + 9 >= 512) return FALSE;
    wsprintfW(subCmd, L"%s\\command", sub);
    if (!SetMenuLabel(sub, label, icon)) return FALSE;
    return SetRegDefault(HKEY_LOCAL_MACHINE, subCmd, cmd);
}

static BOOL InstallCascadeMenu(const WCHAR *exe, WCHAR *err, int errLen)
{
    WCHAR cmd[1024], icon[1024], sub[512];
    int c;

    /* Pure cascade parent, matching Folcolor: MUIVerb + SubCommands, no command. */
    wsprintfW(icon, L"\"%s\",0", exe);
    if (!SetCascade(MENU_ROOT, UI(L_MENU_COLOR), icon))
        goto fail;

    /* Flat one-click color list with 16x16 color swatches, like Folcolor. */
    for (c = 0; c < CF_QUICK_COLOR_COUNT; c++)
    {
        wsprintfW(sub, MENU_ROOT L"\\shell\\0c%02d", c);
        wsprintfW(cmd, L"\"%s\" --index=%d --folder=\"%%1\"", exe, c);
        wsprintfW(icon, L"\"%s\",%d", exe, SWATCH_INDEX(c));
        if (!SetLeaf(sub, ColorName(c), icon, cmd))
            goto fail;
    }

    /* Reset and Launch right after the color list, each preceded by one
     * separator - identical to Folcolor's entries 14 / 15 (CommandFlags=0x20).
     * 14 + 2 = 16 entries exactly fills the static cascade menu's hard cap. */
    wsprintfW(icon, L"\"%s\",0", exe);
    wsprintfW(cmd, L"\"%s\" --reset --folder=\"%%1\"", exe);
    if (!SetLeaf(MENU_ROOT L"\\shell\\1areset", UI(L_MENU_RESET), icon, cmd) ||
        !SetRegDword(HKEY_LOCAL_MACHINE, MENU_ROOT L"\\shell\\1areset",
                     L"CommandFlags", ECF_SEP_BEFORE))
        goto fail;

    wsprintfW(cmd, L"\"%s\" --folder=\"%%1\"", exe);
    if (!SetLeaf(MENU_ROOT L"\\shell\\1bopen", UI(L_OPEN_UI), icon, cmd) ||
        !SetRegDword(HKEY_LOCAL_MACHINE, MENU_ROOT L"\\shell\\1bopen",
                     L"CommandFlags", ECF_SEP_BEFORE))
        goto fail;
    return TRUE;

fail:
    if (err != NULL && errLen > 0)
        wsprintfW(err, UI(L_ERR_REG_WRITE), g_lastRegErr);
    return FALSE;
}

/* ----------------------------------------------------------------------- */
/* Win2000 / XP / Vista COM extension deployment                            */
/* The IContextMenu handler is embedded in colorfolder.exe as RCDATA, so the
 * distributable is a single file. --install extracts it to
 * %APPDATA%\ColorFolder only on these systems (Win7+ uses HKLM SubCommands).
 * ----------------------------------------------------------------------- */

/* Win2000/XP cache their ShellEx context-menu handler list in explorer.exe;
 * a new handler is not shown until Explorer restarts. Vista+ picks it up from
 * SHChangeNotify(SHCNE_ASSOCCHANGED), so only restart on Win2000/XP/2003. */
static void RestartExplorerLegacy(void)
{
    HWND tray = FindWindowW(L"Shell_TrayWnd", NULL);
    DWORD pid = 0;
    WCHAR sysdir[MAX_PATH], cmd[MAX_PATH + 32];
    if (tray != NULL)
    {
        HANDLE h;
        GetWindowThreadProcessId(tray, &pid);
        if (pid != 0)
        {
            h = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
            if (h != NULL)
            {
                TerminateProcess(h, 0);
                CloseHandle(h);
            }
        }
    }
    GetSystemDirectoryW(sysdir, MAX_PATH);
    wsprintfW(cmd, L"%s\\explorer.exe", sysdir);
    ShellExecuteW(NULL, L"open", cmd, NULL, NULL, SW_SHOWNORMAL);
}

static void NotifyMenuChanged(void)
{
    if (!Util_IsVistaPlus())
        RestartExplorerLegacy();
    else
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
}

/* Extracted DLL location: %APPDATA%\ColorFolder, with the exe directory as
 * a fallback when the profile path cannot be resolved. */
static void ShellExtPath(WCHAR *out, int len)
{
    WCHAR appdata[MAX_PATH], dir[MAX_PATH], exe[MAX_PATH];
    DWORD n;
    if (SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, SHGFP_TYPE_CURRENT, appdata) == S_OK)
    {
        PathCombine2(dir, MAX_PATH, appdata, L"ColorFolder");
        CreateDirectoryW(dir, NULL);
        PathCombine2(out, len, dir, L"colorfolder_shell.dll");
        return;
    }
    n = GetModuleFileNameW(NULL, exe, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) { out[0] = 0; return; }
    WcsGetDir(exe, dir, MAX_PATH);
    PathCombine2(out, len, dir, L"colorfolder_shell.dll");
}

static BOOL SameBytes(const void *a, const void *b, DWORD n)
{
    volatile const BYTE *x = (volatile const BYTE *)a;
    const BYTE *y = (const BYTE *)b;
    DWORD i;
    for (i = 0; i < n; i++)
        if (x[i] != y[i]) return FALSE;
    return TRUE;
}

static BOOL WriteDllFile(const WCHAR *path, const void *src, DWORD size)
{
    HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD written = 0;
    BOOL ok;
    if (h == INVALID_HANDLE_VALUE) return FALSE;
    ok = WriteFile(h, src, size, &written, NULL) && written == size;
    CloseHandle(h);
    return ok;
}

/* Extract the embedded DLL, comparing actual bytes (not just size) so a
 * same-size update is not skipped. If Explorer has the old DLL loaded,
 * fall back to a new file name and return that path for registration. */
static BOOL ExtractShellExt(WCHAR *dst, int dstLen)
{
    HRSRC res = FindResourceW(g_app.hInst, MAKEINTRESOURCEW(IDR_SHELLEXT), RT_RCDATA);
    HGLOBAL hg;
    void *src;
    DWORD size, rd = 0;
    HANDLE h;
    if (res == NULL) return FALSE;
    size = SizeofResource(g_app.hInst, res);
    hg = LoadResource(g_app.hInst, res);
    src = (hg != NULL) ? LockResource(hg) : NULL;
    if (src == NULL || size == 0) return FALSE;

    h = CreateFileW(dst, GENERIC_READ, FILE_SHARE_READ, NULL,
                    OPEN_EXISTING, 0, NULL);
    if (h != INVALID_HANDLE_VALUE)
    {
        BOOL same = FALSE;
        if (GetFileSize(h, NULL) == size)
        {
            void *buf = HeapAlloc(GetProcessHeap(), 0, size);
            if (buf != NULL)
            {
                if (ReadFile(h, buf, size, &rd, NULL) && rd == size)
                    same = SameBytes(buf, src, size);
                HeapFree(GetProcessHeap(), 0, buf);
            }
        }
        CloseHandle(h);
        if (same) return TRUE;
    }
    if (WriteDllFile(dst, src, size)) return TRUE;

    /* Loaded by Explorer: side-by-side new file, register that instead. */
    if (dstLen > 32)
    {
        WCHAR *p = dst + WcsLen(dst);
        while (p > dst && *p != L'\\' && *p != L'/') p--;
        if (p > dst && (int)(dstLen - (int)(p - dst) - 1) > 26)
        {
            WcsCpy(p + 1, L"colorfolder_shell_new.dll");
            if (WriteDllFile(dst, src, size)) return TRUE;
        }
    }
    return FALSE;
}

static BOOL InstallShellExt(WCHAR *err, int errLen)
{
    WCHAR dll[MAX_PATH];
    HMODULE h;
    HRESULT (STDMETHODCALLTYPE *regFn)(void);
    HRESULT hr;
    DWORD lastErr;
    ShellExtPath(dll, MAX_PATH);
    if (!ExtractShellExt(dll, MAX_PATH))
    {
        if (err != NULL && errLen > 0)
            wsprintfW(err, UI(L_ERR_SHELLEXT_MISSING), dll);
        return FALSE;
    }
    h = LoadLibraryW(dll);
    if (h == NULL)
    {
        lastErr = GetLastError();
        if (err != NULL && errLen > 0)
            wsprintfW(err, UI(L_ERR_SHELLEXT_LOAD), dll, lastErr);
        return FALSE;
    }
    regFn = (HRESULT (STDMETHODCALLTYPE *)(void))GetProcAddress(h, "DllRegisterServer");
    if (regFn == NULL)
    {
        lastErr = GetLastError();
        FreeLibrary(h);
        if (err != NULL && errLen > 0)
            wsprintfW(err, UI(L_ERR_SHELLEXT_LOAD), dll, lastErr);
        return FALSE;
    }
    hr = regFn();
    FreeLibrary(h);
    if (FAILED(hr) && err != NULL && errLen > 0)
        wsprintfW(err, UI(L_ERR_SHELLEXT_REG), (unsigned long)hr);
    return SUCCEEDED(hr);
}

/* Call the registered handler's DllUnregisterServer before deleting its
 * CLSID key on Win2000/XP/Vista. On Win7+ there is no CLSID, so no-op. */
static void UnloadShellExt(void)
{
    WCHAR dll[MAX_PATH], sub[384];
    HKEY hk;
    DWORD sz = sizeof(dll);
    HMODULE h;
    HRESULT (STDMETHODCALLTYPE *unregFn)(void);
    LONG rc;
    wsprintfW(sub, CF_CLASSES_CLSID_SUB L"\\InprocServer32");
    rc = OpenShellKey(HKEY_LOCAL_MACHINE, sub, KEY_READ, FALSE, &hk);
    if (rc != ERROR_SUCCESS) return;
    rc = RegQueryValueExW(hk, NULL, NULL, NULL, (BYTE *)dll, &sz);
    RegCloseKey(hk);
    if (rc != ERROR_SUCCESS || dll[0] == 0) return;
    dll[(sizeof(dll) / sizeof(WCHAR)) - 1] = 0;
    h = LoadLibraryW(dll);
    if (h == NULL) return;
    unregFn = (HRESULT (STDMETHODCALLTYPE *)(void))GetProcAddress(h, "DllUnregisterServer");
    if (unregFn != NULL) unregFn();
    FreeLibrary(h);
}

/* Delete the DLL extracted by --install on Win2000/XP/Vista, including the
 * side-by-side _new variant. On Win2000/XP, NotifyMenuChanged restarts
 * Explorer and releases the old mapping first; on Vista+ Explorer may still
 * hold it, so removal is best-effort. */
static void DeleteExtractedShellExt(void)
{
    WCHAR appdata[MAX_PATH], dir[MAX_PATH], path[MAX_PATH];
    static const WCHAR *names[2] = {
        L"colorfolder_shell.dll", L"colorfolder_shell_new.dll"
    };
    int i;
    if (SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, SHGFP_TYPE_CURRENT,
                         appdata) != S_OK)
        return;
    PathCombine2(dir, MAX_PATH, appdata, L"ColorFolder");
    for (i = 0; i < 2; i++)
    {
        PathCombine2(path, MAX_PATH, dir, names[i]);
        if (IsFileExists(path))
        {
            SetFileAttributesW(path, FILE_ATTRIBUTE_NORMAL);
            DeleteFileW(path);
        }
    }
    RemoveDirectoryW(dir);  /* no-op when other files remain */
}

/* ----------------------------------------------------------------------- */
/* Legacy key cleanup                                                       */
/* ----------------------------------------------------------------------- */

/* Remove HKCU copies and legacy 32-bit / background-shell registrations
 * left by older builds so only the current HKLM menu remains. */
static void CleanLegacyMenuKeys(void)
{
    int c;
    WCHAR sub[256];
    SHDeleteKeyW(HKEY_CURRENT_USER, MENU_ROOT);
    SHDeleteKeyW(HKEY_LOCAL_MACHINE,
                 L"Software\\WOW6432Node\\Classes\\Directory\\shell\\ColorFolder");
    SHDeleteKeyW(HKEY_CURRENT_USER,
                 L"Software\\Classes\\Directory\\Background\\shell\\ColorFolder");
    SHDeleteKeyW(HKEY_LOCAL_MACHINE,
                 L"Software\\Classes\\Directory\\Background\\shell\\ColorFolder");
    SHDeleteKeyW(HKEY_CLASSES_ROOT, CF_HANDLER_SUB);
    SHDeleteKeyW(HKEY_CLASSES_ROOT, CF_CLSID_SUB);

    /* Win2000/XP/Vista flat verb keys (and any HKCU leftovers). */
    for (c = 0; c < CF_QUICK_COLOR_COUNT; c++)
    {
        wsprintfW(sub, MENU_SHELL L"\\ColorFolderC%02d", c);
        SHDeleteKeyW(HKEY_CURRENT_USER, sub);
        SHDeleteKeyW(HKEY_LOCAL_MACHINE, sub);
    }
    SHDeleteKeyW(HKEY_CURRENT_USER, MENU_SHELL L"\\ColorFolderZReset");
    SHDeleteKeyW(HKEY_LOCAL_MACHINE, MENU_SHELL L"\\ColorFolderZReset");
    SHDeleteKeyW(HKEY_CURRENT_USER, MENU_SHELL L"\\ColorFolderZOpen");
    SHDeleteKeyW(HKEY_LOCAL_MACHINE, MENU_SHELL L"\\ColorFolderZOpen");
}

/* ----------------------------------------------------------------------- */
/* Public API                                                               */
/* ----------------------------------------------------------------------- */

BOOL Shell_MenuInstalled(void)
{
    return RegKeyExists(HKEY_LOCAL_MACHINE, MENU_ROOT) ||
           RegKeyExists(HKEY_LOCAL_MACHINE, MENU_SHELL L"\\ColorFolderZOpen") ||
           RegKeyExists(HKEY_CLASSES_ROOT, CF_HANDLER_SUB);
}

BOOL Shell_InstallMenu(WCHAR *err, int errLen)
{
    WCHAR exe[MAX_PATH];
    DWORD n = GetModuleFileNameW(NULL, exe, MAX_PATH);
    if (err != NULL && errLen > 0) err[0] = 0;
    if (n == 0 || n >= MAX_PATH) return FALSE;

    if (!IsAdmin() && !g_app.noElevate)
    {
        CleanLegacyMenuKeys();
        if (!RunElevated(L"install"))
        {
            if (err != NULL && errLen > 0)
                WcsCpy(err, UI(L_ERR_ELEVATE_INSTALL));
            return FALSE;
        }
        return Shell_MenuInstalled();
    }

    /* Remove any legacy copies and the previous HKLM layout. */
    CleanLegacyMenuKeys();
    SHDeleteKeyW(HKEY_LOCAL_MACHINE, MENU_ROOT);

    if (!Util_IsWin7Plus())
    {
        if (!InstallShellExt(err, errLen))
            return FALSE;
        g_app.cfg.shellInstalled = TRUE;
        Config_Save();
        NotifyMenuChanged();
        return TRUE;
    }
    if (!InstallCascadeMenu(exe, err, errLen))
        return FALSE;

    g_app.cfg.shellInstalled = TRUE;
    Config_Save();
    NotifyMenuChanged();
    return TRUE;
}

BOOL Shell_UninstallMenu(WCHAR *err, int errLen)
{
    if (err != NULL && errLen > 0) err[0] = 0;
    UnloadShellExt();
    CleanLegacyMenuKeys();
    if (!IsAdmin() && !g_app.noElevate)
    {
        if (!RunElevated(L"uninstall"))
        {
            if (err != NULL && errLen > 0)
                WcsCpy(err, UI(L_ERR_ELEVATE_UNINSTALL));
            return FALSE;
        }
        if (Shell_MenuInstalled())
        {
            if (err != NULL && errLen > 0)
                WcsCpy(err, UI(L_ERR_REG_DELETE));
            return FALSE;
        }
    }
    else if (SHDeleteKeyW(HKEY_LOCAL_MACHINE, MENU_ROOT) != ERROR_SUCCESS &&
             Shell_MenuInstalled())
    {
        if (err != NULL && errLen > 0)
            WcsCpy(err, UI(L_ERR_REG_DELETE));
        return FALSE;
    }
    g_app.cfg.shellInstalled = FALSE;
    Config_Save();
    NotifyMenuChanged();
    DeleteExtractedShellExt();
    return TRUE;
}

void Shell_RefreshIcons(void)
{
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
    SHChangeNotify(SHCNE_UPDATEIMAGE, SHCNF_DWORD, NULL, NULL);
}
