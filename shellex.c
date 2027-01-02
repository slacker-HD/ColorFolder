/* ColorFolder Explorer context-menu extension (IContextMenu / IShellExtInit).
 * No CRT.
 *
 * Windows 2000/XP/Vista cannot render static registry cascade menus
 * (SubCommands was introduced in Windows 7), so this DLL supplies the real
 * submenu on those systems. Win7+ uses the HKLM cascade directly and never
 * loads this DLL. Built with CF_WIN2000 for x86; see main.h for OS support.
 */
#define INITGUID
#define COBJMACROS
#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shlwapi.h>
#include <shellapi.h>
#include "main.h"
#include "util.h"
#include "lang.h"
#include "icons.h"
#include "shellext.h"

#ifdef CF_WIN2000
/* Windows 2000 rejects KEY_WOW64_64KEY with ERROR_ACCESS_DENIED; decide at
 * runtime so one x86 DLL works on both Win2000 and XP+ x64. */
#define CF_REG_64KEY (Util_IsWin2000() ? 0 : (REGSAM)KEY_WOW64_64KEY)
#else
#define CF_REG_64KEY KEY_WOW64_64KEY
#endif

/* Must match CF_CLSID_STR in shellext.h. */
static const GUID CLSID_ColorFolderExt =
{ 0x8f3b1c2d, 0x4e5a, 0x4f6b, { 0x9a, 0x7c, 0x1d, 0x2e, 0x3f, 0x4a, 0x5b, 0x6c } };

typedef struct
{
    IClassFactoryVtbl *lpVtbl;
    LONG refs;
} ClassFactory;

typedef struct
{
    IShellExtInitVtbl *lpExtVtbl;
    IContextMenuVtbl *lpCmVtbl;
    LONG refs;
    WCHAR dir[MAX_PATH];
} ShellExt;

/* The extension links lang.c, which reads g_app.cfg.lang; each module
 * supplies its own instance (main.c defines the one for colorfolder.exe). */
App g_app;

static BOOL SameGuid(REFIID a, REFIID b)
{
    volatile unsigned char *x = (volatile unsigned char *)a;
    const unsigned char *y = (const unsigned char *)b;
    int i;
    for (i = 0; i < 16; i++)
        if (x[i] != y[i]) return FALSE;
    return TRUE;
}

static LONG g_locks = 0;
static HINSTANCE g_dllInst = NULL;
static WCHAR s_exePath[MAX_PATH];

/* Forward declarations of COM methods */
static HRESULT STDMETHODCALLTYPE CF_QueryInterface(IClassFactory *, REFIID, void **);
static ULONG   STDMETHODCALLTYPE CF_AddRef(IClassFactory *);
static ULONG   STDMETHODCALLTYPE CF_Release(IClassFactory *);
static HRESULT STDMETHODCALLTYPE CF_CreateInstance(IClassFactory *, IUnknown *, REFIID, void **);
static HRESULT STDMETHODCALLTYPE CF_LockServer(IClassFactory *, BOOL);

static HRESULT STDMETHODCALLTYPE Ex_QueryInterface(IShellExtInit *, REFIID, void **);
static ULONG   STDMETHODCALLTYPE Ex_AddRef(IShellExtInit *);
static ULONG   STDMETHODCALLTYPE Ex_Release(IShellExtInit *);
static HRESULT STDMETHODCALLTYPE Ex_Initialize(IShellExtInit *, LPCITEMIDLIST, IDataObject *, HKEY);

static HRESULT STDMETHODCALLTYPE Cm_QI(IContextMenu *, REFIID, void **);
static ULONG   STDMETHODCALLTYPE Cm_AddRef(IContextMenu *);
static ULONG   STDMETHODCALLTYPE Cm_Release(IContextMenu *);
static HRESULT STDMETHODCALLTYPE Cm_QueryContextMenu(IContextMenu *, HMENU, UINT, UINT, UINT, UINT);
static HRESULT STDMETHODCALLTYPE Cm_InvokeCommand(IContextMenu *, LPCMINVOKECOMMANDINFO);
static HRESULT STDMETHODCALLTYPE Cm_GetCommandString(IContextMenu *, UINT_PTR, UINT, UINT *, LPSTR, UINT);

static void GetExePath(WCHAR *out, int len);

static IClassFactoryVtbl s_cfVtbl =
{ CF_QueryInterface, CF_AddRef, CF_Release, CF_CreateInstance, CF_LockServer };

