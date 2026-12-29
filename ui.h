#ifndef UI_H
#define UI_H

#include <windows.h>

void UI_RegisterClass(HINSTANCE hInst);
void UI_Show(HWND owner);
void UI_SetTarget(const WCHAR *dir);
void UI_SetStatus(const WCHAR *text);
void UI_RefreshStrings(void);
void UI_ApplySelection(void);
void UI_ApplyBuiltin(int index, const WCHAR *dir);
void UI_ApplyCustom(const WCHAR *iconPath, const WCHAR *dir);

#endif
