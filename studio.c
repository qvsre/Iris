#include "studio.h"
#include "access.h"
#include <commctrl.h>
#include <commdlg.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strsafe.h>
Settings prefs, display;
wchar_t family[LF_FACESIZE];
wchar_t wallpaper[MAX_PATH];
const wchar_t *cards[6] = {L"Processor", L"Memory",     L"Disk I/O",
                           L"Network",   L"GPU engine", L"Processes"};
static wchar_t cfg[MAX_PATH], img[MAX_PATH], backup[MAX_PATH];
static int editing, busy, indexNow, lastIndex;
typedef struct {
  Settings settings;
  wchar_t path[MAX_PATH];
} State;
static State undo[48];
static const wchar_t *names[] = {
    L"Gradient start",  L"Gradient middle", L"Gradient end",
    L"Card surface",    L"Primary text",    L"Secondary text",
    L"Accent",          L"Border",          L"Hover",
    L"Selection",       L"Processor",       L"Memory",
    L"Storage",         L"Network",         L"Graphics",
    L"Processes",       L"Gradient angle",  L"Middle stop %",
    L"Image opacity %", L"Image scaling",   L"Image anchor",
    L"Typeface",        L"Text size",       L"Font weight",
    L"Corner radius",   L"Border width",    L"Card spacing",
    L"Row density",     L"Right sidebar",   L"Motion",
    L"Graph stroke",    L"History seconds", L"Follow Windows",
    L"Window material", L"Start stop %",    L"End stop %"};
static const wchar_t *choices[][9] = {
    {L"Cover", L"Contain", L"Stretch"},
    {L"Top left", L"Top", L"Top right", L"Left", L"Center", L"Right",
     L"Bottom left", L"Bottom", L"Bottom right"},
    {L"Segoe UI", L"Calibri", L"Consolas", L"Georgia", L"Arial"},
    {L"Compact", L"Normal", L"Relaxed"},
    {L"Solid", L"Mica (Windows 11)", L"Acrylic (Windows 11)"}};
