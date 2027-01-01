#include "monitor.h"
#include "access.h"
#include <commctrl.h>
#include <commdlg.h>
#include <stdlib.h>
#include <strsafe.h>
static Sample buffers[2], *live;
static Row *view[LIMIT];
static HWND table, search, pauseBtn, summary;
static HANDLE stop, wake, ready, worker;
static LONG interval = 1000, paused;
static int n, col = 4, dir = -1;
#include "studio.h"
#include <dwmapi.h>
#include <shellapi.h>
#include <windowsx.h>
static HWND board, report, nav[9], treeBtn;
static HBRUSH baseBrush, panelBrush;
static HFONT uiFont, boldFont;
static int page, hot = -1, drag = -1, focusCard = -1, resizing;
static LONG minimized;
static RECT hit[6];
static POINT start;
static float opacity;
static History history;
static HMENU processMenu;
static DWORD folded[LIMIT];
static int foldCount;
static int collapsed(DWORD pid) {
  for (int j = 0; j < foldCount; j++)
    if (folded[j] == pid)
      return 1;
  return 0;
}
static void fold(HWND t) {
  int i = ListView_GetNextItem(t, -1, LVNI_SELECTED);
  if (i < 0 || i >= n)
    return;
  DWORD pid = view[i]->pid;
  for (int j = 0; j < foldCount; j++)
    if (folded[j] == pid) {
      folded[j] = folded[--foldCount];
      return;
    }
  if (foldCount < LIMIT)
    folded[foldCount++] = pid;
}
static Row *treeRows[LIMIT];
static int heads[65536], siblings[LIMIT], visited[LIMIT], treeCount;
static void branch(int pos, int depth, int hidden) {
  if (visited[pos])
    return;
  visited[pos] = 1;
  Row *r = view[pos];
  r->indent = depth;
  if (!hidden)
    treeRows[treeCount++] = r;
  if (depth >= 48 || !r->pid)
    return;
  int hide = hidden || collapsed(r->pid);
  for (int j = heads[r->pid % 65536]; j != -1; j = siblings[j])
    if (view[j]->parent == r->pid &&
        (!r->born || !view[j]->born || r->born <= view[j]->born))
      branch(j, depth + 1, hide);
}
static void treeOrder(void) {
  static DWORD pids[65536];
  memset(pids, 0, sizeof pids);
  memset(heads, 255, sizeof heads);
  memset(visited, 0, sizeof visited);
  treeCount = 0;
  for (int i = n - 1; i >= 0; i--) {
    unsigned parent = view[i]->parent % 65536;
    siblings[i] = heads[parent];
    heads[parent] = i;
    pids[view[i]->pid % 65536] = view[i]->pid;
  }
  for (int i = 0; i < n; i++)
    if (!view[i]->parent || pids[view[i]->parent % 65536] != view[i]->parent)
      branch(i, 0, 0);
  for (int i = 0; i < n; i++)
    if (!visited[i])
      branch(i, 0, 0);
  n = treeCount;
  memcpy(view, treeRows, n * sizeof *view);
}
static int cardAt(POINT p) {
  for (int i = 0; i < CARDS; i++)
    if (PtInRect(hit + i, p))
      return i;
  return -1;
}
static void exchange(int from, int to) {
  Layout *l = prefs.layouts + prefs.slot;
  for (int j = 0; j < CARDS; j++) {
    if (l->order[j] == from)
      l->order[j] = to;
    else if (l->order[j] == to)
      l->order[j] = from;
  }
}
static HWND picker;
static GpuHistory traces;
static int mapping[GPU_LIMIT], choice;
static uint64_t selectedLuid;
static History emptyGraph;
static const wchar_t *metrics[] = {L"GPU utilization", L"Temperature",
                                   L"Dedicated memory", L"Shared memory"};
