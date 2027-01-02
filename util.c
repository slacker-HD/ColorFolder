/* String, path, control and OS version helpers - no CRT. */
#include "main.h"
#include "util.h"

/* GetVersionExW reports Windows 8.1+ as 6.2 without a manifest; RtlGetVersion
 * returns the real version and is available since Windows 2000. */
typedef LONG (WINAPI *PFN_RtlGetVersion)(PRTL_OSVERSIONINFOW);

static DWORD OsVersion(void)
{
    static DWORD cached = 0;
    HMODULE ntdll;
    PFN_RtlGetVersion fn;
    RTL_OSVERSIONINFOW vi;
    if (cached != 0) return cached;
    ntdll = GetModuleHandleW(L"ntdll.dll");
    fn = (ntdll != NULL)
        ? (PFN_RtlGetVersion)GetProcAddress(ntdll, "RtlGetVersion") : NULL;
    ZeroStruct(&vi, sizeof(vi));
    vi.dwOSVersionInfoSize = sizeof(vi);
    if (fn != NULL && fn(&vi) >= 0)
        cached = ((DWORD)vi.dwMajorVersion << 16) | vi.dwMinorVersion;
    else
    {
#ifdef CF_WIN2000
        /* RtlGetVersion is NT5.0+; GetVersionExW covers older/odd shells. */
        OSVERSIONINFOW ovi;
#pragma warning(push)
#pragma warning(disable:4996)  /* deprecated on Vista+, needed as a fallback */
        ZeroStruct(&ovi, sizeof(ovi));
        ovi.dwOSVersionInfoSize = sizeof(ovi);
        cached = GetVersionExW(&ovi)
            ? ((DWORD)ovi.dwMajorVersion << 16) | ovi.dwMinorVersion
            : (10u << 16);  /* unknown OS: assume modern Windows */
#pragma warning(pop)
#else
        cached = (10u << 16);  /* unknown OS: assume modern Windows */
#endif
    }
    return cached;
}

#ifdef CF_WIN2000
/* True only on Windows 2000 (NT 5.0) and earlier. Used at runtime by the
 * unified x86 build so XP+ keeps every modern feature while Win2000 gets
 * its compatible code paths. x64 never includes this. */
BOOL Util_IsWin2000(void)
{
    DWORD v = OsVersion();
    DWORD major = v >> 16;
    return major < 5 || (major == 5 && (v & 0xffff) == 0);
}
#endif

BOOL Util_IsVistaPlus(void)
{
    return (OsVersion() >> 16) >= 6;
}

BOOL Util_IsWin7Plus(void)
{
    DWORD v = OsVersion();
    return (v >> 16) > 6 || ((v >> 16) == 6 && (v & 0xffff) >= 1);
}

int WcsLen(const WCHAR *s)
{
    int n = 0;
    while (s[n] != 0) n++;
    return n;
}

void WcsCpy(WCHAR *d, const WCHAR *s)
{
    /* RtlMoveMemory (kernel32) avoids any CRT dependency while copying in
     * one block instead of a per-character loop. */
    int n = WcsLen(s);
    RtlMoveMemory(d, s, (SIZE_T)(n + 1) * sizeof(WCHAR));
}

static void WcsCat(WCHAR *d, const WCHAR *s)
{
    while (*d != 0) d++;
    WcsCpy(d, s);
}

int WcsCmp(const WCHAR *a, const WCHAR *b)
{
    while (*a != 0 && *a == *b) { a++; b++; }
    return (int)(*a - *b);
}

static WCHAR UpperW(WCHAR c)
{
    if (c >= L'a' && c <= L'z') return (WCHAR)(c - L'a' + L'A');
    return c;
}

int WcsICmp(const WCHAR *a, const WCHAR *b)
{
    while (*a != 0 && UpperW(*a) == UpperW(*b)) { a++; b++; }
    return (int)(UpperW(*a) - UpperW(*b));
}

const WCHAR *WcsChr(const WCHAR *s, WCHAR ch)
{
    while (*s != 0)
    {
        if (*s == ch) return s;
        s++;
    }
    return NULL;
}

/* Pointer to the last '.' in the file name (ignoring dots in directories). */
const WCHAR *WcsExt(const WCHAR *path)
{
    const WCHAR *p, *ext = NULL;
    for (p = path; *p != 0; p++)
    {
        if (*p == L'\\' || *p == L'/')
            ext = NULL;
        else if (*p == L'.')
            ext = p;
    }
    return ext;
}

