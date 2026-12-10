#include "xbox.h"
#include "xpo.h"

#define XINPUT_FLAG_GAMEPAD 1
#define VOICE_MAX_ATTACHED_PACKETS 0xF

static void* voices[XPO_USER_COUNT];

static uint32_t voice_open(uint32_t userIndex) {
  if (voices[userIndex]) return 0;
  void* voice = NULL;
  uint32_t status = XamVoiceCreate(userIndex, VOICE_MAX_ATTACHED_PACKETS, &voice);
  if (status == 0) voices[userIndex] = voice;
  return status;
}

static JSValue js_status(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  uint32_t userIndex = 0;
  JS_ToUint32(context, &userIndex, argv[0]);
  if (userIndex >= XPO_USER_COUNT) return JS_NULL;
  uint32_t voiceStatus = voice_open(userIndex);
  void* voice = voices[userIndex];
  XINPUT_CAPABILITIES capabilities = {0};
  bool isControllerConnected = XamInputGetCapabilities(userIndex, XINPUT_FLAG_GAMEPAD, &capabilities) == 0;
  JSValue status = JS_NewObject(context);
  JS_SetPropertyStr(context, status, "voiceStatus", JS_NewUint32(context, voiceStatus));
  JS_SetPropertyStr(context, status, "isVoiceOpen", JS_NewBool(context, voice != NULL));
  JS_SetPropertyStr(context, status, "isHeadsetPresent", JS_NewBool(context, voice && XamVoiceHeadsetPresent(voice)));
  JS_SetPropertyStr(context, status, "isControllerVoiceCapable", JS_NewBool(context, isControllerConnected && (capabilities.Flags & XINPUT_CAPS_VOICE_SUPPORTED)));
  JS_SetPropertyStr(context, status, "micArrayStatus", JS_NewUint32(context, XamVoiceGetMicArrayStatus()));
  return status;
}

static JSValue js_release(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  for (uint32_t userIndex = 0; userIndex < XPO_USER_COUNT; userIndex++) {
    if (voices[userIndex]) XamVoiceClose(voices[userIndex]);
    voices[userIndex] = NULL;
  }
  return JS_UNDEFINED;
}

void xpo_microphone_install(JsRuntime* runtime) {
  js_runtime_register_function(runtime, "__xpo", "microphoneStatus", js_status, 1);
  js_runtime_register_function(runtime, "__xpo", "microphoneRelease", js_release, 0);
}