static History *currentHistory(void) {
  if (page != 3)
    return &history;
  if (!live || choice < 0 || choice >= live->graphics.count ||
      mapping[choice] < 0)
    return &emptyGraph;
  return &traces.series[mapping[choice]];
}
static void updateDevices(Sample *s) {
  Graphics *g = &s->graphics;
  int changed = !live || live->graphics.count != g->count;
  for (int i = 0; i < g->count; i++) {
    mapping[i] = gpuStore(&traces, g, i);
    if (!changed && live->graphics.device[i].luid != g->device[i].luid)
      changed = 1;
  }
  if (!changed)
    return;
  SendMessageW(picker, CB_RESETCONTENT, 0, 0);
  choice = 0;
  for (int i = 0; i < g->count; i++) {
    Adapter *d = g->device + i;
    wchar_t label[180];
    StringCchPrintfW(label, 180, L"GPU %d    /    %ls", i, d->name);
    SendMessageW(picker, CB_ADDSTRING, 0, (LPARAM)label);
    if (d->luid == selectedLuid)
      choice = i;
  }
  if (g->count)
    selectedLuid = g->device[choice].luid;
  else
    SendMessageW(picker, CB_ADDSTRING, 0, (LPARAM)L"No hardware GPU detected");
  SendMessageW(picker, CB_SETCURSEL, choice, 0);
  EnableWindow(picker, g->count > 0);
}
static void describeMetric(wchar_t *out, size_t cap, const History *h,
                           int index, int gpu, int range) {
  const wchar_t *name = gpu ? metrics[index] : cards[index];
  const wchar_t *unit = gpu          ? (index == 0   ? L"%"
                                        : index == 1 ? L" degrees Celsius"
                                                     : L" MiB")
                        : index == 5 ? L""
                        : (index == 2 || index == 3) ? L" MiB/s"
                                                     : L"%";
  float last =
      h->count ? h->data[index][(h->next + MAXSAMPLES - 1) % MAXSAMPLES] : -1;
  float low = 1e30f, high = -1;
  int limit = min(h->count, display.v[HISTORY] * 1000 / display.interval);
  for (int j = 0; j < limit; j++) {
    float x = h->data[index][(h->next + MAXSAMPLES - j - 1) % MAXSAMPLES];
    if (x >= 0) {
      if (x < low)
        low = x;
      if (x > high)
        high = x;
    }
  }
  if (last < 0)
    StringCchPrintfW(out, cap, L"%ls unavailable", name);
  else
    StringCchPrintfW(out, cap, L"%ls   %.2f%ls", name, last, unit);
  if (range && high >= 0) {
    wchar_t tail[120];
    StringCchPrintfW(tail, 120, L"    (min %.2f, max %.2f)", low, high);
    StringCchCatW(out, cap, tail);
  }
}
static void announce(void) {
  int gpu = page == 3;
  if (focusCard < 0 || focusCard >= (gpu ? 4 : 6))
    return;
  wchar_t name[300];
  describeMetric(name, 300, currentHistory(), focusCard, gpu, 0);
  StringCchCatW(name, 300,
                L". Arrow keys change chart. Control R reads all values.");
  SetWindowTextW(board, name);
  accessible(board, name);
}
static void gpuText(void) {
  if (GetFocus() == report)
    return;
  wchar_t text[1600] = L"";
  History *h = currentHistory();
  if (!h->count)
    StringCchCopyW(
        text, 1600,
        L"Graphics unavailable. Windows did not report a hardware adapter.");
  else {
    for (int i = 0; i < 4; i++) {
      wchar_t line[240];
      describeMetric(line, 240, h, i, 1, 0);
      StringCchCatW(text, 1600, line);
      StringCchCatW(text, 1600, i % 2 ? L"\r\n" : L"      ");
    }
    if (h->data[1][(h->next + MAXSAMPLES - 1) % MAXSAMPLES] < 0)
      StringCchCatW(text, 1600,
                    L"No temperature sensor reported by this driver. ");
    StringCchCatW(text, 1600, L"Ctrl+R opens a reading snapshot.");
  }
  SetWindowTextW(report, text);
}
static INT_PTR CALLBACK readings(HWND d, UINT m, WPARAM a, LPARAM b) {
  (void)b;
  if (m == WM_CLOSE ||
      (m == WM_COMMAND && (LOWORD(a) == IDCANCEL || LOWORD(a) == IDOK))) {
    EndDialog(d, 0);
    return TRUE;
  }
  if (m == WM_INITDIALOG || (m == WM_COMMAND && LOWORD(a) == 263)) {
    wchar_t text[16384] = L"Overview\r\n", line[260];
    for (int i = 0; i < CARDS; i++) {
      describeMetric(line, 260, &history, i, 0, 1);
      StringCchCatW(text, 16384, line);
      StringCchCatW(text, 16384, L"\r\n");
    }
    if (!live || !live->graphics.count)
      StringCchCatW(text, 16384, L"\r\nNo hardware GPU reported by Windows.");
    if (live)
      for (int j = 0; j < live->graphics.count; j++) {
        if (mapping[j] < 0)
          continue;
        StringCchPrintfW(line, 260, L"\r\nGPU %d    %ls\r\n", j,
                         live->graphics.device[j].name);
        StringCchCatW(text, 16384, line);
        for (int i = 0; i < 4; i++) {
          describeMetric(line, 260, traces.series + mapping[j], i, 1, 1);
          StringCchCatW(text, 16384, line);
          StringCchCatW(text, 16384, L"\r\n");
        }
      }
    SetDlgItemTextW(d, 262, text);
    HWND control = GetDlgItem(d, 262);
    accessible(control, L"Chart readings, current values and ranges");
    SetFocus(control);
    SendMessageW(control, EM_SETSEL, 0, 0);
    return FALSE;
  }
  return FALSE;
}

