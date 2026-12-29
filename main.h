/* ColorFolder - shared definitions. No CRT. */
#ifndef MAIN_H
#define MAIN_H

#include <windows.h>
#include <shellapi.h>
#include "resource.h"
#include "icons.h"

#define APP_TITLE     L"ColorFolder"
#define APP_HOMEPAGE  L"https://www.hudi.site"
#define APP_CLASS     L"ColorFolderMain"
#define APP_UI_CLASS  L"ColorFolderUI"
#define GRID_CLASS    L"ColorFolderGrid"

typedef struct
{
    int lang;              /* 0=Simplified Chinese, 1=English */
    int lastIndex;         /* 0..ICON_COUNT-1 */
    BOOL shellInstalled;
} Config;

typedef struct
{
    HINSTANCE hInst;
    HWND hwndMain;         /* hidden message window */
    HWND hwndUI;           /* main UI window */
    Config cfg;
    BOOL modalOpen;
    BOOL running;
    BOOL noElevate;        /* elevated child must not re-trigger UAC */

    /* Current UI state */
    WCHAR targetDir[MAX_PATH];
    int style;             /* 0..STYLE_COUNT-1 */
    int color;             /* 0..COLOR_COUNT-1 */
    int selIndex;          /* 0..ICON_COUNT-1, or -1 for custom icon */
    WCHAR customIcon[MAX_PATH];
    WCHAR customSource[MAX_PATH]; /* original .ico/.exe/.dll for index changes */
    int iconIndex;         /* selected icon group in customSource */
    int iconCount;         /* icon group count in customSource */
    WCHAR statusText[256];
    int statusKey;         /* LangKey of statusText, or -1 for dynamic text */
} App;

extern App g_app;

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrev, LPSTR cmd, int show);
void EntryPoint(void);

#endif
