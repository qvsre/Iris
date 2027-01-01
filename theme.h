#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
enum {
  BACK,
  MID,
  END,
  PANEL,
  TEXT,
  SUB,
  ACCENT,
  EDGE,
  HOVER,
  SELECTED,
  CPU,
  RAM,
  DISK,
  NET,
  GPU,
  COUNT,
  ANGLE,
  STOP,
  OPACITY,
  FIT,
  POSITION,
  FONT,
  FONTSIZE,
  WEIGHT,
  RADIUS,
  BORDER,
  GAP,
  DENSITY,
  RIGHT,
  MOTION,
  LINE,
  HISTORY,
  SYSTEM,
  OPTIONS
};
enum { CARDS = 6, SLOTS = 4, MAXSAMPLES = 600 };
typedef struct {
  int order[CARDS], width[CARDS], style[CARDS];
  char name[32];
} Layout;
typedef struct {
  int v[OPTIONS];
  Layout layouts[SLOTS];
  int slot, interval, cols[12], rect[4], tree;
} Settings;
typedef struct {
  float data[CARDS][MAXSAMPLES];
  int next, count;
} History;
typedef struct {
  const char *key;
  int low, high;
} Range;
extern const Range ranges[OPTIONS];
void preset(Settings *, int);
void defaults(Settings *);
void resetLayout(Layout *, int);
int decode(Settings *, const char *, size_t, int);
char *encode(const Settings *, int);
void record(History *, const float *);
double blend(double, double, double);

#ifdef __cplusplus
}
#endif
