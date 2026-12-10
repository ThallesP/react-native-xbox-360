#include "xpo.h"

#include <stdlib.h>
#include "xbox.h"

static JsRuntime* installedRuntime;

JSValue xpo_promise_create(JSContext* context, XpoPromise* promise) {
  JSValue functions[2];
  JSValue value = JS_NewPromiseCapability(context, functions);
  promise->resolve = functions[0];
  promise->reject = functions[1];
  return value;
}

static void promise_settle(JSContext* context, XpoPromise* promise, JSValueConst settle, JSValue value) {
  JS_FreeValue(context, JS_Call(context, settle, JS_UNDEFINED, 1, &value));
  JS_FreeValue(context, value);
  JS_FreeValue(context, promise->resolve);
  JS_FreeValue(context, promise->reject);
  promise->resolve = JS_UNDEFINED;
  promise->reject = JS_UNDEFINED;
}

void xpo_promise_resolve(JSContext* context, XpoPromise* promise, JSValue value) {
  promise_settle(context, promise, promise->resolve, value);
}

JSValue xpo_error(JSContext* context, const char* code, const char* message) {
  JSValue error = JS_NewError(context);
  JS_DefinePropertyValueStr(context, error, "message", JS_NewString(context, message), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE);
  JS_DefinePropertyValueStr(context, error, "code", JS_NewString(context, code), JS_PROP_C_W_E);
  return error;
}

void xpo_promise_reject(JSContext* context, XpoPromise* promise, const char* code, const char* message) {
  promise_settle(context, promise, promise->reject, xpo_error(context, code, message));
}

uint16_t* xpo_utf16_from_value(JSContext* context, JSValueConst value) {
  size_t length = 0;
  const char* text = JS_ToCStringLen(context, &length, value);
  uint16_t* result = calloc(length + 1, sizeof(uint16_t));
  if (!text) return result;
  const uint8_t* bytes = (const uint8_t*)text;
  const uint8_t* end = bytes + length;
  uint32_t count = 0;
  while (bytes < end) {
    uint32_t codepoint = *bytes++;
    uint32_t continuationCount = codepoint >= 0xF0 ? 3 : codepoint >= 0xE0 ? 2 : codepoint >= 0xC0 ? 1 : 0;
    if (continuationCount) codepoint &= 0x3F >> continuationCount;
    for (; continuationCount && bytes < end; continuationCount--) codepoint = (codepoint << 6) | (*bytes++ & 0x3F);
    result[count++] = codepoint > 0xFFFF ? '?' : (uint16_t)codepoint;
  }
  JS_FreeCString(context, text);
  return result;
}

void xpo_thread_start(void* entry, uint32_t stackSizeInBytes, uint32_t processorMask) {
  HANDLE thread;
  uint32_t threadId;
  if (ExCreateThread(&thread, stackSizeInBytes, &threadId, 0, entry, 0, 0) < 0) return;
  void* threadObject = 0;
  if (ObReferenceObjectByHandle(thread, 0, &threadObject) != 0) return;
  uint32_t previousAffinity = 0;
  KeSetAffinityThread(threadObject, processorMask, &previousAffinity);
  ObDereferenceObject(threadObject);
}

bool xpo_is_emulator(void) {
  return XamGetSystemVersion() == 0;
}

void xpo_install(JsRuntime* runtime) {
  installedRuntime = runtime;
  xpo_haptics_install(runtime);
  xpo_audio_install(runtime);
  xpo_storage_install(runtime);
  xpo_device_install(runtime);
  xpo_controller_install(runtime);
  xpo_microphone_install(runtime);
  xpo_camera_install(runtime);
  xpo_alert_install(runtime);
}

void xpo_frame(const UiGamepad* gamepad, double nowMs) {
  xpo_haptics_frame(nowMs);
  xpo_audio_frame(installedRuntime, nowMs);
  xpo_storage_frame(installedRuntime);
  xpo_controller_frame(installedRuntime);
  xpo_alert_frame(installedRuntime);
}
