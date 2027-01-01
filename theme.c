#include "theme.h"
#include "cJSON.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#define COLOR(s) {s, 0, 16777215}
const Range ranges[OPTIONS] = {COLOR("background"),
                               COLOR("middle"),
                               COLOR("end"),
                               COLOR("surface"),
                               COLOR("text"),
                               COLOR("secondary"),
                               COLOR("accent"),
                               COLOR("border"),
                               COLOR("hover"),
                               COLOR("selection"),
                               COLOR("cpu"),
                               COLOR("memory"),
                               COLOR("storage"),
                               COLOR("network"),
                               COLOR("graphics"),
                               COLOR("processes"),
                               {"angle", 0, 360},
                               {"middlePercent", 1, 99},
                               {"imageOpacity", 0, 100},
                               {"imageFit", 0, 2},
                               {"imageAnchor", 0, 8},
                               {"font", 0, 4},
                               {"size", 11, 19},
                               {"weight", 3, 8},
                               {"radius", 0, 28},
                               {"borderWidth", 0, 4},
                               {"space", 4, 24},
                               {"density", 0, 2},
                               {"rightSidebar", 0, 1},
                               {"animation", 0, 10},
                               {"stroke", 1, 6},
                               {"seconds", 10, 300},
                               {"followSystem", 0, 1},
                               {"backdrop", 0, 2},
                               {"startPercent", 0, 98},
                               {"endPercent", 2, 100}};
void preset(Settings *s, int id) {
  static const int colors[][16] = {
      {0x101017, 0x1b1828, 0x11131d, 0x211f30, 0xf4f1ff, 0xbab5cf, 0xc3acff,
       0x413b54, 0x353049, 0x50416f, 0xc3acff, 0x76dfce, 0xfbb789, 0x8fbfff,
       0xff94bd, 0xebd984},
      {0xf3f2fa, 0xece8fb, 0xf6f7fb, 0xffffff, 0x211c36, 0x5c5574, 0x623dac,
       0xd4cbe6, 0xeeeafa, 0xdcd2f9, 0x7140c4, 0x007769, 0xa34614, 0x245cba,
       0xa93673, 0x86620d},
      {0x041418, 0x09262b, 0x081920, 0x102f33, 0xe5ffff, 0xa1c7c6, 0x68f0d4,
       0x295258, 0x19474a, 0x235557, 0x68f0d4, 0x90bfff, 0xfbc77f, 0x75dcff,
       0xf8a6cf, 0xbada88},
      {0x1a1118, 0x301d26, 0x190f19, 0x36242d, 0xfff5ec, 0xdec0be, 0xffbd94,
       0x62434a, 0x513540, 0x70414d, 0xffbc91, 0xf49ba5, 0x83e6d2, 0xc7baff,
       0xffdb72, 0xc5dd93}};
  memcpy(s->v, colors[id >= 0 && id < 4 ? id : 0], sizeof colors[0]);
  s->v[SYSTEM] = id == 4;
}
void resetLayout(Layout *l, int slot) {
  memset(l, 0, sizeof *l);
  snprintf(l->name, sizeof l->name, "Workspace %d", slot + 1);
  for (int i = 0; i < CARDS; i++) {
    l->order[i] = i;
    l->width[i] = 1;
    l->style[i] = i == 2 ? 2 : 1;
  }
}
void defaults(Settings *s) {
  memset(s, 0, sizeof *s);
  preset(s, 0);
  int a[] = {125, 49, 30, 0, 4, 0,  14, 4, 14, 1,
             12,  1,  0,  4, 2, 60, 0,  0, 0,  100};
  memcpy(s->v + ANGLE, a, sizeof a);
  s->interval = 1000;
  for (int i = 0; i < SLOTS; i++)
    resetLayout(s->layouts + i, i);
  for (int i = 0; i < 13; i++) {
    s->columnOrder[i] = i;
    s->cols[i] = i ? 96 : 235;
  }
  s->rect[2] = 1220;
  s->rect[3] = 840;
}
double blend(double a, double b, double t) {
  return a + (b - a) * (t < 0 ? 0 : t > 1 ? 1 : t);
}
void record(History *h, const float *v) {
  for (int i = 0; i < CARDS; i++)
    h->data[i][h->next] = v[i];
  h->next = (h->next + 1) % MAXSAMPLES;
  if (h->count < MAXSAMPLES)
    h->count++;
}
static int valid(cJSON *j, int lo, int hi, int *d) {
  if (!cJSON_IsNumber(j) || !isfinite(j->valuedouble) || j->valuedouble < lo ||
      j->valuedouble > hi || j->valueint != j->valuedouble)
    return 0;
  *d = j->valueint;
  return 1;
}
static int array(cJSON *j, int *n, int len, int lo, int hi) {
  if (!cJSON_IsArray(j) || cJSON_GetArraySize(j) != len)
    return 0;
  for (int i = 0; i < len; i++)
    if (!valid(cJSON_GetArrayItem(j, i), lo, hi, n + i))
      return 0;
  return 1;
}
#define GET(o, k) cJSON_GetObjectItemCaseSensitive(o, k)
int decode(Settings *out, const char *buf, size_t len, int theme) {
  if (!buf || !len || len > 65536 || memchr(buf, 0, len))
    return 0;
  const char *end = NULL;
  cJSON *o = cJSON_ParseWithLengthOpts(buf, len, &end, 0);
  int ok = 0, version = 0;
  Settings s = *out;
  if (!o || !cJSON_IsObject(o))
    goto done;
  while (end < buf + len && strchr(" \r\n\t", *end))
    end++;
  if (end != buf + len || !valid(GET(o, "version"), 1, 3, &version))
    goto done;
  cJSON *t = GET(o, "theme");
  int fields = version < 3 ? BACKDROP : OPTIONS;
  if (!cJSON_IsObject(t) || cJSON_GetArraySize(t) != fields + (version == 3) ||
      cJSON_GetArraySize(o) != (theme          ? 2
                                : version == 3 ? 9
                                               : 8))
    goto done;
  for (int i = 0; i < fields; i++)
    if (!valid(GET(t, ranges[i].key), ranges[i].low, ranges[i].high, s.v + i))
      goto done;
  memset(s.family, 0, sizeof s.family);
  if (version == 3) {
    char *font = cJSON_GetStringValue(GET(t, "family"));
    if (!font || strlen(font) >= sizeof s.family || strpbrk(font, "/\\:"))
      goto done;
    for (char *p = font; *p; p++)
      if ((unsigned char)*p < 32)
        goto done;
    memcpy(s.family, font, strlen(font) + 1);
  } else {
    s.v[BACKDROP] = 0;
    s.v[FIRSTSTOP] = 0;
    s.v[LASTSTOP] = 100;
  }
  if (s.v[FIRSTSTOP] >= s.v[STOP] || s.v[STOP] >= s.v[LASTSTOP])
    goto done;
  if (!theme) {
    for (int i = 0; i < 13; i++)
      s.columnOrder[i] = i;
    if (version == 3) {
      if (!array(GET(o, "columnOrder"), s.columnOrder, 13, 0, 12))
        goto done;
      int order = 0;
      for (int i = 0; i < 13; i++)
        order |= 1 << s.columnOrder[i];
      if (order != 8191)
        goto done;
    } else
      s.cols[12] = 96;
    if (!valid(GET(o, "slot"), 0, SLOTS - 1, &s.slot) ||
        !valid(GET(o, "tree"), 0, 1, &s.tree) ||
        !valid(GET(o, "interval"), 500, 3000, &s.interval) ||
        !array(GET(o, "columns"), s.cols, version == 3 ? 13 : 12, 0, 4096) ||
        !array(GET(o, "window"), s.rect, 4, -65535, 65535))
      goto done;
    if (s.rect[2] < 600 || s.rect[3] < 400 || s.rect[2] > 16000 ||
        s.rect[3] > 16000 || s.cols[0] < 40)
      goto done;
    cJSON *ls = GET(o, "layouts");
    if (!cJSON_IsArray(ls) || cJSON_GetArraySize(ls) != SLOTS)
      goto done;
    for (int i = 0; i < SLOTS; i++) {
      Layout *l = s.layouts + i;
      cJSON *j = cJSON_GetArrayItem(ls, i);
      char *name = cJSON_GetStringValue(GET(j, "name"));
      if (!name || !*name || strlen(name) >= sizeof l->name ||
          strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ012"
                       "3456789 _-") != strlen(name))
        goto done;
      memcpy(l->name, name, strlen(name) + 1);
      if (!array(GET(j, "order"), l->order, CARDS, 0, CARDS - 1) ||
          !array(GET(j, "width"), l->width, CARDS, 0, 3) ||
          !array(GET(j, "style"), l->style, CARDS, 0, 2))
        goto done;
      int mask = 0;
      for (int k = 0; k < CARDS; k++)
        mask |= 1 << l->order[k];
      if (mask != 63)
        goto done;
    }
  }
  *out = s;
  ok = 1;
