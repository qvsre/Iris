#include <stdint.h>
// COM graphics bindings live here. The UI thread owns this single dashboard
// target.
#include "visual.h"
extern "C" wchar_t family[LF_FACESIZE];
#include <d2d1.h>
#include <dwrite.h>
#include <dxgi.h>
#include <math.h>
#include <strsafe.h>
#include <wincodec.h>
using namespace D2D1;
template <typename T> static T lesser(T a, T b) { return a < b ? a : b; }
template <typename T> static T greaterOf(T a, T b) { return a > b ? a : b; }
template <typename T> static void drop(T *&p) {
  if (p)
    p->Release();
  p = nullptr;
}
static ID2D1Factory *factory;
static IDWriteFactory *writeFactory;
static ID2D1HwndRenderTarget *rt;
static ID2D1SolidColorBrush *ink;
static IDWriteTextFormat *formats[3];
static wchar_t lastFamily[LF_FACESIZE];
static int lastFont = -1, lastSize, lastWeight;
static ID2D1Bitmap *image;
static wchar_t cached[MAX_PATH];
static void resetTarget() {
  drop(image);
  cached[0] = 0;
  drop(ink);
  drop(rt);
}
void releaseBoard() {
  lastFont = -1; // Text formats are released too, even when settings are unchanged.
  resetTarget();
  for (auto &f : formats)
    drop(f);
  drop(writeFactory);
  drop(factory);
}
static void picture(const wchar_t *file) {
  if (!wcscmp(file, cached))
    return;
  drop(image);
  StringCchCopyW(cached, MAX_PATH, file);
  if (!*file)
    return;
  IWICImagingFactory *f = nullptr;
  IWICBitmapDecoder *d = nullptr;
  IWICBitmapFrameDecode *frame = nullptr;
  IWICFormatConverter *c = nullptr;
  UINT w = 0, h = 0;
  if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr,
                                 CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))) &&
      SUCCEEDED(f->CreateDecoderFromFilename(
          file, nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &d)) &&
      SUCCEEDED(d->GetFrame(0, &frame)) && SUCCEEDED(frame->GetSize(&w, &h)) &&
      w && h && w <= 8192 && h <= 8192 && uint64_t(w) * h <= 20000000 &&
      SUCCEEDED(f->CreateFormatConverter(&c)) &&
      SUCCEEDED(c->Initialize(frame, GUID_WICPixelFormat32bppPBGRA,
                              WICBitmapDitherTypeNone, nullptr, 0,
                              WICBitmapPaletteTypeCustom)))
    rt->CreateBitmapFromWicBitmap(c, nullptr, &image);
  drop(c);
  drop(frame);
  drop(d);
  drop(f);
}
static void label(const wchar_t *str, float x, float y, float right, int color,
                  int kind) {
  ink->SetColor(ColorF((UINT32)color));
  rt->DrawText(str, (UINT32)wcslen(str), formats[kind],
               RectF(x, y, right, y + 50), ink, D2D1_DRAW_TEXT_OPTIONS_CLIP);
}
static bool init(HWND window, const int *v, UINT w, UINT h) {
  if (!factory &&
      FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &factory)))
    return false;
  if (!writeFactory && FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,
                                                  __uuidof(IDWriteFactory),
                                                  (IUnknown **)&writeFactory)))
    return false;
  if (!rt) {
    auto properties = RenderTargetProperties();
    properties.dpiX = properties.dpiY = 96;
    if (FAILED(factory->CreateHwndRenderTarget(
            properties, HwndRenderTargetProperties(window, SizeU(w, h)), &rt)))
      return false;
    if (FAILED(rt->CreateSolidColorBrush(ColorF(0u), &ink))) {
      resetTarget();
      return false;
    }
  } else if (rt->GetPixelSize().width != w || rt->GetPixelSize().height != h) {
    if (FAILED(rt->Resize(SizeU(w, h)))) {
      resetTarget();
      return false;
    }
  }
  static const wchar_t *fonts[] = {L"Segoe UI", L"Calibri", L"Consolas",
                                   L"Georgia", L"Arial"};
  if (wcscmp(family, lastFamily) || lastFont != v[FONT] ||
      lastSize != v[FONTSIZE] || lastWeight != v[WEIGHT]) {
    lastFont = -1;
    for (int i = 0; i < 3; i++) {
      drop(formats[i]);
      if (FAILED(writeFactory->CreateTextFormat(
              *family ? family : fonts[v[FONT]], nullptr,
              (DWRITE_FONT_WEIGHT)(i == 1 ? 600 : v[WEIGHT] * 100),
              DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
              (float)v[FONTSIZE] * (i == 1   ? 1.8f
                                    : i == 2 ? .86f
                                             : 1.f),
              L"en-US", &formats[i])))
        return false;
      formats[i]->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    }
    StringCchCopyW(lastFamily, LF_FACESIZE, family);
    lastFont = v[FONT];
    lastSize = v[FONTSIZE];
    lastWeight = v[WEIGHT];
  }
  return true;
}
int paintBoard(HWND win, const Settings *s, const History *hist, RECT *hit,
               const wchar_t *file, int hot, int focus, float alpha, int gpu) {
  RECT rc;
  GetClientRect(win, &rc);
  float w = (float)rc.right, h = (float)rc.bottom;
  const int *v = s->v;
  if (w < 2 || h < 2 || !init(win, v, rc.right, rc.bottom))
    return 0;
  picture(file);
  rt->BeginDraw();
  rt->Clear(ColorF((UINT32)v[BACK]));
  D2D1_GRADIENT_STOP stops[] = {{v[FIRSTSTOP] / 100.f, ColorF((UINT32)v[BACK])},
                                {v[STOP] / 100.f, ColorF((UINT32)v[MID])},
                                {v[LASTSTOP] / 100.f, ColorF((UINT32)v[END])}};
  ID2D1GradientStopCollection *sc = nullptr;
  ID2D1LinearGradientBrush *bg = nullptr;
  float a = v[ANGLE] * .017453293f, x = cosf(a), y = sinf(a),
        r = (fabsf(w * x) + fabsf(h * y)) * .5f;
  if (SUCCEEDED(rt->CreateGradientStopCollection(stops, 3, &sc)) &&
      SUCCEEDED(rt->CreateLinearGradientBrush(
          LinearGradientBrushProperties(Point2F(w / 2 - x * r, h / 2 - y * r),
                                        Point2F(w / 2 + x * r, h / 2 + y * r)),
          sc, &bg)))
    rt->FillRectangle(RectF(0, 0, w, h), bg);
  drop(bg);
  drop(sc);
  if (image) {
    auto sz = image->GetSize();
    float k = v[FIT] == 1 ? lesser(w / sz.width, h / sz.height)
                          : greaterOf(w / sz.width, h / sz.height);
    float iw = v[FIT] == 2 ? w : k * sz.width,
          ih = v[FIT] == 2 ? h : k * sz.height,
          left = (w - iw) * (v[POSITION] % 3) * .5f,
          top = (h - ih) * (v[POSITION] / 3) * .5f;
    rt->DrawBitmap(image, RectF(left, top, left + iw, top + ih),
                   v[OPACITY] / 100.f);
  }
  Layout l = s->layouts[s->slot];
  if (gpu) {
    int style = l.style[4];
    for (int i = 0; i < 6; i++) {
      l.order[i] = i;
      l.style[i] = style;
      l.width[i] = i < 4 ? 1 : 0;
    }
  }
  int cols = gpu || w < 620 ? 2 : 3, rows = 0, used = 0, xx[6] = {}, yy[6] = {};
  for (int i : l.order) {
    int span = lesser(cols, l.width[i]);
    hit[i] = {};
    if (!span)
      continue;
    if (used + span > cols) {
      used = 0;
      rows++;
    }
    xx[i] = used;
    yy[i] = rows;
    used += span;
  }
  rows++;
  float gap = (float)v[GAP], cw = (w - gap) / cols, ch = (h - gap) / rows;
  static const wchar_t *names[] = {L"Processor", L"Memory",     L"Disk I/O",
                                   L"Network",   L"GPU engine", L"Processes"};
  int count = lesser(hist->count, v[HISTORY] * 1000 / s->interval);
  for (int i : l.order) {
    if (!l.width[i])
      continue;
    float left = gap + xx[i] * cw, top = gap + yy[i] * ch,
          right = left + cw * lesser(cols, l.width[i]) - gap,
          bottom = top + ch - gap;
    if (right - left < 55 || bottom - top < 30)
      continue;
    hit[i] = {(LONG)left, (LONG)top, (LONG)right, (LONG)bottom};
    auto box = RoundedRect(RectF(left, top, right, bottom), (float)v[RADIUS],
                           (float)v[RADIUS]);
    int color = v[CPU + i];
    ink->SetColor(ColorF((UINT32)v[PANEL], image ? .82f : .93f));
    rt->FillRoundedRectangle(box, ink);
    if (i == hot) {
      ink->SetColor(ColorF((UINT32)v[HOVER], alpha));
      rt->FillRoundedRectangle(box, ink);
    }
    ink->SetColor(ColorF((UINT32)(i == focus ? v[ACCENT] : v[EDGE])));
    if (v[BORDER] || i == focus)
      rt->DrawRoundedRectangle(box, ink, i == focus ? 2.f : (float)v[BORDER]);
    rt->PushAxisAlignedClip(box.rect, D2D1_ANTIALIAS_MODE_ALIASED);
    const float *series = hist->data[i];
    float val = count ? series[(hist->next + MAXSAMPLES - 1) % MAXSAMPLES] : -1;
    wchar_t text[64];
    if (gpu && val >= 0)
      StringCchPrintfW(text, 64,
                       i == 0   ? L"%.1f%%"
                       : i == 1 ? L"%.1f \u00b0C"
                                : L"%.1f MiB",
                       val);
    else if (val < 0)
      StringCchCopyW(text, 64, L"Unavailable");
    else
      StringCchPrintfW(text, 64,
                       i == 2 || i == 3 ? L"%.2f MiB/s"
                       : i == 5         ? L"%.0f"
                                        : L"%.1f%%",
                       val);
    float pad = 14;
    bool compact = bottom - top < 122;
    static const wchar_t *graphicsNames[] = {L"GPU utilization", L"Temperature",
                                             L"Dedicated memory",
                                             L"Shared memory"};
    label(gpu ? graphicsNames[i] : names[i], left + pad, top + 10, right - 12,
          v[SUB], 0);
    label(text, left + pad, top + 12 + v[FONTSIZE] * 1.45f, right - 8,
          val < 0 ? v[SUB] : color, compact || val < 0 ? 0 : 1);
    if (!compact)
      label(gpu      ? (i == 0   ? L"Busiest engine"
                        : i == 1 ? L"Driver sensor"
                                 : L"Currently in use")
            : i == 2 ? L"Read + write"
            : i == 3 ? L"Receive + send"
            : i == 4 ? L"Busiest engine"
                     : L"",
            left + pad, top + 16 + v[FONTSIZE] * 3.6f, right - 10, v[SUB], 2);
    float base = bottom - 15,
          high = top +
                 (compact ? 12 + v[FONTSIZE] * 3.f : 22 + v[FONTSIZE] * 4.9f),
          peak = (i < 2 || i == 4) ? 100.f : 1.f;
    if (base > high && count > 0) {
      for (int j = 0; j < count; j++) {
        float z = series[(hist->next + MAXSAMPLES - count + j) % MAXSAMPLES];
        peak = greaterOf(peak, z);
      }
      float step = (right - left - 2 * pad) / greaterOf(1, count - 1);
      D2D1_POINT_2F prev = {};
      bool connected = false;
      ink->SetColor(ColorF((UINT32)v[EDGE], .65f));
      for (int j = 0; j < 3; j++) {
        float gy = high + (base - high) * j * .5f;
        rt->DrawLine(Point2F(left + pad, gy), Point2F(right - pad, gy), ink);
      }
      for (int j = 0; j < count; j++) {
        float z = series[(hist->next + MAXSAMPLES - count + j) % MAXSAMPLES];
        if (z < 0) {
          connected = false;
          continue;
        }
        auto p =
            Point2F(left + pad + j * step, base - (base - high) * z / peak);
        if (l.style[i] == 2) {
          ink->SetColor(ColorF((UINT32)color, .85f));
          rt->DrawLine(Point2F(p.x, base), p, ink,
                       greaterOf(1.f, lesser(12.f, step * .72f)));
        } else if (connected) {
          if (l.style[i] == 1) {
            ink->SetColor(ColorF((UINT32)color, .21f));
            for (float u = 0; u < step; u += 1.f) {
              float py = (float)blend(prev.y, p.y, u / step);
              rt->DrawLine(Point2F(prev.x + u, py), Point2F(prev.x + u, base),
                           ink, 1.f);
            }
          }
          ink->SetColor(ColorF((UINT32)color));
          rt->DrawLine(prev, p, ink, (float)v[LINE]);
        }
        prev = p;
        connected = true;
      }
      if (connected) {
        ink->SetColor(ColorF((UINT32)color));
        rt->FillEllipse(Ellipse(prev, 3, 3), ink);
      }
    }
    ink->SetColor(ColorF((UINT32)v[SUB]));
    if (!gpu)
      for (int j = 0; j < 3; j++)
        rt->DrawLine(Point2F(right - 6 - j * 4, bottom - 5),
                     Point2F(right - 5, bottom - 6 - j * 4), ink);
    rt->PopAxisAlignedClip();
  }
  if (!used)
    label(L"Restore widgets from Layout", gap, gap, w - gap, v[TEXT], 0);
  if (FAILED(rt->EndDraw())) {
    resetTarget();
    return 0;
  }
  return 1;
}
void videoInfo(wchar_t *out, size_t cap) {
  IDXGIFactory1 *f = nullptr;
  if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void **)&f)))
    return;
  IDXGIAdapter1 *d = nullptr;
  for (UINT i = 0; SUCCEEDED(f->EnumAdapters1(i, &d)); i++) {
    DXGI_ADAPTER_DESC1 desc = {};
    if (SUCCEEDED(d->GetDesc1(&desc)) &&
        !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
      wchar_t b[350];
      StringCchPrintfW(
          b, 350, L"%ls   |   Dedicated %llu MiB   /   Shared %llu MiB\r\n",
          desc.Description,
          (unsigned long long)(desc.DedicatedVideoMemory >> 20),
          (unsigned long long)(desc.SharedSystemMemory >> 20));
      StringCchCatW(out, cap, b);
    }
    drop(d);
  }
  drop(f);
}

