/* Owner-drawn grid of built-in colored folder icons. No CRT. */
#include "main.h"
#include "grid.h"
#include "theme.h"
#include "util.h"
#include "lang.h"

#define GRID_COLS 10
#define GRID_ROWS 6

static HICON s_icons[ICON_COUNT];
static int s_selected = -1;
static int s_hover = -1;
static int s_gridId = 0;
static int s_iconSize = 0;
static int s_loadedSize = 0;
static int s_cellW = 0;
static int s_cellH = 0;
static BOOL s_loaded = FALSE;
static BOOL s_tracking = FALSE;

static void UnloadIcons(void);

/* Cell geometry and icon size are recalculated once per WM_SIZE instead of
 * querying GetClientRect several times on every paint and mouse move. */
static void UpdateGeometry(HWND hwnd)
{
    RECT rc;
    int s;
    GetClientRect(hwnd, &rc);
    s_cellW = (rc.right > 0) ? rc.right / GRID_COLS : Theme_Scale(58);
    s_cellH = (rc.bottom > 0) ? rc.bottom / GRID_ROWS : Theme_Scale(56);
    s = (s_cellW < s_cellH ? s_cellW : s_cellH) - Theme_Scale(16);
    s_iconSize = (s > Theme_Scale(16)) ? s : Theme_Scale(16);
}

static void LoadIcons(void)
{
    int i;
    if (s_loaded && s_iconSize == s_loadedSize) return;
    if (s_loaded) UnloadIcons();
    for (i = 0; i < ICON_COUNT; i++)
    {
        s_icons[i] = (HICON)LoadImageW(g_app.hInst,
                        MAKEINTRESOURCEW(ICON_RES_ID(i)),
                        IMAGE_ICON, s_iconSize, s_iconSize, LR_DEFAULTCOLOR);
    }
    s_loadedSize = s_iconSize;
    s_loaded = TRUE;
}

static void UnloadIcons(void)
{
    int i;
    if (!s_loaded) return;
    for (i = 0; i < ICON_COUNT; i++)
    {
        if (s_icons[i] != NULL) DestroyIcon(s_icons[i]);
        s_icons[i] = NULL;
    }
    s_loadedSize = 0;
    s_loaded = FALSE;
}

static int HitTest(int x, int y)
{
    int col, row, idx;
    if (x < 0 || y < 0 || s_cellW <= 0 || s_cellH <= 0)
        return -1;
    col = x / s_cellW;
    row = y / s_cellH;
    if (col >= GRID_COLS || row >= GRID_ROWS) return -1;
    idx = row * GRID_COLS + col;
    return (idx >= 0 && idx < ICON_COUNT) ? idx : -1;
}

static void InvalidateCell(HWND hwnd, int idx)
{
    RECT rc;
    if (idx < 0 || idx >= ICON_COUNT) return;
    rc.left = (idx % GRID_COLS) * s_cellW;
    rc.top = (idx / GRID_COLS) * s_cellH;
    rc.right = rc.left + s_cellW;
    rc.bottom = rc.top + s_cellH;
    InvalidateRect(hwnd, &rc, FALSE);
}

