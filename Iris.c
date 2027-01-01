#include "monitor.h"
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
static COLORREF accent = RGB(187, 163, 255), bg = RGB(22, 21, 29);
static wchar_t *labels[] = {L"Process",   L"PID",     L"Parent",
                            L"CPU %",     L"RAM MiB", L"Private MiB",
                            L"I/O KiB/s", L"Threads", L"Handles"};
static DWORD WINAPI collect(void *arg) {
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
            (DWORD)InterlockedCompareExchange(&interval, 0, 0)) == 0)
      break;
  }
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
                   L"IRIS      /      CPU   %ls        Memory   %.0f%%        "
                   L"Available   %.2f GiB        Processes   %d / %d",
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
  if (!j)
    StringCchCopyW(out, len, r->name);
  else if (j > 0 && j < 9)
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
    pauseBtn =
        CreateWindowW(L"BUTTON", L"Pause", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                      296, 55, 100, 28, w, (HMENU)11, NULL, NULL);
    table = CreateWindowW(WC_LISTVIEWW, L"Processes",
                          WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT |
                              LVS_OWNERDATA | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                          0, 95, 900, 420, w, (HMENU)12, NULL, NULL);
    if (!table || !search || !summary || !pauseBtn)
      return -1;
    ListView_SetExtendedListViewStyle(table, LVS_EX_FULLROWSELECT |
                                                 LVS_EX_DOUBLEBUFFER |
                                                 LVS_EX_HEADERDRAGDROP);
    ListView_SetBkColor(table, bg);
    ListView_SetTextBkColor(table, bg);
    ListView_SetTextColor(table, RGB(232, 230, 241));
    for (int j = 0; j < 9; j++) {
      LVCOLUMNW c = {0};
      c.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
      c.pszText = labels[j];
      c.cx = j ? 100 : 240;
      c.fmt = j ? LVCFMT_RIGHT : LVCFMT_LEFT;
      ListView_InsertColumn(table, j, &c);
    }
    HMENU menu = CreateMenu(), p = CreatePopupMenu(), v = CreatePopupMenu();
    wchar_t *verbs[] = {L"&Inspect", L"Request &close...",
                        L"&Force termination...", L"&Below-normal priority...",
                        L"&Normal priority..."};
    for (int j = 0; j < 5; j++)
      AppendMenuW(p, MF_STRING, 20 + j, verbs[j]);
    AppendMenuW(v, 0, 30, L"500 ms");
    AppendMenuW(v, 0, 31, L"1 second");
    AppendMenuW(v, 0, 32, L"3 seconds");
    AppendMenuW(v, 0, 33, L"Accent color...");
    for (int j = 1; j < 9; j++)
      AppendMenuW(v, MF_CHECKED, 40 + j, labels[j]);
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)p, L"&Process");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)v, L"&View");
    SetMenu(w, menu);
    stop = CreateEventW(NULL, TRUE, FALSE, NULL);
    ready = CreateEventW(NULL, FALSE, TRUE, NULL);
    wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (!stop || !ready || !wake ||
        !(worker = CreateThread(NULL, 0, collect, w, 0, NULL)))
      return -1;
    return 0;
  }
  case WM_SIZE:
    MoveWindow(table, 0, 96, LOWORD(b), HIWORD(b) > 96 ? HIWORD(b) - 96 : 0,
               TRUE);
    MoveWindow(summary, 16, 18, LOWORD(b) - 20, 30, TRUE);
    return 0;
  case WM_CTLCOLORSTATIC:
    SetTextColor((HDC)a, accent);
    SetBkColor((HDC)a, bg);
    return (LRESULT)GetClassLongPtrW(w, GCLP_HBRBACKGROUND);
  case WM_APP + 1:
    refresh(&buffers[a]);
    SetEvent(ready);
    return 0;
  case WM_NOTIFY: {
    NMHDR *h = (NMHDR *)b;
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
      InterlockedExchange(&interval, id == 30 ? 500 : id == 31 ? 1000 : 3000);
      SetEvent(wake);
    }
    if (id == 33) {
      static COLORREF custom[16];
      CHOOSECOLORW c = {sizeof c};
      c.hwndOwner = w;
      c.lpCustColors = custom;
      c.rgbResult = accent;
      c.Flags = CC_RGBINIT | CC_FULLOPEN;
      if (ChooseColorW(&c)) {
        accent = c.rgbResult;
        InvalidateRect(summary, NULL, TRUE);
      }
    }
    if (id > 40 && id < 49) {
      int j = id - 40, show = !ListView_GetColumnWidth(table, j);
      ListView_SetColumnWidth(table, j, show ? 100 : 0);
      CheckMenuItem(GetSubMenu(GetMenu(w), 1), id,
                    show ? MF_CHECKED : MF_UNCHECKED);
    }
    return 0;
  }
  case WM_DESTROY:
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
  INITCOMMONCONTROLSEX controls = {sizeof controls, ICC_LISTVIEW_CLASSES};
  InitCommonControlsEx(&controls);
  WNDCLASSW wc = {0};
  wc.hInstance = inst;
  wc.lpszClassName = L"IrisMonitor";
  wc.lpfnWndProc = proc;
  wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
  wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
  wc.hbrBackground = CreateSolidBrush(bg);
  if (!RegisterClassW(&wc))
    return 1;
  HWND w =
      CreateWindowW(wc.lpszClassName, L"Iris    /    See beneath the surface.",
                    WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1100,
                    720, NULL, NULL, inst, NULL);
  if (!w)
    return 1;
  ShowWindow(w, show);
  MSG msg;
  while (GetMessageW(&msg, NULL, 0, 0) > 0) {
    if (!IsDialogMessageW(w, &msg)) {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
  }
  return 0;
}
