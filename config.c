/* colorfolder.ini configuration - no CRT. */
#include "main.h"
#include "config.h"
#include "util.h"

#define INI_SECTION L"ColorFolder"

static WCHAR g_iniPath[MAX_PATH];
static WCHAR g_iniTmpPath[MAX_PATH];
static WCHAR *g_iniWritePath;

static void BuildPath(void)
{
    WCHAR dir[MAX_PATH];
    GetModuleDir(dir, MAX_PATH);
    PathCombine2(g_iniPath, MAX_PATH, dir, L"colorfolder.ini");
    PathCombine2(g_iniTmpPath, MAX_PATH, dir, L"colorfolder.ini.tmp");
    g_iniWritePath = g_iniPath;
}

void Config_Init(void)
{
    ZeroStruct(&g_app.cfg, sizeof(g_app.cfg));
    g_app.cfg.lang = 0;
    g_app.cfg.lastIndex = 7;   /* Classic / Blue */
    g_app.cfg.shellInstalled = FALSE;
    BuildPath();
}

static int GetInt(const WCHAR *key, int def)
{
    return (int)GetPrivateProfileIntW(INI_SECTION, key, def, g_iniPath);
}

static void PutInt(const WCHAR *key, int value)
{
    WCHAR buf[32];
    IntToW(value, buf);
    WritePrivateProfileStringW(INI_SECTION, key, buf, g_iniWritePath);
}

void Config_Load(void)
{
    int v = GetInt(L"Language", 0);
    g_app.cfg.lang = (v == 1) ? 1 : 0;
    v = GetInt(L"LastIndex", -1);
    g_app.cfg.lastIndex = (v >= 0 && v < ICON_COUNT) ? v : 7;
    g_app.cfg.shellInstalled = (GetInt(L"ShellInstalled", 0) != 0);
}

/* Custom icon state is session-only: never restore a previously browsed
 * .exe/.dll on startup. Remove legacy keys from older builds as well. */
static void SaveTo(const WCHAR *path)
{
    PutInt(L"Language", g_app.cfg.lang);
    PutInt(L"LastIndex", g_app.cfg.lastIndex);
    PutInt(L"ShellInstalled", g_app.cfg.shellInstalled ? 1 : 0);
    WritePrivateProfileStringW(INI_SECTION, L"LastCustom", NULL, path);
    WritePrivateProfileStringW(INI_SECTION, L"CustomSource", NULL, path);
    WritePrivateProfileStringW(INI_SECTION, L"CustomIconIndex", NULL, path);
}

void Config_Save(void)
{
    DeleteFileW(g_iniTmpPath);
    g_iniWritePath = g_iniTmpPath;
    SaveTo(g_iniTmpPath);

    if (MoveFileExW(g_iniTmpPath, g_iniPath, MOVEFILE_REPLACE_EXISTING))
    {
        g_iniWritePath = g_iniPath;
        return;
    }
    g_iniWritePath = g_iniPath;
    SaveTo(g_iniPath);
}
