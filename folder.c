/* Folder customization core: desktop.ini icon / hover-tip settings,
 * custom icon export and Explorer refresh. No CRT, Windows XP through 11.
 */
#include "main.h"
#include "folder.h"
#include "util.h"
#include "lang.h"
#include <shlobj.h>
#include <shlwapi.h>

#define INI_NAME         L"desktop.ini"
#define SHELLINFO_SECTION L".ShellClassInfo"

static void StripTrailingSlash(WCHAR *s)
{
    int n = WcsLen(s);
    while (n > 3 && (s[n - 1] == L'\\' || s[n - 1] == L'/'))
    {
        s[--n] = 0;
    }
}

/* Known Windows shell folders that own a system-managed desktop.ini.
 * Folcolor refuses these too (restoring them is complex). */
static const int g_specialCsidl[] = {
    0x0000, /* Desktop */
    0x0002, /* Programs */
    0x0005, /* Personal / Documents */
    0x0006, /* Favorites */
    0x0007, /* Startup */
    0x0008, /* Recent */
    0x0009, /* SendTo */
    0x000B, /* Start Menu */
    0x000D, /* My Music */
    0x000E, /* My Video */
    0x0010, /* Desktop Directory */
    0x0013, /* NetHood */
    0x0015, /* Templates */
    0x0016, /* Common Start Menu */
    0x0017, /* Common Programs */
    0x0018, /* Common Startup */
    0x0019, /* Common Desktop */
    0x001A, /* AppData */
    0x001C, /* Local AppData */
    0x001F, /* Common Favorites */
    0x0023, /* Common AppData */
    0x0024, /* Windows */
    0x0025, /* System */
    0x0026, /* Program Files */
    0x0027, /* My Pictures */
    0x0028, /* Profile */
    0x0029, /* SystemX86 */
    0x002A, /* Program Files x86 */
    0x002B, /* Program Files Common */
    0x002D, /* Common Templates */
    0x002E, /* Common Documents */
    0x002F, /* Common AdminTools */
    0x0030, /* AdminTools */
    0x0035, /* Common Music */
    0x0036, /* Common Pictures */
    0x0037, /* Common Video */
    0x003B  /* CDBurn Area */
};

/* Resolved once per process: SHGetFolderPathW is comparatively expensive and
 * Folder_IsSpecial runs on every apply/reset action. */
#define SPECIAL_CSIDL_COUNT \
    ((int)(sizeof(g_specialCsidl) / sizeof(g_specialCsidl[0])))
static WCHAR s_specialDirs[SPECIAL_CSIDL_COUNT + 1][MAX_PATH];
static int s_specialCount = -1;

static void InitSpecialDirs(void)
{
    WCHAR prof[MAX_PATH];
    int i, n = 0;
    if (s_specialCount >= 0) return;
    for (i = 0; i < SPECIAL_CSIDL_COUNT; i++)
    {
        if (SHGetFolderPathW(NULL, g_specialCsidl[i], NULL,
                             SHGFP_TYPE_CURRENT, s_specialDirs[n]) == S_OK &&
            s_specialDirs[n][0] != 0)
        {
            StripTrailingSlash(s_specialDirs[n]);
            n++;
        }
    }
    /* Downloads (Vista+ CSIDL has no classic constant; derive from profile) */
    if (SHGetFolderPathW(NULL, 0x0028, NULL, SHGFP_TYPE_CURRENT, prof) == S_OK)
    {
        PathCombine2(s_specialDirs[n], MAX_PATH, prof, L"Downloads");
        StripTrailingSlash(s_specialDirs[n]);
        if (s_specialDirs[n][0] != 0) n++;
    }
    s_specialCount = n;
}

BOOL Folder_IsSpecial(const WCHAR *dir)
{
    WCHAR norm[MAX_PATH];
    int i;
    if (!IsDirExists(dir))
        return FALSE;
    InitSpecialDirs();
    WcsCpy(norm, dir);
    StripTrailingSlash(norm);
    for (i = 0; i < s_specialCount; i++)
    {
        if (WcsICmp(norm, s_specialDirs[i]) == 0)
            return TRUE;
    }
    return FALSE;
}

static void MakeIniPath(const WCHAR *dir, WCHAR *out, int outLen)
{
    PathCombine2(out, outLen, dir, INI_NAME);
}

static void HideIni(const WCHAR *ini)
{
    DWORD a = GetFileAttributesW(ini);
    if (a != INVALID_FILE_ATTRIBUTES)
        SetFileAttributesW(ini, a | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM);
}

