#include "model.h"
#include <stdio.h>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "failed: %s\n", #x);                                     \
      return 1;                                                                \
    }                                                                          \
  } while (0)
int main(void) {
  Row a = {.pid = 42, .born = 10}, b = a;
  CHECK(allowed(&a, &b, 72, 1));
  CHECK(!allowed(&a, &b, 42, 1));
  CHECK(!allowed(&a, &b, 72, 0));
  b.born++;
  CHECK(!allowed(&a, &b, 72, 1));
  b = a;
  b.pid++;
  CHECK(!same(&a, &b));
  a.born = b.born = 0;
  b.pid = a.pid;
  CHECK(!same(&a, &b));
  CHECK(delta(30, 10, 80, 100) == 25);
  CHECK(delta(10, 30, 80, 100) < 0);
  CHECK(delta(30, 10, 0, 100) < 0);
  return 0;
}
