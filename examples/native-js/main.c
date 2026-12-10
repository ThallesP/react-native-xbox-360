#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "js-runtime.h"
#include "libc-tests.h"
#include "xbox.h"

#define FRAME_INTERVAL_MS (1000.0 / 60.0)

extern const char tests_script[];
extern const unsigned tests_script_length;
extern const char react_script[];
extern const unsigned react_script_length;

uint32_t libc_heap_committed_bytes(void);

static JSValue eventCallback;

static JSValue native_add(JSContext* context, JSValueConst self, int argumentCount, JSValueConst* arguments) {
  double left;
  double right;
  if (JS_ToFloat64(context, &left, arguments[0]) || JS_ToFloat64(context, &right, arguments[1])) return JS_EXCEPTION;
  return JS_NewFloat64(context, left + right);
}

static JSValue native_byte_order(JSContext* context, JSValueConst self, int argumentCount, JSValueConst* arguments) {
  return JS_NewString(context, __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__ ? "big" : "little");
}

static JSValue native_on_event(JSContext* context, JSValueConst self, int argumentCount, JSValueConst* arguments) {
  JS_FreeValue(context, eventCallback);
  eventCallback = JS_DupValue(context, arguments[0]);
  return JS_UNDEFINED;
}

static void run_until_idle(JsRuntime* runtime) {
  while (!js_runtime_is_idle(runtime)) {
    double frameStartMs = js_runtime_now();
    if (js_runtime_tick(runtime, frameStartMs) == 0) continue;
    double remainingMs = FRAME_INTERVAL_MS - (js_runtime_now() - frameStartMs);
    if (remainingMs > 0) usleep((unsigned)(remainingMs * 1000));
  }
}

static bool global_equals(JsRuntime* runtime, const char* name, const char* expected) {
  JSContext* context = js_runtime_context(runtime);
  JSValue global = JS_GetGlobalObject(context);
  JSValue value = JS_GetPropertyStr(context, global, name);
  const char* text = JS_ToCString(context, value);
  bool isEqual = text && strcmp(text, expected) == 0;
  JS_FreeCString(context, text);
  JS_FreeValue(context, value);
  JS_FreeValue(context, global);
  return isEqual;
}

static void report(const char* name, bool isOk) {
  printf("%s %s\n", isOk ? "PASS" : "FAIL", name);
}

static void test_event_callback(JsRuntime* runtime) {
  JSContext* context = js_runtime_context(runtime);
  JSValue payload = JS_NewObject(context);
  JS_SetPropertyStr(context, payload, "x", JS_NewInt32(context, 640));
  JS_SetPropertyStr(context, payload, "y", JS_NewInt32(context, 360));
  JSValue arguments[] = {JS_NewString(context, "press"), payload};
  bool isCalled = js_runtime_call(runtime, eventCallback, 2, arguments);
  JS_FreeValue(context, arguments[0]);
  JS_FreeValue(context, arguments[1]);
  report("C calls a JS callback", isCalled && global_equals(runtime, "lastEvent", "press:640,360"));
}

static void test_bytecode(JsRuntime* runtime) {
  static const char source[] = "globalThis.bytecodeResult = [1, 2, 3].map((value) => value * 14).join('-');";
  size_t length;
  uint8_t* bytecode = js_runtime_compile(runtime, source, sizeof source - 1, "bytecode.js", &length);
  bool isOk = bytecode && js_runtime_eval_bytecode(runtime, bytecode, length) && global_equals(runtime, "bytecodeResult", "14-28-42");
  js_free(js_runtime_context(runtime), bytecode);
  report("bytecode round-trip", isOk);
}

static void test_error_reporting(JsRuntime* runtime) {
  static const char throwing[] =
    "function loadSettings() { return JSON.parse('{broken'); }\n"
    "function boot() { return loadSettings(); }\n"
    "boot();";
  static const char rejecting[] = "(async function fetchProfile() { throw new Error('profile not found'); })();";
  report("uncaught exception is reported", !js_runtime_eval(runtime, throwing, sizeof throwing - 1, "throwing.js"));
  report("unhandled rejection does not stop the runtime", js_runtime_eval(runtime, rejecting, sizeof rejecting - 1, "rejecting.js"));
}

static void print_memory(JsRuntime* runtime) {
  JSMemoryUsage usage;
  JS_ComputeMemoryUsage(JS_GetRuntime(js_runtime_context(runtime)), &usage);
  printf("MEMORY js heap %u KB in %u blocks, libc heap committed %u KB\n", (unsigned)(usage.malloc_size / 1024), (unsigned)usage.malloc_count, (unsigned)(libc_heap_committed_bytes() / 1024));
}

int main(void) {
  libc_tests_run();

  double startMs = js_runtime_now();
  JsRuntime* runtime = js_runtime_create((JsRuntimeOptions){0});
  printf("RUNTIME created in %.1f ms\n", js_runtime_now() - startMs);
  eventCallback = JS_UNDEFINED;
  js_runtime_register_function(runtime, "native", "add", native_add, 2);
  js_runtime_register_function(runtime, "native", "byteOrder", native_byte_order, 0);
  js_runtime_register_function(runtime, "native", "onEvent", native_on_event, 1);

  startMs = js_runtime_now();
  js_runtime_eval(runtime, tests_script, tests_script_length, "tests.js");
  run_until_idle(runtime);
  printf("TESTS ran in %.1f ms\n", js_runtime_now() - startMs);
  test_event_callback(runtime);
  test_bytecode(runtime);
  test_error_reporting(runtime);
  print_memory(runtime);

  startMs = js_runtime_now();
  bool isLoaded = js_runtime_eval(runtime, react_script, react_script_length, "react-smoke.js");
  printf("REACT bundle eval %.1f ms (%u bytes) %s\n", js_runtime_now() - startMs, react_script_length, isLoaded ? "ok" : "failed");
  run_until_idle(runtime);
  print_memory(runtime);

  JS_FreeValue(js_runtime_context(runtime), eventCallback);
  js_runtime_destroy(runtime);
  printf("DONE\n");
  XamLoaderTerminateTitle();
  return 0;
}