/* desktop.ini needs a UTF-16 LE BOM to hold localized strings such as InfoTip
 * or non-ASCII icon paths on any system locale. WritePrivateProfileStringW
 * creates ANSI files when the ini is new, so create/convert to Unicode first. */
static void EnsureUnicodeIni(const WCHAR *ini)
{
    HANDLE h;
    DWORD attr = GetFileAttributesW(ini);
    BYTE bom[2];
    DWORD n = 0;

    bom[0] = 0xFF; bom[1] = 0xFE;
    if (attr != INVALID_FILE_ATTRIBUTES &&
        (attr & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_READONLY)))
        SetFileAttributesW(ini, FILE_ATTRIBUTE_NORMAL);

    h = CreateFileW(ini, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
    {
        h = CreateFileW(ini, GENERIC_WRITE, 0, NULL, CREATE_NEW,
                        FILE_ATTRIBUTE_NORMAL, NULL);
        if (h != INVALID_HANDLE_VALUE)
        {
            WriteFile(h, bom, 2, &n, NULL);
            CloseHandle(h);
        }
        return;
    }
    if (ReadFile(h, bom, 2, &n, NULL) && n == 2 && bom[0] == 0xFF && bom[1] == 0xFE)
    {
        CloseHandle(h);
        return;
    }
    {
        DWORD size = GetFileSize(h, NULL);
        char *ansi = NULL;
        if (size > 0 && size < 65536)
        {
            ansi = (char *)HeapAlloc(GetProcessHeap(), 0, size + 1);
            if (ansi != NULL)
            {
                DWORD got = 0;
                SetFilePointer(h, 0, NULL, FILE_BEGIN);
                if (ReadFile(h, ansi, size, &got, NULL))
                {
                    int wlen;
                    WCHAR *wide;
                    ansi[got] = 0;
                    wlen = MultiByteToWideChar(CP_ACP, 0, ansi, -1, NULL, 0);
                    wide = (WCHAR *)HeapAlloc(GetProcessHeap(), 0,
                                              (SIZE_T)wlen * sizeof(WCHAR));
                    if (wide != NULL && wlen > 0 &&
                        MultiByteToWideChar(CP_ACP, 0, ansi, -1, wide, wlen) > 0)
                    {
                        CloseHandle(h);
                        h = CreateFileW(ini, GENERIC_WRITE, 0, NULL,
                                        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
                        if (h != INVALID_HANDLE_VALUE)
                        {
                            WriteFile(h, bom, 2, &n, NULL);
                            WriteFile(h, wide,
                                      (DWORD)(wlen - 1) * sizeof(WCHAR), &n, NULL);
                            CloseHandle(h);
                        }
                        HeapFree(GetProcessHeap(), 0, wide);
                        HeapFree(GetProcessHeap(), 0, ansi);
                        return;
                    }
                    if (wide != NULL) HeapFree(GetProcessHeap(), 0, wide);
                }
                HeapFree(GetProcessHeap(), 0, ansi);
            }
        }
    }
    CloseHandle(h);
}

/* True when the ini has at least one key=value entry worth keeping. */
static BOOL IniHasAnyValue(const WCHAR *ini)
{
    WCHAR names[4096];
    WCHAR *p;
    if (GetPrivateProfileSectionNamesW(names, 4096, ini) == 0)
        return FALSE;
    for (p = names; *p != 0; p += WcsLen(p) + 1)
    {
        WCHAR vals[8192];
        WCHAR *q;
        GetPrivateProfileSectionW(p, vals, 8192, ini);
        for (q = vals; *q != 0; q += WcsLen(q) + 1)
        {
            if (*q != 0 && WcsChr(q, L'=') != NULL)
                return TRUE;
        }
    }
    return FALSE;
}

static void EnsureValidIni(const WCHAR *dir, const WCHAR *ini, BOOL wasSystem)
{
    DWORD attr;
    HideIni(ini);
    attr = GetFileAttributesW(dir);
    if (!IniHasAnyValue(ini))
    {
        DeleteFileW(ini);
        if (!wasSystem && attr != INVALID_FILE_ATTRIBUTES)
            SetFileAttributesW(dir, attr & ~FILE_ATTRIBUTE_SYSTEM);
        PathUnmakeSystemFolderW(dir);
    }
    else
    {
        PathMakeSystemFolderW(dir);
        attr = GetFileAttributesW(dir);
        /* Some Windows builds leave FILE_ATTRIBUTE_SYSTEM unset in
         * PathMakeSystemFolderW; desktop.ini only takes effect with it. */
        if (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_SYSTEM))
            SetFileAttributesW(dir, attr | FILE_ATTRIBUTE_SYSTEM);
    }
}

