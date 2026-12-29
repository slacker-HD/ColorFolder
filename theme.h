/* ColorFolder modern theme: Fluent-style drawing and custom controls.
 * No CRT, Windows XP compatible.
 */
#ifndef THEME_H
#define THEME_H

#include <windows.h>

#define THEME_BTN_CLASS L"ColorFolderButton"
#define THEME_NONE 0xFFFFFFFFu

typedef enum
{
    BTN_NORMAL = 0,     /* white card button with subtle border */
    BTN_PRIMARY,        /* blue filled call-to-action */
    BTN_SUBTLE,         /* flat text button */
    BTN_PATH,           /* path bar with folder glyph */
    BTN_SEG_LEFT,       /* segmented control pieces */
    BTN_SEG_MID,
    BTN_SEG_RIGHT
} ThemeBtnStyle;

enum
{
    C_BG = 0, C_CARD, C_BORDER, C_TEXT, C_MUTED,
    C_PRIMARY, C_PRIMARY_HOVER, C_PRIMARY_PRESS,
    C_BTN_HOVER, C_BTN_PRESS, C_SUBTLE_BG,
    C_SELECTION, C_SELECTION_BORDER, C_HEADER_ACCENT,
    C_COUNT
};

void Theme_Init(HINSTANCE hInst);
int Theme_Dpi(void);
int Theme_Scale(int px);
HFONT Theme_Font(int pt, int bold);
COLORREF Theme_Color(int id);
HBRUSH Theme_Brush(COLORREF color);
void Theme_RoundRect(HDC dc, int x, int y, int w, int h, int radius,
                     COLORREF fill, COLORREF border);
void Theme_DrawCard(HDC dc, int x, int y, int w, int h);

HWND Theme_CreateButton(HWND parent, int x, int y, int w, int h, int id,
                        const WCHAR *text, ThemeBtnStyle style, COLORREF swatch);
void Theme_SetButtonText(HWND btn, const WCHAR *text);
void Theme_SetButtonChecked(HWND btn, BOOL checked);

#endif
