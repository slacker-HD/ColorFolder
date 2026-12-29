/* Modern custom-drawn About dialog with standard Windows title bar
 * and homepage link. No CRT, Windows XP compatible.
 */
#include "main.h"
#include "about.h"
#include "dlg.h"
#include "theme.h"
#include "lang.h"
#include "util.h"

#define ABOUT_CLASS L"ColorFolderAboutDlg"
#define ABOUT_W 580

static HICON s_aboutIcon = NULL;

static LRESULT CALLBACK AboutProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_CREATE:
    {
        RECT rc;
        int pad = Theme_Scale(26);
        int btnH = Theme_Scale(34);
        int okW = Theme_Scale(96), homeW = Theme_Scale(112);
        int btnY;

        GetClientRect(hwnd, &rc);
        btnY = rc.bottom - pad - btnH;
        s_aboutIcon = (HICON)LoadImageW(g_app.hInst, MAKEINTRESOURCEW(IDI_APP),
                                        IMAGE_ICON, Theme_Scale(48), Theme_Scale(48),
                                        LR_DEFAULTCOLOR);
        Theme_CreateButton(hwnd, rc.right - pad - okW, btnY, okW, btnH,
                           ID_DLG_OK, UI(L_BTN_OK), BTN_PRIMARY, 0);
        Theme_CreateButton(hwnd, rc.right - pad - okW - Theme_Scale(8) - homeW,
                           btnY, homeW, btnH,
                           ID_DLG_HOME, UI(L_OPEN_HOMEPAGE), BTN_NORMAL, 0);
        return 0;
    }

    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc;
        HFONT font, old;
        WCHAR sub[512];
        int pad = Theme_Scale(26);
        int bodyH, bodyTextW, bodyY;

        GetClientRect(hwnd, &rc);
        FillRect(dc, &rc, Theme_Brush(Theme_Color(C_CARD)));

        if (s_aboutIcon != NULL)
            DrawIconEx(dc, pad, pad, s_aboutIcon,
                       Theme_Scale(48), Theme_Scale(48), 0, NULL, DI_NORMAL);

        rc.left = pad + Theme_Scale(62);
        rc.top = pad + Theme_Scale(2);
        rc.right = Theme_Scale(ABOUT_W) - pad - Theme_Scale(36);
        rc.bottom = pad + Theme_Scale(30);
        font = Theme_Font(14, 1);
        old = (HFONT)SelectObject(dc, font);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, Theme_Color(C_TEXT));
        DrawTextW(dc, APP_TITLE, -1, &rc,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, old);

        wsprintfW(sub, L"%s  ·  %s", APP_VERSION, UI(L_ABOUT_SUBTITLE));
        rc.left = pad + Theme_Scale(62);
        rc.top = pad + Theme_Scale(32);
        rc.right = Theme_Scale(ABOUT_W) - pad - Theme_Scale(36);
        rc.bottom = pad + Theme_Scale(56);
        font = Theme_Font(9, 0);
        old = (HFONT)SelectObject(dc, font);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, Theme_Color(C_MUTED));
        DrawTextW(dc, sub, -1, &rc,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        SelectObject(dc, old);

        /* divider */
        {
            RECT line = {pad, pad + Theme_Scale(66),
                         Theme_Scale(ABOUT_W) - pad, pad + Theme_Scale(67)};
            FillRect(dc, &line, Theme_Brush(Theme_Color(C_BORDER)));
        }

        GetClientRect(hwnd, &rc);
        bodyY = pad + Theme_Scale(76);
        bodyTextW = rc.right - 2 * pad - Theme_Scale(24);
        {
            HDC measureDc = GetDC(hwnd);
            bodyH = (measureDc != NULL)
                ? Dlg_MeasureText(measureDc, UI(L_ABOUT_TEXT), bodyTextW, 9, 0)
                : Theme_Scale(100);
            if (measureDc != NULL) ReleaseDC(hwnd, measureDc);
        }
        if (bodyH < Theme_Scale(100)) bodyH = Theme_Scale(100);

        Theme_RoundRect(dc, pad, bodyY, rc.right - 2 * pad,
                        bodyH + Theme_Scale(20), Theme_Scale(8),
                        Theme_Color(C_SUBTLE_BG), Theme_Color(C_BORDER));

        rc.left = pad + Theme_Scale(12);
        rc.top = bodyY + Theme_Scale(10);
        rc.right = rc.left + bodyTextW;
        rc.bottom = bodyY + Theme_Scale(10) + bodyH;
        font = Theme_Font(9, 0);
        old = (HFONT)SelectObject(dc, font);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, Theme_Color(C_TEXT));
        DrawTextW(dc, UI(L_ABOUT_TEXT), -1, &rc,
                  DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);
        SelectObject(dc, old);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_ERASEBKGND:
        return TRUE;

    case WM_COMMAND:
    {
        WORD id = LOWORD(wp);
        if (id == ID_DLG_HOME)
        {
            ShellExecuteW(hwnd, L"open", APP_HOMEPAGE, NULL, NULL, SW_SHOWNORMAL);
            return 0;
        }
        if (id == ID_DLG_OK)
        {
            Dlg_SetResult(IDOK);
            DestroyWindow(hwnd);
            return 0;
        }
        return 0;
    }

    case WM_KEYDOWN:
        if (wp == VK_ESCAPE || wp == VK_RETURN)
        {
            Dlg_SetResult(IDOK);
            DestroyWindow(hwnd);
            return 0;
        }
        break;

    case WM_CLOSE:
        Dlg_SetResult(IDOK);
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        if (s_aboutIcon != NULL) { DestroyIcon(s_aboutIcon); s_aboutIcon = NULL; }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void Dlg_About(HWND parent)
{
    WNDCLASSW wc;
    HDC dc;
    RECT wr;
    int w = Theme_Scale(ABOUT_W);
    int pad = Theme_Scale(26);
    int bodyH, bodyTextW, clientH, outerW, outerH, x, y;
    HWND hwnd;
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU;

    dc = GetDC(NULL);
    if (dc == NULL) return;
    bodyTextW = w - 2 * pad - Theme_Scale(24);
    bodyH = Dlg_MeasureText(dc, UI(L_ABOUT_TEXT), bodyTextW, 9, 0);
    ReleaseDC(NULL, dc);
    if (bodyH < Theme_Scale(100)) bodyH = Theme_Scale(100);
    clientH = pad + Theme_Scale(76) + bodyH + Theme_Scale(20) +
              Theme_Scale(18) + Theme_Scale(34) + pad;

    wr.left = 0; wr.top = 0; wr.right = w; wr.bottom = clientH;
    AdjustWindowRectEx(&wr, style, FALSE, 0);
    outerW = wr.right - wr.left;
    outerH = wr.bottom - wr.top;

    ZeroStruct(&wc, sizeof(wc));
    wc.lpfnWndProc = AboutProc;
    wc.hInstance = g_app.hInst;
    wc.hIcon = (HICON)LoadImageW(g_app.hInst, MAKEINTRESOURCEW(IDI_APP),
                                 IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR);
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetSysColorBrush(COLOR_WINDOW);
    wc.lpszClassName = ABOUT_CLASS;
    RegisterClassW(&wc);

    CenterWindowOnCursor(outerW, outerH, &x, &y);
    Dlg_SetResult(IDOK);
    hwnd = CreateWindowExW(WS_EX_TOPMOST, ABOUT_CLASS, UI(L_APP_TITLE), style,
                           x, y, outerW, outerH, parent, NULL, g_app.hInst, NULL);
    Dlg_RunModal(hwnd, parent);
}
