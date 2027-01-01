#include <windows.h>
#include <oleacc.h>
#include <stdio.h>
#include "visual.h"
#include "access.h"
#include "gpu.h"
wchar_t family[LF_FACESIZE];
#define VERIFY(x)                                                              \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "Windows check %d: %s\n", __LINE__, #x);                 \
      return 1;                                                                \
    }                                                                          \
  } while (0)
int main(void) {
  VERIFY(SUCCEEDED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED)));
  HWND parent = CreateWindowW(L"STATIC", L"Graphics test", WS_POPUP, 0, 0, 900,
                              500, NULL, NULL, NULL, NULL);
  VERIFY(parent);
  HWND edit = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_TABSTOP, 0, 0, 100, 30,
                            parent, NULL, NULL, NULL);
  VERIFY(edit);
  fprintf(stderr,"Validating accessible names\n");
  accessible(edit, L"Graphics test label");
  IAccessible *acc = NULL;
  VARIANT child;
  VariantInit(&child);
  child.vt = VT_I4;
  child.lVal = CHILDID_SELF;
  VERIFY(SUCCEEDED(AccessibleObjectFromWindow(
      edit, OBJID_CLIENT, &IID_IAccessible, (void **)&acc)));
  BSTR name = NULL;
  HRESULT hr = acc->lpVtbl->get_accName(acc, child, &name);
  VERIFY(SUCCEEDED(hr) && name && wcscmp(name, L"Graphics test label") == 0);
  SysFreeString(name);
  acc->lpVtbl->Release(acc);
  Settings s;
  defaults(&s);
  History h = {0};
  RECT hit[CARDS] = {0};
  for (int i = 0; i < 70; i++) {
    float sample[] = {(float)i,  i == 55 ? -1.f : gpuTemperature(450 + i),
                      512.f + i, 32,
                      0,         0};
    record(&h, sample);
  }
  for (int style = 0; style < 3; style++) {
    fprintf(stderr,"Recreating renderer with chart style %d\n",style);
    s.layouts[0].style[4] = style;
    VERIFY(paintBoard(parent, &s, &h, hit, L"", -1, 1, 1, 1));
    VERIFY(hit[0].right <= hit[1].left && hit[1].bottom <= hit[3].top &&
           hit[3].right > hit[3].left);
    MoveWindow(parent, 0, 0, 720 + style * 30, 480, FALSE);
    releaseBoard();
  }
  DestroyWindow(parent);
  endAccess();
  CoUninitialize();
  return 0;
}
