/* ColorFolder modern theme: Fluent-style GDI drawing and custom buttons.
 * No CRT.
 */
#include "main.h"
#include "theme.h"
#include "util.h"

typedef HRESULT (WINAPI *PFN_GetDpiForMonitor)(HMONITOR, int, UINT *, UINT *);
typedef UINT (WINAPI *PFN_GetDpiForWindow)(HWND);

static PFN_GetDpiForMonitor s_getDpiForMonitor = (PFN_GetDpiForMonitor)-1;
static PFN_GetDpiForWindow s_getDpiForWindow = (PFN_GetDpiForWindow)-1;

/* Peak live buttons: ~15 in the main UI + 2 in dialogs. */
#define MAX_BTNS 56
/* Path buttons can hold a full MAX_PATH string. */
#define BTN_TEXT_LEN 272

typedef struct
{
    HWND hwnd;
    ThemeBtnStyle style;
    COLORREF swatch;
    BOOL hover;
    BOOL pressed;
    BOOL checked;
    WCHAR text[BTN_TEXT_LEN];
} BtnInfo;

static BtnInfo s_btns[MAX_BTNS];
static int s_btnCount = 0;
static const int s_fontPts[6] = {8, 9, 10, 12, 14, 16};
static HFONT s_fonts[6][2];
static BOOL s_registered = FALSE;

/* Process-lifetime DPI cache: SetProcessDPIAware fixes the process scale. */
static int s_dpi = 0;

/* Cache GDI brushes to avoid create/delete churn on every paint. */
#define MAX_BRUSHES 24
static HBRUSH s_brushes[MAX_BRUSHES];
static COLORREF s_brushColors[MAX_BRUSHES];
static int s_brushCount = 0;

static const COLORREF s_colors[C_COUNT] = {
    RGB(243, 244, 246),  /* C_BG */
    RGB(255, 255, 255),  /* C_CARD */
    RGB(226, 230, 238),  /* C_BORDER */
    RGB(31, 41, 55),     /* C_TEXT */
    RGB(107, 114, 128),  /* C_MUTED */
    RGB(37, 99, 235),    /* C_PRIMARY */
    RGB(29, 78, 216),    /* C_PRIMARY_HOVER */
    RGB(30, 64, 175),    /* C_PRIMARY_PRESS */
    RGB(243, 244, 246),  /* C_BTN_HOVER */
    RGB(229, 231, 235),  /* C_BTN_PRESS */
    RGB(249, 250, 251),  /* C_SUBTLE_BG */
    RGB(239, 246, 255),  /* C_SELECTION */
    RGB(37, 99, 235),    /* C_SELECTION_BORDER */
    RGB(96, 165, 250)    /* C_HEADER_ACCENT */
};

COLORREF Theme_Color(int id)
{
    if (id < 0 || id >= C_COUNT) id = C_TEXT;
    return s_colors[id];
}

HBRUSH Theme_Brush(COLORREF color)
{
    int i;
    for (i = 0; i < s_brushCount; i++)
        if (s_brushColors[i] == color) return s_brushes[i];
    if (s_brushCount >= MAX_BRUSHES)
        return CreateSolidBrush(color);
    s_brushColors[s_brushCount] = color;
    s_brushes[s_brushCount] = CreateSolidBrush(color);
    return s_brushes[s_brushCount++];
}

static int MonitorDpiAtCursor(void)
{
    POINT pt;
    HMONITOR mon;
    UINT dx = 96, dy = 96;

    if (s_getDpiForMonitor == (PFN_GetDpiForMonitor)-1)
    {
        HMODULE shcore = LoadLibraryW(L"shcore.dll");
        s_getDpiForMonitor = (shcore != NULL)
            ? (PFN_GetDpiForMonitor)GetProcAddress(shcore, "GetDpiForMonitor")
            : NULL;
    }
    if (s_getDpiForMonitor == NULL)
        return 0;
    GetCursorPos(&pt);
    mon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    if (mon != NULL && s_getDpiForMonitor(mon, 0, &dx, &dy) == S_OK && dx > 0)
        return (int)dx;
    return 0;
}

