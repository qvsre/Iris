// clang-format off
#include <winsock2.h>
#include <ws2tcpip.h>
// clang-format on
#include "monitor.h"
#include "visual.h"
#include <commctrl.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <psapi.h>
#include <softpub.h>
#include <stdlib.h>
#include <wbemidl.h>
#include <strsafe.h>
#include <wincrypt.h>
#include <windows.h>
#include <winioctl.h>
#include <wintrust.h>
static PDH_HQUERY query;
static PDH_HCOUNTER counters[9];
static const wchar_t *paths[] = {
    L"\\PhysicalDisk(_Total)\\Disk Read Bytes/sec",
    L"\\PhysicalDisk(_Total)\\Disk Write Bytes/sec",
    L"\\PhysicalDisk(_Total)\\% Idle Time",
    L"\\Processor Information(*)\\% Processor Time",
    L"\\GPU Engine(*)\\Utilization Percentage",
    L"\\Paging File(_Total)\\% Usage",
    L"\\Processor Information(_Total)\\Processor Frequency",
    L"\\GPU Adapter Memory(*)\\Dedicated Usage",
    L"\\GPU Adapter Memory(*)\\Shared Usage"};
static MIB_IF_TABLE2 *previous;
static ULONGLONG stamp;
void closeTelemetry(void) {
  if (query)
    PdhCloseQuery(query);
  if (previous)
    FreeMibTable(previous);
}
static double counter(int i) {
  PDH_FMT_COUNTERVALUE v;
  if (!counters[i] ||
      PdhGetFormattedCounterValue(counters[i], PDH_FMT_DOUBLE, NULL, &v) ||
      v.CStatus > 1)
    return -1;
  return v.doubleValue;
}
static void append(wchar_t *out, size_t cap, const wchar_t *fmt, ...) {
  size_t used = wcslen(out);
  if (used + 1 >= cap)
    return;
  va_list ap;
  va_start(ap, fmt);
  StringCchVPrintfW(out + used, cap - used, fmt, ap);
  va_end(ap);
}
#define INFO(...) append(s->report, 32768, __VA_ARGS__)
static void engines(Sample *s, int id) {
  DWORD size = 0, n = 0;
  if (!counters[id] ||
      PdhGetFormattedCounterArrayW(counters[id], PDH_FMT_DOUBLE, &size, &n,
                                   NULL) != PDH_MORE_DATA ||
      !size || size > 8388608)
    return;
  PDH_FMT_COUNTERVALUE_ITEM_W *items = malloc(size);
  if (!items)
    return;
  if (!PdhGetFormattedCounterArrayW(counters[id], PDH_FMT_DOUBLE, &size, &n,
                                    items)) {
    int shown = 0;
    for (DWORD i = 0; i < n; i++) {
      if (items[i].FmtValue.CStatus > 1)
        continue;
      double value = items[i].FmtValue.doubleValue;
      if (id != 3)
        gpuCounter(&s->graphics, items[i].szName, id, value);
      if (id >= 7) {
        if (shown++ < 16)
          INFO(L"%ls    %ls %.1f MiB\r\n", items[i].szName,
               id == 7 ? L"Dedicated in use" : L"Shared in use",
               value / 1048576.);
      } else if (id == 3) {
        if (!wcsstr(items[i].szName, L"_Total")) {
          INFO(L"%ls   %.0f%%       ", items[i].szName, value);
          if (++shown % 5 == 0)
            INFO(L"\r\n");
        }
      } else {
        const wchar_t *name = items[i].szName;
        if (!wcsncmp(name, L"pid_", 4)) {
          wchar_t *end = NULL;
          unsigned long pid = wcstoul(name + 4, &end, 10);
          if (pid && end && *end == L'_')
            for (int j = 0; j < s->n; j++)
              if (s->rows[j].pid == pid) {
                if (value > s->rows[j].gpu)
                  s->rows[j].gpu = value;
                break;
              }
        }
        if (value > s->gpu)
          s->gpu = value;
        if (value > .05 && shown++ < 40)
          INFO(L"%ls    %.1f%%\r\n", items[i].szName, value);
      }
    }
  }
  free(items);
}
static void network(Sample *s) {
  MIB_IF_TABLE2 *t = NULL;
  if (GetIfTable2(&t) != NO_ERROR) {
    INFO(L"Interface statistics unavailable.\r\n");
    return;
  }
  ULONGLONG now = GetTickCount64();
  double sum = 0;
  int measured = 0;
  for (ULONG i = 0; i < t->NumEntries; i++) {
    MIB_IF_ROW2 *r = t->Table + i;
    if (r->Type == IF_TYPE_SOFTWARE_LOOPBACK)
      continue;
    INFO(L"%ls   /   %ls   /   RX %.2f GiB   TX %.2f GiB", r->Alias,
         r->OperStatus == IfOperStatusUp ? L"Up" : L"Offline",
         r->InOctets / 1073741824., r->OutOctets / 1073741824.);
    if (previous && r->OperStatus == IfOperStatusUp)
      for (ULONG j = 0; j < previous->NumEntries; j++) {
        MIB_IF_ROW2 *old = previous->Table + j;
        if (old->InterfaceLuid.Value != r->InterfaceLuid.Value)
          continue;
        double down = delta(r->InOctets, old->InOctets, now - stamp,
                            1000. / 1048576),
               up = delta(r->OutOctets, old->OutOctets, now - stamp,
                          1000. / 1048576);
        if (down >= 0 && up >= 0) {
          INFO(L"    Down %.3f    Up %.3f MiB/s", down, up);
          if (r->InterfaceAndOperStatusFlags.HardwareInterface) {
            sum += down + up;
            measured++;
          }
        }
        break;
      }
    INFO(L"\r\n");
  }
  if (measured)
    s->net = sum;
  if (previous)
    FreeMibTable(previous);
  previous = t;
  stamp = now;
}
static DWORD regnum(const wchar_t *key, const wchar_t *name) {
  DWORD v = 0, size = 4;
  RegGetValueW(HKEY_LOCAL_MACHINE, key, name, RRF_RT_REG_DWORD, NULL, &v,
               &size);
  return v;
}
static void inventory(wchar_t *out, size_t cap) {
  wchar_t model[256] = L"Unavailable", build[48] = L"Unknown",
          pc[128] = L"Unknown";
  DWORD len = sizeof model;
  RegGetValueW(HKEY_LOCAL_MACHINE,
               L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
               L"ProcessorNameString", RRF_RT_REG_SZ, NULL, model, &len);
  len = sizeof build;
  RegGetValueW(HKEY_LOCAL_MACHINE,
               L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
               L"CurrentBuildNumber", RRF_RT_REG_SZ, NULL, build, &len);
  len = sizeof pc;
  RegGetValueW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\BIOS",
               L"SystemProductName", RRF_RT_REG_SZ, NULL, pc, &len);
  DWORD bytes = 0, cores = 0;
  GetLogicalProcessorInformationEx(RelationProcessorCore, NULL, &bytes);
  BYTE *mem = malloc(bytes);
  if (mem && GetLogicalProcessorInformationEx(RelationProcessorCore,
                                              (void *)mem, &bytes)) {
    for (DWORD pos = 0; pos < bytes;) {
      PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX e = (void *)(mem + pos);
      if (!e->Size)
        break;
      cores++;
      pos += e->Size;
    }
  }
  free(mem);
  SYSTEM_INFO sys;
  GetNativeSystemInfo(&sys);
  append(out, cap,
         L"%ls    /    Windows build %ls.%lu    /    %ls\r\n%ls    /    %lu "
         L"cores    /    %lu logical processors\r\n",
         pc, build,
         regnum(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"UBR"),
         sys.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_ARM64 ? L"ARM64"
                                                                    : L"x64",
         model, cores, GetActiveProcessorCount(ALL_PROCESSOR_GROUPS));
  videoInfo(out, cap);
  for (int i = 0; i < 32; i++) {
    wchar_t path[64];
    StringCchPrintfW(path, 64, L"\\\\.\\PhysicalDrive%d", i);
    HANDLE h = CreateFileW(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                           OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE)
      continue;
    STORAGE_PROPERTY_QUERY q = {
        StorageDeviceProperty, PropertyStandardQuery, {0}};
    BYTE data[4096] = {0};
    DWORD actual = 0;
    if (DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, data,
                        sizeof data - 1, &actual, NULL)) {
      STORAGE_DEVICE_DESCRIPTOR *desc = (void *)data;
      DWORD off = desc->ProductIdOffset;
      append(out, cap, L"Disk %d    %hs\r\n", i,
             off && off < actual ? (char *)data + off : "Model unavailable");
    }
    CloseHandle(h);
  }
}
void telemetry(Sample *s) {
  static wchar_t hardware[4096];
  s->gpu = s->disk = s->net = -1;
  pollAdapters(&s->graphics);
  s->report[0] = 0;
  if (!*hardware)
    inventory(hardware, 4096);
  if (!query && !PdhOpenQueryW(NULL, 0, &query))
    for (int i = 0; i < 9; i++)
      PdhAddEnglishCounterW(query, paths[i], 0, &counters[i]);
  int good = query && !PdhCollectQueryData(query);
  ULONGLONG secs = GetTickCount64() / 1000;
  INFO(L"SYSTEM    /    Uptime %llu h %llu min\r\n%ls", secs / 3600,
       secs / 60 % 60, hardware);
  SYSTEM_POWER_STATUS power;
  if (GetSystemPowerStatus(&power) && power.BatteryLifePercent <= 100)
    INFO(L"Battery   %u%%\r\n", power.BatteryLifePercent);
  INFO(L"\r\nMEMORY    /    %.2f GiB used    %.2f GiB available    %.2f GiB "
       L"total\r\n",
       (s->totalRam - s->free) / 1073741824., s->free / 1073741824.,
       s->totalRam / 1073741824.);
  PERFORMANCE_INFORMATION pi = {sizeof pi};
  if (GetPerformanceInfo(&pi, sizeof pi))
    INFO(L"Committed %.2f GiB    Limit %.2f GiB\r\n",
         pi.CommitTotal * pi.PageSize / 1073741824.,
         pi.CommitLimit * pi.PageSize / 1073741824.);
  if (good && counter(5) >= 0)
    INFO(L"Page file %.1f%%\r\n", counter(5));
  INFO(L"\r\nSTORAGE\r\n");
  double read = good ? counter(0) : -1, write = good ? counter(1) : -1;
  if (read >= 0 && write >= 0) {
    s->disk = (read + write) / 1048576.;
    INFO(L"Read %.2f MiB/s    Write %.2f MiB/s", read / 1048576.,
         write / 1048576.);
    double idle = counter(2);
    if (idle >= 0)
      INFO(L"    Active %.1f%%", 100 - idle);
    INFO(L"\r\n");
  } else
    INFO(L"Waiting for physical disk counters.\r\n");
  DWORD mask = GetLogicalDrives();
  for (int i = 0; i < 26; i++)
    if (mask & (1u << i)) {
      wchar_t drive[] = {L'A' + i, L':', L'\\', 0};
      ULARGE_INTEGER total, avail;
      if (GetDriveTypeW(drive) == DRIVE_FIXED &&
          GetDiskFreeSpaceExW(drive, NULL, &total, &avail))
        INFO(L"%ls    %.1f GiB used    %.1f GiB free    %.1f GiB total\r\n",
             drive, (total.QuadPart - avail.QuadPart) / 1073741824.,
             avail.QuadPart / 1073741824., total.QuadPart / 1073741824.);
    }
  INFO(L"\r\nNETWORK    /    Dashboard totals hardware interfaces\r\n");
  network(s);
  INFO(L"\r\nPROCESSOR    /    Logical utilization\r\n");
  if (good && counter(6) >= 0)
    INFO(L"%.0f MHz\r\n", counter(6));
  if (good)
    engines(s, 3);
  INFO(L"\r\n\r\nGRAPHICS    /    Active process engines\r\n");
  if (good) {
    engines(s, 4);
    engines(s, 7);
    engines(s, 8);
  }
  if (s->gpu < 0)
    INFO(L"No GPU counters reported by the driver.\r\n");
  for (int i = 0; i < s->graphics.count; i++) {
    const Adapter *a = s->graphics.device + i;
    if (a->value[0] > s->gpu)
      s->gpu = a->value[0];
    INFO(L"GPU %d    %ls    ", i, a->name);
    if (a->value[1] >= 0)
      INFO(L"%.1f \x00b0"
           "C\r\n",
           a->value[1]);
    else
      INFO(L"Temperature unavailable from driver.\r\n");
  }
  if (!s->graphics.count)
    INFO(L"No hardware graphics adapter reported by DXGI.\r\n");
}
typedef struct {
  wchar_t name[260], line[600], info[2048];
  DWORD state, type, bytes;
} Entry;
typedef struct {
  int mode, n;
  Entry *items;
  const wchar_t *details;
} Manager;
static const wchar_t *keys[] = {
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
    L"Software\\Dolores\\Iris\\DisabledStartup"};
