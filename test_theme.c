#include "cJSON.h"
#include "theme.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define REQUIRE(x)                                                             \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "Failed line %d: %s\n", __LINE__, #x);                   \
      return 1;                                                                \
    }                                                                          \
  } while (0)
static void *fail(size_t size) {
  (void)size;
  return NULL;
}
int main(void) {
  Settings a, b;
  defaults(&a);
  defaults(&b);
  memcpy(a.family, "Segoe UI", 9);
  a.columnOrder[0] = 2;
  a.columnOrder[2] = 0;
  a.slot = 3;
  a.layouts[3].width[1] = 3;
  a.cols[4] = 0;
  a.v[ANGLE] = 250;
  char *j = encode(&a, 0);
  REQUIRE(j && decode(&b, j, strlen(j), 0) && !memcmp(&a, &b, sizeof a));
  REQUIRE(!decode(&b, j, strlen(j) - 1, 0));
  REQUIRE(!decode(&b, j, 65537, 0));
  free(j);
  j = encode(&a, 1);
  REQUIRE(j && decode(&b, j, strlen(j), 1));
  REQUIRE(!decode(&b, j, strlen(j), 0));
  free(j);
  j = encode(&a, 0);
  cJSON *legacy = cJSON_Parse(j);
  free(j);
  REQUIRE(legacy);
  cJSON_SetNumberValue(cJSON_GetObjectItem(legacy, "version"), 2);
  cJSON *old = cJSON_GetObjectItem(legacy, "theme");
  cJSON_DeleteItemFromObject(old, "family");
  cJSON_DeleteItemFromObject(old, "startPercent");
  cJSON_DeleteItemFromObject(old, "endPercent");
  cJSON_DeleteItemFromObject(old, "backdrop");
  cJSON_DeleteItemFromObject(legacy, "columnOrder");
  cJSON_DeleteItemFromArray(cJSON_GetObjectItem(legacy, "columns"), 12);
  j = cJSON_PrintUnformatted(legacy);
  cJSON_Delete(legacy);
  REQUIRE(j && decode(&b, j, strlen(j), 0) && b.v[LASTSTOP] == 100 &&
          !b.family[0] && b.columnOrder[0] == 0 && b.slot == 3);
  free(j);
  a.v[FIRSTSTOP] = a.v[STOP];
  j = encode(&a, 1);
  REQUIRE(j && !decode(&b, j, strlen(j), 1));
  free(j);
  a.v[FIRSTSTOP] = 0;
  a.v[FONTSIZE] = 999;
  j = encode(&a, 1);
  REQUIRE(j && !decode(&b, j, strlen(j), 1) && b.v[FONTSIZE] == 14);
  free(j);
  a.v[FONTSIZE] = 14;
  a.layouts[0].order[1] = 0;
  j = encode(&a, 0);
  REQUIRE(j && !decode(&b, j, strlen(j), 0));
  free(j);
  REQUIRE(!decode(&b, "{}", 2, 1));
  REQUIRE(blend(10, 20, .5) == 15 && blend(20, 40, 2) == 40);
  History h = {0};
  float v[CARDS] = {0};
  for (int i = 0; i <= MAXSAMPLES; i++) {
    v[1] = (float)i;
    record(&h, v);
  }
  REQUIRE(h.count == MAXSAMPLES && h.next == 1 && h.data[1][0] == MAXSAMPLES);
  cJSON_Hooks hooks = {fail, free};
  cJSON_InitHooks(&hooks);
  REQUIRE(!encode(&b, 0) && !decode(&b, "{}", 2, 0));
  cJSON_InitHooks(NULL);
  return 0;
}
