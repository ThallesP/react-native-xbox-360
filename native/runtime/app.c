#include <stdio.h>
#include "app-assets.h"
#include "clock.h"
#include "gamepad.h"
#include "gpu.h"
#include "js-runtime.h"
#include "net.h"
#include "ui-binding.h"
#include "ui-commands.h"
#include "ui-lock.h"
#include "ui.h"
#include "xbox.h"
#include "xpo.h"

#define JS_MEMORY_LIMIT (192u * 1024 * 1024)
#define JS_STACK_LIMIT (768u * 1024)
#define JS_THREAD_STACK (2u * 1024 * 1024)
#define JS_THREAD_PROCESSOR_MASK (1u << 2)
#define X_CREATE_SUSPENDED 1

typedef struct {
  double windowStartMs;
  uint32_t frames;
  uint32_t renders;
  double uiMs;
} FrameStats;

static X_KEVENT jsWake;
static UiGamepad sharedGamepad;
static UiLock gamepadLock;
static volatile uint32_t jsBusyMicroseconds;
static volatile uint32_t jsCommitCount;

void rnx_js_thread_entry(void* context);

void ui_binding_log(const char* message, const char* stack) {
  DbgPrint("RNX: JS error: %s\n%s\n", message, stack);
}

static void log_line(const char* text) {
  DbgPrint("RNX: %s\n", text);
}

void rnx_js_thread_main(void* context) {
  JsRuntime* runtime = js_runtime_create((JsRuntimeOptions){JS_MEMORY_LIMIT, JS_STACK_LIMIT});
  JSContext* jsContext = js_runtime_context(runtime);
  ui_binding_install(jsContext);
  xpo_install(runtime);
  net_install(runtime, (NetOptions){rnx_root_certificates, rnx_root_certificates_length, rnx_build_unix_time});

  double loadStart = js_runtime_now();
  if (!js_runtime_eval(runtime, (const char*)rnx_bundle, rnx_bundle_length, "index.bundle.js")) log_line("bundle failed to evaluate");
  js_runtime_tick(runtime, js_runtime_now());
  ui_commands_publish();
  char message[96];
  snprintf(message, sizeof(message), "bundle evaluated in %.1f ms (%u bytes)", js_runtime_now() - loadStart, rnx_bundle_length);
  log_line(message);

  for (;;) {
    LARGE_INTEGER timeout = {-10000LL * 16};
    KeWaitForSingleObject(&jsWake, 0, 1, 0, &timeout);
    double start = js_runtime_now();
    ui_lock_enter(&gamepadLock);
    UiGamepad gamepad = sharedGamepad;
    ui_lock_leave(&gamepadLock);
    xpo_frame(&gamepad, start);
    net_frame(runtime);
    uint32_t dispatched = ui_binding_dispatch(jsContext);
    js_runtime_tick(runtime, start);
    ui_commands_publish();
    double elapsed = js_runtime_now() - start;
    jsBusyMicroseconds += (uint32_t)(elapsed * 1000.0);
    if (dispatched || elapsed > 0.5) jsCommitCount++;
  }
}

static void start_js_thread(void) {
  HANDLE thread;
  uint32_t threadId;
  uint32_t suspendCount = 0;
  ExCreateThread(&thread, JS_THREAD_STACK, &threadId, 0, rnx_js_thread_entry, 0, X_CREATE_SUSPENDED);
  void* threadObject = 0;
  if (ObReferenceObjectByHandle(thread, 0, &threadObject) == 0) {
    uint32_t previousAffinity = 0;
    KeSetAffinityThread(threadObject, JS_THREAD_PROCESSOR_MASK, &previousAffinity);
    ObDereferenceObject(threadObject);
  }
  NtResumeThread(thread, &suspendCount);
}

static void report_stats(FrameStats* stats, double nowMs) {
  double elapsed = nowMs - stats->windowStartMs;
  if (elapsed < 1000) return;
  double framesPerSecond = stats->frames * 1000.0 / elapsed;
  double averageUi = stats->uiMs / (stats->frames ? stats->frames : 1);
  double jsLoad = jsBusyMicroseconds / (elapsed * 10.0);
  double gpuWait = gpu_take_fence_wait_microseconds() / 1000.0 / (stats->frames ? stats->frames : 1);
  char text[160];
  snprintf(text, sizeof(text), "%d fps  ui %.1f ms (gpu wait %.1f)  js %d%% busy  %u draws/s  %u views", (int)(framesPerSecond + 0.5), averageUi, gpuWait, (int)(jsLoad + 0.5), stats->renders, ui_view_count());
  if (rnx_show_perf_overlay) ui_set_overlay(text);
  log_line(text);
  jsBusyMicroseconds = 0;
  *stats = (FrameStats){nowMs, 0, 0, 0};
}

int main(void) {
  clock_init();
  gpu_init_with_microcode(rnx_gpu_pfp_microcode, rnx_gpu_me_microcode);
  ui_init(rnx_fonts, rnx_font_count);
  for (uint32_t index = 0; index < rnx_image_count; index++) ui_register_image(&rnx_images[index]);
  KeInitializeEvent(&jsWake, 1, 0);
  ui_lock_init(&gamepadLock);
  start_js_thread();

  FrameStats stats = {clock_now_ms(), 0, 0, 0};
  for (;;) {
    double frameStart = clock_now_ms();
    UiGamepad gamepad;
    gamepad_read(&gamepad);
    ui_lock_enter(&gamepadLock);
    sharedGamepad = gamepad;
    ui_lock_leave(&gamepadLock);
    ui_lock();
    ui_commands_apply();
    ui_frame(frameStart, &gamepad);
    if (ui_needs_render()) {
      ui_render();
      stats.renders++;
    }
    ui_unlock();
    KeSetEvent(&jsWake, 1, 0);

    stats.frames++;
    stats.uiMs += clock_now_ms() - frameStart;
    report_stats(&stats, frameStart);
    gpu_wait_vblank();
  }
  return 0;
}