/* Vista+ Explorer reads IconResource ("path,index") and applies it right
 * away; IconFile/IconIndex is the legacy XP pair. Folcolor writes only
 * IconResource on modern Windows. We write both so XP and Vista+ both work. */
static void MakeIconResource(const WCHAR *iconFile, int index, WCHAR *out, int outLen)
{
    int n = WcsLen(iconFile);
    WCHAR idx[32];
    if (n + 34 >= outLen) { out[0] = 0; return; }
    WcsCpy(out, iconFile);
    out[n] = L',';
    IntToW(index, idx);
    WcsCpy(out + n + 1, idx);
}

static int ParseDecimal(const WCHAR *s)
{
    int v = 0;
    while (*s >= L'0' && *s <= L'9')
        v = v * 10 + (*s++ - L'0');
    return v;
}

BOOL Folder_GetIcon(const WCHAR *dir, WCHAR *iconFile, int len, int *index)
{
    WCHAR ini[MAX_PATH];
    WCHAR res[MAX_PATH + 64];
    MakeIniPath(dir, ini, MAX_PATH);
    iconFile[0] = 0;
    *index = 0;
    if (!IsFileExists(ini))
        return FALSE;
    GetPrivateProfileStringW(SHELLINFO_SECTION, L"IconResource", L"",
                             res, MAX_PATH + 64, ini);
    if (res[0] != 0)
    {
        const WCHAR *comma = WcsChr(res, L',');
        if (comma != NULL)
        {
            int n = (int)(comma - res);
            if (n > 0 && n < len)
            {
                RtlMoveMemory(iconFile, res, (SIZE_T)n * sizeof(WCHAR));
                iconFile[n] = 0;
                *index = ParseDecimal(comma + 1);
                return TRUE;
            }
        }
    }
    GetPrivateProfileStringW(SHELLINFO_SECTION, L"IconFile", L"",
                             iconFile, (DWORD)len, ini);
    *index = GetPrivateProfileIntW(SHELLINFO_SECTION, L"IconIndex", 0, ini);
    return iconFile[0] != 0;
}

/* Vista+ SHGetSetFolderCustomSettings (shell32 ordinal 709, stable from
 * Vista through Windows 11). Explorer's own "Properties -> Customize ->
 * Change Icon" uses this API: it writes [.ShellClassInfo] IconResource, marks
 * the folder system/hidden, and invalidates Explorer's cached folder settings
 * right away. Writing desktop.ini directly via WritePrivateProfileString
 * leaves that cache stale until Explorer's background rescans catch up,
 * which is why icon changes looked delayed. Ordinal is resolved dynamically
 * so Windows XP (which has a different struct layout) keeps working. */
#define CF_FCS_FORCEWRITE 0x00000002
#define CF_FCSM_INFOTIP   0x00000004
#define CF_FCSM_ICONFILE  0x00000010

typedef struct
{
    DWORD   dwSize;
    DWORD   dwMask;
    void   *pvid;
    WCHAR  *pszWebViewTemplate;
    DWORD   cchWebViewTemplate;
    WCHAR  *pszWebViewTemplateVersion;
    WCHAR  *pszInfoTip;
    DWORD   cchInfoTip;
    void   *pclsid;
    DWORD   dwFlags;
    WCHAR  *pszIconFile;
    DWORD   cchIconFile;
    int     iIconIndex;
    WCHAR  *pszLogo;
    DWORD   cchLogo;
} CF_FOLDERCUSTOMSETTINGS;

typedef HRESULT (WINAPI *PFN_SetFolderCustomSettings)(
    CF_FOLDERCUSTOMSETTINGS *pfcs, const WCHAR *path, DWORD dwReadWrite);

/* Resolve shell32 ordinal 709 once per process. */
static PFN_SetFolderCustomSettings GetSetFolderCustomSettings(void)
{
    static PFN_SetFolderCustomSettings fn = NULL;
    static BOOL resolved = FALSE;
    HMODULE shell32;
    if (resolved) return fn;
    resolved = TRUE;
    if (!Util_IsVistaPlus()) return NULL;
    shell32 = GetModuleHandleW(L"shell32.dll");
    if (shell32 == NULL) shell32 = LoadLibraryW(L"shell32.dll");
    if (shell32 == NULL) return NULL;
    fn = (PFN_SetFolderCustomSettings)GetProcAddress(shell32, MAKEINTRESOURCEA(709));
    return fn;
}

