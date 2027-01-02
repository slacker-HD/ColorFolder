/* System helpers - no CRT. */
#ifndef UTIL_H
#define UTIL_H

#include <windows.h>

/* The SDK macros expand to CRT memcpy/memset/memmove; this no-CRT build
 * calls kernel32's Rtl*Memory exports directly instead. */
#undef RtlMoveMemory
#undef RtlZeroMemory
void WINAPI RtlMoveMemory(void *dest, const void *src, SIZE_T len);
void WINAPI RtlZeroMemory(void *dest, SIZE_T len);

int WcsLen(const WCHAR *s);
void WcsCpy(WCHAR *d, const WCHAR *s);
int WcsCmp(const WCHAR *a, const WCHAR *b);
int WcsICmp(const WCHAR *a, const WCHAR *b);
const WCHAR *WcsChr(const WCHAR *s, WCHAR ch);
const WCHAR *WcsExt(const WCHAR *path);
void WcsGetDir(const WCHAR *path, WCHAR *out, int outLen);
void WcsGetName(const WCHAR *path, WCHAR *out, int outLen);
void WcsTrim(WCHAR *s);
void ZeroStruct(void *p, int n);
void IntToW(int v, WCHAR *out);
BOOL IsDirExists(const WCHAR *path);
BOOL IsFileExists(const WCHAR *path);
void GetModuleDir(WCHAR *out, int outLen);
void PathCombine2(WCHAR *out, int outLen, const WCHAR *dir, const WCHAR *name);
void CenterWindowOnCursor(int w, int h, int *x, int *y);
#ifdef CF_WIN2000
BOOL Util_IsWin2000(void);
#endif
BOOL Util_IsVistaPlus(void);
BOOL Util_IsWin7Plus(void);

#endif