static void entries(Manager *m) {
  m->n = 0;
  if (m->mode == 1) {
    SC_HANDLE scm = OpenSCManagerW(NULL, NULL, SC_MANAGER_ENUMERATE_SERVICE);
    if (!scm)
      return;
    DWORD bytes = 0, n = 0, resume = 0;
    BYTE *buf = malloc(262144);
    if (buf && EnumServicesStatusExW(scm, SC_ENUM_PROCESS_INFO, SERVICE_WIN32,
                                     SERVICE_STATE_ALL, buf, 262144, &bytes, &n,
                                     &resume, NULL)) {
      ENUM_SERVICE_STATUS_PROCESSW *rows = (void *)buf;
      for (DWORD i = 0; i < n && m->n < 2048; i++) {
        Entry *e = m->items + m->n++;
        StringCchCopyW(e->name, 260, rows[i].lpServiceName);
        e->state = rows[i].ServiceStatusProcess.dwCurrentState;
        StringCchPrintfW(e->line, 600, L"%-12ls   %ls    /    %ls",
                         e->state == SERVICE_RUNNING   ? L"Running"
                         : e->state == SERVICE_STOPPED ? L"Stopped"
                                                       : L"Other",
                         rows[i].lpDisplayName, e->name);
      }
    }
    free(buf);
    CloseServiceHandle(scm);
  } else
    for (int group = 0; group < 2; group++) {
      HKEY key;
      if (RegOpenKeyExW(HKEY_CURRENT_USER, keys[group], 0, KEY_QUERY_VALUE,
                        &key))
        continue;
      for (DWORD i = 0; m->n < 2048; i++) {
        Entry *e = m->items + m->n;
        DWORD n = 260;
        e->bytes = sizeof e->info;
        LONG status = RegEnumValueW(key, i, e->name, &n, NULL, &e->type,
                                    (BYTE *)e->info, &e->bytes);
        if (status == ERROR_NO_MORE_ITEMS)
          break;
        if (status == ERROR_MORE_DATA)
          continue;
        if (status)
          break;
        if (!n || (e->type != REG_SZ && e->type != REG_EXPAND_SZ) ||
            e->bytes < 4 || e->bytes % 2 || e->info[e->bytes / 2 - 1] ||
            e->bytes != (wcslen(e->info) + 1) * 2)
          continue;
        e->state = group;
        StringCchPrintfW(e->line, 600, L"%ls      %ls",
                         group ? L"Disabled by Iris" : L"Run entry", e->name);
        m->n++;
      }
      RegCloseKey(key);
    }
}
static int toggle(Entry *e) {
  HKEY src = NULL, dst = NULL;
  int ok = 0;
  wchar_t check[2048];
  DWORD n = sizeof check, type = 0;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, keys[e->state], 0,
                    KEY_QUERY_VALUE | KEY_SET_VALUE, &src) ||
      RegCreateKeyExW(HKEY_CURRENT_USER, keys[1 - e->state], 0, NULL, 0,
                      KEY_QUERY_VALUE | KEY_SET_VALUE, NULL, &dst, NULL))
    goto done;
  if (RegQueryValueExW(src, e->name, NULL, &type, (BYTE *)check, &n) ||
      type != e->type || n != e->bytes || memcmp(check, e->info, n) ||
      RegQueryValueExW(dst, e->name, NULL, NULL, NULL, NULL) !=
          ERROR_FILE_NOT_FOUND)
    goto done;
  if (!RegSetValueExW(dst, e->name, 0, type, (BYTE *)check, n))
    ok = !RegDeleteValueW(src, e->name);
