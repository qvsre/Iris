#include "monitor.h"
#include <psapi.h>
#include <strsafe.h>
#include <tlhelp32.h>
static void identity(HANDLE h, Row *r) {
  USHORT process = 0, native = 0;
  if (IsWow64Process2(h, &process, &native)) {
    USHORT a = process ? process : native;
    StringCchCopyW(r->arch, 16,
                   a == IMAGE_FILE_MACHINE_AMD64   ? L"x64"
                   : a == IMAGE_FILE_MACHINE_I386  ? L"x86"
                   : a == IMAGE_FILE_MACHINE_ARM64 ? L"ARM64"
                                                   : L"Other");
  }
  HANDLE token;
  if (OpenProcessToken(h, TOKEN_QUERY, &token)) {
    DWORD len = 0;
    BYTE buffer[512];
    if (GetTokenInformation(token, TokenUser, buffer, sizeof buffer, &len)) {
      wchar_t domain[256];
      DWORD n = 96, d = 256;
      SID_NAME_USE use;
      if (!LookupAccountSidW(NULL, ((TOKEN_USER *)buffer)->User.Sid, r->user,
                             &n, domain, &d, &use))
        r->user[0] = 0;
    }
    CloseHandle(token);
  }
}
static uint64_t ticks(FILETIME f) {
  return ((uint64_t)f.dwHighDateTime << 32) | f.dwLowDateTime;
}
static int times(HANDLE h, Row *r) {
  FILETIME b, e, k, u;
  if (!GetProcessTimes(h, &b, &e, &k, &u))
    return 0;
  r->born = ticks(b);
  r->time = ticks(k) + ticks(u);
  return 1;
}
int sample(Sample *s, const Sample *p) {
  FILETIME i, k, u;
  MEMORYSTATUSEX m = {sizeof m};
  if (!GetSystemTimes(&i, &k, &u) || !GlobalMemoryStatusEx(&m))
    return 0;
  s->idle = ticks(i);
  s->total = ticks(k) + ticks(u);
  s->tick = GetTickCount64();
  s->ram = m.dwMemoryLoad;
  s->free = m.ullAvailPhys;
  s->totalRam = m.ullTotalPhys;
  uint64_t dt = s->total - p->total;
  s->cpu = p->total && dt && s->idle - p->idle <= dt
               ? 100 - delta(s->idle, p->idle, dt, 100)
               : -1;
  HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (list == INVALID_HANDLE_VALUE)
    return 0;
  PROCESSENTRY32W e = {sizeof e};
  s->n = 0;
  if (Process32FirstW(list, &e))
    do {
      Row *r = &s->rows[s->n++];
      *r = (Row){0};
      r->pid = e.th32ProcessID;
      r->parent = e.th32ParentProcessID;
      r->threads = e.cntThreads;
      r->gpu = r->cpu = r->rate = -1;
      StringCchCopyW(r->name, 260, e.szExeFile);
      HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, r->pid);
      if (!h)
        continue;
      PROCESS_MEMORY_COUNTERS_EX mem = {0};
      IO_COUNTERS io;
      if (times(h, r)) {

        DWORD count;
        if (GetProcessHandleCount(h, &count))
          r->handles = count;
        if (GetProcessMemoryInfo(h, (PROCESS_MEMORY_COUNTERS *)&mem,
                                 sizeof mem)) {
          r->ram = mem.WorkingSetSize;
          r->priv = mem.PrivateUsage;
        }
        if (GetProcessIoCounters(h, &io))
          r->io = 1 + io.ReadTransferCount + io.WriteTransferCount;
        for (int j = 0; j < p->n; j++)
          if (same(r, p->rows + j)) {
            const Row *old = p->rows + j;
            memcpy(r->arch, old->arch, sizeof r->arch);
            memcpy(r->user, old->user, sizeof r->user);
            r->samples = min(15, old->samples);
            memcpy(r->recent, old->recent + old->samples - r->samples,
                   r->samples * sizeof(double));
            r->cpu = delta(r->time, old->time, dt, 100);
            if (r->cpu > 100)
              r->cpu = 100;
            if (old->io && r->io)
              r->rate = delta(r->io, old->io, s->tick - p->tick, 1000.0 / 1024);
            break;
          }
      }
      if (r->born && !*r->arch)
        identity(h, r);
      if (r->cpu >= 0)
        r->recent[r->samples++] = r->cpu;
      CloseHandle(h);
    } while (s->n < LIMIT && Process32NextW(list, &e));
  CloseHandle(list);
  telemetry(s);
  return s->n != 0;
}
typedef struct {
  DWORD pid;
  int sent;
} Target;
static BOOL CALLBACK close_window(HWND w, LPARAM l) {
  Target *t = (Target *)l;
  DWORD pid = 0;
  GetWindowThreadProcessId(w, &pid);
  if (pid == t->pid && IsWindowVisible(w) && PostMessageW(w, WM_CLOSE, 0, 0))
    t->sent++;
  return TRUE;
}
void inspect(HWND w, Row r, int action) {
  wchar_t path[32768] = L"", msg[34000];
  DWORD len = 32768;
  Row current = {0};
  BOOL critical = TRUE;
  HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE |
                             (action == 2   ? PROCESS_TERMINATE
                              : action >= 3 ? PROCESS_SET_INFORMATION
                                            : 0),
                         FALSE, r.pid);
  current.pid = r.pid;
  if (!h || !times(h, &current) || !same(&r, &current) ||
      !QueryFullProcessImageNameW(h, 0, path, &len))
    goto denied;
  const wchar_t *verbs[] = {L"Details", L"Request close", L"Force termination",
                            L"Set below-normal priority",
                            L"Set normal priority"};
  StringCchPrintfW(
      msg, 34000,
      L"%ls   |   PID %u   |   Parent %u\n%ls\n\nThreads %u    Handles "
      L"%u\nWorking set %.1f MiB    Private %.1f MiB\nPriority class "
      L"0x%lx\n\n%ls",
      r.name, r.pid, r.parent, path, r.threads, r.handles, r.ram / 1048576.,
      r.priv / 1048576., GetPriorityClass(h),
      action ? L"This can disrupt applications or lose unsaved work. Continue?"
             : L"");
  if (!action) {
    details(w, h, &r, path);
    goto done;
  }
  if (MessageBoxW(w, msg, verbs[action],
                  MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES)
    goto done;
  DWORD session, own;
  if (!times(h, &current) ||
      !allowed(&r, &current, GetCurrentProcessId(),
               IsProcessCritical(h, &critical) && !critical) ||
      WaitForSingleObject(h, 0) != WAIT_TIMEOUT ||
      !ProcessIdToSessionId(r.pid, &session) ||
      !ProcessIdToSessionId(GetCurrentProcessId(), &own) || !session ||
      session != own)
    goto denied;
  const wchar_t *blocked[] = {L"winlogon.exe", L"csrss.exe",  L"lsass.exe",
                              L"services.exe", L"smss.exe",   L"wininit.exe",
                              L"dwm.exe",      L"svchost.exe"};
  for (unsigned j = 0; j < ARRAYSIZE(blocked); j++)
    if (!_wcsicmp(r.name, blocked[j]))
      goto denied;
  if (action == 1) {
    Target t = {r.pid, 0};
    EnumWindows(close_window, (LPARAM)&t);
    if (!t.sent)
      goto denied;
  } else if (action == 2) {
    if (!TerminateProcess(h, 1))
      goto denied;
  } else if (!SetPriorityClass(h, action == 3 ? BELOW_NORMAL_PRIORITY_CLASS
                                              : NORMAL_PRIORITY_CLASS))
    goto denied;
  MessageBoxW(w,
              action <= 2 ? L"Request submitted. Exit is not yet confirmed."
                          : L"Priority changed.",
              L"Iris", MB_OK);
  goto done;
denied:
  MessageBoxW(w,
              L"Unavailable, protected, changed or exited process. Operation "
              L"could not be completed.",
              L"Iris", MB_ICONWARNING);
done:
  if (h)
    CloseHandle(h);
}
