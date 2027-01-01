#pragma once
#include "theme.h"
#include <windows.h>
#ifdef __cplusplus
extern "C" {
#endif
int paintBoard(HWND, const Settings *, const History *, RECT *, const wchar_t *,
               int, int, float, int);
void releaseBoard(void);
void videoInfo(wchar_t *, size_t);
#ifdef __cplusplus
}
#endif
