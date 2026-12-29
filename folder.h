#ifndef FOLDER_H
#define FOLDER_H

#include <windows.h>

BOOL Folder_IsSpecial(const WCHAR *dir);
BOOL Folder_GetIcon(const WCHAR *dir, WCHAR *iconFile, int len, int *index);
BOOL Folder_SetIcon(const WCHAR *dir, const WCHAR *iconFile, int index,
                    WCHAR *err, int errLen);
BOOL Folder_Reset(const WCHAR *dir, WCHAR *err, int errLen);
void Folder_Refresh(const WCHAR *dir);
UINT Folder_CountExeIcons(const WCHAR *src);
BOOL Folder_DeployCustomIcon(const WCHAR *src, int iconIndex,
                             WCHAR *dst, int dstLen);

#endif
