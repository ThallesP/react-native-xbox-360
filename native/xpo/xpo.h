#pragma once

#include "js-runtime.h"
#include "ui.h"

#define XPO_USER_COUNT 4

typedef struct {
  JSValue resolve;
  JSValue reject;
} XpoPromise;

typedef struct {
  uint32_t id;
  uint32_t frameCount;
  const int16_t* samples;
} XpoSoundAsset;

extern const XpoSoundAsset rnx_sounds[];
extern const uint32_t rnx_sound_count;

void xpo_install(JsRuntime* runtime);
void xpo_frame(const UiGamepad* gamepad, double nowMs);

JSValue xpo_promise_create(JSContext* context, XpoPromise* promise);
void xpo_promise_resolve(JSContext* context, XpoPromise* promise, JSValue value);
void xpo_promise_reject(JSContext* context, XpoPromise* promise, const char* code, const char* message);
JSValue xpo_error(JSContext* context, const char* code, const char* message);
uint16_t* xpo_utf16_from_value(JSContext* context, JSValueConst value);
void xpo_thread_start(void* entry, uint32_t stackSizeInBytes, uint32_t processorMask);
bool xpo_is_emulator(void);

void xpo_haptics_install(JsRuntime* runtime);
void xpo_haptics_frame(double nowMs);
void xpo_audio_install(JsRuntime* runtime);
void xpo_audio_frame(JsRuntime* runtime, double nowMs);
void xpo_storage_install(JsRuntime* runtime);
void xpo_storage_frame(JsRuntime* runtime);
void xpo_device_install(JsRuntime* runtime);
void xpo_controller_install(JsRuntime* runtime);
void xpo_controller_frame(JsRuntime* runtime);
void xpo_microphone_install(JsRuntime* runtime);
void xpo_camera_install(JsRuntime* runtime);
void xpo_alert_install(JsRuntime* runtime);
void xpo_alert_frame(JsRuntime* runtime);