done:
  cJSON_Delete(o);
  return ok;
}
char *encode(const Settings *s, int theme) {
  cJSON *o = cJSON_CreateObject();
  char *result = NULL;
  if (!o || !cJSON_AddNumberToObject(o, "version", 3))
    goto done;
  cJSON *t = cJSON_AddObjectToObject(o, "theme");
  if (!t || !cJSON_AddStringToObject(t, "family", s->family))
    goto done;
  for (int i = 0; i < OPTIONS; i++)
    if (!cJSON_AddNumberToObject(t, ranges[i].key, s->v[i]))
      goto done;
  if (!theme) {
    if (!cJSON_AddNumberToObject(o, "interval", s->interval) ||
        !cJSON_AddNumberToObject(o, "slot", s->slot) ||
        !cJSON_AddNumberToObject(o, "tree", s->tree))
      goto done;
#define ADD(o, k, a, n)                                                        \
  do {                                                                         \
    cJSON *item = cJSON_CreateIntArray(a, n);                                  \
    if (!item || !cJSON_AddItemToObject(o, k, item)) {                         \
      cJSON_Delete(item);                                                      \
      goto done;                                                               \
    }                                                                          \
  } while (0)
    ADD(o, "columns", s->cols, 13);
    ADD(o, "columnOrder", s->columnOrder, 13);
    ADD(o, "window", s->rect, 4);
    cJSON *ls = cJSON_AddArrayToObject(o, "layouts");
    if (!ls)
      goto done;
    for (int i = 0; i < SLOTS; i++) {
      const Layout *l = s->layouts + i;
      cJSON *j = cJSON_CreateObject();
      if (!j || !cJSON_AddItemToArray(ls, j)) {
        cJSON_Delete(j);
        goto done;
      }
      if (!cJSON_AddStringToObject(j, "name", l->name))
        goto done;
      ADD(j, "order", l->order, CARDS);
      ADD(j, "width", l->width, CARDS);
      ADD(j, "style", l->style, CARDS);
    }
  }
  result = cJSON_PrintUnformatted(o);
done:
  cJSON_Delete(o);
  return result;
}
