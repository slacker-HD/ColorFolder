/* Main UI window: modern Fluent-style card layout. No CRT.
 *
 * CalcLayout computes the shared UiLayout geometry used by both control
 * placement (LayoutUi/BuildUi) and custom painting (PaintShell).
 * Icon actions and hover-tip actions are kept independent.
 */
#include <stddef.h>
#include "main.h"
#include "ui.h"
#include "theme.h"
#include "grid.h"
#include "folder.h"
#include "shell.h"
#include "about.h"
#include "dlg.h"
#include "config.h"
#include "util.h"
#include "lang.h"
#include <commdlg.h>
#include <shlobj.h>

#define WIN_W 960
#define WIN_H 724
#define GRID_COLS 10
#define CELL_W 58
#define CELL_H 56

#define S(x) Theme_Scale(x)
/* Shared sizing rules: standard fields/buttons share FIELD_H and adjacent
 * rows use BTN_GAP. The header uses compact S(28) buttons; the primary
 * icon-apply button is taller (S(38)) to stand out. */
#define FIELD_H S(30)
#define BTN_GAP S(8)
#ifndef EM_SETCUEBANNER
#define EM_SETCUEBANNER 0x1501
#endif

/* Shared layout geometry: single source of truth for coordinates. */
typedef struct
{
    int px, pw, ph;
    int c1y, c1h;
    int c2x, c2y, c2w, c2h;
    int c3x, c3y, c3w, c3h;
    int bottomY, bottomH;
    int gridX, gridY, gridW, gridH;
    int fieldX, fieldW, fieldY, tipY;
    int browseX, browseW;
    int tipBtnW, clearTipX, applyTipX;
    int shellX, refreshX;
} UiLayout;

static void CalcLayout(int cw, int ch, UiLayout *L)
{
    int px = S(16), ph = S(72), c1h = S(152);
    int c1y = ph + S(16);
    int bottomH = S(40), bottomY = ch - bottomH - S(16);
    int c2y = c1y + c1h + S(16);
    int c2h = bottomY - c2y - S(16);
    int c3w = S(300), c2w = cw - 2 * px - c3w - S(16);

    if (c2h < S(240)) { c2h = S(240); bottomY = c2y + c2h + S(16); }
    if (c2w < S(360)) c2w = S(360);
    L->px = px; L->pw = cw - 2 * px; L->ph = ph;
    L->c1y = c1y; L->c1h = c1h;
    L->c2x = px; L->c2y = c2y; L->c2w = c2w; L->c2h = c2h;
    L->c3x = px + c2w + S(16); L->c3y = c2y; L->c3w = c3w; L->c3h = c2h;
    L->bottomY = bottomY; L->bottomH = bottomH;
    L->gridX = L->c2x + S(16);
    L->gridY = L->c2y + S(120);
    L->gridW = L->c2w - S(32);
    L->gridH = L->c2h - S(136);
    /* Card 1: target-folder and hover-tip fields share the exact same x/width,
     * and the right-hand buttons share the same outer bounds. */
    L->fieldX = L->px + S(16);
    L->fieldW = L->pw - S(202);
    L->fieldY = L->c1y + S(46);
    L->tipY = L->c1y + S(112);
    L->browseX = L->px + L->pw - S(170);
    L->browseW = S(154);
    L->tipBtnW = (L->browseW - S(6)) / 2;
    L->clearTipX = L->browseX;
    L->applyTipX = L->clearTipX + L->tipBtnW + S(6);
    L->refreshX = L->px + L->pw - S(16) - S(92);
    L->shellX = L->refreshX - S(8) - S(140);
}

/* UI state */
static HICON s_previewIcon = NULL;
static HICON s_headerIcon = NULL;
static BOOL s_classRegistered = FALSE;
static WNDPROC s_origTipEditProc = NULL;
static BOOL s_tipLoading = FALSE;
static BOOL s_tipFocused = FALSE;
static WCHAR s_committedTip[512];

/* Forward declarations */
static void UpdateIconPathLabel(HWND hwnd);
static void UpdateIconIndexLabel(HWND hwnd);
static void UpdatePreview(HWND hwnd);
static void SyncSelectionFromUi(HWND hwnd);
static void LoadInfoTipField(HWND hwnd);
static void SetStatusKey(LangKey key);
static BOOL ElevateGuiAction(const WCHAR *params);

/* LoadImageW with LR_LOADFROMFILE only handles standalone .ico files; PE
 * executables and DLLs store icon groups and require ExtractIconExW (the same
 * API Explorer uses). Try .ico at 112px first for crisp preview, then fall
 * back to ExtractIconExW for the selected icon group in .exe / .dll. */
static HICON LoadCustomIcon(const WCHAR *path, int iconIndex)
{
    const WCHAR *ext = WcsExt(path);
    HICON largeIcon = NULL, smallIcon = NULL;
    UINT n;

    if (ext == NULL)
        return NULL;

    if (WcsICmp(ext + 1, L"ico") == 0)
    {
        largeIcon = (HICON)LoadImageW(NULL, path, IMAGE_ICON,
                                      S(112), S(112), LR_LOADFROMFILE);
        if (largeIcon != NULL)
            return largeIcon;
    }
    else if (WcsICmp(ext + 1, L"exe") != 0 &&
             WcsICmp(ext + 1, L"dll") != 0)
    {
        return NULL;
    }

    /* ExtractIconExW is what Explorer uses; SHGetFileInfoW is a last-resort
     * fallback via the shell icon cache. */
    n = ExtractIconExW(path, iconIndex, &largeIcon, &smallIcon, 1);
    if (smallIcon != NULL)
        DestroyIcon(smallIcon);
    if (n > 0 && largeIcon != NULL)
        return largeIcon;
    if (largeIcon != NULL)
    {
        DestroyIcon(largeIcon);
        largeIcon = NULL;
    }
    {
        SHFILEINFOW sfi;
        ZeroStruct(&sfi, sizeof(sfi));
        if (SHGetFileInfoW(path, 0, &sfi, sizeof(sfi),
                           SHGFI_ICON | SHGFI_LARGEICON) != 0 &&
            sfi.hIcon != NULL)
            return sfi.hIcon;
    }
    return NULL;
}

static void SetPreviewIcon(void)
{
    if (s_previewIcon != NULL)
    {
        DestroyIcon(s_previewIcon);
        s_previewIcon = NULL;
    }
    if (g_app.selIndex >= 0 && g_app.selIndex < ICON_COUNT)
    {
        s_previewIcon = (HICON)LoadImageW(g_app.hInst,
                          MAKEINTRESOURCEW(ICON_RES_ID(g_app.selIndex)),
                          IMAGE_ICON, S(112), S(112), LR_DEFAULTCOLOR);
    }
    else
    {
        const WCHAR *src = g_app.customSource[0] ? g_app.customSource : g_app.customIcon;
        if (src[0] != 0)
            s_previewIcon = LoadCustomIcon(src, g_app.iconIndex);
    }
}