static IShellExtInitVtbl s_extVtbl =
{ Ex_QueryInterface, Ex_AddRef, Ex_Release, Ex_Initialize };

static IContextMenuVtbl s_cmVtbl =
{ Cm_QI, Cm_AddRef, Cm_Release,
  Cm_QueryContextMenu, Cm_InvokeCommand, Cm_GetCommandString };

/* ----------------------------------------------------------------------- */
/* GDI bitmaps for MIIM_BITMAP (Win2000/XP menu icons)                      */
/* ----------------------------------------------------------------------- */

static HBITMAP s_swatchBmp[CF_QUICK_COLOR_COUNT];
static HBITMAP s_appBmp = NULL;

static HBITMAP IconToBmp(HICON hicon)
{
    ICONINFO ii;
    ZeroStruct(&ii, sizeof(ii));
    if (!GetIconInfo(hicon, &ii)) return NULL;
    if (ii.hbmColor == NULL)
    {
        if (ii.hbmMask != NULL) DeleteObject(ii.hbmMask);
        return NULL;
    }
    if (ii.hbmMask != NULL) DeleteObject(ii.hbmMask);
    return ii.hbmColor;
}

/* Load a 16x16 icon from an already-mapped colorfolder.exe and convert it with
 * GetIconInfo. Win2000/XP's MIIM_BITMAP renders these reliably, whereas a raw
 * CreateDIBSection bitmap is ignored even when 32bpp and bottom-up. */
static HBITMAP LoadExeIconBmp(HMODULE mod, UINT resId)
{
    HICON hicon = (HICON)LoadImageW(mod, MAKEINTRESOURCEW(resId),
                                    IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR);
    HBITMAP bmp = NULL;
    if (hicon != NULL)
    {
        bmp = IconToBmp(hicon);
        DestroyIcon(hicon);
    }
    return bmp;
}

/* Map the EXE once for the whole 15-icon batch instead of mapping/unmapping
 * the ~1.2 MB image on every swatch. Release immediately afterwards so the
 * user can still replace colorfolder.exe while Explorer is running. */
static void EnsureMenuBitmaps(void)
{
    WCHAR exe[MAX_PATH];
    HMODULE mod;
    int c;
    if (s_appBmp != NULL) return;
    GetExePath(exe, MAX_PATH);
    if (exe[0] == 0) return;
    mod = LoadLibraryExW(exe, NULL, LOAD_LIBRARY_AS_DATAFILE);
    if (mod == NULL) return;
    s_appBmp = LoadExeIconBmp(mod, IDI_APP);
    for (c = 0; c < CF_QUICK_COLOR_COUNT; c++)
        /* SWATCH_INDEX is the Windows icon index (ID-1); LoadImageW
         * needs the resource ID itself: 42..61. */
        s_swatchBmp[c] = LoadExeIconBmp(mod, IDI_SWATCH_FIRST + c);
    FreeLibrary(mod);
}

/* ----------------------------------------------------------------------- */
/* exe / ini path helpers (registered exe path + DLL directory fallback)    */
/* ----------------------------------------------------------------------- */

static void ReplaceFilename(WCHAR *path, const WCHAR *file)
{
    WCHAR *p = path + WcsLen(path);
    while (p > path && *p != L'\\' && *p != L'/') p--;
    if (p > path)
        WcsCpy(p + 1, file);
    else
        path[0] = 0;
}

static void GetExePath(WCHAR *out, int len)
{
    HKEY hk;
    WCHAR sub[384];
    DWORD n, sz = (DWORD)len * sizeof(WCHAR);
    if (s_exePath[0] != 0)
    {
        WcsCpy(out, s_exePath);
        return;
    }
    /* Explorer loads this DLL from %APPDATA%, so the exe path is stored
     * alongside InprocServer32 at registration time. */
    WcsCpy(sub, CF_CLASSES_CLSID_SUB L"\\InprocServer32");
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, sub,
                      0, KEY_READ | CF_REG_64KEY, &hk) == ERROR_SUCCESS ||
        RegOpenKeyExW(HKEY_LOCAL_MACHINE, sub,
                      0, KEY_READ, &hk) == ERROR_SUCCESS)
    {
        LONG rc = RegQueryValueExW(hk, L"ColorFolderExe", NULL, NULL,
                                   (BYTE *)out, &sz);
        RegCloseKey(hk);
        if (rc == ERROR_SUCCESS && out[0] != 0)
        {
            out[(len - 1)] = 0;
            return;
        }
    }
    n = GetModuleFileNameW(g_dllInst, out, (DWORD)len);
    if (n == 0 || n >= (DWORD)len) { out[0] = 0; return; }
    ReplaceFilename(out, L"colorfolder.exe");
    if (out[0] != 0) WcsCpy(s_exePath, out);
}

