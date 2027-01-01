#pragma once
#include <stdint.h>
#include <wchar.h>
#include "theme.h"
#ifdef __cplusplus
extern "C" {
#endif
enum { GPU_LIMIT = 16, ENGINE_LIMIT = 128 };
typedef struct {
  uint64_t luid;
  wchar_t name[128];
  float value[CARDS]; /* usage, Celsius, dedicated MiB, shared MiB */
  double engines[ENGINE_LIMIT];
} Adapter;
typedef struct {
  int count;
  Adapter device[GPU_LIMIT];
} Graphics;
typedef struct {
  uint64_t key[GPU_LIMIT];
  History series[GPU_LIMIT];
} GpuHistory;
float gpuTemperature(uint32_t raw);
void gpuInit(Adapter *, uint64_t);
int gpuCounter(Graphics *, const wchar_t *, int, double);
int gpuStore(GpuHistory *, const Graphics *, int);
void pollAdapters(Graphics *);
#ifdef __cplusplus
}
#endif