static void UpdateIconIndexLabel(HWND hwnd)
{
    WCHAR buf[48];
    int total = g_app.iconCount;
    int idx = (total > 0 && g_app.iconIndex >= 0 && g_app.iconIndex < total)
              ? g_app.iconIndex + 1 : 0;
    wsprintfW(buf, L"%d / %d", idx, total);
    Theme_SetButtonText(GetDlgItem(hwnd, IDC_BTN_ICON_INDEX), buf);
}

static void UpdatePreview(HWND hwnd)
{
    SetPreviewIcon();
    InvalidateRect(hwnd, NULL, FALSE);
}

static void SyncSelectionFromUi(HWND hwnd)
{
    int i;
    for (i = 0; i < STYLE_COUNT; i++)
        Theme_SetButtonChecked(GetDlgItem(hwnd, IDC_STYLE_BASE + i),
                               (i == g_app.style));
    g_app.selIndex = g_app.style * COLOR_COUNT + g_app.color;
    Grid_SetSelected(GetDlgItem(hwnd, IDC_GRID), g_app.selIndex);
    UpdatePreview(hwnd);
}

void UI_SetStatus(const WCHAR *text)
{
    g_app.statusKey = -1;
    WcsCpy(g_app.statusText, text);
    if (g_app.hwndUI != NULL)
        InvalidateRect(g_app.hwndUI, NULL, FALSE);
}

static void SetStatusKey(LangKey key)
{
    UI_SetStatus(UI(key));
    g_app.statusKey = (int)key;
}

/* Apply the edited hover tip only; never touches the folder icon. */
static BOOL ApplyInfoTip(HWND hwnd, WCHAR *err, int errLen)
{
    HWND edit;
    WCHAR tip[512];

    if (s_tipLoading || hwnd == NULL || !IsWindow(hwnd) || g_app.targetDir[0] == 0)
        return TRUE;
    edit = GetDlgItem(hwnd, IDC_INFOTIP_EDIT);
    if (edit == NULL) return TRUE;
    tip[0] = 0;
    GetWindowTextW(edit, tip, 512);
    if (WcsCmp(tip, s_committedTip) == 0) return TRUE;
    if (Folder_SetInfoTip(g_app.targetDir, tip[0] ? tip : NULL, err, errLen))
    {
        WcsCpy(s_committedTip, tip);
        return TRUE;
    }
    return FALSE;
}

static void ApplyTipAction(HWND hwnd)
{
    WCHAR err[256], tip[512], tipArg[512], cmd[1024];
    HWND edit;
    int i;

    if (g_app.targetDir[0] == 0)
    {
        SetStatusKey(L_STATUS_NO_FOLDER);
        return;
    }
    edit = GetDlgItem(hwnd, IDC_INFOTIP_EDIT);
    tip[0] = 0;
    if (edit != NULL) GetWindowTextW(edit, tip, 512);
    if (WcsCmp(tip, s_committedTip) == 0)
    {
        SetStatusKey(L_STATUS_TIP_UNCHANGED);
        return;
    }
    for (i = 0; i < 511 && tip[i] != 0; i++)
        tipArg[i] = (tip[i] == L'"') ? L'\'' : tip[i];
    tipArg[i] = 0;
    if (!g_app.noElevate && !Shell_IsAdmin())
    {
        wsprintfW(cmd, L"--infotip=\"%s\" --folder=\"%s\"", tipArg, g_app.targetDir);
        if (ElevateGuiAction(cmd))
        {
            WcsCpy(s_committedTip, tip);
            SetStatusKey(tip[0] ? L_STATUS_INFOTIP : L_STATUS_INFOTIP_CLEARED);
            return;
        }
    }
    if (ApplyInfoTip(hwnd, err, 256))
        SetStatusKey(tip[0] ? L_STATUS_INFOTIP : L_STATUS_INFOTIP_CLEARED);
    else
    {
        UI_SetStatus(err);
        Dlg_Message(hwnd, UI(L_ERR_TITLE), err, DLG_WARN, DLG_OK);
    }
}

static void ClearTipAction(HWND hwnd)
{
    WCHAR err[256], cmd[1024];
    HWND edit = GetDlgItem(hwnd, IDC_INFOTIP_EDIT);

    if (g_app.targetDir[0] == 0)
    {
        SetStatusKey(L_STATUS_NO_FOLDER);
        return;
    }
    s_tipLoading = TRUE;
    if (edit != NULL) SetWindowTextW(edit, L"");
    s_tipLoading = FALSE;
    if (s_committedTip[0] == 0)
    {
        SetStatusKey(L_STATUS_INFOTIP_CLEARED);
        return;
    }
    if (!g_app.noElevate && !Shell_IsAdmin())
    {
        wsprintfW(cmd, L"--infotip= --folder=\"%s\"", g_app.targetDir);
        if (ElevateGuiAction(cmd))
        {
            s_committedTip[0] = 0;
            SetStatusKey(L_STATUS_INFOTIP_CLEARED);
            return;
        }
    }
    if (Folder_SetInfoTip(g_app.targetDir, NULL, err, 256))
    {
        s_committedTip[0] = 0;
        SetStatusKey(L_STATUS_INFOTIP_CLEARED);
    }
    else
    {
        UI_SetStatus(err);
        Dlg_Message(hwnd, UI(L_ERR_TITLE), err, DLG_WARN, DLG_OK);
    }
}

/* Native cue banner requires comctl32 v6 (XP+); on Win2000 (v5.81) the
 * equivalent grey hint is drawn by TipEditProc's WM_PAINT handler. */
static void SetTipCueBanner(HWND edit)
{
    if (edit == NULL) return;
#ifdef CF_WIN2000
    if (Util_IsWin2000()) return;
#endif
    SendMessageW(edit, EM_SETCUEBANNER, TRUE, (LPARAM)UI(L_INFOTIP_HINT));
}

