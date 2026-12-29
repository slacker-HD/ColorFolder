/* ColorFolder - built-in icon palette definitions. No CRT. */
#ifndef ICONS_H
#define ICONS_H

#include <windows.h>
#include "resource.h"

#define STYLE_COUNT  2
#define COLOR_COUNT  20
#define ICON_COUNT   (STYLE_COUNT * COLOR_COUNT)

/* Built-in ICON resource IDs are contiguous 2..41; Windows assigns icon
 * index = resource ID - 1 when all IDs are ascending with no gaps. */
#define ICON_RES_ID(index) (IDI_FOLDER_FIRST + (index))
#define ICON_INDEX(index)  (IDI_FOLDER_FIRST + (index) - 1)

/* Color swatch icons (IDs 42..61) for right-click menu shortcuts.
 * SWATCH_INDEX is the Windows icon index (ID - 1); LoadImageW requires
 * the resource ID itself: IDI_SWATCH_FIRST + color. */
#define IDI_SWATCH_FIRST 42
#define SWATCH_INDEX(color) (IDI_SWATCH_FIRST + (color) - 1)

typedef struct
{
    const WCHAR *zh;
    const WCHAR *en;
    COLORREF rgb;
} IconColor;

extern const IconColor g_iconColors[COLOR_COUNT];
extern const WCHAR *g_styleNamesZh[STYLE_COUNT];
extern const WCHAR *g_styleNamesEn[STYLE_COUNT];

#endif