/* Returns TRUE when the shell API applied the icon successfully. */
static BOOL ApplyVistaIconSetting(const WCHAR *dir, const WCHAR *iconFile, int index)
{
    PFN_SetFolderCustomSettings fn = GetSetFolderCustomSettings();
    CF_FOLDERCUSTOMSETTINGS fcs;

    if (fn == NULL)
        return FALSE;

    ZeroStruct(&fcs, sizeof(fcs));
    fcs.dwSize = sizeof(fcs);
    fcs.dwMask = CF_FCSM_ICONFILE;
    fcs.pszIconFile = (WCHAR *)iconFile;
    fcs.cchIconFile = 0;
    fcs.iIconIndex = index;
    return fn(&fcs, dir, CF_FCS_FORCEWRITE) >= 0;
}

/* Same shell API for InfoTip so Explorer's tooltip cache updates immediately. */
static BOOL ApplyVistaInfoTip(const WCHAR *dir, const WCHAR *text)
{
    PFN_SetFolderCustomSettings fn = GetSetFolderCustomSettings();
    CF_FOLDERCUSTOMSETTINGS fcs;
    WCHAR empty[1] = {0};

    if (fn == NULL)
        return FALSE;
    ZeroStruct(&fcs, sizeof(fcs));
    fcs.dwSize = sizeof(fcs);
    fcs.dwMask = CF_FCSM_INFOTIP;
    fcs.pszInfoTip = (WCHAR *)((text != NULL) ? text : empty);
    fcs.cchInfoTip = 0;
    return fn(&fcs, dir, CF_FCS_FORCEWRITE) >= 0;
}

/* Shared validation for SetIcon / Reset; returns the folder's SYSTEM state
 * so EnsureValidIni can restore it when desktop.ini ends up empty. */
static BOOL BeginFolderEdit(const WCHAR *dir, WCHAR *err, int errLen,
                            BOOL *wasSystem)
{
    DWORD attr;
    if (err != NULL && errLen > 0) err[0] = 0;
    if (!IsDirExists(dir))
        return FALSE;
    if (Folder_IsSpecial(dir))
    {
        if (err != NULL && errLen > 0)
            WcsCpy(err, UI(L_STATUS_SPECIAL));
        return FALSE;
    }
    attr = GetFileAttributesW(dir);
    *wasSystem = (attr != INVALID_FILE_ATTRIBUTES) &&
                 ((attr & FILE_ATTRIBUTE_SYSTEM) != 0);
    return TRUE;
}

static void ClearIconKeys(const WCHAR *dir, BOOL wasSystem)
{
    WCHAR ini[MAX_PATH];
    MakeIniPath(dir, ini, MAX_PATH);
    WritePrivateProfileStringW(SHELLINFO_SECTION, L"IconResource", NULL, ini);
    WritePrivateProfileStringW(SHELLINFO_SECTION, L"IconFile", NULL, ini);
    WritePrivateProfileStringW(SHELLINFO_SECTION, L"IconIndex", NULL, ini);
    EnsureValidIni(dir, ini, wasSystem);
}

BOOL Folder_SetIcon(const WCHAR *dir, const WCHAR *iconFile, int index,
                    WCHAR *err, int errLen)
{
    WCHAR ini[MAX_PATH];
    WCHAR idx[32];
    WCHAR res[MAX_PATH + 64];
    BOOL wasSystem;

    if (!BeginFolderEdit(dir, err, errLen, &wasSystem))
        return FALSE;
    if (iconFile != NULL && iconFile[0] != 0 && !IsFileExists(iconFile))
    {
        if (err != NULL && errLen > 0)
            WcsCpy(err, UI(L_STATUS_ERR_ICON));
        return FALSE;
    }

    MakeIniPath(dir, ini, MAX_PATH);
    if (iconFile != NULL && iconFile[0] != 0)
    {
        EnsureUnicodeIni(ini);
        IntToW(index, idx);
        MakeIconResource(iconFile, index, res, MAX_PATH + 64);
        if (!WritePrivateProfileStringW(SHELLINFO_SECTION, L"IconResource", res, ini) ||
            !WritePrivateProfileStringW(SHELLINFO_SECTION, L"IconFile", iconFile, ini) ||
            !WritePrivateProfileStringW(SHELLINFO_SECTION, L"IconIndex", idx, ini))
        {
            if (err != NULL && errLen > 0)
                WcsCpy(err, UI(L_STATUS_ERR_WRITE));
            return FALSE;
        }
        /* Vista+: go through the shell API so Explorer's internal folder
         * settings cache is invalidated immediately, not seconds later. */
        ApplyVistaIconSetting(dir, iconFile, index);
        EnsureValidIni(dir, ini, wasSystem);
    }
    else
    {
        ClearIconKeys(dir, wasSystem);
    }
    Folder_Refresh(dir);
    return TRUE;
}