static LRESULT CALLBACK TipEditProc(HWND edit, UINT msg, WPARAM wp, LPARAM lp)
{
    HWND parent = GetParent(edit);
    if (msg == WM_KEYDOWN)
    {
        if (wp == VK_RETURN)
        {
            SendMessageW(parent, WM_COMMAND,
                         MAKEWPARAM(IDC_BTN_APPLY_TIP, 0),
                         (LPARAM)GetDlgItem(parent, IDC_BTN_APPLY_TIP));
            return 0;
        }
        if (wp == VK_ESCAPE)
        {
            s_tipLoading = TRUE;
            SetWindowTextW(edit, s_committedTip);
            s_tipLoading = FALSE;
            return 0;
        }
    }
    else if (msg == WM_SETFOCUS)
    {
        LRESULT r = CallWindowProcW(s_origTipEditProc, edit, msg, wp, lp);
        s_tipFocused = TRUE;
        InvalidateRect(edit, NULL, FALSE);
        InvalidateRect(parent, NULL, FALSE);
        return r;
    }
    else if (msg == WM_KILLFOCUS)
    {
        s_tipFocused = FALSE;
        InvalidateRect(parent, NULL, FALSE);
    }
    else if (msg == WM_ERASEBKGND)
        return TRUE;
    else if (msg == WM_PAINT)
    {
        LRESULT r = CallWindowProcW(s_origTipEditProc, edit, msg, wp, lp);
        HDC dc = GetDC(edit);
        RECT rc, edge;
        HBRUSH bg = Theme_Brush(Theme_Color(C_SUBTLE_BG));
        GetClientRect(edit, &rc);
        /* Borderless EDIT draws a dotted focus rectangle inside its edges;
         * cover it so only the rounded focus border of the card is visible. */
        edge = rc; edge.bottom = rc.top + 1;
        FillRect(dc, &edge, bg);
        edge = rc; edge.top = rc.bottom - 1;
        FillRect(dc, &edge, bg);
        edge = rc; edge.right = rc.left + 1;
        FillRect(dc, &edge, bg);
        edge = rc; edge.left = rc.right - 1;
        FillRect(dc, &edge, bg);
#ifdef CF_WIN2000
        /* Windows 2000 has comctl32 v5.81 without EM_SETCUEBANNER, so draw
         * the same grey hint ourselves whenever the field is empty. */
        if (Util_IsWin2000() && GetWindowTextLengthW(edit) == 0)
        {
            HFONT font = Theme_Font(9, 0);
            HFONT old = (HFONT)SelectObject(dc, font);
            RECT hint = rc;
            /* The EDIT sits S(8) below the visual box top so XP+ native
             * (top-aligned) text looks centered; DT_VCENTER centers across
             * the full EDIT rect, so lift the hint to match the box/caret. */
            hint.top -= S(4);
            hint.bottom -= S(4);
            hint.left += S(2);
            hint.right -= S(2);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, Theme_Color(C_MUTED));
            DrawTextW(dc, UI(L_INFOTIP_HINT), -1, &hint,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE |
                      DT_END_ELLIPSIS | DT_NOPREFIX);
            SelectObject(dc, old);
        }
#endif
        ReleaseDC(edit, dc);
        return r;
    }
    return CallWindowProcW(s_origTipEditProc, edit, msg, wp, lp);
}

static void LoadInfoTipField(HWND hwnd)
{
    WCHAR tip[512];
    HWND edit = GetDlgItem(hwnd, IDC_INFOTIP_EDIT);

    tip[0] = 0;
    if (g_app.targetDir[0] != 0)
        Folder_GetInfoTip(g_app.targetDir, tip, 512);
    s_tipLoading = TRUE;
    SetWindowTextW(edit, tip);
    s_tipLoading = FALSE;
    WcsCpy(s_committedTip, tip);
    InvalidateRect(edit, NULL, FALSE);
}

void UI_SetTarget(const WCHAR *dir)
{
    WCHAR exe[MAX_PATH], iconFile[MAX_PATH];
    int idx, builtin;
    HWND hwnd = g_app.hwndUI;

    WcsCpy(g_app.targetDir, dir);
    if (hwnd != NULL)
    {
        Theme_SetButtonText(GetDlgItem(hwnd, IDC_DIR_EDIT), dir);
        LoadInfoTipField(hwnd);
    }

    if (Folder_GetIcon(dir, iconFile, MAX_PATH, &idx))
    {
        GetModuleFileNameW(NULL, exe, MAX_PATH);
        if (WcsICmp(iconFile, exe) == 0 && idx >= 1 && idx <= ICON_COUNT)
        {
            builtin = idx - 1;
            g_app.style = builtin / COLOR_COUNT;
            g_app.color = builtin % COLOR_COUNT;
            g_app.selIndex = builtin;
            if (hwnd != NULL) SyncSelectionFromUi(hwnd);
        }
    }
}

void UI_RefreshStrings(void)
{
    HWND hwnd = g_app.hwndUI;
    int i;
    if (hwnd == NULL) return;
    SetWindowTextW(hwnd, UI(L_APP_TITLE));
    Theme_SetButtonText(GetDlgItem(hwnd, IDC_DIR_EDIT),
                        g_app.targetDir[0] ? g_app.targetDir : UI(L_DIR_PLACEHOLDER));
    Theme_SetButtonText(GetDlgItem(hwnd, IDC_BTN_BROWSE_DIR), UI(L_BROWSE_DIR));
    SetTipCueBanner(GetDlgItem(hwnd, IDC_INFOTIP_EDIT));
    Theme_SetButtonText(GetDlgItem(hwnd, IDC_BTN_APPLY_TIP), UI(L_APPLY_TIP));
    Theme_SetButtonText(GetDlgItem(hwnd, IDC_BTN_CLEAR_TIP), UI(L_CLEAR_TIP));
    LoadInfoTipField(hwnd);
    for (i = 0; i < STYLE_COUNT; i++)
        Theme_SetButtonText(GetDlgItem(hwnd, IDC_STYLE_BASE + i), StyleName(i));
    Theme_SetButtonText(GetDlgItem(hwnd, IDC_BTN_BROWSE_ICON), UI(L_BROWSE_ICON));
    Theme_SetButtonText(GetDlgItem(hwnd, IDC_BTN_ICON_CLEAR), UI(L_ICON_CLEAR));
    Theme_SetButtonText(GetDlgItem(hwnd, IDC_BTN_APPLY), UI(L_APPLY));
    Theme_SetButtonText(GetDlgItem(hwnd, IDC_BTN_RESET), UI(L_RESET));
    Theme_SetButtonText(GetDlgItem(hwnd, IDC_BTN_SHELL),
                        Shell_MenuInstalled() ? UI(L_UNINSTALL_MENU) : UI(L_INSTALL_MENU));
    Theme_SetButtonText(GetDlgItem(hwnd, IDC_BTN_REFRESH), UI(L_REFRESH_ICONS));
    Theme_SetButtonText(GetDlgItem(hwnd, IDC_BTN_LANG), UI(L_LANGUAGE));
    Theme_SetButtonText(GetDlgItem(hwnd, IDC_BTN_ABOUT), UI(L_ABOUT));
    UpdateIconPathLabel(hwnd);
    UpdateIconIndexLabel(hwnd);
    Grid_SetColorNames(GetDlgItem(hwnd, IDC_GRID));
    if (g_app.statusKey >= 0)
        WcsCpy(g_app.statusText, UI((LangKey)g_app.statusKey));
    else
        g_app.statusText[0] = 0;
    InvalidateRect(hwnd, NULL, FALSE);
}

static void UpdateIconPathLabel(HWND hwnd)
{
    Theme_SetButtonText(GetDlgItem(hwnd, IDC_ICON_PATH),
                        g_app.customIcon[0] ? g_app.customIcon : UI(L_NONE_BUILTIN));
}

static void BrowseFolder(HWND hwnd)
{
    BROWSEINFOW bi;
    LPITEMIDLIST pidl;
    WCHAR path[MAX_PATH];
    ZeroStruct(&bi, sizeof(bi));
    bi.hwndOwner = hwnd;
    bi.lpszTitle = UI(L_DIALOG_BROWSE_DIR);
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    pidl = SHBrowseForFolderW(&bi);
    if (pidl != NULL)
    {
        if (SHGetPathFromIDListW(pidl, path))
            UI_SetTarget(path);
        CoTaskMemFree(pidl);
    }
}