static LRESULT CALLBACK GridProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_CREATE:
        UpdateGeometry(hwnd);
        LoadIcons();
        return 0;

    case WM_SIZE:
        /* Only recreate ICON_COUNT HICONs when the computed icon size changes. */
        UpdateGeometry(hwnd);
        LoadIcons();
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;

    case WM_ERASEBKGND:
        return TRUE;

    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC dc;
        HFONT old;
        int i, cw = s_cellW, ch = s_cellH, isz = s_iconSize;
        int nameH = Theme_Scale(17);

        dc = BeginPaint(hwnd, &ps);
        old = (HFONT)SelectObject(dc, Theme_Font(8, 0));
        SetBkMode(dc, TRANSPARENT);
        for (i = 0; i < ICON_COUNT; i++)
        {
            int cx = (i % GRID_COLS) * cw;
            int cy = (i / GRID_COLS) * ch;
            const WCHAR *name = ColorName(i % COLOR_COUNT);
            RECT box;
            int pad = Theme_Scale(3);

            if (i == s_selected)
                Theme_RoundRect(dc, cx + pad, cy + pad, cw - pad * 2, ch - pad * 2,
                                Theme_Scale(6), Theme_Color(C_SELECTION),
                                Theme_Color(C_SELECTION_BORDER));
            else if (i == s_hover)
                Theme_RoundRect(dc, cx + pad, cy + pad, cw - pad * 2, ch - pad * 2,
                                Theme_Scale(6), Theme_Color(C_BTN_HOVER), THEME_NONE);

            if (s_icons[i] != NULL)
                DrawIconEx(dc, cx + (cw - isz) / 2,
                           cy + (ch - nameH - isz) / 2,
                           s_icons[i], isz, isz, 0, NULL, DI_NORMAL);

            box.left = cx;
            box.top = cy + ch - nameH - Theme_Scale(2);
            box.right = cx + cw;
            box.bottom = cy + ch - Theme_Scale(2);
            SetTextColor(dc, (i == s_selected) ? Theme_Color(C_PRIMARY)
                                               : Theme_Color(C_MUTED));
            DrawTextW(dc, name, -1, &box,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
        SelectObject(dc, old);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_MOUSEMOVE:
    {
        int idx = HitTest((int)(short)LOWORD(lp), (int)(short)HIWORD(lp));
        if (idx != s_hover)
        {
            InvalidateCell(hwnd, s_hover);
            s_hover = idx;
            InvalidateCell(hwnd, s_hover);
        }
        /* TrackMouseEvent is one-shot: request WM_MOUSELEAVE only on entry. */
        if (!s_tracking)
        {
            TRACKMOUSEEVENT tme;
            ZeroStruct(&tme, sizeof(tme));
            tme.cbSize = sizeof(tme);
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = hwnd;
            if (TrackMouseEvent(&tme)) s_tracking = TRUE;
        }
        return 0;
    }

    case WM_MOUSELEAVE:
        s_tracking = FALSE;
        InvalidateCell(hwnd, s_hover);
        s_hover = -1;
        return 0;

    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
    {
        int idx = HitTest((int)(short)LOWORD(lp), (int)(short)HIWORD(lp));
        if (idx >= 0)
        {
            Grid_SetSelected(hwnd, idx);
            SetFocus(hwnd);
            SendMessageW(GetParent(hwnd), WM_COMMAND,
                         MAKEWPARAM(s_gridId, (msg == WM_LBUTTONDBLCLK) ? 1 : 0),
                         (LPARAM)hwnd);
        }
        return 0;
    }

    case WM_GETDLGCODE:
        return DLGC_WANTARROWS;

    case WM_DESTROY:
        UnloadIcons();
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void Grid_RegisterClass(HINSTANCE hInst)
{
    WNDCLASSW wc;
    ZeroStruct(&wc, sizeof(wc));
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wc.lpfnWndProc = GridProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    wc.lpszClassName = GRID_CLASS;
    RegisterClassW(&wc);
}

HWND Grid_Create(HWND parent, int x, int y, int w, int h, int id)
{
    s_gridId = id;
    return CreateWindowExW(0, GRID_CLASS, L"",
                           WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                           x, y, w, h, parent, (HMENU)(UINT_PTR)id,
                           g_app.hInst, NULL);
}

void Grid_SetSelected(HWND grid, int index)
{
    int old = s_selected;
    if (index < 0 || index >= ICON_COUNT) index = -1;
    s_selected = index;
    InvalidateCell(grid, old);
    InvalidateCell(grid, index);
}

int Grid_GetSelected(HWND grid)
{
    (void)grid;
    return s_selected;
}

void Grid_SetColorNames(HWND grid)
{
    InvalidateRect(grid, NULL, FALSE);
}
