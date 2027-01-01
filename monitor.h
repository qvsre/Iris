#pragma once
#include "model.h"
#include <windows.h>
#define LIMIT 8192
typedef struct {
  Row rows[LIMIT];
  int n;
  double cpu, ram;
  uint64_t tick, total, idle;
  DWORDLONG free, totalRam;
} Sample;
int sample(Sample *s, const Sample *prev);
void inspect(HWND w, Row r, int action);