done:
  if (src)
    RegCloseKey(src);
  if (dst)
    RegCloseKey(dst);
  return ok;
}
static SC_HANDLE service(Entry *e, DWORD access) {
  SC_HANDLE scm = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT);
  if (!scm)
    return NULL;
  SC_HANDLE h = OpenServiceW(scm, e->name, access);
  CloseServiceHandle(scm);
  return h;
}
static INT_PTR CALLBACK manager(HWND d, UINT msg, WPARAM a, LPARAM b) {
  Manager *m = (Manager *)GetWindowLongPtrW(d, DWLP_USER);
  HWND list = GetDlgItem(d, 242);
  if (msg == WM_INITDIALOG) {
    m = (Manager *)b;
    SetWindowLongPtrW(d, DWLP_USER, b);
    SetWindowTextW(d, m->mode == 1   ? L"Iris   /   Windows services"
                      : m->mode == 2 ? L"Iris   /   Startup applications"
                                     : L"Iris   /   Process inspector");
    if (!m->mode) {
      ShowWindow(list, SW_HIDE);
      ShowWindow(GetDlgItem(d, 244), SW_HIDE);
      ShowWindow(GetDlgItem(d, 245), SW_HIDE);
      RECT r;
      GetClientRect(d, &r);
      MoveWindow(GetDlgItem(d, 243), 16, 40, r.right - 32, r.bottom - 104,
                 TRUE);
      SetDlgItemTextW(d, 241, L"Selected process snapshot");
      SetDlgItemTextW(d, 243, m->details);
      return TRUE;
    }
    if (m->mode == 2) {
      SetDlgItemTextW(d, 241,
                      L"Current user Run entries. Windows may apply additional "
                      L"startup policies.");
      SetDlgItemTextW(d, 244, L"Restore entry...");
      SetDlgItemTextW(d, 245, L"Disable entry...");
    }
  } else if (msg == WM_CLOSE) {
    EndDialog(d, 0);
    return TRUE;
  } else if (msg == WM_COMMAND && m) {
    int id = LOWORD(a);
    if (id == IDCANCEL || id == IDOK) {
      EndDialog(d, 0);
      return TRUE;
    }
    int i = (int)SendMessageW(list, LB_GETCURSEL, 0, 0);
    if (i < 0 || i >= m->n)
      return FALSE;
    Entry *e = m->items + i;
    if (id == 242 && HIWORD(a) == LBN_SELCHANGE) {
      if (m->mode == 1) {
        SC_HANDLE h = service(e, SERVICE_QUERY_CONFIG);
        BYTE cfg[8192];
        DWORD need = 0;
        QUERY_SERVICE_CONFIGW *c = (void *)cfg;
        StringCchCopyW(e->info, 2048, L"Configuration unavailable");
        if (h && QueryServiceConfigW(h, c, sizeof cfg, &need))
          StringCchPrintfW(
              e->info, 2048, L"%ls   /   %ls   /   %ls\r\n%ls", e->name,
              c->dwStartType == SERVICE_AUTO_START ? L"Automatic"
              : c->dwStartType == SERVICE_DISABLED ? L"Disabled"
                                                   : L"Manual or system",
              c->lpServiceStartName ? c->lpServiceStartName : L"",
              c->lpBinaryPathName);
        if (h)
          CloseServiceHandle(h);
      }
      SetDlgItemTextW(d, 243, e->info);
      EnableWindow(GetDlgItem(d, 244),
                   m->mode == 1 ? e->state == SERVICE_STOPPED : e->state == 1);
      EnableWindow(GetDlgItem(d, 245),
                   m->mode == 1 ? e->state == SERVICE_RUNNING : e->state == 0);
      return TRUE;
    }
    if (id != 244 && id != 245)
      return FALSE;
    wchar_t prompt[3000];
    StringCchPrintfW(prompt, 3000,
                     L"%ls %ls?\r\n%ls\r\n\r\nThis can affect running "
                     L"applications or your next sign-in.",
                     m->mode == 1 ? (id == 244 ? L"Start" : L"Stop")
                                  : (id == 244 ? L"Restore" : L"Disable"),
                     e->name, e->info);
    if (MessageBoxW(d, prompt, L"Iris",
                    MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES)
      return TRUE;
    int ok = 0;
    if (m->mode == 1) {
      SERVICE_STATUS status;
      SC_HANDLE h = service(e, id == 244 ? SERVICE_START : SERVICE_STOP);
      if (h) {
        ok = id == 244 ? StartServiceW(h, 0, NULL)
                       : ControlService(h, SERVICE_CONTROL_STOP, &status);
        CloseServiceHandle(h);
      }
    } else if ((id == 244) == (e->state == 1))
      ok = toggle(e);
    MessageBoxW(
        d,
        ok ? L"Request accepted. Service transitions can take several seconds."
           : L"Operation unavailable. Check permissions and conflicting "
             L"entries.",
        L"Iris", MB_OK);
  } else
    return FALSE;
  entries(m);
  SendMessageW(list, LB_RESETCONTENT, 0, 0);
  for (int i = 0; i < m->n; i++)
    SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)m->items[i].line);
  EnableWindow(GetDlgItem(d, 244), FALSE);
  EnableWindow(GetDlgItem(d, 245), FALSE);
  SetDlgItemTextW(d, 243,
                  m->n ? L"Select a row to inspect it."
                       : L"No accessible entries.");
  return TRUE;
}
void manage(HWND w, int mode) {
  Manager m = {mode, 0, calloc(2048, sizeof(Entry)), NULL};
  if (m.items) {
    DialogBoxParamW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(240), w, manager,
                    (LPARAM)&m);
    free(m.items);
  }
}
// Query only the selected local process. The original handle pins its identity;
// discard the answer if it exited before WMI returned. Never log arguments.
static void processArguments(HANDLE process, DWORD pid, wchar_t *text) {
  IWbemLocator *locator = NULL;
  IWbemServices *services = NULL;
  IWbemClassObject *item = NULL;
  BSTR ns = SysAllocString(L"ROOT\\CIMV2");
  wchar_t object[80];
  StringCchPrintfW(object, 80, L"Win32_Process.Handle=\"%lu\"", pid);
  BSTR name = SysAllocString(object);
  VARIANT v;
  VariantInit(&v);
  int available = 0;
  if (ns && name &&
      SUCCEEDED(CoCreateInstance(&CLSID_WbemLocator, NULL, CLSCTX_INPROC_SERVER,
                                 &IID_IWbemLocator, (void **)&locator)) &&
      SUCCEEDED(locator->lpVtbl->ConnectServer(locator, ns, NULL, NULL, NULL,
                                               WBEM_FLAG_CONNECT_USE_MAX_WAIT,
                                               NULL, NULL, &services)) &&
      SUCCEEDED(
          CoSetProxyBlanket((IUnknown *)services, RPC_C_AUTHN_WINNT,
                            RPC_C_AUTHZ_NONE, NULL, RPC_C_AUTHN_LEVEL_CALL,
                            RPC_C_IMP_LEVEL_IMPERSONATE, NULL, EOAC_NONE)) &&
      SUCCEEDED(
          services->lpVtbl->GetObject(services, name, 0, NULL, &item, NULL)) &&
      item &&
      SUCCEEDED(item->lpVtbl->Get(item, L"CommandLine", 0, &v, NULL, NULL)) &&
      v.vt == VT_BSTR && v.bstrVal &&
      WaitForSingleObject(process, 0) == WAIT_TIMEOUT) {
    append(text, 49152,
           L"\r\nCommand line (may contain private arguments)\r\n%ls\r\n",
           v.bstrVal);
    available = 1;
  }
  if (!available)
    append(text, 49152, L"\r\nCommand line unavailable for this process.\r\n");
  VariantClear(&v);
  SysFreeString(name);
  SysFreeString(ns);
  if (item)
    item->lpVtbl->Release(item);
  if (services)
    services->lpVtbl->Release(services);
  if (locator)
    locator->lpVtbl->Release(locator);
}

