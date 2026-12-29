/* Modern custom-drawn message dialog and shared modal helpers.
 * No CRT, Windows XP compatible.
 */
#include "main.h"
#include "dlg.h"
#include "theme.h"
#include "lang.h"
#include "util.h"

#define MSG_CLASS L"ColorFolderMsgDlg"

typedef struct
{
    int w, h;
    int bodyY, bodyH;
    int btnY, btnH;
    int okX, okW;
    int yesX, noX, yesW, noW;
    DlgIcon icon;
    int buttons;
    WCHAR title[128];
    WCHAR text[1024];
} MsgState;

static MsgState s_msg;
static int s_result = IDCANCEL;

void Dlg_SetResult(int r)
{
    s_result = r;
}

int Dlg_GetResult(void)
{
    return s_result;
}

int Dlg_MeasureText(HDC dc, const WCHAR *text, int width, int pt, int bold)
{
    RECT rc;
    HFONT font = Theme_Font(pt, bold);
    HFONT old = (HFONT)SelectObject(dc, font);
    rc.left = 0; rc.top = 0; rc.right = width; rc.bottom = 0;
    DrawTextW(dc, text, -1, &rc,
              DT_LEFT | DT_TOP | DT_WORDBREAK | DT_CALCRECT | DT_NOPREFIX);
    SelectObject(dc, old);
    return rc.bottom - rc.top;
}

void Dlg_PaintFrame(HDC dc, int w, int h)
{
    RECT rc = {0, 0, w, h};
    int r = Theme_Scale(12);

    /* Soft layered shadow on the right and bottom edges. */
    FillRect(dc, &rc, Theme_Brush(RGB(226, 229, 235)));
    Theme_RoundRect(dc, Theme_Scale(3), Theme_Scale(3),
                    w - DLG_SHADOW - Theme_Scale(2), h - DLG_SHADOW - Theme_Scale(2),
                    r, RGB(238, 240, 244), THEME_NONE);
    /* Main white card. */
    Theme_RoundRect(dc, 0, 0, w - DLG_SHADOW, h - DLG_SHADOW,
                    Theme_Scale(10), Theme_Color(C_CARD), Theme_Color(C_BORDER));
}

void Dlg_DrawStatusIcon(HDC dc, int x, int y, int size, DlgIcon icon)
{
    COLORREF fill = Theme_Color(C_PRIMARY);
    const WCHAR *glyph = L"i";
    HBRUSH oldBrush;
    HPEN oldPen;
    HFONT font, oldFont;
    RECT rc;

    switch (icon)
    {
    case DLG_WARN:
        fill = RGB(245, 158, 11); glyph = L"!"; break;
    case DLG_ERROR:
        fill = RGB(239, 68, 68);  glyph = L"!"; break;
    case DLG_QUESTION:
        fill = Theme_Color(C_PRIMARY); glyph = L"?"; break;
    default:
        fill = Theme_Color(C_PRIMARY); glyph = L"i"; break;
    }
    oldPen = (HPEN)SelectObject(dc, GetStockObject(NULL_PEN));
    oldBrush = (HBRUSH)SelectObject(dc, Theme_Brush(fill));
    Ellipse(dc, x, y, x + size, y + size);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);

    rc.left = x; rc.top = y; rc.right = x + size; rc.bottom = y + size;
    font = Theme_Font(16, 1);
    oldFont = (HFONT)SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    DrawTextW(dc, glyph, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, oldFont);
}

