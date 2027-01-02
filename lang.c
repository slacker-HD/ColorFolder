/* Localized UI strings and built-in color palette. */
#include "main.h"
#include "lang.h"

const IconColor g_iconColors[COLOR_COUNT] = {
    {L"红色",   L"Red",     RGB(229, 57, 53)},
    {L"珊瑚",   L"Coral",   RGB(244, 81, 30)},
    {L"粉红",   L"Pink",    RGB(236, 64, 122)},
    {L"玫红",   L"Magenta", RGB(216, 27, 96)},
    {L"紫色",   L"Purple",  RGB(171, 71, 188)},
    {L"紫罗兰", L"Violet",  RGB(142, 36, 170)},
    {L"靛蓝",   L"Indigo",  RGB(94, 53, 182)},
    {L"蓝色",   L"Blue",    RGB(30, 136, 229)},
    {L"天蓝",   L"Sky",     RGB(41, 182, 246)},
    {L"青色",   L"Cyan",    RGB(0, 172, 193)},
    {L"青绿",   L"Teal",    RGB(0, 137, 123)},
    {L"绿色",   L"Green",   RGB(67, 160, 71)},
    {L"草绿",   L"Lime",    RGB(124, 179, 66)},
    {L"黄绿",   L"Olive",   RGB(156, 204, 101)},
    {L"黄色",   L"Yellow",  RGB(253, 216, 53)},
    {L"琥珀",   L"Amber",   RGB(255, 179, 0)},
    {L"橙色",   L"Orange",  RGB(251, 140, 0)},
    {L"棕色",   L"Brown",   RGB(141, 110, 99)},
    {L"银灰",   L"Silver",  RGB(144, 164, 174)},
    {L"石板灰", L"Slate",   RGB(84, 110, 122)}
};

const WCHAR *g_styleNamesZh[STYLE_COUNT] = {L"经典立体", L"扁平现代"};
const WCHAR *g_styleNamesEn[STYLE_COUNT] = {L"Classic",  L"Flat"};

static const WCHAR *g_zh[L_COUNT] = {
    L"ColorFolder - 彩色文件夹",
    L"目标文件夹：",
    L"选择文件夹...",
    L"样式：",
    L"经典立体",
    L"扁平现代",
    L"应用图标",
    L"恢复默认图标",
    L"自定义图标：",
    L"浏览图标...",
    L"清除",
    L"安装右键菜单",
    L"卸载右键菜单",
    L"刷新图标",
    L"English",
    L"关于",
    L"退出",
    L"启动 ColorFolder",
    L"选择文件夹和颜色/图标后点「应用图标」；悬停提示单独点「应用提示」。",
    L"已应用图标到文件夹。",
    L"已恢复默认文件夹图标。",
    L"请先选择一个目标文件夹。",
    L"这是系统特殊文件夹，为避免损坏系统显示已跳过。",
    L"图标文件不存在或不受支持（请使用 .ico / .exe / .dll）。",
    L"写入 desktop.ini 失败，请检查文件夹权限。",
    L"已使用自定义图标。",
    L"右键菜单已安装。",
    L"右键菜单已卸载。",
    L"已通知资源管理器刷新图标。",
    L"ColorFolder",
    L"提示",
    L"ColorFolder " APP_VERSION L"\r\n\r\n"
    L"彩色文件夹与自定义图标工具。\r\n"
    L"通过 desktop.ini 设置文件夹图标，并集成资源管理器右键菜单。\r\n\r\n"
    L"用法：\r\n"
    L"  colorfolder.exe --folder=<路径>               打开界面并选中文件夹\r\n"
    L"  colorfolder.exe --index=<0..39> --folder=<路径> 直接应用内置图标\r\n"
    L"  colorfolder.exe --custom=<图标路径> --icon-index=<序号> --folder=<路径> 应用自定义图标\r\n"
    L"  colorfolder.exe --reset --folder=<路径>       恢复默认图标\r\n"
    L"  colorfolder.exe --infotip=<文字> --folder=<路径> 设置悬停提示（留空清除）\r\n"
    L"  colorfolder.exe --install / --uninstall        安装 / 卸载右键菜单\r\n"
    L"  colorfolder.exe --refresh                     刷新资源管理器图标",
    L"检测到「%s」属于系统特殊文件夹（如 文档、下载、桌面等）。\r\n"
    L"修改这类文件夹的 desktop.ini 可能影响系统显示，ColorFolder 已拒绝操作。\r\n"
    L"如需强制修改，请手动删除该文件夹下的 desktop.ini 后重试。",
    L"彩色文件夹",
    L"恢复默认",
    L"确定要卸载 ColorFolder 的右键菜单吗？",
    L"图标文件 (*.ico;*.exe;*.dll)\0*.ico;*.exe;*.dll\0",
    L"选择目标文件夹",
    L"选择自定义图标文件",
    L"确定",
    L"是",
    L"否",
    L"打开主页",
    L"彩色文件夹与自定义图标",
    L"彩色文件夹与自定义图标",
    L"点击选择目标文件夹...",
    L"未选择（使用内置图标）",
    L"没有管理员权限，无法安装右键菜单：请以管理员身份运行本程序，或在管理员终端执行 --install",
    L"没有管理员权限，无法卸载右键菜单：请以管理员身份运行本程序，或在管理员终端执行 --uninstall",
    L"写入注册表失败（错误 %lu）",
    L"删除注册表项失败",
    L"释放内嵌右键菜单扩展失败（%s）",
    L"加载右键菜单扩展失败（%s，错误 %lu）",
    L"注册右键菜单扩展失败（错误 0x%08lX）",
    L"图标序号：",
    L"找不到该图标序号（共 %d 个图标）",
    L"悬停提示：",
    L"鼠标悬停在该文件夹上时显示的文字，留空则无提示（点「应用提示」生效）",
    L"应用提示",
    L"清除提示",
    L"已设置文件夹提示文字。",
    L"已清除文件夹提示文字。",
    L"悬停提示没有变化。",
    L"请拖入文件夹或图标文件（.ico / .exe / .dll）。"
};

