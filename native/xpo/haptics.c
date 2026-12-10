#include "xbox.h"
#include "xpo.h"

static double stopAtMs[XPO_USER_COUNT];
static bool isVibrating[XPO_USER_COUNT];

static uint16_t motor_speed(double strength) {
  if (!(strength > 0)) return 0;
  return strength >= 1 ? 65535 : (uint16_t)(strength * 65535.0);
}

static void vibrate_user(uint32_t user, double left, double right, double durationMs) {
  XINPUT_VIBRATION vibration = {motor_speed(left), motor_speed(right)};
  XamInputSetState(user, 0, &vibration);
  stopAtMs[user] = js_runtime_now() + durationMs;
  isVibrating[user] = vibration.wLeftMotorSpeed || vibration.wRightMotorSpeed;
}

static JSValue js_vibrate(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  double left = 0;
  double right = 0;
  double durationMs = 0;
  JS_ToFloat64(context, &left, argv[0]);
  JS_ToFloat64(context, &right, argv[1]);
  JS_ToFloat64(context, &durationMs, argv[2]);
  for (uint32_t user = 0; user < XPO_USER_COUNT; user++) vibrate_user(user, left, right, durationMs);
  return JS_UNDEFINED;
}

static JSValue js_vibrate_user(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  uint32_t user = 0;
  double left = 0;
  double right = 0;
  double durationMs = 0;
  JS_ToUint32(context, &user, argv[0]);
  JS_ToFloat64(context, &left, argv[1]);
  JS_ToFloat64(context, &right, argv[2]);
  JS_ToFloat64(context, &durationMs, argv[3]);
  if (user < XPO_USER_COUNT) vibrate_user(user, left, right, durationMs);
  return JS_UNDEFINED;
}

void xpo_haptics_install(JsRuntime* runtime) {
  js_runtime_register_function(runtime, "__xpo", "vibrate", js_vibrate, 3);
  js_runtime_register_function(runtime, "__xpo", "vibrateUser", js_vibrate_user, 4);
}

void xpo_haptics_frame(double nowMs) {
  for (uint32_t user = 0; user < XPO_USER_COUNT; user++) {
    if (!isVibrating[user] || nowMs < stopAtMs[user]) continue;
    vibrate_user(user, 0, 0, 0);
  }
}
