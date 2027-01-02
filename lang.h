/* Simplified Chinese / English UI strings. */
#ifndef LANG_H
#define LANG_H

#include <windows.h>

/* Keep the g_zh and g_en tables in lang.c in the same order as this enum. */
typedef enum
{
    /* Main UI labels and buttons */
    L_APP_TITLE,
    L_TARGET,
    L_BROWSE_DIR,
    L_STYLE,
    L_STYLE_CLASSIC,
    L_STYLE_FLAT,
    L_APPLY,
    L_RESET,
    L_CUSTOM_ICON,
    L_BROWSE_ICON,
    L_ICON_CLEAR,
    L_INSTALL_MENU,
    L_UNINSTALL_MENU,
    L_REFRESH_ICONS,
    L_LANGUAGE,
    L_ABOUT,
    L_EXIT,
    L_OPEN_UI,

    /* Status bar messages */
    L_STATUS_READY,
    L_STATUS_APPLIED,
    L_STATUS_RESET,
    L_STATUS_NO_FOLDER,
    L_STATUS_SPECIAL,
    L_STATUS_ERR_ICON,
    L_STATUS_ERR_WRITE,
    L_STATUS_CUSTOM,
    L_STATUS_MENU_OK,
    L_STATUS_MENU_REMOVED,
    L_STATUS_REFRESHED,

    /* Dialogs, error messages, shell menu and about box */
    L_ERR_TITLE,
    L_OK_TITLE,
    L_ABOUT_TEXT,
    L_SPECIAL_TEXT,
    L_MENU_COLOR,
    L_MENU_RESET,
    L_CONFIRM_UNINSTALL,
    L_ICON_FILTER,
    L_DIALOG_BROWSE_DIR,
    L_DIALOG_BROWSE_ICON,
    L_BTN_OK,
    L_BTN_YES,
    L_BTN_NO,
    L_OPEN_HOMEPAGE,
    L_ABOUT_SUBTITLE,
    L_APP_SUBTITLE,
    L_DIR_PLACEHOLDER,
    L_NONE_BUILTIN,
    L_ERR_ELEVATE_INSTALL,
    L_ERR_ELEVATE_UNINSTALL,
    L_ERR_REG_WRITE,
    L_ERR_REG_DELETE,
    L_ERR_SHELLEXT_MISSING,
    L_ERR_SHELLEXT_LOAD,
    L_ERR_SHELLEXT_REG,
    L_ICON_INDEX,
    L_ERR_ICON_INDEX,

    /* Hover tip (InfoTip) field and actions */
    L_INFOTIP_LABEL,
    L_INFOTIP_HINT,
    L_APPLY_TIP,
    L_CLEAR_TIP,
    L_STATUS_INFOTIP,
    L_STATUS_INFOTIP_CLEARED,
    L_STATUS_TIP_UNCHANGED,

    /* Drag & drop */
    L_STATUS_DROP_INVALID,
    L_COUNT
} LangKey;

const WCHAR *LangText(LangKey key);
const WCHAR *StyleName(int style);
const WCHAR *ColorName(int color);
#define UI(k) LangText(k)

#endif