/* Use the DPI of the window's own monitor rather than the system DPI:
 * on multi-monitor setups with mixed scaling the latter is wrong. */
int Theme_Dpi(void)
{
    HDC dc;
    int d = 0;
    if (g_app.hwndUI != NULL)
    {
        if (s_dpi > 0) return s_dpi;
        if (s_getDpiForWindow == (PFN_GetDpiForWindow)-1)
        {
            HMODULE user32 = GetModuleHandleW(L"user32.dll");
            s_getDpiForWindow = (user32 != NULL)
                ? (PFN_GetDpiForWindow)GetProcAddress(user32, "GetDpiForWindow")
                : NULL;
        }
        if (s_getDpiForWindow != NULL)
            d = (int)s_getDpiForWindow(g_app.hwndUI);
        if (d > 0)
        {
            s_dpi = d;
            return d;
        }
    }
    if (d <= 0) d = MonitorDpiAtCursor();
    if (d <= 0)
    {
        dc = GetDC(NULL);
        if (dc != NULL)
        {
            d = GetDeviceCaps(dc, LOGPIXELSX);
            ReleaseDC(NULL, dc);
        }
    }
    return (d > 0) ? d : 96;
}

int Theme_Scale(int px)
{
    return (px * Theme_Dpi() + 48) / 96;
}

HFONT Theme_Font(int pt, int bold)
{
    int idx = 0, i;
    HFONT *slot;
    for (i = 0; i < 6; i++)
    {
        if (s_fontPts[i] == pt) { idx = i; break; }
        if (s_fontPts[i] < pt) idx = i;
    }
    if (pt > s_fontPts[5]) idx = 5;
    slot = &s_fonts[idx][bold ? 1 : 0];
    if (*slot == NULL)
    {
#ifdef CF_WIN2000
        if (Util_IsWin2000())
        {
            /* Windows 2000 has neither Segoe UI nor ClearType. Requesting a
             * missing TrueType face falls back to a serif font, so take the
             * system's own UI font with the pre-Vista struct size it accepts. */
            NONCLIENTMETRICS ncm;
            ZeroStruct(&ncm, sizeof(ncm));
            ncm.cbSize = sizeof(NONCLIENTMETRICS) - sizeof(ncm.iPaddedBorderWidth);
            if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS,
                                      ncm.cbSize, &ncm, 0))
            {
                LOGFONTW lf = ncm.lfMenuFont;
                lf.lfHeight = -MulDiv(pt, Theme_Dpi(), 72);
                lf.lfWeight = bold ? FW_BOLD : FW_NORMAL;
                lf.lfQuality = DEFAULT_QUALITY;
                *slot = CreateFontIndirectW(&lf);
            }
            if (*slot == NULL)
                *slot = CreateFontW(-MulDiv(pt, Theme_Dpi(), 72), 0, 0, 0,
                                    bold ? FW_BOLD : FW_NORMAL,
                                    0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                    CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                                    DEFAULT_PITCH | FF_SWISS, L"MS Sans Serif");
        }
        else
#endif
        {
            *slot = CreateFontW(-MulDiv(pt, Theme_Dpi(), 72), 0, 0, 0,
                                bold ? FW_SEMIBOLD : FW_NORMAL,
                                0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS,
                                CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                                DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
        }
        if (*slot == NULL)
            *slot = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    }
    return *slot;
}

void Theme_RoundRect(HDC dc, int x, int y, int w, int h, int radius,
                     COLORREF fill, COLORREF border)
{
    HRGN rgn;
    if (w <= 0 || h <= 0) return;
    if (radius < 0) radius = 0;
    if (radius > w / 2) radius = w / 2;
    if (radius > h / 2) radius = h / 2;
    rgn = CreateRoundRectRgn(x, y, x + w + 1, y + h + 1, radius * 2, radius * 2);
    if (rgn == NULL) return;
    if (fill != THEME_NONE)
        FillRgn(dc, rgn, Theme_Brush(fill));
    if (border != THEME_NONE && border != fill)
        FrameRgn(dc, rgn, Theme_Brush(border), 1, 1);
    DeleteObject(rgn);
}

