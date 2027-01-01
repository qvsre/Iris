#include "gpu.h"
#include <string.h>
#include <math.h>

float gpuTemperature(uint32_t raw) {
  /* Drivers may return success with a zero-filled unsupported sensor. */
  return raw && raw <= 1500 ? raw / 10.f : -1.f;
}
void gpuInit(Adapter *a, uint64_t id) {
  memset(a, 0, sizeof *a);
  a->luid = id;
  for (int i = 0; i < CARDS; i++)
    a->value[i] = -1;
}
static int hexPart(const wchar_t **p, uint32_t *out) {
  const wchar_t *s = *p;
  if (s[0] != L'0' || (s[1] != L'x' && s[1] != L'X'))
    return 0;
  s += 2;
  uint32_t value = 0;
  for (int i = 0; i < 8; i++) {
    wchar_t c = *s++;
    unsigned digit = c >= '0' && c <= '9'   ? c - '0'
                     : c >= 'a' && c <= 'f' ? c - 'a' + 10
                     : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                            : 16;
    if (digit > 15)
      return 0;
    value = value * 16 + digit;
  }
  *out = value;
  *p = s;
  return 1;
}
/* Match Windows GPU performance instances by adapter LUID, never by list
   position. Aggregate process counters per engine before taking the busiest
   engine. */
int gpuCounter(Graphics *g, const wchar_t *instance, int kind, double value) {
  if (!instance || !isfinite(value) || value < 0)
    return 0;
  const wchar_t *p = wcsstr(instance, L"luid_");
  if (!p)
    return 0;
  p += 5;
  uint32_t hi, lo;
  if (!hexPart(&p, &hi) || *p++ != '_' || !hexPart(&p, &lo) ||
      wcsncmp(p, L"_phys_0", 7))
    return 0;
  p += 7;
  if (*p && *p != '_' && *p != '#')
    return 0;
  uint64_t id = ((uint64_t)hi << 32) | lo;
  for (int i = 0; i < g->count; i++) {
    Adapter *a = &g->device[i];
    if (a->luid != id)
      continue;
    if (kind == 7 || kind == 8) {
      a->value[kind - 5] = (float)(value / 1048576.);
      return 1;
    }
    if (kind != 4 || wcsncmp(p, L"_eng_", 5))
      return 0;
    p += 5;
    int engine = 0;
    if (*p < '0' || *p > '9')
      return 0;
    while (*p >= '0' && *p <= '9') {
      engine = engine * 10 + (*p++ - '0');
      if (engine >= ENGINE_LIMIT)
        return 0;
    }
    if (*p && *p != '_' && *p != '#')
      return 0;
    double aggregate = (a->engines[engine] += value);
    if (aggregate > 100)
      aggregate = 100;
    if (aggregate > a->value[0])
      a->value[0] = (float)aggregate;
    return 1;
  }
  return 0;
}
int gpuStore(GpuHistory *h, const Graphics *g, int pos) {
  if (pos < 0 || pos >= g->count || pos >= GPU_LIMIT)
    return -1;
  const Adapter *a = g->device + pos;
  int slot = -1;
  for (int i = 0; i < GPU_LIMIT; i++)
    if (h->series[i].count && h->key[i] == a->luid) {
      slot = i;
      break;
    }
  if (slot < 0)
    for (int i = 0; i < GPU_LIMIT; i++) {
      int used = 0;
      for (int k = 0; k < g->count; k++)
        if (h->series[i].count && h->key[i] == g->device[k].luid)
          used = 1;
      if (!used) {
        slot = i;
        h->key[i] = a->luid;
        memset(h->series + i, 0, sizeof(History));
        break;
      }
    }
  if (slot >= 0)
    record(h->series + slot, a->value);
  return slot;
}
