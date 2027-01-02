/* Shared constants for HKLM menu registration and the Win2000/XP/Vista
 * COM handler. Kept in one place so the command IDs and CLSID cannot drift
 * between colorfolder.exe and the embedded colorfolder_shell.dll. */
#ifndef SHELLEXT_H
#define SHELLEXT_H

#define CF_CLSID_STR L"{8F3B1C2D-4E5A-4F6B-9A7C-1D2E3F4A5B6C}"

/* Menu layout: 14 quick colors + separator + Restore default + separator +
 * Launch ColorFolder. Matches Folcolor's 16-entry static cascade limit. */
#define CF_QUICK_COLOR_COUNT 14
#define CF_CMD_RESET         14
#define CF_CMD_OPEN          15
#define CF_CMD_COUNT         16

/* Registry paths under HKCR (merged view) and HKLM\Software\Classes. */
#define CF_CLSID_SUB           L"CLSID\\" CF_CLSID_STR
#define CF_HANDLER_SUB         L"Directory\\ShellEx\\ContextMenuHandlers\\ColorFolder"
#define CF_CLASSES_CLSID_SUB   L"Software\\Classes\\" CF_CLSID_SUB
#define CF_CLASSES_HANDLER_SUB L"Software\\Classes\\" CF_HANDLER_SUB

#endif