void Theme_DrawCard(HDC dc, int x, int y, int w, int h)
{
    Theme_RoundRect(dc, x, y, w, h, Theme_Scale(8),
                    Theme_Color(C_CARD), Theme_Color(C_BORDER));
}

static int BtnFind(HWND hwnd)
{
    int i;
    for (i = 0; i < s_btnCount; i++)
        if (s_btns[i].hwnd == hwnd) return i;
    return -1;
}

static void DrawFolderGlyph(HDC dc, int x, int y, int size)
{
    int t = Theme_Scale(3);
    HBRUSH br = Theme_Brush(Theme_Color(C_PRIMARY));
    RECT tab = {x, y, x + size * 2 / 5, y + t};
    RECT body = {x, y + t, x + size, y + size * 4 / 5};
    FillRect(dc, &tab, br);
    FillRect(dc, &body, br);
}

static void BtnPaint(HWND hwnd, BtnInfo *b)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    RECT rc;
    int w, h, radius, pad;
    COLORREF fill = Theme_Color(C_CARD), border = Theme_Color(C_BORDER);
    COLORREF text = Theme_Color(C_TEXT);
    int bold = 0;
    HFONT font;
    HFONT old;

    GetClientRect(hwnd, &rc);
    w = rc.right;
    h = rc.bottom;
    radius = Theme_Scale(6);
    pad = Theme_Scale(10);

    switch (b->style)
    {
    case BTN_PRIMARY:
        fill = b->pressed ? Theme_Color(C_PRIMARY_PRESS)
             : b->hover   ? Theme_Color(C_PRIMARY_HOVER)
                          : Theme_Color(C_PRIMARY);
        border = fill;
        text = RGB(255, 255, 255);
        bold = 1;
        break;
    case BTN_SUBTLE:
        fill = (b->hover || b->pressed) ? Theme_Color(C_BTN_HOVER) : THEME_NONE;
        border = THEME_NONE;
        text = b->checked ? Theme_Color(C_PRIMARY) : Theme_Color(C_MUTED);
        break;
    case BTN_PATH:
        fill = Theme_Color(C_SUBTLE_BG);
        border = b->hover ? Theme_Color(C_PRIMARY) : Theme_Color(C_BORDER);
        text = b->text[0] ? Theme_Color(C_TEXT) : Theme_Color(C_MUTED);
        break;
    case BTN_SEG_LEFT:
    case BTN_SEG_MID:
    case BTN_SEG_RIGHT:
        radius = Theme_Scale(5);
        if (b->checked)
        {
            fill = Theme_Color(C_PRIMARY);
            border = fill;
            text = RGB(255, 255, 255);
            bold = 1;
        }
        else
        {
            fill = b->pressed ? Theme_Color(C_BTN_PRESS)
                 : b->hover   ? Theme_Color(C_BTN_HOVER)
                              : Theme_Color(C_CARD);
            text = Theme_Color(C_MUTED);
        }
        break;
    default:
        fill = b->pressed ? Theme_Color(C_BTN_PRESS)
             : b->hover   ? Theme_Color(C_BTN_HOVER)
                          : Theme_Color(C_CARD);
        break;
    }

    Theme_RoundRect(dc, 0, 0, w, h, radius, fill, border);

    font = Theme_Font(9, bold);
    old = (HFONT)SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, text);

    if (b->style == BTN_PATH)
    {
        int g = Theme_Scale(14);
        int gx = pad, gy = (h - g) / 2;
        DrawFolderGlyph(dc, gx, gy, g);
        rc.left = gx + g + Theme_Scale(8);
        rc.right -= pad;
        DrawTextW(dc, b->text, -1, &rc,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    }
    else
    {
        DrawTextW(dc, b->text, -1, &rc,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    }
    SelectObject(dc, old);
    EndPaint(hwnd, &ps);
}

static void BtnNotifyClick(HWND hwnd)
{
    SendMessageW(GetParent(hwnd), WM_COMMAND,
                 MAKEWPARAM(GetDlgCtrlID(hwnd), BN_CLICKED), (LPARAM)hwnd);
}

static LRESULT CALLBACK BtnProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    int idx = BtnFind(hwnd);
    BtnInfo *b = (idx >= 0) ? &s_btns[idx] : NULL;

    switch (msg)
    {
    case WM_PAINT:
        if (b != NULL) BtnPaint(hwnd, b);
        return 0;

    case WM_ERASEBKGND:
        return TRUE;

    case WM_MOUSEMOVE:
        if (b != NULL && !b->hover)
        {
            TRACKMOUSEEVENT tme;
            b->hover = TRUE;
            ZeroStruct(&tme, sizeof(tme));
            tme.cbSize = sizeof(tme);
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = hwnd;
            TrackMouseEvent(&tme);
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;

    case WM_MOUSELEAVE:
        if (b != NULL && (b->hover || b->pressed))
        {
            b->hover = FALSE;
            b->pressed = FALSE;
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;

    case WM_LBUTTONDOWN:
        if (b != NULL)
        {
            b->pressed = TRUE;
            b->hover = TRUE;
            SetCapture(hwnd);
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;

    case WM_LBUTTONUP:
        if (b != NULL && b->pressed)
        {
            POINT pt;
            RECT rc;
            b->pressed = FALSE;
            ReleaseCapture();
            pt.x = (int)(short)LOWORD(lp);
            pt.y = (int)(short)HIWORD(lp);
            GetClientRect(hwnd, &rc);
            if (PtInRect(&rc, pt)) BtnNotifyClick(hwnd);
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;

    case WM_KEYDOWN:
        if (wp == VK_RETURN || wp == VK_SPACE)
        {
            BtnNotifyClick(hwnd);
            return 0;
        }
        break;

    case WM_GETDLGCODE:
        return DLGC_BUTTON;

    case WM_DESTROY:
    {
        int i = BtnFind(hwnd);
        if (i >= 0)
        {
            int n = (s_btnCount - i - 1) * (int)sizeof(BtnInfo);
            if (n > 0)
                RtlMoveMemory(&s_btns[i], &s_btns[i + 1], (SIZE_T)n);
            s_btnCount--;
        }
        return 0;
    }
    }
    if (msg == BM_CLICK)
    {
        BtnNotifyClick(hwnd);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void Theme_Init(HINSTANCE hInst)
{
    WNDCLASSW wc;
    if (s_registered) return;
    ZeroStruct(&wc, sizeof(wc));
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = BtnProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
    wc.lpszClassName = THEME_BTN_CLASS;
    if (RegisterClassW(&wc) != 0)
        s_registered = TRUE;
}

HWND Theme_CreateButton(HWND parent, int x, int y, int w, int h, int id,
                        const WCHAR *text, ThemeBtnStyle style, COLORREF swatch)
{
    HWND hwnd;
    if (s_btnCount >= MAX_BTNS)
        return NULL;
    hwnd = CreateWindowExW(0, THEME_BTN_CLASS, text,
                           WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                           x, y, w, h, parent, (HMENU)(UINT_PTR)id,
                           g_app.hInst, NULL);
    if (hwnd == NULL) return NULL;
    s_btns[s_btnCount].hwnd = hwnd;
    s_btns[s_btnCount].style = style;
    s_btns[s_btnCount].swatch = swatch;
    s_btns[s_btnCount].hover = FALSE;
    s_btns[s_btnCount].pressed = FALSE;
    s_btns[s_btnCount].checked = FALSE;
    WcsCpy(s_btns[s_btnCount].text, text != NULL ? text : L"");
    s_btnCount++;
    InvalidateRect(hwnd, NULL, TRUE);
    return hwnd;
}

void Theme_SetButtonText(HWND btn, const WCHAR *text)
{
    int idx = BtnFind(btn);
    if (idx < 0) return;
    WcsCpy(s_btns[idx].text, text != NULL ? text : L"");
    InvalidateRect(btn, NULL, FALSE);
}

void Theme_SetButtonChecked(HWND btn, BOOL checked)
{
    int idx = BtnFind(btn);
    if (idx < 0) return;
    s_btns[idx].checked = checked;
    InvalidateRect(btn, NULL, FALSE);
}