BOOL Folder_Reset(const WCHAR *dir, WCHAR *err, int errLen)
{
    BOOL wasSystem;
    if (!BeginFolderEdit(dir, err, errLen, &wasSystem))
        return FALSE;
    ClearIconKeys(dir, wasSystem);
    Folder_Refresh(dir);
    return TRUE;
}

BOOL Folder_GetInfoTip(const WCHAR *dir, WCHAR *out, int len)
{
    WCHAR ini[MAX_PATH];
    out[0] = 0;
    if (len <= 0 || !IsDirExists(dir)) return FALSE;
    MakeIniPath(dir, ini, MAX_PATH);
    if (!IsFileExists(ini)) return FALSE;
    GetPrivateProfileStringW(SHELLINFO_SECTION, L"InfoTip", L"",
                             out, (DWORD)len, ini);
    return out[0] != 0;
}

/* Empty or NULL text clears the folder's hover tooltip. */
BOOL Folder_SetInfoTip(const WCHAR *dir, const WCHAR *text,
                       WCHAR *err, int errLen)
{
    WCHAR ini[MAX_PATH];
    BOOL wasSystem;
    const WCHAR *val = (text != NULL && text[0] != 0) ? text : NULL;

    if (!BeginFolderEdit(dir, err, errLen, &wasSystem))
        return FALSE;
    MakeIniPath(dir, ini, MAX_PATH);
    if (val != NULL)
        EnsureUnicodeIni(ini);
    if (!WritePrivateProfileStringW(SHELLINFO_SECTION, L"InfoTip", val, ini))
    {
        if (err != NULL && errLen > 0)
            WcsCpy(err, UI(L_STATUS_ERR_WRITE));
        return FALSE;
    }
    ApplyVistaInfoTip(dir, val);
    /* The shell caches localized copies of InfoTip in .A/.W sections and may
     * leave an old encoded value behind when the tip is changed or cleared. */
    WritePrivateProfileStringW(L".ShellClassInfo.A", L"InfoTip", NULL, ini);
    WritePrivateProfileStringW(L".ShellClassInfo.W", L"InfoTip", NULL, ini);
    EnsureValidIni(dir, ini, wasSystem);
    Folder_Refresh(dir);
    return TRUE;
}

/* WM_COMMAND 41504 is what Folder Options -> Apply sends to all Explorer
 * windows; 28931 is the view's Refresh (F5) command. Together with the shell
 * change notifications below they force open folder views and the desktop to
 * repaint immediately without restarting explorer.exe. */
static BOOL CALLBACK RefreshCabinetProc(HWND hwnd, LPARAM lParam)
{
    WCHAR cls[64];
    (void)lParam;
    if (!IsWindowVisible(hwnd))
        return TRUE;
    if (GetClassNameW(hwnd, cls, 64) == 0)
        return TRUE;
    if (WcsCmp(cls, L"CabinetWClass") == 0)
    {
        PostMessageW(hwnd, WM_COMMAND, 41504, 0);
        PostMessageW(hwnd, WM_COMMAND, 28931, 0);
    }
    return TRUE;
}

static void RefreshExplorerViews(void)
{
    HWND shell;
    EnumWindows(RefreshCabinetProc, 0);
    shell = GetShellWindow();
    if (shell != NULL)
    {
        PostMessageW(shell, WM_COMMAND, 41504, 0);
        PostMessageW(shell, WM_COMMAND, 28931, 0);
    }
}