void WcsGetDir(const WCHAR *path, WCHAR *out, int outLen)
{
    int n = 0;
    const WCHAR *p;
    if (outLen <= 0) return;
    for (p = path; *p != 0; p++)
    {
        if (*p == L'\\' || *p == L'/') n = (int)(p - path) + 1;
    }
    if (n > outLen - 1) n = outLen - 1;
    for (p = path; p < path + n; p++) *out++ = *p;
    *out = 0;
}

void WcsGetName(const WCHAR *path, WCHAR *out, int outLen)
{
    const WCHAR *p = path, *last = path;
    int n;
    if (outLen <= 0) return;
    while (*p != 0)
    {
        if (*p == L'\\' || *p == L'/') last = p + 1;
        p++;
    }
    n = WcsLen(last);
    if (n > outLen - 1) n = outLen - 1;
    for (p = last; p < last + n; p++) *out++ = *p;
    *out = 0;
}

void WcsTrim(WCHAR *s)
{
    int n = WcsLen(s);
    int a = 0, b = n;
    WCHAR *d;
    while (a < b && (s[a] == L' ' || s[a] == L'\t' || s[a] == L'\r' || s[a] == L'\n')) a++;
    while (b > a && (s[b - 1] == L' ' || s[b - 1] == L'\t' || s[b - 1] == L'\r' || s[b - 1] == L'\n')) b--;
    d = s;
    while (a < b) *d++ = s[a++];
    *d = 0;
}

void ZeroStruct(void *p, int n)
{
    RtlZeroMemory(p, (SIZE_T)n);
}

void IntToW(int v, WCHAR *out)
{
    WCHAR tmp[16];
    int n = 0, neg = 0;
    if (v < 0) { neg = 1; v = -v; }
    if (v == 0) tmp[n++] = L'0';
    while (v > 0) { tmp[n++] = (WCHAR)(L'0' + (v % 10)); v /= 10; }
    if (neg) *out++ = L'-';
    while (n > 0) *out++ = tmp[--n];
    *out = 0;
}


BOOL IsDirExists(const WCHAR *path)
{
    DWORD a = GetFileAttributesW(path);
    return (a != INVALID_FILE_ATTRIBUTES) && ((a & FILE_ATTRIBUTE_DIRECTORY) != 0);
}

BOOL IsFileExists(const WCHAR *path)
{
    DWORD a = GetFileAttributesW(path);
    return (a != INVALID_FILE_ATTRIBUTES) && ((a & FILE_ATTRIBUTE_DIRECTORY) == 0);
}

void GetModuleDir(WCHAR *out, int outLen)
{
    WCHAR exe[MAX_PATH];
    DWORD n = GetModuleFileNameW(NULL, exe, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) out[0] = 0;
    else WcsGetDir(exe, out, outLen);
}

void PathCombine2(WCHAR *out, int outLen, const WCHAR *dir, const WCHAR *name)
{
    int n;
    if (outLen <= 0) return;
    if (name[0] != 0 && name[1] == L':')
    {
        WcsCpy(out, name);
        return;
    }
    WcsCpy(out, dir);
    n = WcsLen(out);
    if (n > 0 && out[n - 1] != L'\\' && out[n - 1] != L'/')
    {
        if (n + 1 < outLen) { out[n++] = L'\\'; out[n] = 0; }
    }
    if (n + WcsLen(name) < outLen) WcsCat(out, name);
    else out[outLen - 1] = 0;
}

void CenterWindowOnCursor(int w, int h, int *x, int *y)
{
    POINT pt;
    MONITORINFO mi;
    HMONITOR mon;
    GetCursorPos(&pt);
    mon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    ZeroStruct(&mi, sizeof(mi));
    mi.cbSize = sizeof(mi);
    if (mon != NULL && GetMonitorInfoW(mon, &mi))
    {
        *x = mi.rcWork.left + (mi.rcWork.right - mi.rcWork.left - w) / 2;
        *y = mi.rcWork.top + (mi.rcWork.bottom - mi.rcWork.top - h) / 2;
        if (*x < mi.rcWork.left) *x = mi.rcWork.left;
        if (*y < mi.rcWork.top) *y = mi.rcWork.top;
    }
    else
    {
        int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
        int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
        int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
        int vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
        *x = vx + (vw - w) / 2;
        *y = vy + (vh - h) / 2;
        if (*x < vx) *x = vx;
        if (*y < vy) *y = vy;
    }
}