// GDI exports the WDDM query entry points. These x64 layouts mirror the public
// d3dkmthk.h structures without requiring the kernel driver kit to build Iris.
#include "gpu.h"
struct OpenByLuid {
  LUID id;
  UINT handle;
};
struct AdapterQuery {
  UINT handle, type;
  void *data;
  UINT bytes;
};
struct PerformanceData {
  UINT physicalIndex;
  UINT64 memoryHz, maxHz, maxOverclockHz, memoryBytes, pciBytes;
  ULONG fan, power, temperature;
  UCHAR powerState;
};
static_assert(sizeof(PerformanceData) == 64 &&
                  offsetof(PerformanceData, temperature) == 56,
              "WDDM x64 ABI");
static_assert(sizeof(OpenByLuid) == 12 && sizeof(AdapterQuery) == 24,
              "adapter query ABI");
static float temperature(LUID id) {
  using Open = LONG(WINAPI *)(OpenByLuid *);
  using Query = LONG(WINAPI *)(AdapterQuery *);
  using Close = LONG(WINAPI *)(const UINT *);
  HMODULE lib = GetModuleHandleW(L"gdi32.dll");
  auto open =
      reinterpret_cast<Open>(GetProcAddress(lib, "D3DKMTOpenAdapterFromLuid"));
  auto query =
      reinterpret_cast<Query>(GetProcAddress(lib, "D3DKMTQueryAdapterInfo"));
  auto close =
      reinterpret_cast<Close>(GetProcAddress(lib, "D3DKMTCloseAdapter"));
  if (!open || !query || !close)
    return -1;
  OpenByLuid a = {id, 0};
  if (open(&a) < 0)
    return -1;
  PerformanceData perf = {};
  AdapterQuery q = {a.handle, 62, &perf,
                    sizeof perf}; // KMTQAITYPE_ADAPTERPERFDATA
  LONG status = query(&q);
  close(&a.handle);
  return status < 0 ? -1 : gpuTemperature(perf.temperature);
}
void pollAdapters(Graphics *g) {
  g->count = 0;
  IDXGIFactory1 *f = nullptr;
  if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void **)&f)))
    return;
  IDXGIAdapter1 *d = nullptr;
  for (UINT i = 0; g->count < GPU_LIMIT && SUCCEEDED(f->EnumAdapters1(i, &d));
       i++) {
    DXGI_ADAPTER_DESC1 info = {};
    if (SUCCEEDED(d->GetDesc1(&info)) &&
        !(info.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
      Adapter *a = &g->device[g->count++];
      auto id = info.AdapterLuid;
      gpuInit(a, ((uint64_t)(UINT32)id.HighPart << 32) | id.LowPart);
      StringCchCopyW(a->name, 128, info.Description);
      a->value[1] = temperature(id);
    }
    drop(d);
  }
  drop(f);
}