void Folder_Refresh(const WCHAR *dir)
{
    /* Flush the association/icon cache first (Folcolor's exact call), then
     * notify the item and its parent directory, then repaint open views.
     * SHCNF_FLUSHNOWAIT avoids blocking the one-shot CLI on a busy Explorer. */
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
    if (dir != NULL && dir[0] != 0)
    {
        SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW | SHCNF_FLUSHNOWAIT, dir, NULL);
        SHChangeNotify(SHCNE_UPDATEDIR, SHCNF_PATHW | SHCNF_FLUSHNOWAIT, dir, NULL);
    }
    RefreshExplorerViews();
    PostMessageW(HWND_BROADCAST, WM_SETTINGCHANGE, 0, 0);
}

static void Put16(BYTE **p, WORD v)
{
    (*p)[0] = (BYTE)(v & 0xff);
    (*p)[1] = (BYTE)((v >> 8) & 0xff);
    *p += 2;
}

static void Put32(BYTE **p, DWORD v)
{
    (*p)[0] = (BYTE)(v & 0xff);
    (*p)[1] = (BYTE)((v >> 8) & 0xff);
    (*p)[2] = (BYTE)((v >> 16) & 0xff);
    (*p)[3] = (BYTE)((v >> 24) & 0xff);
    *p += 4;
}

/* Serialize an HICON as a standalone 32bpp BMP .ico file (XP+ compatible).
 * This lets us store only the icon extracted from an .exe/.dll instead of
 * copying the entire multi-hundred-MB executable into custom\.
 *
 * Legacy 4/8/24bpp icons (common in old programs such as AutoCAD 2004)
 * store transparency in GetIconInfo().hbmMask while hbmColor's alpha channel
 * is all zero. Deriving the AND mask from alpha alone marks every pixel
 * transparent and produces a blank/broken icon. Read the real 1bpp AND mask
 * from hbmMask and synthesize XOR alpha only when hbmColor has no alpha. */
