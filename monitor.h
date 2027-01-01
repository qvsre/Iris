#pragma once
#include "model.h"
#include "gpu.h"
#include <windows.h>
#define LIMIT 8192
typedef struct {
  Row rows[LIMIT];
  Graphics graphics;
  int n;
  double cpu, ram;
  double disk, net, gpu;
  wchar_t report[32768];
  uint64_t tick, total, idle;
  DWORDLONG free, totalRam;
} Sample;
int sample(Sample *s, const Sample *prev);
void telemetry(Sample *);
void closeTelemetry(void);
void manage(HWND, int);
void details(HWND, HANDLE, const Row *, const wchar_t *);
void inspect(HWND w, Row r, int action);
