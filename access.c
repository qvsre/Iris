#include <windows.h>
#include <initguid.h>
#include <oleacc.h>
#include <commctrl.h>
#include "access.h"
// Dynamic annotations supplement standard Win32 roles and keyboard behavior.
static IAccPropServices *properties;
static LRESULT CALLBACK clearName(HWND w, UINT msg, WPARAM a, LPARAM b,
                                  UINT_PTR id, DWORD_PTR data) {
  (void)data;
  if (msg == WM_NCDESTROY) {
    MSAAPROPID key = PROPID_ACC_NAME;
    if (properties)
      properties->lpVtbl->ClearHwndProps(properties, w, OBJID_CLIENT,
                                         CHILDID_SELF, &key, 1);
    RemoveWindowSubclass(w, clearName, id);
  }
  return DefSubclassProc(w, msg, a, b);
}
void accessible(HWND w, const wchar_t *name) {
  if (!w)
    return;
  if (!properties && FAILED(CoCreateInstance(
                         &CLSID_AccPropServices, NULL, CLSCTX_INPROC_SERVER,
                         &IID_IAccPropServices, (void **)&properties)))
    return;
  if (SUCCEEDED(properties->lpVtbl->SetHwndPropStr(
          properties, w, OBJID_CLIENT, CHILDID_SELF, PROPID_ACC_NAME, name))) {
    SetWindowSubclass(w, clearName, 1, 0);
    NotifyWinEvent(EVENT_OBJECT_NAMECHANGE, w, OBJID_CLIENT, CHILDID_SELF);
  }
}
void endAccess(void) {
  if (properties)
    properties->lpVtbl->Release(properties);
  properties = NULL;
}