static BOOL SaveIconAsIco(HICON hicon, const WCHAR *path)
{
    ICONINFO ii;
    BITMAP bmColor, bmMask;
    BITMAPINFO bmi;
    HDC dc;
    BYTE *block = NULL, *xorBits, *andBits, *maskAll, *buf, *q;
    int w, h, xorSize, andRow, andSize, maskRows, maskSize, total;
    int x, y, hasAlpha = 0;
    HANDLE file;
    DWORD written = 0;
    BOOL ok = FALSE;

    ZeroStruct(&ii, sizeof(ii));
    ZeroStruct(&bmColor, sizeof(bmColor));
    ZeroStruct(&bmMask, sizeof(bmMask));
    if (!GetIconInfo(hicon, &ii) || ii.hbmMask == NULL)
        goto done;
    if (GetObjectW(ii.hbmMask, sizeof(bmMask), &bmMask) != sizeof(bmMask))
        goto done;
    if (ii.hbmColor != NULL)
    {
        if (GetObjectW(ii.hbmColor, sizeof(bmColor), &bmColor) != sizeof(bmColor))
            goto done;
        w = bmColor.bmWidth;
        h = bmColor.bmHeight;
    }
    else
    {
        /* Monochrome icon: hbmMask contains AND mask above 1bpp XOR mask. */
        w = bmMask.bmWidth;
        h = bmMask.bmHeight / 2;
    }
    if (w <= 0 || h <= 0 || w > 256 || h > 256 ||
        bmMask.bmWidth < w || bmMask.bmHeight < h)
        goto done;
    dc = GetDC(NULL);
    if (dc == NULL)
        goto done;

    xorSize = w * h * 4;
    andRow = ((w + 31) / 32) * 4;
    andSize = andRow * h;
    maskRows = bmMask.bmHeight;
    maskSize = andRow * maskRows;
    total = 6 + 16 + 40 + xorSize + andSize;

    /* One heap block for all four scratch buffers instead of four allocations. */
    block = (BYTE *)HeapAlloc(GetProcessHeap(), 0,
                              (SIZE_T)(xorSize + andSize + maskSize + total));
    if (block == NULL)
        goto doneRel;
    xorBits = block;
    andBits = xorBits + xorSize;
    maskAll = andBits + andSize;
    buf = maskAll + maskSize;

    /* Read the entire 1bpp hbmMask bottom-up. When it is 2*h tall (monochrome
     * icon), the bottom-up buffer holds the XOR half first and the AND half
     * last; otherwise the whole buffer is the AND mask. */
    ZeroStruct(&bmi, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = maskRows;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 1;
    bmi.bmiHeader.biCompression = BI_RGB;
    bmi.bmiColors[0].rgbBlue = 0;
    bmi.bmiColors[0].rgbGreen = 0;
    bmi.bmiColors[0].rgbRed = 0;
    bmi.bmiColors[0].rgbReserved = 0;
    bmi.bmiColors[1].rgbBlue = 255;
    bmi.bmiColors[1].rgbGreen = 255;
    bmi.bmiColors[1].rgbRed = 255;
    bmi.bmiColors[1].rgbReserved = 0;
    if (GetDIBits(dc, ii.hbmMask, 0, (UINT)maskRows, maskAll, &bmi,
                  DIB_RGB_COLORS) == 0)
        goto doneRel;
    RtlMoveMemory(andBits, maskAll + (maskRows - h) * andRow, (SIZE_T)andSize);

    if (ii.hbmColor != NULL)
    {
        ZeroStruct(&bmi, sizeof(bmi));
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = w;
        bmi.bmiHeader.biHeight = h;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        if (GetDIBits(dc, ii.hbmColor, 0, (UINT)h, xorBits, &bmi,
                      DIB_RGB_COLORS) == 0)
            goto doneRel;
        for (y = 0; y < w * h; y++)
        {
            if (xorBits[y * 4 + 3] != 0)
            {
                hasAlpha = 1;
                break;
            }
        }
    }

    if (hasAlpha)
    {
        /* 32bpp icon with real alpha: AND mask for XP, alpha for Vista+. */
        ZeroStruct(andBits, andSize);
        for (y = 0; y < h; y++)
        {
            BYTE *row = andBits + y * andRow;
            const BYTE *px = xorBits + y * w * 4;
            for (x = 0; x < w; x++)
            {
                if (px[x * 4 + 3] < 128)
                    row[x >> 3] |= (BYTE)(0x80 >> (x & 7));
            }
        }
    }
    else
    {
        /* Legacy icon: transparency comes from the AND mask, not alpha.
         * Synthesize alpha so both XP (AND mask) and Vista+ (alpha) agree. */
        for (y = 0; y < h; y++)
        {
            BYTE *row = xorBits + y * w * 4;
            const BYTE *andRowBits = andBits + y * andRow;
            const BYTE *xor1 = (ii.hbmColor == NULL) ? (maskAll + y * andRow) : NULL;
            for (x = 0; x < w; x++)
            {
                int transparent = (andRowBits[x >> 3] & (0x80 >> (x & 7))) != 0;
                if (ii.hbmColor == NULL)
                {
                    int white = (xor1[x >> 3] & (0x80 >> (x & 7))) != 0;
                    BYTE v = white ? 255 : 0;
                    row[x * 4 + 0] = v;
                    row[x * 4 + 1] = v;
                    row[x * 4 + 2] = v;
                }
                row[x * 4 + 3] = transparent ? 0 : 255;
            }
        }
    }

    q = buf;
    Put16(&q, 0); Put16(&q, 1); Put16(&q, 1);
    q[0] = (BYTE)(w & 0xff); q[1] = (BYTE)(h & 0xff);
    q[2] = 0; q[3] = 0;
    q += 4;
    Put16(&q, 1); Put16(&q, 32);
    Put32(&q, (DWORD)(40 + xorSize + andSize));
    Put32(&q, 22);
    Put32(&q, 40);
    Put32(&q, (DWORD)w);
    Put32(&q, (DWORD)(h * 2));
    Put16(&q, 1); Put16(&q, 32); Put32(&q, BI_RGB);
    Put32(&q, (DWORD)(xorSize + andSize));
    Put32(&q, 0); Put32(&q, 0); Put32(&q, 0); Put32(&q, 0);
    RtlMoveMemory(q, xorBits, (SIZE_T)xorSize); q += xorSize;
    RtlMoveMemory(q, andBits, (SIZE_T)andSize);

    if (IsFileExists(path))
        SetFileAttributesW(path, FILE_ATTRIBUTE_NORMAL);
    file = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                       FILE_ATTRIBUTE_NORMAL, NULL);
    if (file != INVALID_HANDLE_VALUE)
    {
        ok = WriteFile(file, buf, (DWORD)total, &written, NULL) &&
             written == (DWORD)total;
        CloseHandle(file);
    }

doneRel:
    ReleaseDC(NULL, dc);
done:
    if (ii.hbmColor != NULL) DeleteObject(ii.hbmColor);
    if (ii.hbmMask != NULL) DeleteObject(ii.hbmMask);
    if (block != NULL) HeapFree(GetProcessHeap(), 0, block);
    return ok;
}

