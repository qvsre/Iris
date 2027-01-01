#pragma once
#include "visual.h"
extern Settings prefs, display;
extern wchar_t wallpaper[MAX_PATH];
extern const wchar_t *cards[6];
void loadPrefs(void);
int savePrefs(void);
void studio(HWND, int);
void syncTheme(HWND);
COLORREF color(int);
