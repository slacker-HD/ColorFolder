/* colorfolder.ini configuration: language, selection and menu flag. No CRT.
 * Custom icon choices are deliberately session-only (never persisted). */
#include "main.h"
#include "config.h"
#include "util.h"

#define INI_SECTION L"ColorFolder"

static WCHAR g_iniPath[MAX_PATH];
static WCHAR g_iniTmpPath[MAX_PATH];

static void BuildPath(void)
{
    WCHAR dir[MAX_PATH];
    GetModuleDir(dir, MAX_PATH);
    PathCombine2(g_iniPath, MAX_PATH, dir, L"colorfolder.ini");
    PathCombine2(g_iniTmpPath, MAX_PATH, dir, L"colorfolder.ini.tmp");
}

void Config_Init(void)
{
    ZeroStruct(&g_app.cfg, sizeof(g_app.cfg));
    g_app.cfg.lastIndex = 7;   /* Classic / Blue */
    BuildPath();
}

static int GetInt(const WCHAR *key, int def)
{
    return (int)GetPrivateProfileIntW(INI_SECTION, key, def, g_iniPath);
}

static void PutInt(const WCHAR *path, const WCHAR *key, int value)
{
    WCHAR buf[32];
    IntToW(value, buf);
    WritePrivateProfileStringW(INI_SECTION, key, buf, path);
}

void Config_Load(void)
{
    int v = GetInt(L"Language", 0);
    g_app.cfg.lang = (v == 1) ? 1 : 0;
    v = GetInt(L"LastIndex", -1);
    g_app.cfg.lastIndex = (v >= 0 && v < ICON_COUNT) ? v : 7;
    g_app.cfg.shellInstalled = (GetInt(L"ShellInstalled", 0) != 0);
}

/* Write the current keys and purge legacy custom-icon keys left by older
 * builds so custom icons remain session-only. */
static void SaveTo(const WCHAR *path)
{
    PutInt(path, L"Language", g_app.cfg.lang);
    PutInt(path, L"LastIndex", g_app.cfg.lastIndex);
    PutInt(path, L"ShellInstalled", g_app.cfg.shellInstalled ? 1 : 0);
    WritePrivateProfileStringW(INI_SECTION, L"LastCustom", NULL, path);
    WritePrivateProfileStringW(INI_SECTION, L"CustomSource", NULL, path);
    WritePrivateProfileStringW(INI_SECTION, L"CustomIconIndex", NULL, path);
}

/* Write via a temp file and replace atomically; fall back to a direct write
 * if the replace is blocked. */
void Config_Save(void)
{
    DeleteFileW(g_iniTmpPath);
    SaveTo(g_iniTmpPath);
    if (MoveFileExW(g_iniTmpPath, g_iniPath, MOVEFILE_REPLACE_EXISTING))
        return;
    SaveTo(g_iniPath);
}