void details(HWND w, HANDLE h, const Row *r, const wchar_t *path) {
  wchar_t *text = calloc(49152, sizeof(wchar_t));
  if (!text)
    return;
  FILETIME b, e, k, u, local;
  SYSTEMTIME st = {0};
  GetProcessTimes(h, &b, &e, &k, &u);
  FileTimeToLocalFileTime(&b, &local);
  FileTimeToSystemTime(&local, &st);
  FILETIME now;
  GetSystemTimeAsFileTime(&now);
  ULONGLONG stampNow =
      ((ULONGLONG)now.dwHighDateTime << 32) | now.dwLowDateTime;
  append(text, 49152,
         L"%ls     /     PID %u     /     Parent %u\r\n%ls\r\n\r\n%ls    "
         L"%ls\r\nStarted %04d-%02d-%02d %02d:%02d:%02d    Runtime %llu "
         L"s\r\nThreads %u    Handles %u    Priority class 0x%lx\r\n",
         r->name, r->pid, r->parent, path,
         *r->user ? r->user : L"Account unavailable", r->arch, st.wYear,
         st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
         stampNow > r->born ? (stampNow - r->born) / 10000000 : 0, r->threads,
         r->handles, GetPriorityClass(h));
  if (r->ram)
    append(text, 49152, L"Working set %.1f MiB    Private %.1f MiB\r\n",
           r->ram / 1048576., r->priv / 1048576.);
  if (r->gpu >= 0)
    append(text, 49152, L"Busiest GPU engine %.1f%%\r\n", r->gpu);
  if (r->rate >= 0)
    append(text, 49152, L"I/O %.1f KiB/s\r\n", r->rate);
  append(text, 49152, L"Recent CPU (%%): ");
  for (int i = 0; i < r->samples; i++)
    append(text, 49152, L"%.1f  ", r->recent[i]);
  append(text, 49152, L"\r\n\r\n");
  if (path[1] == L':' &&
      GetDriveTypeW((wchar_t[]){path[0], L':', L'\\', 0}) == DRIVE_FIXED) {
    WINTRUST_FILE_INFO file = {sizeof file};
    file.pcwszFilePath = path;
    GUID policy = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    WINTRUST_DATA trust = {sizeof trust};
    trust.dwUIChoice = WTD_UI_NONE;
    trust.fdwRevocationChecks = WTD_REVOKE_NONE;
    trust.dwUnionChoice = WTD_CHOICE_FILE;
    trust.pFile = &file;
    trust.dwStateAction = WTD_STATEACTION_VERIFY;
    trust.dwProvFlags = WTD_CACHE_ONLY_URL_RETRIEVAL;
    LONG result = WinVerifyTrust(NULL, &policy, &trust);
    append(text, 49152, L"Offline file signature: %ls\r\n",
           !result ? L"Trusted (no online revocation check)"
           : result == TRUST_E_NOSIGNATURE ? L"No embedded signature found"
           : result == TRUST_E_BAD_DIGEST ? L"Invalid file digest"
                                          : L"Trust unavailable or unverified");
    CRYPT_PROVIDER_DATA *provider =
        WTHelperProvDataFromStateData(trust.hWVTStateData);
    CRYPT_PROVIDER_SGNR *signer =
        provider ? WTHelperGetProvSignerFromChain(provider, 0, FALSE, 0) : NULL;
    if (signer && signer->csCertChain && signer->pasCertChain->pCert) {
      wchar_t name[512];
      if (CertGetNameStringW(signer->pasCertChain->pCert,
                             CERT_NAME_SIMPLE_DISPLAY_TYPE, 0, NULL, name,
                             512) > 1)
        append(text, 49152, L"Signer: %ls\r\n", name);
    }
    trust.dwStateAction = WTD_STATEACTION_CLOSE;
    WinVerifyTrust(NULL, &policy, &trust);
  }
  processArguments(h, r->pid, text);
  Manager m = {0, 0, NULL, text};
  DialogBoxParamW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(240), w, manager,
                  (LPARAM)&m);
  free(text);
}
