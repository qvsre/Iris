#pragma once
#include <stdint.h>
#include <wchar.h>
typedef struct {
  wchar_t name[260];
  wchar_t user[96], arch[16];
  int indent;
  double recent[16];
  int samples;
  uint32_t pid, parent, threads, handles;
  uint64_t born, time, ram, priv, io;
  double cpu, rate, gpu;
} Row;
static inline double delta(uint64_t current, uint64_t old, uint64_t elapsed,
                           double scale) {
  return elapsed && current >= old ? (double)(current - old) / elapsed * scale
                                   : -1;
}
static inline int same(const Row *a, const Row *b) {
  return a->born && a->pid == b->pid && a->born == b->born;
}
static inline int allowed(const Row *a, const Row *b, uint32_t self, int safe) {
  return same(a, b) && a->pid > 4 && a->pid != self && safe;
}