/* Number of selectable icon groups inside a .exe / .dll. */
UINT Folder_CountExeIcons(const WCHAR *src)
{
    const WCHAR *ext = WcsExt(src);
    if (ext == NULL || !IsFileExists(src))
        return 0;
    if (WcsICmp(ext + 1, L"ico") == 0)
        return 1;
    if (WcsICmp(ext + 1, L"exe") != 0 && WcsICmp(ext + 1, L"dll") != 0)
        return 0;
    return ExtractIconExW(src, -1, NULL, NULL, 0);
}

/* Deploy a user-selected icon into custom\ so the folder keeps its icon
 * even if the source file is later moved or deleted. .ico files are copied
 * directly; .exe / .dll extract the icon group at iconIndex into a small
 * standalone .ico named <basename>_<index>.ico (never copy the entire
 * executable). Falls back to the original path if deployment is blocked. */
BOOL Folder_DeployCustomIcon(const WCHAR *src, int iconIndex,
                             WCHAR *dst, int dstLen)
{
    WCHAR dir[MAX_PATH], name[MAX_PATH];
    WCHAR target[MAX_PATH], icoTarget[MAX_PATH];
    const WCHAR *ext;
    WCHAR *dot;
    HICON largeIcon = NULL, smallIcon = NULL;
    UINT n, count;
    BOOL done = FALSE;

    if (iconIndex < 0) iconIndex = 0;
    if (!IsFileExists(src))
        return FALSE;
    ext = WcsExt(src);
    if (ext == NULL)
        return FALSE;
    /* Accept .ico, .exe, .dll only */
    if (WcsICmp(ext + 1, L"ico") != 0 &&
        WcsICmp(ext + 1, L"exe") != 0 &&
        WcsICmp(ext + 1, L"dll") != 0)
        return FALSE;

    GetModuleDir(dir, MAX_PATH);
    PathCombine2(dir, MAX_PATH, dir, L"custom");
    CreateDirectoryW(dir, NULL);
    WcsGetName(src, name, MAX_PATH);
    PathCombine2(target, MAX_PATH, dir, name);

    if (WcsICmp(ext + 1, L"ico") == 0)
    {
        if (IsFileExists(target))
            SetFileAttributesW(target, FILE_ATTRIBUTE_NORMAL);
        if (CopyFileW(src, target, FALSE) && IsFileExists(target))
        {
            if (WcsLen(target) < dstLen)
            {
                WcsCpy(dst, target);
                return TRUE;
            }
        }
    }
    else
    {
        /* Build custom\<basename>_<index>.ico from the selected icon group. */
        WcsCpy(icoTarget, target);
        dot = icoTarget + WcsLen(icoTarget);
        while (dot > icoTarget && *dot != L'.') dot--;
        if (*dot == L'.')
        {
            WCHAR suffix[32];
            wsprintfW(suffix, L"_%d.ico", iconIndex);
            WcsCpy(dot, suffix);
        }

        count = ExtractIconExW(src, -1, NULL, NULL, 0);
        if (count == 0 || (UINT)iconIndex >= count)
            return FALSE;

        n = ExtractIconExW(src, iconIndex, &largeIcon, &smallIcon, 1);
        if (smallIcon != NULL) DestroyIcon(smallIcon);
        if (n > 0 && largeIcon != NULL &&
            SaveIconAsIco(largeIcon, icoTarget) && IsFileExists(icoTarget))
        {
            if (WcsLen(icoTarget) < dstLen)
            {
                WcsCpy(dst, icoTarget);
                done = TRUE;
            }
        }
        else if (iconIndex == 0 && largeIcon == NULL)
        {
            SHFILEINFOW sfi;
            ZeroStruct(&sfi, sizeof(sfi));
            if (SHGetFileInfoW(src, 0, &sfi, sizeof(sfi),
                               SHGFI_ICON | SHGFI_LARGEICON) != 0 &&
                sfi.hIcon != NULL)
            {
                if (SaveIconAsIco(sfi.hIcon, icoTarget) && IsFileExists(icoTarget) &&
                    WcsLen(icoTarget) < dstLen)
                {
                    WcsCpy(dst, icoTarget);
                    done = TRUE;
                }
                DestroyIcon(sfi.hIcon);
            }
        }
        if (largeIcon != NULL) DestroyIcon(largeIcon);
        if (done) return TRUE;
    }

    /* Fallback: use the original file path directly. */
    if (WcsLen(src) < dstLen)
    {
        WcsCpy(dst, src);
        return TRUE;
    }
    return FALSE;
}