static void LoadLanguage(void)
{
    WCHAR ini[MAX_PATH];
    GetExePath(ini, MAX_PATH);
    if (ini[0] == 0) return;
    ReplaceFilename(ini, L"colorfolder.ini");
    g_app.cfg.lang = (GetPrivateProfileIntW(L"ColorFolder", L"Language", 0, ini) == 1) ? 1 : 0;
}

/* ----------------------------------------------------------------------- */
/* IClassFactory                                                            */
/* ----------------------------------------------------------------------- */

static HRESULT STDMETHODCALLTYPE CF_QueryInterface(IClassFactory *self,
                                                   REFIID riid, void **ppv)
{
    (void)self;
    if (ppv == NULL) return E_POINTER;
    if (SameGuid(riid, &IID_IUnknown) || SameGuid(riid, &IID_IClassFactory))
    {
        *ppv = self;
        CF_AddRef(self);
        return S_OK;
    }
    *ppv = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE CF_AddRef(IClassFactory *self)
{
    ClassFactory *f = (ClassFactory *)self;
    return (ULONG)InterlockedIncrement(&f->refs);
}

static ULONG STDMETHODCALLTYPE CF_Release(IClassFactory *self)
{
    ClassFactory *f = (ClassFactory *)self;
    ULONG r = (ULONG)InterlockedDecrement(&f->refs);
    if (r == 0)
        HeapFree(GetProcessHeap(), 0, f);
    return r;
}

static HRESULT STDMETHODCALLTYPE CF_CreateInstance(IClassFactory *self,
                                                   IUnknown *pOuter,
                                                   REFIID riid, void **ppv)
{
    ShellExt *obj;
    HRESULT hr;
    (void)self;
    if (ppv == NULL) return E_POINTER;
    if (pOuter != NULL) return CLASS_E_NOAGGREGATION;
    obj = (ShellExt *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(ShellExt));
    if (obj == NULL) return E_OUTOFMEMORY;
    obj->lpExtVtbl = &s_extVtbl;
    obj->lpCmVtbl = &s_cmVtbl;
    obj->refs = 1;
    InterlockedIncrement(&g_locks);
    hr = Ex_QueryInterface((IShellExtInit *)obj, riid, ppv);
    Ex_Release((IShellExtInit *)obj);
    return hr;
}

static HRESULT STDMETHODCALLTYPE CF_LockServer(IClassFactory *self, BOOL lock)
{
    (void)self;
    if (lock) InterlockedIncrement(&g_locks);
    else InterlockedDecrement(&g_locks);
    return S_OK;
}

/* ----------------------------------------------------------------------- */
/* IShellExtInit + IContextMenu (single object)                             */
/* ----------------------------------------------------------------------- */

static ShellExt *FromMenu(IContextMenu *self)
{
    return (ShellExt *)((BYTE *)self - sizeof(IShellExtInitVtbl *));
}

static HRESULT STDMETHODCALLTYPE Ex_QueryInterface(IShellExtInit *self,
                                                   REFIID riid, void **ppv)
{
    ShellExt *obj = (ShellExt *)self;
    if (ppv == NULL) return E_POINTER;
    if (SameGuid(riid, &IID_IUnknown) || SameGuid(riid, &IID_IShellExtInit))
    {
        *ppv = (IShellExtInit *)obj;
    }
    else if (SameGuid(riid, &IID_IContextMenu))
    {
        *ppv = (IContextMenu *)&obj->lpCmVtbl;
    }
    else
    {
        *ppv = NULL;
        return E_NOINTERFACE;
    }
    InterlockedIncrement(&obj->refs);
    return S_OK;
}

static ULONG STDMETHODCALLTYPE Ex_AddRef(IShellExtInit *self)
{
    ShellExt *obj = (ShellExt *)self;
    return (ULONG)InterlockedIncrement(&obj->refs);
}

static ULONG STDMETHODCALLTYPE Ex_Release(IShellExtInit *self)
{
    ShellExt *obj = (ShellExt *)self;
    ULONG r = (ULONG)InterlockedDecrement(&obj->refs);
    if (r == 0)
    {
        HeapFree(GetProcessHeap(), 0, obj);
        InterlockedDecrement(&g_locks);
    }
    return r;
}

static HRESULT STDMETHODCALLTYPE Ex_Initialize(IShellExtInit *self,
                                               LPCITEMIDLIST pidlFolder,
                                               IDataObject *pdtobj, HKEY hkeyProgID)
{
    ShellExt *obj = (ShellExt *)self;
    (void)hkeyProgID;
    obj->dir[0] = 0;
    if (pidlFolder != NULL)
    {
        SHGetPathFromIDListW(pidlFolder, obj->dir);
        return S_OK;
    }
    if (pdtobj != NULL)
    {
        FORMATETC etc;
        STGMEDIUM stg;
        ZeroStruct(&etc, sizeof(etc));
        ZeroStruct(&stg, sizeof(stg));
        etc.cfFormat = CF_HDROP;
        etc.dwAspect = DVASPECT_CONTENT;
        etc.lindex = -1;
        etc.tymed = TYMED_HGLOBAL;
        if (SUCCEEDED(IDataObject_GetData(pdtobj, &etc, &stg)))
        {
            if (stg.hGlobal != NULL)
            {
                HDROP drop = (HDROP)stg.hGlobal;
                if (DragQueryFileW(drop, 0, obj->dir, MAX_PATH) > 0)
                {
                    /* If a file was selected, use its parent directory. */
                    DWORD attr = GetFileAttributesW(obj->dir);
                    if (attr != INVALID_FILE_ATTRIBUTES &&
                        (attr & FILE_ATTRIBUTE_DIRECTORY) == 0)
                    {
                        WCHAR *slash = obj->dir + WcsLen(obj->dir);
                        while (slash > obj->dir && *slash != L'\\' && *slash != L'/')
                            slash--;
                        if (slash > obj->dir) *slash = 0;
                    }
                }
            }
            ReleaseStgMedium(&stg);
        }
    }
    return S_OK;
}

static void SetItemBitmap(HMENU menu, UINT pos, HBITMAP bmp)
{
    MENUITEMINFOW mii;
    ZeroStruct(&mii, sizeof(mii));
    mii.cbSize = sizeof(mii);
    mii.fMask = MIIM_BITMAP;
    mii.hbmpItem = bmp;
    SetMenuItemInfoW(menu, pos, TRUE, &mii);
}

static HRESULT STDMETHODCALLTYPE Cm_QI(IContextMenu *self, REFIID riid, void **ppv)
{
    return Ex_QueryInterface((IShellExtInit *)FromMenu(self), riid, ppv);
}

static ULONG STDMETHODCALLTYPE Cm_AddRef(IContextMenu *self)
{
    return Ex_AddRef((IShellExtInit *)FromMenu(self));
}

static ULONG STDMETHODCALLTYPE Cm_Release(IContextMenu *self)
{
    return Ex_Release((IShellExtInit *)FromMenu(self));
}

static HRESULT STDMETHODCALLTYPE Cm_QueryContextMenu(IContextMenu *self,
                                                     HMENU hmenu, UINT indexMenu,
                                                     UINT idCmdFirst, UINT idCmdLast,
                                                     UINT uFlags)
{
    ShellExt *obj = FromMenu(self);
    HMENU sub;
    int c;
    UINT pos = 0;
    (void)idCmdLast;
    if (uFlags & CMF_DEFAULTONLY)
        return MAKE_HRESULT(SEVERITY_SUCCESS, FACILITY_NULL, 0);
    LoadLanguage();
    EnsureMenuBitmaps();
    sub = CreatePopupMenu();
    if (sub == NULL) return E_OUTOFMEMORY;

    for (c = 0; c < CF_QUICK_COLOR_COUNT; c++)
    {
        AppendMenuW(sub, MF_STRING, idCmdFirst + (UINT)c, ColorName(c));
        SetItemBitmap(sub, pos++, s_swatchBmp[c]);
    }
    AppendMenuW(sub, MF_SEPARATOR, 0, NULL);
    pos++;
    AppendMenuW(sub, MF_STRING, idCmdFirst + CF_CMD_RESET, UI(L_MENU_RESET));
    SetItemBitmap(sub, pos++, s_appBmp);
    AppendMenuW(sub, MF_SEPARATOR, 0, NULL);
    pos++;
    AppendMenuW(sub, MF_STRING, idCmdFirst + CF_CMD_OPEN, UI(L_OPEN_UI));
    SetItemBitmap(sub, pos++, s_appBmp);

    if (!InsertMenuW(hmenu, indexMenu,
                     MF_BYPOSITION | MF_POPUP | MF_STRING,
                     (UINT_PTR)sub, UI(L_MENU_COLOR)))
    {
        DestroyMenu(sub);
        return E_FAIL;
    }
    SetItemBitmap(hmenu, indexMenu, s_appBmp);
    (void)obj;
    return MAKE_HRESULT(SEVERITY_SUCCESS, FACILITY_NULL, CF_CMD_COUNT);
}

static HRESULT STDMETHODCALLTYPE Cm_InvokeCommand(IContextMenu *self,
                                                  LPCMINVOKECOMMANDINFO pici)
{
    ShellExt *obj = FromMenu(self);
    WCHAR exe[MAX_PATH], params[1024];
    UINT offset;
    if (pici == NULL || HIWORD(pici->lpVerb) != 0)
        return E_INVALIDARG;
    offset = LOWORD(pici->lpVerb);
    if (offset >= CF_CMD_COUNT) return E_INVALIDARG;
    GetExePath(exe, MAX_PATH);
    if (exe[0] == 0) return E_FAIL;

    if (offset < CF_QUICK_COLOR_COUNT)
    {
        if (obj->dir[0] == 0) return E_FAIL;
        wsprintfW(params, L"--no-elevate --index=%d --folder=\"%s\"",
                  (int)offset, obj->dir);
    }
    else if (offset == CF_CMD_RESET)
    {
        if (obj->dir[0] == 0) return E_FAIL;
        wsprintfW(params, L"--no-elevate --reset --folder=\"%s\"", obj->dir);
    }
    else
    {
        if (obj->dir[0] != 0)
            wsprintfW(params, L"--no-elevate --folder=\"%s\"", obj->dir);
        else
            params[0] = 0;
    }

    if ((int)(INT_PTR)ShellExecuteW(NULL, L"open", exe, params, NULL,
                                    (offset == CF_CMD_OPEN) ? SW_SHOWNORMAL : SW_HIDE) <= 32)
        return E_FAIL;
    return S_OK;
}

static HRESULT VerbName(UINT_PTR idCmd, LPSTR ansi, LPWSTR wide)
{
    if (idCmd < CF_QUICK_COLOR_COUNT)
    {
        wsprintfA(ansi, "cf_color_%d", (int)idCmd);
        wsprintfW(wide, L"cf_color_%d", (int)idCmd);
    }
    else if (idCmd == CF_CMD_RESET)
    {
        lstrcpyA(ansi, "cf_reset");
        lstrcpyW(wide, L"cf_reset");
    }
    else if (idCmd == CF_CMD_OPEN)
    {
        lstrcpyA(ansi, "cf_open");
        lstrcpyW(wide, L"cf_open");
    }
    else
        return E_INVALIDARG;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE Cm_GetCommandString(IContextMenu *self,
                                                     UINT_PTR idCmd, UINT uFlags,
                                                     UINT *pwReserved,
                                                     LPSTR pszName, UINT cchMax)
{
    CHAR ansi[32];
    WCHAR wide[32];
    HRESULT hr;
    (void)self; (void)pwReserved;
    if (pszName == NULL || cchMax == 0) return E_INVALIDARG;
    if (uFlags != GCS_VERBA && uFlags != GCS_VERBW) return E_INVALIDARG;
    hr = VerbName(idCmd, ansi, wide);
    if (FAILED(hr)) return hr;
    if (uFlags == GCS_VERBA)
        return lstrcpynA(pszName, ansi, (int)cchMax) != NULL ? S_OK : E_FAIL;
    return lstrcpynW((LPWSTR)pszName, wide, (int)cchMax) != NULL ? S_OK : E_FAIL;
}

/* ----------------------------------------------------------------------- */
/* DLL exports                                                              */
/* ----------------------------------------------------------------------- */

HRESULT STDMETHODCALLTYPE DllGetClassObject(REFCLSID rclsid, REFIID riid, void **ppv)
{
    ClassFactory *factory;
    HRESULT hr;
    if (ppv == NULL) return E_POINTER;
    if (!SameGuid(rclsid, &CLSID_ColorFolderExt)) return CLASS_E_CLASSNOTAVAILABLE;
    factory = (ClassFactory *)HeapAlloc(GetProcessHeap(), 0, sizeof(ClassFactory));
    if (factory == NULL) return E_OUTOFMEMORY;
    factory->lpVtbl = &s_cfVtbl;
    factory->refs = 1;
    hr = CF_QueryInterface((IClassFactory *)factory, riid, ppv);
    CF_Release((IClassFactory *)factory);
    return hr;
}

HRESULT STDMETHODCALLTYPE DllCanUnloadNow(void)
{
    return g_locks == 0 ? S_OK : S_FALSE;
}

/* Write under HKLM\Software\Classes explicitly. HKCR is a merged view whose
 * write permissions can be ambiguous; HKLM is the authoritative hive for
 * machine-wide Shell extensions. KEY_WOW64_64KEY is rejected on Win2000 and
 * 32-bit XP, so CF_REG_64KEY / the native-view fallback cover those systems. */
static HRESULT WriteClassKey(const WCHAR *sub, const WCHAR *value, const WCHAR *data)
{
    HKEY hk;
    LONG rc = RegCreateKeyExW(HKEY_LOCAL_MACHINE, sub, 0, NULL, 0,
                              KEY_WRITE | CF_REG_64KEY, NULL, &hk, NULL);
    if (rc == ERROR_INVALID_PARAMETER || rc == ERROR_INVALID_FLAGS)
        rc = RegCreateKeyExW(HKEY_LOCAL_MACHINE, sub, 0, NULL, 0,
                             KEY_WRITE, NULL, &hk, NULL);
    if (rc != ERROR_SUCCESS) return HRESULT_FROM_WIN32(rc);
    rc = RegSetValueExW(hk, value, 0, REG_SZ,
                        (const BYTE *)data, (DWORD)(WcsLen(data) + 1) * sizeof(WCHAR));
    RegCloseKey(hk);
    return HRESULT_FROM_WIN32(rc);
}

HRESULT STDMETHODCALLTYPE DllRegisterServer(void)
{
    WCHAR dll[MAX_PATH], sub[384];
    HRESULT hr;
    DWORD n = GetModuleFileNameW(g_dllInst, dll, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return E_FAIL;

    /* Called from colorfolder.exe: remember its path for when Explorer
     * later instantiates this DLL from %APPDATA%\ColorFolder. */
    n = GetModuleFileNameW(NULL, s_exePath, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) s_exePath[0] = 0;

    WcsCpy(sub, CF_CLASSES_CLSID_SUB);
    hr = WriteClassKey(sub, NULL, L"ColorFolder Shell Extension");
    if (FAILED(hr)) return hr;
    WcsCpy(sub, CF_CLASSES_CLSID_SUB L"\\InprocServer32");
    hr = WriteClassKey(sub, NULL, dll);
    if (FAILED(hr)) return hr;
    hr = WriteClassKey(sub, L"ThreadingModel", L"Apartment");
    if (FAILED(hr)) return hr;
    if (s_exePath[0] != 0)
    {
        hr = WriteClassKey(sub, L"ColorFolderExe", s_exePath);
        if (FAILED(hr)) return hr;
    }
    return WriteClassKey(
        CF_CLASSES_HANDLER_SUB,
        NULL, CF_CLSID_STR);
}

HRESULT STDMETHODCALLTYPE DllUnregisterServer(void)
{
    SHDeleteKeyW(HKEY_LOCAL_MACHINE,
                 CF_CLASSES_HANDLER_SUB);
    SHDeleteKeyW(HKEY_LOCAL_MACHINE, CF_CLASSES_CLSID_SUB);
    SHDeleteKeyW(HKEY_CLASSES_ROOT,
                 CF_HANDLER_SUB);
    SHDeleteKeyW(HKEY_CLASSES_ROOT, CF_CLSID_SUB);
    return S_OK;
}

BOOL WINAPI DllEntry(HINSTANCE hInst, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH)
    {
        g_dllInst = hInst;
        DisableThreadLibraryCalls(hInst);
        ZeroStruct(&g_app, sizeof(g_app));
        LoadLanguage();
    }
    return TRUE;
}