/* Deploy one icon from src and refresh selection/preview. Shared by the
 * Browse dialog and drag-and-drop so both take the same code path. */
static BOOL SelectCustomIcon(HWND hwnd, const WCHAR *src)
{
    WCHAR dst[MAX_PATH];
    UINT count = Folder_CountExeIcons(src);
    if (count == 0 || !Folder_DeployCustomIcon(src, 0, dst, MAX_PATH))
        return FALSE;
    WcsCpy(g_app.customSource, src);
    WcsCpy(g_app.customIcon, dst);
    g_app.iconCount = (int)count;
    g_app.iconIndex = 0;
    g_app.selIndex = -1;
    Grid_SetSelected(GetDlgItem(hwnd, IDC_GRID), -1);
    UpdateIconPathLabel(hwnd);
    UpdateIconIndexLabel(hwnd);
    UpdatePreview(hwnd);
    Config_Save();
    SetStatusKey(L_STATUS_CUSTOM);
    return TRUE;
}

static void BrowseCustomIcon(HWND hwnd)
{
    OPENFILENAMEW ofn;
    WCHAR src[MAX_PATH];
    ZeroStruct(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFilter = UI(L_ICON_FILTER);
    ofn.lpstrFile = src;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY |
                OFN_EXPLORER | OFN_ENABLESIZING;
    ofn.lpstrTitle = UI(L_DIALOG_BROWSE_ICON);
    src[0] = 0;
    if (!GetOpenFileNameW(&ofn))
        return;
    if (!SelectCustomIcon(hwnd, src))
        Dlg_Message(hwnd, UI(L_ERR_TITLE), UI(L_STATUS_ERR_ICON), DLG_WARN, DLG_OK);
}

/* WM_DROPFILES: a folder sets the target directory, an icon file selects the
 * custom icon (without applying either until the corresponding Apply button).
 * When several items are dropped, the first folder and first icon are used. */
static void HandleDropFiles(HWND hwnd, HDROP hDrop)
{
    WCHAR folder[MAX_PATH], icon[MAX_PATH];
    UINT count = DragQueryFileW(hDrop, 0xFFFFFFFF, NULL, 0);
    UINT i;

    folder[0] = 0;
    icon[0] = 0;
    for (i = 0; i < count; i++)
    {
        WCHAR path[MAX_PATH];
        const WCHAR *ext;
        if (DragQueryFileW(hDrop, i, path, MAX_PATH) == 0 || path[0] == 0)
            continue;
        if (folder[0] == 0 && IsDirExists(path))
        {
            WcsCpy(folder, path);
            continue;
        }
        if (icon[0] == 0)
        {
            ext = WcsExt(path);
            if (ext != NULL &&
                (WcsICmp(ext + 1, L"ico") == 0 ||
                 WcsICmp(ext + 1, L"exe") == 0 ||
                 WcsICmp(ext + 1, L"dll") == 0))
                WcsCpy(icon, path);
        }
    }
    DragFinish(hDrop);

    if (folder[0] != 0)
        UI_SetTarget(folder);
    if (icon[0] != 0)
    {
        if (!SelectCustomIcon(hwnd, icon))
            SetStatusKey(L_STATUS_ERR_ICON);
    }
    else if (folder[0] == 0)
        SetStatusKey(L_STATUS_DROP_INVALID);
}

/* Step through icon groups inside the selected .exe/.dll. Re-deploys so the
 * custom\ .ico, preview and Apply all stay in sync. */
static void StepCustomIcon(HWND hwnd, int delta)
{
    WCHAR dst[MAX_PATH], err[256];
    if (g_app.iconCount <= 0)
    {
        SetStatusKey(L_STATUS_ERR_ICON);
        return;
    }
    g_app.iconIndex += delta;
    if (g_app.iconIndex < 0) g_app.iconIndex = g_app.iconCount - 1;
    if (g_app.iconIndex >= g_app.iconCount) g_app.iconIndex = 0;
    if (!Folder_DeployCustomIcon(g_app.customSource, g_app.iconIndex,
                                 dst, MAX_PATH))
    {
        wsprintfW(err, UI(L_ERR_ICON_INDEX), g_app.iconCount);
        UI_SetStatus(err);
        return;
    }
    WcsCpy(g_app.customIcon, dst);
    g_app.selIndex = -1;
    Grid_SetSelected(GetDlgItem(hwnd, IDC_GRID), -1);
    UpdateIconPathLabel(hwnd);
    UpdateIconIndexLabel(hwnd);
    UpdatePreview(hwnd);
    Config_Save();
    SetStatusKey(L_STATUS_CUSTOM);
}

/* Run a one-shot CLI equivalent of a GUI action elevated when needed. */
static BOOL ElevateGuiAction(const WCHAR *params)
{
    if (g_app.noElevate || Shell_IsAdmin()) return FALSE;
    return Shell_RunElevatedArgs(params);
}

void UI_ApplySelection(void)
{
    WCHAR err[512], exe[MAX_PATH];
    HWND hwnd = g_app.hwndUI;
    BOOL ok;

    if (g_app.targetDir[0] == 0 || !IsDirExists(g_app.targetDir))
    {
        SetStatusKey(L_STATUS_NO_FOLDER);
        return;
    }
    if (!g_app.noElevate && !Shell_IsAdmin())
    {
        WCHAR cmd[2048];
        if (g_app.selIndex >= 0)
            wsprintfW(cmd, L"--index=%d --folder=\"%s\"", g_app.selIndex, g_app.targetDir);
        else if (g_app.customIcon[0] != 0)
            wsprintfW(cmd, L"--custom=\"%s\" --icon-index=%d --folder=\"%s\"",
                      g_app.customIcon, g_app.iconIndex, g_app.targetDir);
        else
            cmd[0] = 0;
        if (cmd[0] != 0 && ElevateGuiAction(cmd))
        {
            UI_SetStatus(g_app.selIndex >= 0 ? UI(L_STATUS_APPLIED) : UI(L_STATUS_CUSTOM));
            return;
        }
    }
    if (g_app.selIndex >= 0)
    {
        GetModuleFileNameW(NULL, exe, MAX_PATH);
        ok = Folder_SetIcon(g_app.targetDir, exe, ICON_INDEX(g_app.selIndex), err, 256);
        if (ok)
        {
            g_app.cfg.lastIndex = g_app.selIndex;
            Config_Save();
            SetStatusKey(L_STATUS_APPLIED);
        }
    }
    else
    {
        if (g_app.customIcon[0] == 0)
        {
            SetStatusKey(L_STATUS_ERR_ICON);
            return;
        }
        ok = Folder_SetIcon(g_app.targetDir, g_app.customIcon, 0, err, 256);
        if (ok)
            SetStatusKey(L_STATUS_CUSTOM);
    }
    if (!ok && err[0] != 0)
    {
        UI_SetStatus(err);
        Dlg_Message(hwnd, UI(L_ERR_TITLE), err, DLG_WARN, DLG_OK);
    }
}

void UI_ApplyBuiltin(int index, const WCHAR *dir)
{
    WCHAR exe[MAX_PATH], err[256];
    if (index < 0 || index >= ICON_COUNT) return;
    if (dir == NULL || dir[0] == 0 || !IsDirExists(dir))
    {
        SetStatusKey(L_STATUS_NO_FOLDER);
        return;
    }
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    if (Folder_SetIcon(dir, exe, ICON_INDEX(index), err, 256))
    {
        g_app.cfg.lastIndex = index;
        Config_Save();
        SetStatusKey(L_STATUS_APPLIED);
    }
    else
        Dlg_Message(g_app.hwndUI != NULL ? g_app.hwndUI : g_app.hwndMain,
                    UI(L_ERR_TITLE), err[0] ? err : UI(L_STATUS_SPECIAL),
                    DLG_WARN, DLG_OK);
}

void UI_ApplyCustom(const WCHAR *iconPath, const WCHAR *dir)
{
    WCHAR deployed[MAX_PATH], err[256];
    if (dir == NULL || dir[0] == 0 || !IsDirExists(dir))
    {
        SetStatusKey(L_STATUS_NO_FOLDER);
        return;
    }
    if (iconPath != NULL && iconPath[0] != 0)
    {
        const WCHAR *ext = WcsExt(iconPath);
        BOOL isIco = (ext != NULL && WcsICmp(ext + 1, L"ico") == 0);
        /* CLI --custom may point at the deployed .ico (whose name already
         * encodes the index) or at the original .exe/.dll. */
        if (isIco)
        {
            WcsCpy(deployed, iconPath);
        }
        else if (!Folder_DeployCustomIcon(iconPath, g_app.iconIndex,
                                          deployed, MAX_PATH))
        {
            Dlg_Message(NULL, UI(L_ERR_TITLE), UI(L_STATUS_ERR_ICON), DLG_WARN, DLG_OK);
            return;
        }
        WcsCpy(g_app.customIcon, deployed);
        if (!isIco)
        {
            WcsCpy(g_app.customSource, iconPath);
            g_app.iconCount = (int)Folder_CountExeIcons(iconPath);
        }
        g_app.selIndex = -1;
    }
    if (g_app.customIcon[0] == 0) return;
    if (Folder_SetIcon(dir, g_app.customIcon, 0, err, 256))
        SetStatusKey(L_STATUS_CUSTOM);
    else
        Dlg_Message(NULL, UI(L_ERR_TITLE), err[0] ? err : UI(L_STATUS_ERR_ICON),
                    DLG_WARN, DLG_OK);
}

static void Place(HWND hwnd, int id, int x, int y, int w, int h)
{
    HWND c = GetDlgItem(hwnd, id);
    if (c != NULL)
        SetWindowPos(c, NULL, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
}

static void LayoutUi(HWND hwnd, int cw, int ch)
{
    UiLayout L;
    int i, segW = S(110);
    int aboutX, langX;
    int c3Bottom, applyY, resetY, browseY, pathY, indexY, applyH;
    int stepX, clearX, clearW;

    CalcLayout(cw, ch, &L);

    /* header: 28px buttons vertically centered in the 72px bar */
    aboutX = cw - S(16) - S(80);
    langX = aboutX - S(4) - S(80);
    Place(hwnd, IDC_BTN_LANG, langX, S(22), S(80), S(28));
    Place(hwnd, IDC_BTN_ABOUT, aboutX, S(22), S(80), S(28));

    /* card 1: both boxed fields and the three action buttons share FIELD_H;
     * the native hint EDIT sits inside the tip box */
    Place(hwnd, IDC_DIR_EDIT, L.fieldX, L.fieldY, L.fieldW, FIELD_H);
    Place(hwnd, IDC_BTN_BROWSE_DIR, L.browseX, L.fieldY, L.browseW, FIELD_H);
    Place(hwnd, IDC_INFOTIP_EDIT, L.fieldX + S(30) + 2, L.tipY + S(8),
          L.fieldW - S(30) - 4, S(20));
    Place(hwnd, IDC_BTN_APPLY_TIP, L.applyTipX, L.tipY, L.tipBtnW, FIELD_H);
    Place(hwnd, IDC_BTN_CLEAR_TIP, L.clearTipX, L.tipY, L.tipBtnW, FIELD_H);

    /* card 2: segmented styles + elastic icon grid */
    for (i = 0; i < STYLE_COUNT; i++)
        Place(hwnd, IDC_STYLE_BASE + i,
              L.c2x + S(16) + i * (segW + S(4)), L.c2y + S(75), segW, FIELD_H);
    Place(hwnd, IDC_GRID, L.gridX, L.gridY, L.gridW, L.gridH);

    /* card 3: uniform FIELD_H controls, BTN_GAP rows; primary apply taller */
    c3Bottom = L.c3y + L.c3h - S(16);
    resetY = c3Bottom - FIELD_H;
    applyH = S(38);
    applyY = resetY - BTN_GAP - applyH;
    browseY = applyY - BTN_GAP - FIELD_H;
    pathY = browseY - BTN_GAP - FIELD_H;
    indexY = pathY - BTN_GAP - FIELD_H;
    stepX = L.c3x + S(92);
    Place(hwnd, IDC_BTN_ICON_PREV, stepX, indexY, FIELD_H, FIELD_H);
    Place(hwnd, IDC_BTN_ICON_INDEX, stepX + FIELD_H + S(4), indexY, S(80), FIELD_H);
    Place(hwnd, IDC_BTN_ICON_NEXT,
          stepX + FIELD_H + S(4) + S(80) + S(4), indexY, FIELD_H, FIELD_H);
    Place(hwnd, IDC_ICON_PATH, L.c3x + S(16), pathY, L.c3w - S(32), FIELD_H);
    Place(hwnd, IDC_BTN_BROWSE_ICON, L.c3x + S(16), browseY, S(128), FIELD_H);
    clearX = L.c3x + S(16) + S(128) + BTN_GAP;
    clearW = L.c3w - S(32) - S(128) - BTN_GAP;
    Place(hwnd, IDC_BTN_ICON_CLEAR, clearX, browseY, clearW, FIELD_H);
    Place(hwnd, IDC_BTN_APPLY, L.c3x + S(16), applyY, L.c3w - S(32), applyH);
    Place(hwnd, IDC_BTN_RESET, L.c3x + S(16), resetY, L.c3w - S(32), FIELD_H);

    /* bottom toolbar: 30px buttons centered in the 40px bar */
    Place(hwnd, IDC_BTN_REFRESH, L.refreshX, L.bottomY + S(5), S(92), FIELD_H);
    Place(hwnd, IDC_BTN_SHELL, L.shellX, L.bottomY + S(5), S(140), FIELD_H);
}

static void DrawLabel(HDC dc, const WCHAR *text, int x, int y, int w,
                      int pt, int bold, COLORREF color)
{
    RECT rc;
    HFONT font = Theme_Font(pt, bold);
    HFONT old = (HFONT)SelectObject(dc, font);
    rc.left = x; rc.top = y; rc.right = x + w; rc.bottom = y + S(24);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    DrawTextW(dc, text, -1, &rc,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(dc, old);
}

/* Small speech-bubble glyph for the hover-tip field, aligned with the folder
 * glyph of the path bar above. */
static void DrawTipGlyph(HDC dc, int x, int y, int size)
{
    HBRUSH primary = Theme_Brush(Theme_Color(C_PRIMARY));
    HBRUSH white = Theme_Brush(RGB(255, 255, 255));
    RECT r;
    Theme_RoundRect(dc, x, y, size, size - Theme_Scale(2),
                    Theme_Scale(3), Theme_Color(C_PRIMARY), THEME_NONE);
    r.left = x + Theme_Scale(3);
    r.top = y + size - Theme_Scale(3);
    r.right = r.left + Theme_Scale(4);
    r.bottom = y + size + Theme_Scale(1);
    FillRect(dc, &r, primary);
    r.left = x + Theme_Scale(3);
    r.right = x + size - Theme_Scale(3);
    r.top = y + Theme_Scale(4);
    r.bottom = r.top + 1;
    FillRect(dc, &r, white);
    r.top += Theme_Scale(3);
    r.bottom = r.top + 1;
    FillRect(dc, &r, white);
}

static void PaintShell(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    RECT rc;
    UiLayout L;
    int previewY, previewH;

    GetClientRect(hwnd, &rc);
    CalcLayout(rc.right, rc.bottom, &L);
    /* window background */
    FillRect(dc, &rc, Theme_Brush(Theme_Color(C_BG)));

    /* header */
    {
        RECT h = {0, 0, rc.right, L.ph};
        FillRect(dc, &h, Theme_Brush(Theme_Color(C_CARD)));
        h.top = L.ph - 1; h.bottom = L.ph;
        FillRect(dc, &h, Theme_Brush(Theme_Color(C_BORDER)));
    }
    if (s_headerIcon != NULL)
        DrawIconEx(dc, S(20), S(20), s_headerIcon, S(32), S(32), 0, NULL, DI_NORMAL);
    DrawLabel(dc, L"ColorFolder", S(62), S(14), S(240), 14, 1, Theme_Color(C_TEXT));
    DrawLabel(dc, UI(L_APP_SUBTITLE), S(62), S(40), S(400), 9, 0, Theme_Color(C_MUTED));

    /* cards */
    Theme_DrawCard(dc, L.px, L.c1y, L.pw, L.c1h);
    Theme_DrawCard(dc, L.c2x, L.c2y, L.c2w, L.c2h);
    Theme_DrawCard(dc, L.c3x, L.c3y, L.c3w, L.c3h);
    Theme_DrawCard(dc, L.px, L.bottomY, L.pw, L.bottomH);

    /* card titles */
    DrawLabel(dc, UI(L_TARGET), L.px + S(16), L.c1y + S(10), S(300), 10, 1, Theme_Color(C_TEXT));
    DrawLabel(dc, UI(L_INFOTIP_LABEL), L.px + S(16), L.c1y + S(86),
              S(300), 9, 0, Theme_Color(C_MUTED));
    Theme_RoundRect(dc, L.fieldX, L.tipY, L.fieldW, FIELD_H,
                    Theme_Scale(6), Theme_Color(C_SUBTLE_BG),
                    s_tipFocused ? Theme_Color(C_PRIMARY) : Theme_Color(C_BORDER));
    DrawTipGlyph(dc, L.fieldX + S(10), L.tipY + S(8), S(14));
    DrawLabel(dc, UI(L_APPLY), L.c2x + S(16), L.c2y + S(12), S(260), 10, 1, Theme_Color(C_TEXT));
    DrawLabel(dc, UI(L_CUSTOM_ICON), L.c3x + S(16), L.c3y + S(12), S(260), 10, 1, Theme_Color(C_TEXT));
    DrawLabel(dc, UI(L_STYLE), L.c2x + S(16), L.c2y + S(49), S(60), 9, 0, Theme_Color(C_MUTED));

    /* elastic preview well */
    previewY = L.c3y + S(44);
    /* leave BTN_GAP above the icon-index stepper row */
    previewH = L.c3h - S(258);
    if (previewH < S(100)) previewH = S(100);
    Theme_RoundRect(dc, L.c3x + S(16), previewY, L.c3w - S(32), previewH,
                    Theme_Scale(8), Theme_Color(C_SUBTLE_BG), Theme_Color(C_BORDER));
    if (s_previewIcon != NULL)
    {
        int isz = S(112);
        int wx = L.c3x + S(16), ww = L.c3w - S(32);
        DrawIconEx(dc, wx + (ww - isz) / 2,
                   previewY + (previewH - isz) / 2,
                   s_previewIcon, isz, isz, 0, NULL, DI_NORMAL);
    }

    /* icon group index stepper label (centered with the 30px stepper row) */
    DrawLabel(dc, UI(L_ICON_INDEX), L.c3x + S(16),
              L.c3y + L.c3h - S(206) + S(3),
              S(76), 9, 0, Theme_Color(C_MUTED));

    /* status dot + text */
    {
        int sy = L.bottomY + S(17);
        RECT dot = {L.px + S(16), sy, L.px + S(22), sy + S(6)};
        FillRect(dc, &dot, Theme_Brush(Theme_Color(C_PRIMARY)));
        DrawLabel(dc, g_app.statusText[0] ? g_app.statusText : UI(L_STATUS_READY),
                  L.px + S(30), L.bottomY + S(8),
                  (L.shellX > L.px + S(48)) ? L.shellX - L.px - S(60) : S(100),
                  9, 0, Theme_Color(C_MUTED));
    }
    EndPaint(hwnd, &ps);
}

/* All control positions come from LayoutUi (the single layout source of
 * truth); buttons are created at 1x1 and positioned right after creation.
 * The grid is created at its final size so icons load once, not twice. */
static void BuildUi(HWND hwnd)
{
    RECT rc;
    UiLayout L;
    int i;

    GetClientRect(hwnd, &rc);
    CalcLayout(rc.right, rc.bottom, &L);
    s_headerIcon = (HICON)LoadImageW(g_app.hInst, MAKEINTRESOURCEW(IDI_APP),
                                     IMAGE_ICON, S(32), S(32), LR_DEFAULTCOLOR);

    Theme_CreateButton(hwnd, 0, 0, 1, 1, IDC_BTN_LANG, UI(L_LANGUAGE), BTN_SUBTLE, 0);
    Theme_CreateButton(hwnd, 0, 0, 1, 1, IDC_BTN_ABOUT, UI(L_ABOUT), BTN_SUBTLE, 0);
    Theme_CreateButton(hwnd, 0, 0, 1, 1, IDC_DIR_EDIT,
                       UI(L_DIR_PLACEHOLDER), BTN_PATH, 0);
    Theme_CreateButton(hwnd, 0, 0, 1, 1, IDC_BTN_BROWSE_DIR,
                       UI(L_BROWSE_DIR), BTN_PRIMARY, 0);
    {
        HWND edit = CreateWindowExW(0, L"EDIT", L"",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                    0, 0, 1, 1, hwnd, (HMENU)(UINT_PTR)IDC_INFOTIP_EDIT,
                                    g_app.hInst, NULL);
        if (edit != NULL)
        {
            SendMessageW(edit, WM_SETFONT, (WPARAM)Theme_Font(9, 0), TRUE);
            SendMessageW(edit, EM_SETMARGINS, EC_LEFTMARGIN, 0);
            SetTipCueBanner(edit);
            s_origTipEditProc = (WNDPROC)SetWindowLongPtrW(
                edit, GWLP_WNDPROC, (LONG_PTR)TipEditProc);
        }
    }
    Theme_CreateButton(hwnd, 0, 0, 1, 1, IDC_BTN_APPLY_TIP,
                       UI(L_APPLY_TIP), BTN_PRIMARY, 0);
    Theme_CreateButton(hwnd, 0, 0, 1, 1, IDC_BTN_CLEAR_TIP,
                       UI(L_CLEAR_TIP), BTN_NORMAL, 0);
    for (i = 0; i < STYLE_COUNT; i++)
    {
        ThemeBtnStyle seg = (i == 0) ? BTN_SEG_LEFT :
                            (i == STYLE_COUNT - 1) ? BTN_SEG_RIGHT : BTN_SEG_MID;
        Theme_CreateButton(hwnd, 0, 0, 1, 1, IDC_STYLE_BASE + i,
                           UI(L_STYLE_CLASSIC + i), seg, 0);
    }
    Grid_Create(hwnd, L.gridX, L.gridY, L.gridW, L.gridH, IDC_GRID);
    Theme_CreateButton(hwnd, 0, 0, 1, 1, IDC_BTN_ICON_PREV, L"<", BTN_NORMAL, 0);
    Theme_CreateButton(hwnd, 0, 0, 1, 1, IDC_BTN_ICON_INDEX, L"0 / 0", BTN_NORMAL, 0);
    Theme_CreateButton(hwnd, 0, 0, 1, 1, IDC_BTN_ICON_NEXT, L">", BTN_NORMAL, 0);
    Theme_CreateButton(hwnd, 0, 0, 1, 1, IDC_ICON_PATH, L"", BTN_PATH, 0);
    Theme_CreateButton(hwnd, 0, 0, 1, 1, IDC_BTN_BROWSE_ICON,
                       UI(L_BROWSE_ICON), BTN_NORMAL, 0);
    Theme_CreateButton(hwnd, 0, 0, 1, 1, IDC_BTN_ICON_CLEAR,
                       UI(L_ICON_CLEAR), BTN_NORMAL, 0);
    Theme_CreateButton(hwnd, 0, 0, 1, 1, IDC_BTN_APPLY, UI(L_APPLY), BTN_PRIMARY, 0);
    Theme_CreateButton(hwnd, 0, 0, 1, 1, IDC_BTN_RESET, UI(L_RESET), BTN_NORMAL, 0);
    Theme_CreateButton(hwnd, 0, 0, 1, 1, IDC_BTN_SHELL,
                       Shell_MenuInstalled() ? UI(L_UNINSTALL_MENU) : UI(L_INSTALL_MENU),
                       BTN_NORMAL, 0);
    Theme_CreateButton(hwnd, 0, 0, 1, 1, IDC_BTN_REFRESH,
                       UI(L_REFRESH_ICONS), BTN_NORMAL, 0);

    g_app.style = g_app.cfg.lastIndex / COLOR_COUNT;
    g_app.color = g_app.cfg.lastIndex % COLOR_COUNT;
    g_app.selIndex = g_app.cfg.lastIndex;
    /* Custom icon selection is session-only: a fresh launch always starts
     * on the built-in icon and never auto-reads a previously browsed exe. */
    g_app.customIcon[0] = 0;
    g_app.customSource[0] = 0;
    g_app.iconIndex = 0;
    g_app.iconCount = 0;
    SyncSelectionFromUi(hwnd);
    UpdateIconPathLabel(hwnd);
    UpdateIconIndexLabel(hwnd);
    Theme_SetButtonText(GetDlgItem(hwnd, IDC_DIR_EDIT),
                        g_app.targetDir[0] ? g_app.targetDir : UI(L_DIR_PLACEHOLDER));
    LoadInfoTipField(hwnd);
    LayoutUi(hwnd, rc.right, rc.bottom);
}

/* --- UI actions (called from UiProc's WM_COMMAND dispatcher) --- */

/* Highlight a built-in icon across style buttons, grid and preview. */
static void SelectBuiltin(HWND hwnd, int sel)
{
    int i;
    g_app.style = sel / COLOR_COUNT;
    g_app.color = sel % COLOR_COUNT;
    g_app.selIndex = sel;
    for (i = 0; i < STYLE_COUNT; i++)
        Theme_SetButtonChecked(GetDlgItem(hwnd, IDC_STYLE_BASE + i),
                               (i == g_app.style));
    Grid_SetSelected(GetDlgItem(hwnd, IDC_GRID), sel);
    UpdatePreview(hwnd);
}

/* Drop the session-only custom icon and return to the built-in selection. */
static void ClearCustomIcon(HWND hwnd)
{
    g_app.customIcon[0] = 0;
    g_app.customSource[0] = 0;
    g_app.iconIndex = 0;
    g_app.iconCount = 0;
    SelectBuiltin(hwnd, g_app.style * COLOR_COUNT + g_app.color);
    UpdateIconPathLabel(hwnd);
    UpdateIconIndexLabel(hwnd);
    Config_Save();
}

/* Restore the folder's default icon only; never modifies the hover tip. */
static void ResetIconAction(HWND hwnd)
{
    WCHAR err[512];
    if (g_app.targetDir[0] == 0)
    {
        SetStatusKey(L_STATUS_NO_FOLDER);
        return;
    }
    if (!g_app.noElevate && !Shell_IsAdmin())
    {
        WCHAR cmd[1024];
        wsprintfW(cmd, L"--reset --folder=\"%s\"", g_app.targetDir);
        if (ElevateGuiAction(cmd))
        {
            SetStatusKey(L_STATUS_RESET);
            return;
        }
    }
    if (Folder_Reset(g_app.targetDir, err, 256))
        SetStatusKey(L_STATUS_RESET);
    else
        UI_SetStatus(err);
}

/* Install or uninstall the Explorer context menu (admin via elevation). */
static void ToggleShellMenu(HWND hwnd)
{
    WCHAR err[512];
    if (Shell_MenuInstalled())
    {
        if (Dlg_Message(hwnd, UI(L_APP_TITLE), UI(L_CONFIRM_UNINSTALL),
                        DLG_QUESTION, DLG_YESNO) == IDYES)
        {
            Shell_UninstallMenu(err, 512);
            SetStatusKey(L_STATUS_MENU_REMOVED);
            Theme_SetButtonText(GetDlgItem(hwnd, IDC_BTN_SHELL), UI(L_INSTALL_MENU));
        }
    }
    else if (Shell_InstallMenu(err, 512))
    {
        SetStatusKey(L_STATUS_MENU_OK);
        Theme_SetButtonText(GetDlgItem(hwnd, IDC_BTN_SHELL), UI(L_UNINSTALL_MENU));
    }
    else
        Dlg_Message(hwnd, UI(L_ERR_TITLE), err, DLG_WARN, DLG_OK);
}

static LRESULT CALLBACK UiProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_CREATE:
        return 0;

    case WM_PAINT:
        PaintShell(hwnd);
        return 0;

    case WM_ERASEBKGND:
        return TRUE;

    case WM_CTLCOLOREDIT:
        SetBkMode((HDC)wp, TRANSPARENT);
        SetBkColor((HDC)wp, Theme_Color(C_SUBTLE_BG));
        SetTextColor((HDC)wp, Theme_Color(C_TEXT));
        return (LRESULT)Theme_Brush(Theme_Color(C_SUBTLE_BG));

    case WM_GETMINMAXINFO:
    {
        MINMAXINFO *mm = (MINMAXINFO *)lp;
        mm->ptMinTrackSize.x = S(760);
        mm->ptMinTrackSize.y = S(480);
        return 0;
    }

    case WM_SIZE:
        LayoutUi(hwnd, LOWORD(lp), HIWORD(lp));
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;

    case WM_DROPFILES:
        HandleDropFiles(hwnd, (HDROP)wp);
        return 0;

    case WM_COMMAND:
    {
        WORD id = LOWORD(wp);
        WORD code = HIWORD(wp);
        if (id >= IDC_STYLE_BASE && id < IDC_STYLE_BASE + STYLE_COUNT)
        {
            SelectBuiltin(hwnd, (id - IDC_STYLE_BASE) * COLOR_COUNT + g_app.color);
            return 0;
        }
        switch (id)
        {
        case IDC_GRID:
        {
            int sel = Grid_GetSelected(GetDlgItem(hwnd, IDC_GRID));
            if (sel >= 0)
            {
                SelectBuiltin(hwnd, sel);
                if (code == 1)
                    UI_ApplySelection();
            }
            return 0;
        }
        case IDC_DIR_EDIT:
        case IDC_BTN_BROWSE_DIR:
            BrowseFolder(hwnd);
            return 0;
        case IDC_ICON_PATH:
        case IDC_BTN_BROWSE_ICON:
            BrowseCustomIcon(hwnd);
            return 0;
        case IDC_BTN_ICON_CLEAR:
            ClearCustomIcon(hwnd);
            return 0;
        case IDC_BTN_ICON_PREV:
            StepCustomIcon(hwnd, -1);
            return 0;
        case IDC_BTN_ICON_NEXT:
        case IDC_BTN_ICON_INDEX:
            StepCustomIcon(hwnd, 1);
            return 0;
        case IDC_BTN_APPLY_TIP:
            ApplyTipAction(hwnd);
            return 0;
        case IDC_BTN_CLEAR_TIP:
            ClearTipAction(hwnd);
            return 0;
        case IDC_BTN_APPLY:
            UI_ApplySelection();
            return 0;
        case IDC_BTN_RESET:
            ResetIconAction(hwnd);
            return 0;
        case IDC_BTN_SHELL:
            ToggleShellMenu(hwnd);
            return 0;
        case IDC_BTN_REFRESH:
            Shell_RefreshIcons();
            SetStatusKey(L_STATUS_REFRESHED);
            return 0;
        case IDC_BTN_LANG:
            g_app.cfg.lang = 1 - g_app.cfg.lang;
            Config_Save();
            UI_RefreshStrings();
            return 0;
        case IDC_BTN_ABOUT:
            Dlg_About(hwnd);
            return 0;
        }
        break;
    }

    case WM_COPYDATA:
    {
        COPYDATASTRUCT *cds = (COPYDATASTRUCT *)lp;
        if (cds != NULL && cds->dwData == 1 && cds->lpData != NULL &&
            cds->cbData >= sizeof(WCHAR) &&
            (cds->cbData % sizeof(WCHAR)) == 0 &&
            cds->cbData / sizeof(WCHAR) <= MAX_PATH)
        {
            const WCHAR *path = (const WCHAR *)cds->lpData;
            int n = (int)(cds->cbData / sizeof(WCHAR));
            if (path[n - 1] == 0)
                UI_SetTarget(path);
        }
        return 0;
    }

    case WM_CLOSE:
        /* Closing the UI exits the process and releases the single-instance mutex. */
        PostMessageW(g_app.hwndMain, WM_CLOSE, 0, 0);
        return 0;

    case WM_DESTROY:
        DragAcceptFiles(hwnd, FALSE);
        if (s_previewIcon != NULL) { DestroyIcon(s_previewIcon); s_previewIcon = NULL; }
        if (s_headerIcon != NULL) { DestroyIcon(s_headerIcon); s_headerIcon = NULL; }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void UI_RegisterClass(HINSTANCE hInst)
{
    WNDCLASSW wc;
    if (s_classRegistered) return;
    ZeroStruct(&wc, sizeof(wc));
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = UiProc;
    wc.hInstance = hInst;
    wc.hIcon = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APP),
                                 IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR);
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
    wc.lpszClassName = APP_UI_CLASS;
    if (RegisterClassW(&wc) != 0)
        s_classRegistered = TRUE;
}

void UI_Show(HWND owner)
{
    int x, y, w, h;
    (void)owner;
    if (g_app.hwndUI != NULL)
    {
        ShowWindow(g_app.hwndUI, SW_RESTORE);
        SetForegroundWindow(g_app.hwndUI);
        return;
    }
    /* Create the window first so Theme_Dpi can query its monitor DPI before
     * sizing and building controls. WS_EX_APPWINDOW keeps an owned top-level
     * window visible on the taskbar. */
    g_app.hwndUI = CreateWindowExW(WS_EX_APPWINDOW, APP_UI_CLASS, UI(L_APP_TITLE),
                                   WS_OVERLAPPEDWINDOW, 0, 0, 1, 1,
                                   g_app.hwndMain, NULL, g_app.hInst, NULL);
    if (g_app.hwndUI == NULL)
        return;
    DragAcceptFiles(g_app.hwndUI, TRUE);
    w = S(WIN_W);
    h = S(WIN_H);
    CenterWindowOnCursor(w, h, &x, &y);
    SetWindowPos(g_app.hwndUI, NULL, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
    BuildUi(g_app.hwndUI);
    ShowWindow(g_app.hwndUI, SW_SHOW);
    UpdateWindow(g_app.hwndUI);
    SetForegroundWindow(g_app.hwndUI);
}