static LRESULT CALLBACK chartProc(HWND w, UINT msg, WPARAM a, LPARAM b) {
  POINT pt = {GET_X_LPARAM(b), GET_Y_LPARAM(b)};
  HWND owner = GetParent(w);
  int i = cardAt(pt);
  switch (msg) {
  case WM_ERASEBKGND:
    return TRUE;
  case WM_PAINT: {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(w, &ps);
    int ok = paintBoard(w, &display, currentHistory(), hit, wallpaper, hot,
                        GetFocus() == w ? focusCard : -1, opacity, page == 3);
    SetPropW(w, L"Iris.Rendered", (HANDLE)(INT_PTR)ok);
    if (!ok) {
      FillRect(dc, &ps.rcPaint, baseBrush);
      SetTextColor(dc, color(TEXT));
      SetBkMode(dc, TRANSPARENT);
      DrawTextW(dc, L"Graphics unavailable. Live readings remain in System.",
                -1, &ps.rcPaint, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
    }
    EndPaint(w, &ps);
    return 0;
  }
  case WM_SETFOCUS:
  case WM_KILLFOCUS:
    if (focusCard < 0 || focusCard >= (page == 3 ? 4 : 6))
      focusCard = 0;
    if (msg == WM_SETFOCUS) {
      if (page != 3 && !display.layouts[display.slot].width[focusCard])
        for (int j = 0; j < 6; j++) {
          int k = display.layouts[display.slot].order[j];
          if (display.layouts[display.slot].width[k]) {
            focusCard = k;
            break;
          }
        }
      announce();
    }
    InvalidateRect(w, NULL, FALSE);
    return 0;
  case WM_GETDLGCODE:
    return DLGC_WANTARROWS;
  case WM_KEYDOWN:
    if (a == VK_LEFT || a == VK_UP || a == VK_RIGHT || a == VK_DOWN) {
      int step = (a == VK_LEFT || a == VK_UP) ? -1 : 1, next = focusCard;
      if (page == 3)
        next = (focusCard + 4 + step) % 4;
      else {
        Layout *l = display.layouts + display.slot;
        int pos = 0;
        while (pos < 6 && l->order[pos] != focusCard)
          pos++;
        for (int j = 0; j < 6; j++) {
          pos = (pos + 6 + step) % 6;
          if (l->width[l->order[pos]]) {
            next = l->order[pos];
            break;
          }
        }
      }
      if (page != 3 && GetKeyState(VK_CONTROL) < 0) {
        exchange(focusCard, next);
        syncTheme(owner);
        savePrefs();
      } else
        focusCard = next;
      announce();
      InvalidateRect(w, NULL, FALSE);
      return 0;
    }
    if (a == VK_SPACE && page != 3) {
      studio(owner, 1);
      return 0;
    }
    break;
  case WM_MOUSEMOVE: {
    TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, w, 0};
    TrackMouseEvent(&t);
    if (hot != i) {
      hot = i;
      opacity = display.v[MOTION] ? 0 : 1;
      if (!opacity)
        SetTimer(w, 1, 16, NULL);
      InvalidateRect(w, NULL, FALSE);
    }
    if (page != 3 && i >= 0 && pt.x >= hit[i].right - 20 &&
        pt.y >= hit[i].bottom - 20)
      SetCursor(LoadCursor(NULL, IDC_SIZEWE));
    else if (drag >= 0)
      SetCursor(LoadCursor(NULL, IDC_SIZEALL));
    return 0;
  }
  case WM_TIMER:
    opacity += 1.f / (1 + display.v[MOTION]);
    if (opacity >= 1) {
      opacity = 1;
      KillTimer(w, 1);
    }
    InvalidateRect(w, NULL, FALSE);
    return 0;
  case WM_MOUSELEAVE:
    hot = -1;
    InvalidateRect(w, NULL, FALSE);
    return 0;
  case WM_LBUTTONDOWN:
    if (i >= 0) {
      SetFocus(w);
      focusCard = i;
      announce();
      if (page == 3) {
        InvalidateRect(w, NULL, FALSE);
        return 0;
      }
      start = pt;
      drag = focusCard = i;
      resizing = pt.x >= hit[i].right - 20 && pt.y >= hit[i].bottom - 20;
      SetCapture(w);
      InvalidateRect(w, NULL, FALSE);
    }
    return 0;
  case WM_LBUTTONUP:
    if (drag >= 0) {
      Layout *l = prefs.layouts + prefs.slot;
      if (resizing && abs(pt.x - start.x) > 15) {
        int size = l->width[drag] + (pt.x > start.x ? 1 : -1);
        l->width[drag] = max(1, min(3, size));
      } else if (i >= 0 && i != drag)
        exchange(i, drag);
      drag = -1;
      ReleaseCapture();
      syncTheme(owner);
      savePrefs();
    }
    return 0;
  case WM_CAPTURECHANGED:
    drag = -1;
    return 0;
  case WM_CONTEXTMENU:
    if (page != 3)
      studio(owner, 1);
    return 0;
  case WM_DESTROY:
    RemovePropW(w, L"Iris.Rendered");
    releaseBoard();
    return 0;
  }
  return DefWindowProcW(w, msg, a, b);
}
static int scale(HWND w, int x) { return MulDiv(x, GetDpiForWindow(w), 96); }
static void layout(HWND w) {
  if (!board)
    return;
  RECT rc;
  GetClientRect(w, &rc);
  int width = rc.right, height = rc.bottom;
  int side = scale(w, 166), gap = scale(w, 14), top = scale(w, 60),
      row = scale(w, 39);
  int right = display.v[RIGHT], x = right ? gap : side + gap,
      y = right ? width - side : 0, cw = max(50, width - side - 2 * gap);
  for (int i = 0; i < 9; i++)
    MoveWindow(nav[i], y + gap / 2, top + (row + 4) * i, side - gap, row, TRUE);
  MoveWindow(summary, x, scale(w, 17), max(20, cw - scale(w, 100)),
             scale(w, 35), TRUE);
  MoveWindow(pauseBtn, x + cw - scale(w, 92), scale(w, 12), scale(w, 92),
             scale(w, 32), TRUE);
  int graph = page == 3   ? max(140, height - top - scale(w, 182))
              : page == 0 ? max(140, (height - top) * 50 / 100)
                          : 0;
  MoveWindow(picker, x, top, cw, scale(w, 260), TRUE);
  ShowWindow(picker, page == 3 ? SW_SHOW : SW_HIDE);
  MoveWindow(board, x, top + (page == 3 ? scale(w, 43) : 0), cw, graph, TRUE);
  ShowWindow(board, page == 3 || page == 0 ? SW_SHOW : SW_HIDE);
  int bar = top + graph + gap / 2;
  MoveWindow(search, x, bar, min(cw / 2, scale(w, 365)), scale(w, 32), TRUE);
  MoveWindow(treeBtn, x + min(cw / 2, scale(w, 365)) + gap, bar, scale(w, 150),
             scale(w, 32), TRUE);
  int grid = bar + scale(w, 42);
  MoveWindow(table, x, grid, cw, max(40, height - grid - gap), TRUE);
  MoveWindow(report, x, top, cw, max(30, height - top - gap), TRUE);
  if (page == 3)
    MoveWindow(report, x, top + graph + scale(w, 49), cw, scale(w, 116), TRUE);
  int vis = page >= 2 ? SW_HIDE : SW_SHOW;
  ShowWindow(table, vis);
  ShowWindow(search, vis);
  ShowWindow(treeBtn, vis);
  ShowWindow(report, page >= 2 ? SW_SHOW : SW_HIDE);
  InvalidateRect(w, NULL, TRUE);
}
static void decorate(HWND w) {
  HFONT old = uiFont, bold = boldFont;
  static const wchar_t *fonts[] = {L"Segoe UI", L"Calibri", L"Consolas",
                                   L"Georgia", L"Arial"};
  int *v = display.v;
  const wchar_t *face = *family ? family : fonts[v[FONT]];
  uiFont = CreateFontW(-scale(w, v[FONTSIZE]), 0, 0, 0, v[WEIGHT] * 100, 0, 0,
                       0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, face);
  boldFont = CreateFontW(-scale(w, v[FONTSIZE] + 2), 0, 0, 0, 600, 0, 0, 0,
                         DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, face);
  DeleteObject(baseBrush);
  DeleteObject(panelBrush);
  baseBrush = CreateSolidBrush(color(BACK));
  panelBrush = CreateSolidBrush(color(PANEL));
  for (HWND c = GetWindow(w, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT))
    SendMessageW(c, WM_SETFONT, (WPARAM)uiFont, FALSE);
  DeleteObject(old);
  DeleteObject(bold);
  ListView_SetBkColor(table, color(PANEL));
  ListView_SetTextBkColor(table, color(PANEL));
  ListView_SetTextColor(table, color(TEXT));
  HIMAGELIST icons = ImageList_Create(
      1, scale(w, v[FONTSIZE] + 7 + v[DENSITY] * 5), ILC_COLOR32, 1, 1);
  if (icons) {
    HIMAGELIST prior = ListView_SetImageList(table, icons, LVSIL_SMALL);
    if (prior)
      ImageList_Destroy(prior);
  }
  BOOL dark = GetRValue(color(BACK)) < 120;
  DwmSetWindowAttribute(w, 20, &dark, sizeof dark);
  // DWMWA_SYSTEMBACKDROP_TYPE is supported from Windows 11 build 22621.
  int material = v[BACKDROP] + 1;
  BOOL composited = FALSE;
  if (SUCCEEDED(DwmIsCompositionEnabled(&composited)) && composited) {
    if (FAILED(DwmSetWindowAttribute(w, 38, &material, sizeof material)))
      material = 1;
    MARGINS frame = {0, 0, material == 1 ? 0 : 1, 0};
    DwmExtendFrameIntoClientArea(w, &frame);
  }
  layout(w);
  RedrawWindow(w, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}
static void button(DRAWITEMSTRUCT *d) {
  int active = d->CtlID == (page == 3 ? 108 : 100 + (UINT)page);
  RECT r = d->rcItem;
  HDC dc = d->hDC;
  wchar_t label[100];
  GetWindowTextW(d->hwndItem, label, 100);
  HBRUSH brush = CreateSolidBrush(color((d->itemState & ODS_SELECTED) ? HOVER
                                        : active                      ? SELECTED
                                                                      : PANEL));
  FillRect(dc, &r, baseBrush);
  HGDIOBJ prev = SelectObject(dc, brush),
          pen = SelectObject(dc, GetStockObject(NULL_PEN));
  RoundRect(dc, 0, 0, r.right, r.bottom, display.v[RADIUS], display.v[RADIUS]);
  SelectObject(dc, pen);
  SelectObject(dc, prev);
  DeleteObject(brush);
  SetTextColor(dc, color(active ? ACCENT : TEXT));
  SetBkMode(dc, TRANSPARENT);
  SelectObject(dc, uiFont);
  r.left += 12;
  DrawTextW(dc, label, -1, &r, DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
  if (active) {
    RECT marker = {3, 6, 7, r.bottom - 6};
    HBRUSH mark = CreateSolidBrush(color(ACCENT));
    FillRect(dc, &marker, mark);
    DeleteObject(mark);
  }
  if (d->itemState & ODS_FOCUS) {
    RECT focus = d->rcItem;
    InflateRect(&focus, -2, -2);
    HBRUSH ring = CreateSolidBrush(color(TEXT));
    FrameRect(dc, &focus, ring);
    DeleteObject(ring);
  }
}
static void saveWindow(HWND w) {
  WINDOWPLACEMENT p = {sizeof p};
  if (GetWindowPlacement(w, &p)) {
    RECT r = p.rcNormalPosition;
    prefs.rect[0] = r.left;
    prefs.rect[1] = r.top;
    prefs.rect[2] = r.right - r.left;
    prefs.rect[3] = r.bottom - r.top;
  }
  for (int i = 0; i < 13; i++)
    prefs.cols[i] = ListView_GetColumnWidth(table, i);
  prefs.cols[0] = max(prefs.cols[0], 40);
  ListView_GetColumnOrderArray(table, 13, prefs.columnOrder);
  prefs.interval = interval;
  savePrefs();
}

static wchar_t *labels[] = {
    L"Process",      L"PID",       L"Parent",  L"CPU %",   L"RAM MiB",
    L"Private MiB",  L"I/O KiB/s", L"Threads", L"Handles", L"Account",
    L"Architecture", L"Access",    L"GPU %"};
static DWORD WINAPI collect(void *arg) {
  CoInitializeEx(NULL, COINIT_MULTITHREADED);
  HANDLE events[] = {stop, wake};
  int index = 0;
  for (;;) {
    HANDLE gate[] = {stop, ready};
    if (WaitForMultipleObjects(2, gate, FALSE, INFINITE) != 1)
      break;
    if (!InterlockedCompareExchange(&paused, 0, 0) &&
        sample(&buffers[index], &buffers[1 - index]) &&
        PostMessageW((HWND)arg, WM_APP + 1, index, 0))
      index = 1 - index;
    else
      SetEvent(ready);
    if (WaitForMultipleObjects(
            2, events, FALSE,
            InterlockedCompareExchange(&minimized, 0, 0)
                ? 5000
                : (DWORD)InterlockedCompareExchange(&interval, 0, 0)) == 0)
      break;
  }
  closeTelemetry();
  CoUninitialize();
  return 0;
}
#define COMPARE(field) ((a->field > b->field) - (a->field < b->field))
static int compare(const void *x, const void *y) {
  Row *a = *(Row *const *)x, *b = *(Row *const *)y;
  int c = 0;
  switch (col) {
  case 0:
    c = _wcsicmp(a->name, b->name);
    break;
  case 1:
    c = COMPARE(pid);
    break;
  case 2:
    c = COMPARE(parent);
    break;
  case 3:
    c = COMPARE(cpu);
    break;
  case 4:
    c = COMPARE(ram);
    break;
  case 5:
    c = COMPARE(priv);
    break;
  case 6:
    c = COMPARE(rate);
    break;
  case 7:
    c = COMPARE(threads);
    break;
  case 9:
    c = _wcsicmp(a->user, b->user);
    break;
  case 10:
    c = _wcsicmp(a->arch, b->arch);
    break;
  case 12:
    c = COMPARE(gpu);
    break;
  case 11:
    c = COMPARE(born);
    break;
  case 8:
    c = COMPARE(handles);
    break;
  }
  return c ? dir * c : COMPARE(pid);
}
static void refresh(Sample *s) {
  if (!s)
    return;
  int selected = ListView_GetNextItem(table, -1, LVNI_SELECTED);
  Row old = {0};
  if (selected >= 0 && selected < n)
    old = *view[selected];
  live = s;
  wchar_t filter[260], pid[24], title[256], cpu[32] = L"--";
  GetWindowTextW(search, filter, 260);
  n = 0;
  for (int i = 0; i < s->n; i++) {
    Row *r = s->rows + i;
    StringCchPrintfW(pid, 24, L"%u", r->pid);
    if (!*filter || wcsstr(pid, filter) ||
        FindStringOrdinal(FIND_FROMSTART, r->name, -1, filter, -1, TRUE) >= 0)
      view[n++] = r;
  }
  qsort(view, n, sizeof *view, compare);
  if (prefs.tree && !*filter)
    treeOrder();
  ListView_SetItemState(table, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
  ListView_SetItemCountEx(table, n, LVSICF_NOSCROLL);
  for (int i = 0; i < n; i++)
    if (same(&old, view[i]))
      ListView_SetItemState(table, i, LVIS_SELECTED | LVIS_FOCUSED,
                            LVIS_SELECTED | LVIS_FOCUSED);
  InvalidateRect(table, NULL, FALSE);
  if (s->cpu >= 0)
    StringCchPrintfW(cpu, 32, L"%.1f%%", s->cpu);
  StringCchPrintfW(title, 256,
                   L"CPU   %ls      Memory   %.0f%%      Free   %.2f GiB      "
                   L"Processes   %d / %d",
                   cpu, s->ram, s->free / 1073741824., n, s->n);
  SetWindowTextW(summary, title);
}
static void cell(LVITEMW *item) {
  if (item->iItem < 0 || item->iItem >= n)
    return;
  Row *r = view[item->iItem];
  wchar_t *out = item->pszText;
  int len = item->cchTextMax;
  double values[] = {0,
                     r->pid,
                     r->parent,
                     r->cpu,
                     r->ram ? r->ram / 1048576. : -1,
                     r->priv ? r->priv / 1048576. : -1,
                     r->rate,
                     r->threads,
                     r->handles ? (double)r->handles : -1};
  int j = item->iSubItem;
  if (!j) {
    if (prefs.tree && !GetWindowTextLengthW(search))
      StringCchPrintfW(out, len, L"%*ls%ls%ls", min(r->indent, 18) * 3, L"",
                       collapsed(r->pid) ? L"+ " : L"", r->name);
    else
      StringCchCopyW(out, len, r->name);
  } else if (j == 12) {
    StringCchPrintfW(out, len, r->gpu < 0 ? L"--" : L"%.1f", r->gpu);
  } else if (j >= 9) {
    const wchar_t *t = j == 9    ? r->user
                       : j == 10 ? r->arch
                       : r->born ? L"Readable"
                                 : L"Restricted";
    StringCchCopyW(out, len, *t ? t : L"--");
  } else if (j > 0 && j < 9)
    StringCchPrintfW(out, len,
                     values[j] < 0      ? L"--"
                     : j >= 3 && j <= 6 ? L"%.1f"
                                        : L"%.0f",
                     values[j]);
}
static void action(HWND w, int id) {
  int i = ListView_GetNextItem(table, -1, LVNI_SELECTED);
  if (i >= 0 && i < n)
    inspect(w, *view[i], id);
  else
    MessageBoxW(w, L"Select a process first.", L"Iris", MB_OK);
}
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
  switch (m) {
  case WM_CREATE: {
    const wchar_t *buttons[] = {L"&Overview", L"&Processes", L"&System",
                                L"Ser&vices", L"Start&up",   L"&Appearance",
                                L"&Layouts",  L"&Inspect",   L"&Graphics"};

    summary = CreateWindowW(L"STATIC", L"IRIS    /    Sampling...",
                            WS_CHILD | WS_VISIBLE, 16, 16, 900, 30, w, NULL,
                            NULL, NULL);
    search =
        CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 16,
                        55, 270, 28, w, (HMENU)10, NULL, NULL);
    SendMessageW(search, EM_SETCUEBANNER, TRUE,
                 (LPARAM)L"Search process or PID");
    SendMessageW(search, EM_SETLIMITTEXT, 259, 0);
    pauseBtn = CreateWindowW(L"BUTTON", L"Pause",
                             BS_OWNERDRAW | WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                             296, 55, 100, 28, w, (HMENU)11, NULL, NULL);
    table = CreateWindowW(WC_LISTVIEWW, L"Processes",
                          WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT |
                              LVS_SHAREIMAGELISTS | LVS_OWNERDATA |
                              LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                          0, 95, 900, 420, w, (HMENU)12, NULL, NULL);
    report = CreateWindowExW(0, L"EDIT", L"",
                             WS_CHILD | WS_TABSTOP | ES_MULTILINE |
                                 ES_READONLY | WS_VSCROLL | ES_AUTOVSCROLL,
                             0, 0, 0, 0, w, (HMENU)75, NULL, NULL);
    board =
        CreateWindowW(L"IrisBoard", L"Resource history. Space opens Layouts.",
                      WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 0, 0, w,
                      (HMENU)76, NULL, NULL);
    treeBtn = CreateWindowW(L"BUTTON",
                            prefs.tree ? L"Tree view: on" : L"Tree view: off",
                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                            0, 0, 0, 0, w, (HMENU)77, NULL, NULL);
    for (int i = 0; i < 9; i++)
      nav[i] =
          CreateWindowW(L"BUTTON", buttons[i],
                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0,
                        0, 0, w, (HMENU)(INT_PTR)(100 + i), NULL, NULL);
    picker =
        CreateWindowW(L"COMBOBOX", NULL,
                      WS_CHILD | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, 0,
                      0, 0, 0, w, (HMENU)78, NULL, NULL);
    if (!board || !report || !treeBtn || !picker)
      return -1;
    if (!table || !search || !summary || !pauseBtn)
      return -1;
    accessible(search, L"Search processes by name or PID");
    accessible(table, L"Running processes");
    accessible(report, L"System and graphics details");
    accessible(picker, L"Graphics adapter");
    accessible(board, L"Resource history. Use arrow keys to explore or Control "
                      L"R to read all values.");
    ListView_SetExtendedListViewStyle(table, LVS_EX_FULLROWSELECT |
                                                 LVS_EX_DOUBLEBUFFER |
                                                 LVS_EX_HEADERDRAGDROP);

    ListView_SetTextColor(table, RGB(232, 230, 241));
    for (int j = 0; j < 13; j++) {
      LVCOLUMNW c = {0};
      c.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
      c.pszText = labels[j];
      c.cx = prefs.cols[j];
      c.fmt = j && j < 9 ? LVCFMT_RIGHT : LVCFMT_LEFT;
      ListView_InsertColumn(table, j, &c);
    }
    ListView_SetColumnOrderArray(table, 13, prefs.columnOrder);
    HMENU menu = CreateMenu(), p = CreatePopupMenu(), v = CreatePopupMenu();
    wchar_t *verbs[] = {L"&Inspect", L"Request &close...",
                        L"&Force termination...", L"&Below-normal priority...",
                        L"&Normal priority..."};
    for (int j = 0; j < 5; j++)
      AppendMenuW(p, MF_STRING, 20 + j, verbs[j]);
    AppendMenuW(v, 0, 30, L"500 ms");
    AppendMenuW(v, 0, 31, L"1 second");
    AppendMenuW(v, 0, 32, L"3 seconds");
    AppendMenuW(v, 0, 33, L"Appearance...");
    AppendMenuW(v, 0, 35, L"Chart &readings...\tCtrl+R");
    AppendMenuW(v, 0, 108, L"&Graphics\tCtrl+G");
    AppendMenuW(v, 0, 36, L"Find process\tCtrl+F");
    processMenu = p;
    AppendMenuW(p, 0, 34, L"Expand or collapse branch");
    for (int j = 1; j < 13; j++)
      AppendMenuW(v, prefs.cols[j] ? MF_CHECKED : MF_UNCHECKED, 40 + j,
                  labels[j]);
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)p, L"&Process");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)v, L"&View");
    SetMenu(w, menu);
    HWND tip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL,
                               WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, 0, 0, 0,
                               0, w, NULL, NULL, NULL);
    static wchar_t *help[] = {
        L"Dashboard and recent samples",
        L"Search and sort processes. Space folds a tree branch.",
        L"Hardware, storage and interface readings",
        L"Inspect Windows services",
        L"Manage user Run entries",
        L"Preview colors, images, typography and motion",
        L"Name workspaces and resize widgets",
        L"View the selected process snapshot",
        L"Filter by executable name or PID",
        L"Drag to swap cards or resize from a lower-right corner. Space opens "
        L"Layouts."};
    for (int i = 0; i < 10; i++) {
      TOOLINFOW tool = {sizeof tool};
      tool.hwnd = w;
      tool.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
      tool.uId = (UINT_PTR)(i < 8 ? nav[i] : i == 8 ? search : board);
      tool.lpszText = help[i];
      SendMessageW(tip, TTM_ADDTOOLW, 0, (LPARAM)&tool);
    }
    syncTheme(w);
    stop = CreateEventW(NULL, TRUE, FALSE, NULL);
    ready = CreateEventW(NULL, FALSE, TRUE, NULL);
    wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (!stop || !ready || !wake ||
        !(worker = CreateThread(NULL, 0, collect, w, 0, NULL)))
      return -1;
    return 0;
  }
  case WM_GETMINMAXINFO: {
    MINMAXINFO *mm = (void *)b;
    mm->ptMinTrackSize.x = scale(w, 840);
    mm->ptMinTrackSize.y = scale(w, 600);
    return 0;
  }
  case WM_SETTINGCHANGE:
  case WM_THEMECHANGED:
    if (board)
      syncTheme(w);
    break;
  case WM_DPICHANGED: {
    RECT *r = (void *)b;
    SetWindowPos(w, NULL, r->left, r->top, r->right - r->left,
                 r->bottom - r->top, SWP_NOZORDER);
    decorate(w);
    return 0;
  }
  case WM_SIZE:
    InterlockedExchange(&minimized, a == SIZE_MINIMIZED);
    if (a != SIZE_MINIMIZED)
      layout(w);
    return 0;
  case WM_ERASEBKGND: {
    RECT r;
    GetClientRect(w, &r);
    FillRect((HDC)a, &r,
             baseBrush ? baseBrush : GetSysColorBrush(COLOR_WINDOW));
    return 1;
  }
  case WM_PAINT: {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(w, &ps);
    RECT r;
    GetClientRect(w, &r);
    int x = display.v[RIGHT] ? r.right - scale(w, 166) : 0;
    int sz = scale(w, 34);
    DrawIconEx(dc, x + scale(w, 16), scale(w, 12),
               LoadIconW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(1)), sz, sz,
               0, NULL, DI_NORMAL);
    SelectObject(dc, boldFont);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color(ACCENT));
    TextOutW(dc, x + scale(w, 60), scale(w, 17), L"I R I S", 7);
    EndPaint(w, &ps);
    return 0;
  }
  case WM_DRAWITEM:
    if (a) {
      button((void *)b);
      return TRUE;
    }
    break;
  case WM_CTLCOLOREDIT:
  case WM_CTLCOLORSTATIC: {
    int header = (HWND)b == summary;
    SetTextColor((HDC)a, color(header ? ACCENT : TEXT));
    SetBkColor((HDC)a, color(header ? BACK : PANEL));
    return (LRESULT)(header ? baseBrush : panelBrush);
  }
  case WM_APP + 2:
    decorate(w);
    return 0;
  case WM_APP + 1: {
    Sample *s = buffers + a;
    float readings[] = {(float)s->cpu, (float)s->ram, (float)s->disk,
                        (float)s->net, (float)s->gpu, (float)s->n};
    updateDevices(s);
    record(&history, readings);
    refresh(s);
    if (page == 3)
      gpuText();
    if (!page || page == 3)
      InvalidateRect(board, NULL, FALSE);
    if (page == 2 && GetFocus() != report) {
      int line = (int)SendMessageW(report, EM_GETFIRSTVISIBLELINE, 0, 0);
      SetWindowTextW(report, s->report);
      SendMessageW(report, EM_LINESCROLL, 0, line);
    }
    SetEvent(ready);
    return 0;
  }
  case WM_CONTEXTMENU:
    if ((HWND)a == table) {
      POINT p;
      GetCursorPos(&p);
      TrackPopupMenu(processMenu, TPM_RIGHTBUTTON, p.x, p.y, 0, w, NULL);
      return 0;
    }
    break;
  case WM_NOTIFY: {
    NMHDR *h = (NMHDR *)b;
    if (h->hwndFrom != table)
      break;
    if (h->code == NM_CUSTOMDRAW) {
      NMLVCUSTOMDRAW *d = (void *)b;
      if (d->nmcd.dwDrawStage == CDDS_PREPAINT)
        return CDRF_NOTIFYITEMDRAW;
      if (d->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
        d->clrText = color(TEXT);
        d->clrTextBk = color(d->nmcd.dwItemSpec % 2 ? PANEL : BACK);
        return CDRF_NOTIFYSUBITEMDRAW;
      }
      if (d->nmcd.dwDrawStage == (CDDS_ITEMPREPAINT | CDDS_SUBITEM)) {
        if (d->iSubItem == 3 || d->iSubItem == 4)
          d->clrText = color(d->iSubItem == 3 ? CPU : RAM);
      }
      return CDRF_DODEFAULT;
    }
    if (h->code == LVN_KEYDOWN && prefs.tree &&
        ((NMLVKEYDOWN *)h)->wVKey == VK_SPACE) {
      fold(table);
      refresh(live);
    }
    if (h->code == LVN_GETDISPINFOW)
      cell(&((NMLVDISPINFOW *)b)->item);
    if (h->code == LVN_COLUMNCLICK) {
      int j = ((NMLISTVIEW *)b)->iSubItem;
      dir = j == col ? -dir : j ? -1 : 1;
      col = j;
      refresh(live);
    }
    if (h->code == NM_DBLCLK || h->code == NM_RETURN)
      action(w, 0);
    break;
  }
  case WM_COMMAND: {
    int id = LOWORD(a);
    if (id == 10 && HIWORD(a) == EN_CHANGE)
      refresh(live);
    if (id == 11) {
      InterlockedExchange(&paused, !paused);
      SetWindowTextW(pauseBtn, paused ? L"Resume" : L"Pause");
      SetEvent(wake);
    }
    if (id >= 20 && id < 25)
      action(w, id - 20);
    if (id >= 30 && id <= 32) {
      prefs.interval = display.interval = id == 30   ? 500
                                          : id == 31 ? 1000
                                                     : 3000;
      InterlockedExchange(&interval, prefs.interval);
      history.count = 0;
      memset(&traces, 0, sizeof traces);
      SetEvent(wake);
    }
    if (id == 33 || id == 105 || id == 106) {
      page = 0;
      layout(w);
      studio(w, id == 106);
    }
    if (id == 34 && prefs.tree) {
      fold(table);
      refresh(live);
    }
    if (id == 77) {
      prefs.tree = !prefs.tree;
      SetWindowTextW(treeBtn,
                     prefs.tree ? L"Tree view: on" : L"Tree view: off");
      refresh(live);
    }
    if (id == 35) {
      DialogBoxParamW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(260), w,
                      readings, 0);
      return 0;
    }
    if (id == 36) {
      page = 1;
      layout(w);
      SetFocus(search);
      SendMessageW(search, EM_SETSEL, 0, -1);
      return 0;
    }
    if (id == 78 && HIWORD(a) == CBN_SELCHANGE && live) {
      int sel = (int)SendMessageW(picker, CB_GETCURSEL, 0, 0);
      if (sel >= 0 && sel < live->graphics.count) {
        choice = sel;
        selectedLuid = live->graphics.device[sel].luid;
        gpuText();
        InvalidateRect(board, NULL, FALSE);
      }
    }
    if ((id >= 100 && id <= 102) || id == 108) {
      page = id == 108 ? 3 : id - 100;
      focusCard = 0;
      if (page == 3)
        gpuText();
      if (page == 2 && live)
        SetWindowTextW(report, live->report);
      layout(w);
      for (int i = 0; i < 9; i++)
        InvalidateRect(nav[i], NULL, TRUE);
    }
    if (id == 103 || id == 104)
      manage(w, id - 102);
    if (id == 107)
      action(w, 0);
    if (id > 40 && id < 53) {
      int j = id - 40, show = !ListView_GetColumnWidth(table, j);
      ListView_SetColumnWidth(table, j, show ? 100 : 0);
      CheckMenuItem(GetSubMenu(GetMenu(w), 1), id,
                    show ? MF_CHECKED : MF_UNCHECKED);
    }
    return 0;
  }
  case WM_CLOSE:
    saveWindow(w);
    DestroyWindow(w);
    return 0;
  case WM_DESTROY:
    if (table && IsWindow(table)) {
      HIMAGELIST prior = ListView_SetImageList(table, NULL, LVSIL_SMALL);
      if (prior)
        ImageList_Destroy(prior);
    }
    SetEvent(stop);
    WaitForSingleObject(worker, INFINITE);
    CloseHandle(worker);
    CloseHandle(stop);
    CloseHandle(ready);
    CloseHandle(wake);
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcW(w, m, a, b);
}
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show) {
  (void)prev;
  (void)cmd;
  INITCOMMONCONTROLSEX controls = {sizeof controls,
                                   ICC_LISTVIEW_CLASSES | ICC_BAR_CLASSES};
  InitCommonControlsEx(&controls);
  CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
  loadPrefs();
  interval = prefs.interval;
  WNDCLASSW wc = {0};
  wc.hInstance = inst;
  wc.lpszClassName = L"IrisBoard";
  wc.lpfnWndProc = chartProc;
  wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
  if (!RegisterClassW(&wc))
    return 1;
  wc.hInstance = inst;
  wc.lpszClassName = L"IrisMonitor";
  wc.lpfnWndProc = proc;
  wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
  wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
  wc.hbrBackground = NULL;
  if (!RegisterClassW(&wc))
    return 1;
  HWND w = CreateWindowW(
      wc.lpszClassName, L"Iris    /    See beneath the surface.",
      WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT,
      prefs.rect[2], prefs.rect[3], NULL, NULL, inst, NULL);
  if (!w)
    return 1;
  RECT target = {prefs.rect[0], prefs.rect[1], prefs.rect[0] + prefs.rect[2],
                 prefs.rect[1] + prefs.rect[3]};
  if ((prefs.rect[0] || prefs.rect[1]) &&
      MonitorFromRect(&target, MONITOR_DEFAULTTONULL))
    SetWindowPos(w, NULL, target.left, target.top, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER);
  ShowWindow(w, show);
  ACCEL shortcuts[] = {
      {FVIRTKEY | FCONTROL, 'R', 35},  {FVIRTKEY | FCONTROL, 'F', 36},
      {FVIRTKEY | FCONTROL, 'G', 108}, {FVIRTKEY | FCONTROL, '1', 100},
      {FVIRTKEY | FCONTROL, '2', 101}, {FVIRTKEY | FCONTROL, '3', 102}};
  HACCEL keys = CreateAcceleratorTableW(shortcuts, ARRAYSIZE(shortcuts));
  MSG msg;
  while (GetMessageW(&msg, NULL, 0, 0) > 0) {
    if ((!keys || !TranslateAcceleratorW(w, keys, &msg)) &&
        !IsDialogMessageW(w, &msg)) {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
  }
  if (keys)
    DestroyAcceleratorTable(keys);
  endAccess();
  DeleteObject(uiFont);
  DeleteObject(boldFont);
  DeleteObject(baseBrush);
  DeleteObject(panelBrush);
  CoUninitialize();
  return 0;
}