static int local(const wchar_t *p) {
  if (!p || !p[0] || p[1] != L':' || p[2] != L'\\' || wcschr(p + 2, L':'))
    return 0;
  wchar_t root[] = {p[0], L':', L'\\', 0};
  return GetDriveTypeW(root) == DRIVE_FIXED;
}
static int readFile(const wchar_t *path, Settings *s, int theme) {
  if (!local(path))
    return 0;
  HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                         OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
  if (f == INVALID_HANDLE_VALUE)
    return 0;
  LARGE_INTEGER size;
  int ok = 0;
  DWORD read = 0;
  if (GetFileSizeEx(f, &size) && size.QuadPart > 0 && size.QuadPart <= 65536) {
    char *buf = malloc(size.LowPart);
    if (buf) {
      ok = ReadFile(f, buf, size.LowPart, &read, NULL) &&
           read == size.LowPart && decode(s, buf, read, theme);
      free(buf);
    }
  }
  CloseHandle(f);
  return ok;
}
static int writeFile(const wchar_t *path, const Settings *s, int theme) {
  if (!local(path))
    return 0;
  wchar_t temp[MAX_PATH];
  if (FAILED(StringCchPrintfW(temp, MAX_PATH, L"%ls.%lu.tmp", path,
                              GetCurrentProcessId())))
    return 0;
  char *data = encode(s, theme);
  if (!data)
    return 0;
  HANDLE f = CreateFileW(temp, GENERIC_WRITE, 0, NULL, CREATE_NEW,
                         FILE_ATTRIBUTE_NORMAL, NULL);
  int ok = 0;
  if (f != INVALID_HANDLE_VALUE) {
    DWORD len = (DWORD)strlen(data), written = 0;
    ok = WriteFile(f, data, len, &written, NULL) && written == len &&
         FlushFileBuffers(f);
    CloseHandle(f);
    if (ok)
      ok = MoveFileExW(temp, path,
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!ok)
      DeleteFileW(temp);
  }
  free(data);
  return ok;
}
// Bounded, local event codes only. No process names, arguments or file paths.
static void diagnostic(const char *event) {
  wchar_t path[MAX_PATH];
  if (!*cfg || FAILED(StringCchPrintfW(path, MAX_PATH, L"%ls.log", cfg)))
    return;
  HANDLE f = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, NULL,
                         OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
  if (f == INVALID_HANDLE_VALUE)
    return;
  LARGE_INTEGER length;
  if (GetFileSizeEx(f, &length) && length.QuadPart > 32768 - 128)
    SetEndOfFile(f);
  else
    SetFilePointer(f, 0, NULL, FILE_END);
  SYSTEMTIME t;
  GetSystemTime(&t);
  char record[128];
  DWORD written;
  if (SUCCEEDED(StringCchPrintfA(
          record, 128, "%04d-%02d-%02dT%02d:%02d:%02dZ %s\r\n", t.wYear,
          t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, event)))
    WriteFile(f, record, (DWORD)strlen(record), &written, NULL);
  CloseHandle(f);
}
void loadPrefs(void) {
  defaults(&prefs);
  wchar_t dir[MAX_PATH];
  if (FAILED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, dir)) ||
      FAILED(StringCchCatW(dir, MAX_PATH, L"\\Iris")) || !local(dir) ||
      wcslen(dir) > 220)
    return;
  CreateDirectoryW(dir, NULL);
  StringCchPrintfW(cfg, MAX_PATH, L"%ls\\config.json", dir);
  StringCchPrintfW(backup, MAX_PATH, L"%ls\\previous.json", dir);
  StringCchPrintfW(img, MAX_PATH, L"%ls\\background.img", dir);
  if (!readFile(cfg, &prefs, 0)) {
    int recovered = readFile(backup, &prefs, 0);
    if (GetFileAttributesW(cfg) != INVALID_FILE_ATTRIBUTES)
      diagnostic(recovered ? "settings-backup-restored"
                           : "settings-defaults-restored");
  }
  if (GetFileAttributesW(img) != INVALID_FILE_ATTRIBUTES)
    StringCchCopyW(wallpaper, MAX_PATH, img);
}
int savePrefs(void) {
  if (editing)
    return 0;
  Settings old = prefs;
  if (readFile(cfg, &old, 0))
    writeFile(backup, &old, 0);
  int ok = writeFile(cfg, &prefs, 0);
  if (!ok)
    diagnostic("settings-save-failed");
  return ok;
}
COLORREF color(int id) {
  int c = display.v[id];
  return RGB(c >> 16, (c >> 8) & 255, c & 255);
}
void syncTheme(HWND w) {
  display = prefs;
  family[0] = 0;
  if (*prefs.family &&
      !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, prefs.family, -1,
                           family, LF_FACESIZE))
    family[0] = 0;
  if (display.v[SYSTEM]) {
    DWORD light = 1, len = sizeof light;
    RegGetValueW(
        HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"AppsUseLightTheme", RRF_RT_REG_DWORD, NULL, &light, &len);
    preset(&display, light ? 1 : 0);
  }
  HIGHCONTRASTW hc = {sizeof hc};
  if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof hc, &hc, 0) &&
      (hc.dwFlags & HCF_HIGHCONTRASTON)) {
    for (int i = 0; i < 16; i++) {
      COLORREF c = GetSysColor(i <= PANEL || i == HOVER ? COLOR_WINDOW
                               : i == SELECTED          ? COLOR_HIGHLIGHT
                                                        : COLOR_WINDOWTEXT);
      display.v[i] = RGB(GetBValue(c), GetGValue(c), GetRValue(c));
    }
    display.v[OPACITY] = 0;
    display.v[BACKDROP] = 0;
    display.v[MOTION] = 0;
  }
  BOOL motion = TRUE;
  if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &motion, 0) &&
      !motion)
    display.v[MOTION] = 0;
  SendMessageW(w, WM_APP + 2, 0, 0);
}
static void capture(State *a) {
  a->settings = prefs;
  StringCchCopyW(a->path, MAX_PATH, wallpaper);
}
static void restore(int i) {
  prefs = undo[i].settings;
  StringCchCopyW(wallpaper, MAX_PATH, undo[i].path);
}
static void push(void) {
  if (indexNow == 47) {
    memmove(undo + 1, undo + 2, 46 * sizeof(State));
    indexNow--;
  }
  capture(&undo[++indexNow]);
  lastIndex = indexNow;
}
#define SEND(i, m, a, b) SendDlgItemMessageW(d, i, m, (WPARAM)(a), (LPARAM)(b))
static void update(HWND d) {
  busy = 1;
  if (GetDlgItem(d, 204)) {
    int k = (int)SEND(204, LB_GETCURSEL, 0, 0);
    if (k < 0)
      k = 0;
    int v = prefs.v[k];
    wchar_t val[90];
    int mode = k == BACKDROP   ? 4
               : k == FIT      ? 0
               : k == POSITION ? 1
               : k == FONT     ? 2
               : k == DENSITY  ? 3
                               : -1;
    if (k < 16)
      StringCchPrintfW(val, 90, L"%ls\r\n#%06X", names[k], v);
    else if (k == FONT && family[0])
      StringCchPrintfW(val, 90, L"Typeface\r\n%ls", family);
    else if (mode >= 0)
      StringCchPrintfW(val, 90, L"%ls\r\n%ls", names[k], choices[mode][v]);
    else
      StringCchPrintfW(val, 90, L"%ls\r\n%d", names[k], v);
    SetDlgItemTextW(d, 205, val);
    accessible(GetDlgItem(d, 206), val);
    int selected = -1;
    for (int i = 0; i < 5; i++) {
      Settings model = prefs;
      preset(&model, i);
      if (!memcmp(model.v, prefs.v, sizeof(int) * 16) &&
          model.v[SYSTEM] == prefs.v[SYSTEM])
        selected = i;
    }
    if (prefs.v[SYSTEM])
      selected = 4;
    SEND(201, CB_SETCURSEL, selected, 0);
    ShowWindow(GetDlgItem(d, 207), k < 16 ? SW_SHOW : SW_HIDE);
    ShowWindow(GetDlgItem(d, 206), k >= 16 ? SW_SHOW : SW_HIDE);
    if (k >= 16) {
      SEND(206, TBM_SETRANGE, TRUE, MAKELONG(ranges[k].low, ranges[k].high));
      SEND(206, TBM_SETPOS, TRUE, v);
    }
    EnableWindow(GetDlgItem(d, 202), indexNow > 0);
    EnableWindow(GetDlgItem(d, 203), indexNow < lastIndex);
  } else {
    Layout *l = prefs.layouts + prefs.slot;
    int pos = (int)SEND(223, LB_GETCURSEL, 0, 0);
    if (pos < 0)
      pos = 0;
    SEND(221, CB_RESETCONTENT, 0, 0);
    for (int i = 0; i < SLOTS; i++)
      SendDlgItemMessageA(d, 221, CB_ADDSTRING, 0,
                          (LPARAM)prefs.layouts[i].name);
    SEND(221, CB_SETCURSEL, prefs.slot, 0);
    SetDlgItemTextA(d, 222, l->name);
    SEND(223, LB_RESETCONTENT, 0, 0);
    for (int i = 0; i < CARDS; i++)
      SEND(223, LB_ADDSTRING, 0, cards[l->order[i]]);
    SEND(223, LB_SETCURSEL, pos, 0);
    int k = l->order[pos];
    SEND(224, CB_SETCURSEL, l->width[k], 0);
    SEND(225, CB_SETCURSEL, l->style[k], 0);
  }
  busy = 0;
}
static int choose(HWND d, int id) {
  wchar_t path[MAX_PATH] = L"";
  OPENFILENAMEW o = {sizeof o};
  o.hwndOwner = d;
  o.lpstrFile = path;
  o.nMaxFile = MAX_PATH;
  o.lpstrDefExt = L"json";
  o.lpstrFilter = id == 208 ? L"Local images\0*.png;*.jpg;*.jpeg;*.bmp\0"
                            : L"Iris theme\0*.json\0";
  o.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST |
            OFN_DONTADDTORECENT |
            (id == 211 ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
  if (!(id == 211 ? GetSaveFileNameW(&o) : GetOpenFileNameW(&o)))
    return 0;
  if (local(path)) {
    if (id == 208) {
      WIN32_FILE_ATTRIBUTE_DATA a;
      if (GetFileAttributesExW(path, GetFileExInfoStandard, &a) &&
          !a.nFileSizeHigh && a.nFileSizeLow <= 16777216 &&
          !(a.dwFileAttributes &
            (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY))) {
        StringCchCopyW(wallpaper, MAX_PATH, path);
        return 1;
      }
    }
    if (id == 210 && readFile(path, &prefs, 1))
      return 1;
    if (id == 211 && !_wcsicmp(PathFindExtensionW(path), L".json") &&
        _wcsicmp(path, cfg) && _wcsicmp(path, backup) &&
        writeFile(path, &prefs, 1))
      return 0;
  }
  MessageBoxW(d,
              L"Choose a valid theme (64 KiB max) or image (16 MiB max) on a "
              L"local fixed disk.",
              L"Iris", MB_ICONWARNING);
  return 0;
}
static INT_PTR CALLBACK dialog(HWND d, UINT m, WPARAM a, LPARAM b) {
  HWND w = GetParent(d);
  if (m == WM_INITDIALOG) {
    const wchar_t *p[] = {L"Iris night", L"Porcelain", L"Tidal", L"Ember",
                          L"Windows"};
    for (int i = 0; i < 5; i++)
      SEND(201, CB_ADDSTRING, 0, p[i]);
    for (int i = 0; i < OPTIONS; i++)
      SEND(204, LB_ADDSTRING, 0, names[i]);
    SEND(204, LB_SETCURSEL, 6, 0);
    const wchar_t *widths[] = {L"Hidden",   L"One column", L"Two columns",
                               L"Full row", L"Line",       L"Area",
                               L"Bars"};
    for (int i = 0; i < 7; i++)
      SEND(i < 4 ? 224 : 225, CB_ADDSTRING, 0, widths[i]);
    SEND(222, EM_SETLIMITTEXT, 31, 0);
    accessible(GetDlgItem(d, 201), L"Theme palette");
    accessible(GetDlgItem(d, 204), L"Appearance property");
    accessible(GetDlgItem(d, 224), L"Widget width");
    accessible(GetDlgItem(d, 225), L"Chart style");
    accessible(GetDlgItem(d, 223), L"Widgets in display order");
    accessible(GetDlgItem(d, 221), L"Saved layout");
    accessible(GetDlgItem(d, 222), L"Layout name");
    update(d);
    RECT r, wr;
    GetWindowRect(w, &r);
    GetWindowRect(d, &wr);
    SetWindowPos(d, NULL, max(0, r.right - (wr.right - wr.left) - 14),
                 max(0, r.top + 55), 0, 0, SWP_NOSIZE | SWP_NOZORDER);
    return TRUE;
  }
  if (busy)
    return FALSE;
  if (m == WM_CLOSE) {
    m = WM_COMMAND;
    a = IDCANCEL;
  }
  if (m != WM_COMMAND && m != WM_HSCROLL)
    return FALSE;
  int id = m == WM_HSCROLL ? 206 : LOWORD(a), code = HIWORD(a);
  if (id == IDCANCEL) {
    restore(0);
    syncTheme(w);
    EndDialog(d, 0);
    return TRUE;
  }
  if (id == IDOK) {
    if (wcscmp(wallpaper, undo[0].path)) {
      if (*wallpaper) {
        if (!CopyFileW(wallpaper, img, FALSE)) {
          MessageBoxW(d, L"Could not save background.", L"Iris",
                      MB_ICONWARNING);
          return TRUE;
        }
        StringCchCopyW(wallpaper, MAX_PATH, img);
      } else
        DeleteFileW(img);
    }
    editing = 0;
    if (!savePrefs()) {
      editing = 1;
      MessageBoxW(d, L"Settings could not be saved.", L"Iris", MB_ICONWARNING);
      return TRUE;
    }
    EndDialog(d, 1);
    return TRUE;
  }
  if (id == 204 || id == 223) {
    if (code == LBN_SELCHANGE)
      update(d);
    return TRUE;
  }
  if (id == 222) {
    if (code == EN_CHANGE) {
      char name[32];
      GetDlgItemTextA(d, 222, name, 32);
      if (*name && strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRST"
                                "UVWXYZ0123456789 _-") == strlen(name))
        StringCchCopyA(prefs.layouts[prefs.slot].name, 32, name);
    }
    return TRUE;
  }
  if ((id == 201 || id == 221 || id == 224 || id == 225) &&
      code != CBN_SELCHANGE)
    return FALSE;
  int k = (int)SEND(204, LB_GETCURSEL, 0, 0);
  if (id == 202 || id == 203) {
    int next = indexNow + (id == 202 ? -1 : 1);
    if (next < 0 || next > lastIndex)
      return FALSE;
    restore(indexNow = next);
  } else {
    if (id == 213) {
      LOGFONTW lf = {0};
      lf.lfHeight = -MulDiv(prefs.v[FONTSIZE], GetDpiForWindow(w), 96);
      lf.lfWeight = prefs.v[WEIGHT] * 100;
      StringCchCopyW(lf.lfFaceName, LF_FACESIZE,
                     *family ? family : choices[2][prefs.v[FONT]]);
      CHOOSEFONTW cf = {sizeof cf};
      cf.hwndOwner = d;
      cf.lpLogFont = &lf;
      cf.Flags = CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT | CF_FORCEFONTEXIST |
                 CF_NOVERTFONTS | CF_LIMITSIZE;
      cf.nSizeMin = 8;
      cf.nSizeMax = 14;
      if (!ChooseFontW(&cf))
        return TRUE;
      if (!WideCharToMultiByte(CP_UTF8, 0, lf.lfFaceName, -1, prefs.family,
                               sizeof prefs.family, NULL, NULL))
        return TRUE;
      prefs.v[FONTSIZE] = max(11, min(19, MulDiv(cf.iPointSize, 96, 720)));
      prefs.v[WEIGHT] = max(3, min(8, lf.lfWeight / 100));
      SEND(204, LB_SETCURSEL, FONT, 0);
    } else if (id == 201)
      preset(&prefs, (int)SEND(201, CB_GETCURSEL, 0, 0));
    else if (id == 206 && k >= 16) {
      int value = (int)SEND(206, TBM_GETPOS, 0, 0);
      if (value == prefs.v[k])
        return TRUE;
      if (k == FONT)
        prefs.family[0] = 0;
      if (k == STOP)
        value = max(prefs.v[FIRSTSTOP] + 1, min(prefs.v[LASTSTOP] - 1, value));
      if (k == FIRSTSTOP)
        value = min(prefs.v[STOP] - 1, value);
      if (k == LASTSTOP)
        value = max(prefs.v[STOP] + 1, value);
      prefs.v[k] = value;
    } else if (id == 207 && k >= 0 && k < 16) {
      static COLORREF swatches[16];
      CHOOSECOLORW c = {sizeof c};
      c.hwndOwner = d;
      c.lpCustColors = swatches;
      c.rgbResult = color(k);
      c.Flags = CC_RGBINIT | CC_FULLOPEN;
      if (!ChooseColorW(&c))
        return TRUE;
      prefs.v[SYSTEM] = 0;
      prefs.v[k] = RGB(GetBValue(c.rgbResult), GetGValue(c.rgbResult),
                       GetRValue(c.rgbResult));
    } else if (id == 208 || id == 210 || id == 211) {
      if (!choose(d, id))
        return TRUE;
    } else if (id == 209)
      wallpaper[0] = 0;
    else if (id == 212) {
      Settings def;
      defaults(&def);
      memcpy(prefs.v, def.v, sizeof def.v);
      prefs.family[0] = 0;
      wallpaper[0] = 0;
    } else if (id == 221)
      prefs.slot = (int)SEND(221, CB_GETCURSEL, 0, 0);
    else if (id >= 224 && id <= 228) {
      Layout *l = &prefs.layouts[prefs.slot];
      int pos = (int)SEND(223, LB_GETCURSEL, 0, 0);
      if (pos < 0 || pos >= CARDS)
        return FALSE;
      int card = l->order[pos];
      if (id == 224)
        l->width[card] = (int)SEND(id, CB_GETCURSEL, 0, 0);
      else if (id == 225)
        l->style[card] = (int)SEND(id, CB_GETCURSEL, 0, 0);
      else if (id == 228)
        resetLayout(l, prefs.slot);
      else {
        int to = pos + (id == 226 ? -1 : 1);
        if (to < 0 || to >= CARDS)
          return TRUE;
        l->order[pos] = l->order[to];
        l->order[to] = card;
        SEND(223, LB_SETCURSEL, to, 0);
      }
    } else
      return FALSE;
    push();
  }
  update(d);
  syncTheme(w);
  return TRUE;
}
void studio(HWND w, int layout) {
  editing = 1;
  indexNow = lastIndex = 0;
  capture(undo);
  if (DialogBoxParamW(GetModuleHandleW(NULL),
                      MAKEINTRESOURCEW(layout ? 220 : 200), w, dialog, 0) == -1)
    MessageBoxW(w, L"Could not open this editor.", L"Iris", MB_ICONERROR);
  editing = 0;
  syncTheme(w);
}
