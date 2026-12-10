#include <string.h>
#include "xbox.h"
#include "xpo.h"

#define XINPUT_FLAG_GAMEPAD 1
#define STATS_NOT_REPORTED 0xFFFFFFFFu

typedef struct {
  bool isReported;
  bool isConnected;
  XINPUT_GAMEPAD pad;
} ReportedState;

static JSValue listener = JS_UNDEFINED;
static ReportedState reported[XPO_USER_COUNT];

static JSValue js_set_listener(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  JS_FreeValue(context, listener);
  listener = JS_IsFunction(context, argv[0]) ? JS_DupValue(context, argv[0]) : JS_UNDEFINED;
  memset(reported, 0, sizeof(reported));
  return JS_UNDEFINED;
}

static JSValue stat_value(JSContext* context, uint32_t value) {
  return value == STATS_NOT_REPORTED ? JS_NULL : JS_NewUint32(context, value);
}

static JSValue js_info(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  uint32_t userIndex = 0;
  JS_ToUint32(context, &userIndex, argv[0]);
  XINPUT_CAPABILITIES capabilities = {0};
  if (userIndex >= XPO_USER_COUNT || XamInputGetCapabilities(userIndex, XINPUT_FLAG_GAMEPAD, &capabilities) != 0) return JS_NULL;
  XINPUT_DEVICE_STATS stats;
  memset(&stats, 0xFF, sizeof(stats));
  bool hasStats = !xpo_is_emulator() && XamInputGetDeviceStats(userIndex, &stats) == 0;
  JSValue info = JS_NewObject(context);
  JS_SetPropertyStr(context, info, "type", JS_NewUint32(context, capabilities.Type));
  JS_SetPropertyStr(context, info, "subType", JS_NewUint32(context, capabilities.SubType));
  JS_SetPropertyStr(context, info, "flags", JS_NewUint32(context, capabilities.Flags));
  JS_SetPropertyStr(context, info, "batteryLevel", hasStats ? stat_value(context, stats.BatteryLevel) : JS_NULL);
  JS_SetPropertyStr(context, info, "batteryType", hasStats ? stat_value(context, stats.BatteryType) : JS_NULL);
  JS_SetPropertyStr(context, info, "signalStrength", hasStats ? stat_value(context, stats.SignalStrength) : JS_NULL);
  return info;
}

void xpo_controller_install(JsRuntime* runtime) {
  js_runtime_register_function(runtime, "__xpo", "controllerSetListener", js_set_listener, 1);
  js_runtime_register_function(runtime, "__xpo", "controllerInfo", js_info, 1);
}

void xpo_controller_frame(JsRuntime* runtime) {
  if (JS_IsUndefined(listener)) return;
  JSContext* context = js_runtime_context(runtime);
  for (uint32_t userIndex = 0; userIndex < XPO_USER_COUNT; userIndex++) {
    XINPUT_STATE state = {0};
    bool isConnected = XamInputGetState(userIndex, XINPUT_FLAG_GAMEPAD, &state) == 0;
    XINPUT_GAMEPAD pad = isConnected ? state.Gamepad : (XINPUT_GAMEPAD){0};
    ReportedState* last = &reported[userIndex];
    if (last->isReported && last->isConnected == isConnected && memcmp(&last->pad, &pad, sizeof(pad)) == 0) continue;
    *last = (ReportedState){true, isConnected, pad};
    JSValue arguments[] = {
      JS_NewUint32(context, userIndex),
      JS_NewBool(context, isConnected),
      JS_NewUint32(context, pad.wButtons),
      JS_NewUint32(context, pad.bLeftTrigger),
      JS_NewUint32(context, pad.bRightTrigger),
      JS_NewInt32(context, pad.sThumbLX),
      JS_NewInt32(context, pad.sThumbLY),
      JS_NewInt32(context, pad.sThumbRX),
      JS_NewInt32(context, pad.sThumbRY),
    };
    JSValue callback = JS_DupValue(context, listener);
    js_runtime_call(runtime, callback, sizeof(arguments) / sizeof(arguments[0]), arguments);
    JS_FreeValue(context, callback);
    if (JS_IsUndefined(listener)) return;
  }
}