static const WCHAR *g_en[L_COUNT] = {
    L"ColorFolder - Colored Folders",
    L"Target folder:",
    L"Browse folder...",
    L"Style:",
    L"Classic",
    L"Flat",
    L"Apply icon",
    L"Reset icon",
    L"Custom icon:",
    L"Browse icon...",
    L"Clear",
    L"Install context menu",
    L"Uninstall context menu",
    L"Refresh icons",
    L"简体中文",
    L"About",
    L"Exit",
    L"Launch ColorFolder",
    L"Pick a folder and a color/icon, then click Apply icon; hover tips are applied separately.",
    L"Folder icon applied.",
    L"Default folder icon restored.",
    L"Please choose a target folder first.",
    L"This is a special system folder and was skipped for safety.",
    L"Icon file missing or unsupported (use .ico / .exe / .dll).",
    L"Failed to write desktop.ini; check folder permissions.",
    L"Custom icon applied.",
    L"Context menu installed.",
    L"Context menu uninstalled.",
    L"Explorer notified to refresh icons.",
    L"ColorFolder",
    L"Notice",
    L"ColorFolder " APP_VERSION L"\r\n\r\n"
    L"Colored folder and custom icon utility.\r\n"
    L"Writes desktop.ini for folder icons, with Explorer\r\n"
    L"context menu integration.\r\n\r\n"
    L"Usage:\r\n"
    L"  colorfolder.exe --folder=<path>                     open UI for folder\r\n"
    L"  colorfolder.exe --index=<0..39> --folder=<path>     apply built-in icon\r\n"
    L"  colorfolder.exe --custom=<icon> --icon-index=<n> --folder=<path> apply custom icon\r\n"
    L"  colorfolder.exe --reset --folder=<path>             restore default icon\r\n"
    L"  colorfolder.exe --infotip=<text> --folder=<path>    set hover tip (empty clears)\r\n"
    L"  colorfolder.exe --install / --uninstall             install / remove menu\r\n"
    L"  colorfolder.exe --refresh                          refresh Explorer icons",
    L"\"%s\" is a special system folder (Documents, Downloads, Desktop, etc.).\r\n"
    L"Editing its desktop.ini can break system display, so ColorFolder skipped it.\r\n"
    L"To force it, delete the existing desktop.ini in that folder manually first.",
    L"Color Folder",
    L"Restore default",
    L"Uninstall the ColorFolder context menu?",
    L"Icon files (*.ico;*.exe;*.dll)\0*.ico;*.exe;*.dll\0",
    L"Select target folder",
    L"Select custom icon file",
    L"OK",
    L"Yes",
    L"No",
    L"Open homepage",
    L"Colored folders & custom icons",
    L"Colored folders & custom icons",
    L"Click to select a target folder...",
    L"None (built-in icon)",
    L"Administrator rights required to install the context menu: run this program as an administrator, or execute --install in an elevated terminal",
    L"Administrator rights required to uninstall the context menu: run this program as an administrator, or execute --uninstall in an elevated terminal",
    L"Registry write failed (error %lu)",
    L"Registry delete failed",
    L"Failed to extract embedded context menu extension (%s)",
    L"Failed to load context menu extension (%s, error %lu)",
    L"Failed to register context menu extension (error 0x%08lX)",
    L"Icon index:",
    L"Icon index not found (%d icon(s) available)",
    L"Hover tip:",
    L"Text shown on hover (leave empty for none; click Apply tip to save)",
    L"Apply tip",
    L"Clear tip",
    L"Folder hover tip set.",
    L"Folder hover tip cleared.",
    L"Hover tip unchanged.",
    L"Drop a folder or icon file (.ico / .exe / .dll)."
};

const WCHAR *LangText(LangKey key)
{
    if (key < 0 || key >= L_COUNT) return L"";
    return (g_app.cfg.lang == 1) ? g_en[key] : g_zh[key];
}

const WCHAR *StyleName(int style)
{
    if (style < 0 || style >= STYLE_COUNT) style = 0;
    return (g_app.cfg.lang == 1) ? g_styleNamesEn[style] : g_styleNamesZh[style];
}

const WCHAR *ColorName(int color)
{
    if (color < 0 || color >= COLOR_COUNT) color = 0;
    return (g_app.cfg.lang == 1) ? g_iconColors[color].en : g_iconColors[color].zh;
}
