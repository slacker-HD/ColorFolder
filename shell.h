#ifndef SHELL_H
#define SHELL_H

#include <windows.h>

BOOL Shell_IsAdmin(void);
BOOL Shell_RunElevatedArgs(const WCHAR *args);
BOOL Shell_MenuInstalled(void);
BOOL Shell_InstallMenu(WCHAR *err, int errLen);
BOOL Shell_UninstallMenu(WCHAR *err, int errLen);
void Shell_RefreshIcons(void);

#endif
