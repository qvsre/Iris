#include "gpu.h"
#include <stdio.h>
#include <math.h>
#define CHECK(a)                                                               \
  do {                                                                         \
    if (!(a)) {                                                                \
      fprintf(stderr, "GPU check failed at line %d: %s\n", __LINE__, #a);      \
      return 1;                                                                \
    }                                                                          \
  } while (0)
static GpuHistory history;
int main(void) {
  Graphics g = {0};
  g.count = 2;
  gpuInit(g.device, 0x12345678abcdef01ULL);
  gpuInit(g.device + 1, 2);
  CHECK(gpuTemperature(623) > 62.29f && gpuTemperature(623) < 62.31f);
  CHECK(gpuTemperature(0) < 0 && gpuTemperature(UINT32_MAX) < 0 &&
        gpuTemperature(1501) < 0);
  const wchar_t *a =
      L"pid_42_luid_0x12345678_0xABCDEF01_phys_0_eng_4_engtype_3D";
  const wchar_t *b = L"luid_0x00000000_0x00000002_phys_0";
  CHECK(gpuCounter(&g, a, 4, 26) && gpuCounter(&g, a, 4, 45));
  CHECK(gpuCounter(
      &g, L"pid_8_luid_0x12345678_0xabcdef01_phys_0_eng_1_engtype_Copy", 4,
      40));
  CHECK(g.device[0].value[0] == 71 && g.device[1].value[0] < 0);
  CHECK(gpuCounter(&g, b, 7, 10485760) && gpuCounter(&g, b, 8, 2097152));
  CHECK(g.device[1].value[2] == 10 && g.device[1].value[3] == 2);
  CHECK(!gpuCounter(&g, L"luid_0x123", 4, 12) && !gpuCounter(&g, a, 4, NAN));
  CHECK(!gpuCounter(&g, L"luid_0x00000000_0x00000002_phys_0_eng_128", 4, 2));
  CHECK(!gpuCounter(&g, L"luid_0x00000000_0x00000002_phys_1_eng_0", 4, 3));
  int x = gpuStore(&history, &g, 0), y = gpuStore(&history, &g, 1);
  CHECK(x >= 0 && y >= 0 && x != y);
  Adapter swap = g.device[0];
  g.device[0] = g.device[1];
  g.device[1] = swap;
  CHECK(gpuStore(&history, &g, 1) == x && gpuStore(&history, &g, 0) == y);
  for (int j = 0; j < MAXSAMPLES + 20; j++)
    gpuStore(&history, &g, 1);
  CHECK(history.series[x].count == MAXSAMPLES && history.series[y].count == 2);
  gpuInit(&g.device[1], 8);
  int z = gpuStore(&history, &g, 1);
  CHECK(z >= 0 && history.series[z].count == 1 &&
        history.series[z].data[0][0] < 0);
  g.count = 0;
  CHECK(gpuStore(&history, &g, 0) < 0);
  return 0;
}