HWND Dlg_CreateModal(HWND parent, const WCHAR *cls, WNDPROC proc,
                     const WCHAR *title, int w, int h)
{
    WNDCLASSW wc;
    HWND hwnd;
    HRGN rgn;
    int x, y;

    ZeroStruct(&wc, sizeof(wc));
    wc.lpfnWndProc = proc;
    wc.hInstance = g_app.hInst;
    wc.hIcon = (HICON)LoadImageW(g_app.hInst, MAKEINTRESOURCEW(IDI_APP),
                                 IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR);
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(NULL_BRUSH);
    wc.lpszClassName = cls;
    RegisterClassW(&wc);  /* already registered -> ERROR_CLASS_ALREADY_EXISTS is fine */

    CenterWindowOnCursor(w, h, &x, &y);
    hwnd = CreateWindowExW(WS_EX_TOPMOST, cls, title, WS_POPUP,
                           x, y, w, h, parent, NULL, g_app.hInst, NULL);
    if (hwnd == NULL) return NULL;
    rgn = CreateRoundRectRgn(0, 0, w, h,
                             Theme_Scale(12) * 2, Theme_Scale(12) * 2);
    if (rgn != NULL) SetWindowRgn(hwnd, rgn, TRUE);
    return hwnd;
}

int Dlg_RunModal(HWND hwnd, HWND parent)
{
    MSG msg;
    if (hwnd == NULL) return IDCANCEL;
    if (parent != NULL && IsWindow(parent)) EnableWindow(parent, FALSE);
    g_app.modalOpen = TRUE;
    ShowWindow(hwnd, SW_SHOW);
    SetForegroundWindow(hwnd);
    while (IsWindow(hwnd) && GetMessageW(&msg, NULL, 0, 0) > 0)
    {
        if (!IsDialogMessageW(hwnd, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    g_app.modalOpen = FALSE;
    if (parent != NULL && IsWindow(parent))
    {
        EnableWindow(parent, TRUE);
        SetForegroundWindow(parent);
    }
    return s_result;
}

static void CalcMsgLayout(HDC dc, const WCHAR *text, int buttons, MsgState *L)
{
    int pad = Theme_Scale(24);
    int iconSize = Theme_Scale(40);
    int w = Theme_Scale(440);
    int bodyW = w - 2 * pad;
    int bodyY = pad + iconSize + Theme_Scale(18);
    int bodyH = Dlg_MeasureText(dc, text, bodyW, 9, 0);
    int btnH = Theme_Scale(34);
    int btnY = bodyY + bodyH + Theme_Scale(22);
    int h = btnY + btnH + pad + DLG_SHADOW;

    if (bodyH < Theme_Scale(20)) bodyH = Theme_Scale(20);
    L->w = w; L->h = h;
    L->bodyY = bodyY; L->bodyH = bodyH;
    L->btnY = btnY; L->btnH = btnH;
    L->okW = Theme_Scale(96);
    L->okX = w - DLG_SHADOW - pad - L->okW;
    L->yesW = Theme_Scale(88);
    L->noW = Theme_Scale(88);
    L->noX = w - DLG_SHADOW - pad - L->noW;
    L->yesX = L->noX - Theme_Scale(8) - L->yesW;
    L->buttons = buttons;
}

static LRESULT CALLBACK MsgProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_CREATE:
    {
        int pad = Theme_Scale(24);
        int closeS = Theme_Scale(28);

        Theme_CreateButton(hwnd, s_msg.w - DLG_SHADOW - pad - closeS + Theme_Scale(6),
                           Theme_Scale(12), closeS, closeS,
                           ID_DLG_CLOSE, L"×", BTN_SUBTLE, 0);
        if (s_msg.buttons == DLG_YESNO)
        {
            Theme_CreateButton(hwnd, s_msg.yesX, s_msg.btnY, s_msg.yesW, s_msg.btnH,
                               ID_DLG_YES, UI(L_BTN_YES), BTN_PRIMARY, 0);
            Theme_CreateButton(hwnd, s_msg.noX, s_msg.btnY, s_msg.noW, s_msg.btnH,
                               ID_DLG_NO, UI(L_BTN_NO), BTN_NORMAL, 0);
        }
        else
        {
            Theme_CreateButton(hwnd, s_msg.okX, s_msg.btnY, s_msg.okW, s_msg.btnH,
                               ID_DLG_OK, UI(L_BTN_OK), BTN_PRIMARY, 0);
        }
        return 0;
    }

    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc;
        HFONT font, old;
        int pad = Theme_Scale(24);
        int iconSize = Theme_Scale(40);
        int titleX = pad + iconSize + Theme_Scale(14);
        int titleW = s_msg.w - DLG_SHADOW - titleX - pad - Theme_Scale(32);

        Dlg_PaintFrame(dc, s_msg.w, s_msg.h);
        Dlg_DrawStatusIcon(dc, pad, pad, iconSize, s_msg.icon);

        rc.left = titleX; rc.top = pad + Theme_Scale(2);
        rc.right = titleX + titleW; rc.bottom = pad + Theme_Scale(30);
        font = Theme_Font(12, 1);
        old = (HFONT)SelectObject(dc, font);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, Theme_Color(C_TEXT));
        DrawTextW(dc, s_msg.title, -1, &rc,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        SelectObject(dc, old);

        rc.left = pad; rc.top = s_msg.bodyY;
        rc.right = s_msg.w - DLG_SHADOW - pad; rc.bottom = s_msg.bodyY + s_msg.bodyH;
        font = Theme_Font(9, 0);
        old = (HFONT)SelectObject(dc, font);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, Theme_Color(C_TEXT));
        DrawTextW(dc, s_msg.text, -1, &rc,
                  DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);
        SelectObject(dc, old);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_ERASEBKGND:
        return TRUE;

    case WM_LBUTTONDOWN:
        SendMessageW(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
        return 0;

    case WM_COMMAND:
    {
        WORD id = LOWORD(wp);
        if (id == ID_DLG_OK || id == ID_DLG_YES)
            Dlg_SetResult(id == ID_DLG_YES ? IDYES : IDOK);
        else if (id == ID_DLG_NO || id == ID_DLG_CLOSE)
            Dlg_SetResult(id == ID_DLG_NO ? IDNO : IDCANCEL);
        else
            return 0;
        DestroyWindow(hwnd);
        return 0;
    }

    case WM_KEYDOWN:
        if (wp == VK_ESCAPE)
        {
            Dlg_SetResult(IDCANCEL);
            DestroyWindow(hwnd);
            return 0;
        }
        if (wp == VK_RETURN)
        {
            Dlg_SetResult(s_msg.buttons == DLG_YESNO ? IDYES : IDOK);
            DestroyWindow(hwnd);
            return 0;
        }
        break;

    case WM_CLOSE:
        Dlg_SetResult(IDCANCEL);
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int Dlg_Message(HWND parent, const WCHAR *title, const WCHAR *text,
                DlgIcon icon, int buttons)
{
    HDC dc;
    HWND hwnd;
    WNDCLASSW wc;

    WcsCpy(s_msg.title, title != NULL ? title : L"");
    WcsCpy(s_msg.text, text != NULL ? text : L"");
    s_msg.icon = icon;
    s_msg.buttons = buttons;

    dc = GetDC(NULL);
    if (dc == NULL) return IDCANCEL;
    CalcMsgLayout(dc, s_msg.text, buttons, &s_msg);
    ReleaseDC(NULL, dc);

    ZeroStruct(&wc, sizeof(wc));
    wc.lpfnWndProc = MsgProc;
    wc.hInstance = g_app.hInst;
    wc.hIcon = (HICON)LoadImageW(g_app.hInst, MAKEINTRESOURCEW(IDI_APP),
                                 IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR);
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(NULL_BRUSH);
    wc.lpszClassName = MSG_CLASS;
    RegisterClassW(&wc);
    hwnd = Dlg_CreateModal(parent, MSG_CLASS, MsgProc, s_msg.title, s_msg.w, s_msg.h);
    Dlg_SetResult(IDCANCEL);
    return Dlg_RunModal(hwnd, parent);
}
