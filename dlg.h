/* Modern custom-drawn dialogs (message box, about box).
 * No CRT, Windows XP compatible.
 */
#ifndef DLG_H
#define DLG_H

#include <windows.h>

typedef enum
{
    DLG_INFO = 0,
    DLG_WARN,
    DLG_ERROR,
    DLG_QUESTION
} DlgIcon;

#define DLG_OK    0
#define DLG_YESNO 1

#define ID_DLG_OK     1101
#define ID_DLG_YES    1102
#define ID_DLG_NO     1103
#define ID_DLG_CLOSE  1104
#define ID_DLG_HOME   1105

/* Shadow width in pixels for modal dialog frames. */
#define DLG_SHADOW 6

HWND Dlg_CreateModal(HWND parent, const WCHAR *cls, WNDPROC proc,
                     const WCHAR *title, int w, int h);
int  Dlg_RunModal(HWND hwnd, HWND parent);
void Dlg_SetResult(int r);
int  Dlg_GetResult(void);
void Dlg_PaintFrame(HDC dc, int w, int h);
void Dlg_DrawStatusIcon(HDC dc, int x, int y, int size, DlgIcon icon);
int  Dlg_MeasureText(HDC dc, const WCHAR *text, int width, int pt, int bold);

int  Dlg_Message(HWND parent, const WCHAR *title, const WCHAR *text,
                 DlgIcon icon, int buttons);
void Dlg_About(HWND parent);

#endif
