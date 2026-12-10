#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xbox.h"
#include "xpo.h"

#define BUTTON_CAPACITY 3
#define ERROR_ACCESS_DENIED 5

typedef struct Alert Alert;

struct Alert {
  Alert* next;
  uint16_t* title;
  uint16_t* message;
  const uint16_t* buttons[BUTTON_CAPACITY];
  uint32_t buttonCount;
  uint32_t focusedButton;
  uint32_t icon;
  XpoPromise promise;
};

static Alert* firstAlert;
static Alert* lastAlert;
static bool isShowing;
static XOVERLAPPED overlapped;
static MESSAGEBOX_RESULT result;

static JSValue js_show(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  Alert* alert = calloc(1, sizeof(Alert));
  JSValue promise = xpo_promise_create(context, &alert->promise);
  alert->title = xpo_utf16_from_value(context, argv[0]);
  alert->message = xpo_utf16_from_value(context, argv[1]);
  JSValue length = JS_GetPropertyStr(context, argv[2], "length");
  JS_ToUint32(context, &alert->buttonCount, length);
  JS_FreeValue(context, length);
  if (alert->buttonCount > BUTTON_CAPACITY) alert->buttonCount = BUTTON_CAPACITY;
  for (uint32_t index = 0; index < alert->buttonCount; index++) {
    JSValue label = JS_GetPropertyUint32(context, argv[2], index);
    alert->buttons[index] = xpo_utf16_from_value(context, label);
    JS_FreeValue(context, label);
  }
  JS_ToUint32(context, &alert->focusedButton, argv[3]);
  JS_ToUint32(context, &alert->icon, argv[4]);
  if (alert->focusedButton >= alert->buttonCount) alert->focusedButton = 0;
  if (lastAlert) lastAlert->next = alert;
  else firstAlert = alert;
  lastAlert = alert;
  return promise;
}

static void alert_finish(JSContext* context, uint32_t status) {
  Alert* alert = firstAlert;
  firstAlert = alert->next;
  if (!firstAlert) lastAlert = NULL;
  isShowing = false;
  if (status == 0) {
    xpo_promise_resolve(context, &alert->promise, JS_NewUint32(context, result.ButtonPressed));
  } else if (status == ERROR_CANCELLED) {
    xpo_promise_resolve(context, &alert->promise, JS_NewInt32(context, -1));
  } else {
    char message[64];
    snprintf(message, sizeof(message), "XamShowMessageBoxUI failed with error %u", (unsigned)status);
    xpo_promise_reject(context, &alert->promise, "ERR_ALERT", message);
  }
  for (uint32_t index = 0; index < alert->buttonCount; index++) free((void*)alert->buttons[index]);
  free(alert->title);
  free(alert->message);
  free(alert);
}

void xpo_alert_install(JsRuntime* runtime) {
  js_runtime_register_function(runtime, "__xpo", "alertShow", js_show, 5);
}

void xpo_alert_frame(JsRuntime* runtime) {
  if (!firstAlert) return;
  JSContext* context = js_runtime_context(runtime);
  if (isShowing) {
    uint32_t transferred = 0;
    uint32_t status = XamGetOverlappedResult(&overlapped, &transferred, 0);
    if (status != ERROR_IO_INCOMPLETE && status != ERROR_IO_PENDING) alert_finish(context, status);
    return;
  }
  Alert* alert = firstAlert;
  memset(&overlapped, 0, sizeof(overlapped));
  memset(&result, 0, sizeof(result));
  uint32_t status = XamShowMessageBoxUI(0, alert->title, alert->message, alert->buttonCount, alert->buttons, alert->focusedButton, alert->icon, &result, &overlapped);
  if (status == ERROR_ACCESS_DENIED) return;
  isShowing = true;
  if (status != 0 && status != ERROR_IO_PENDING) alert_finish(context, status);
}
