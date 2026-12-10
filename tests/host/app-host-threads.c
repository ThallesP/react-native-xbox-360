#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "gpu.h"
#include "js-runtime.h"
#include "ui-binding.h"
#include "ui-commands.h"
#include "ui.h"

static uint8_t* read_file(const char* path, long* size) {
  FILE* file = fopen(path, "rb");
  fseek(file, 0, SEEK_END);
  *size = ftell(file);
  fseek(file, 0, SEEK_SET);
  uint8_t* bytes = malloc(*size + 1);
  fread(bytes, 1, *size, file);
  bytes[*size] = 0;
  fclose(file);
  return bytes;
}

void ui_binding_log(const char* message, const char* stack) {
  printf("JS error: %s\n%s\n", message, stack);
}

static char* bundle;
static long bundleSize;
static volatile int jsIterations;

static void* js_thread(void* argument) {
  JsRuntime* runtime = js_runtime_create((JsRuntimeOptions){256u * 1024 * 1024, 1024u * 1024});
  JSContext* context = js_runtime_context(runtime);
  ui_binding_install(context);
  js_runtime_eval(runtime, bundle, bundleSize, "index.bundle.js");
  js_runtime_tick(runtime, js_runtime_now());
  ui_commands_publish();
  for (;;) {
    usleep(16000);
    ui_binding_dispatch(context);
    js_runtime_tick(runtime, js_runtime_now());
    ui_commands_publish();
    jsIterations++;
  }
  return 0;
}

int main(int argc, char** argv) {
  bundle = (char*)read_file(argv[1], &bundleSize);
  int frames = argc > 2 ? atoi(argv[2]) : 300;
  gpu_init();
  long size = 0;
  UiFont fonts[] = {
    {"Inter", 400, false, read_file("native/assets/fonts/Inter-Regular.ttf", &size)},
    {"Inter", 500, false, read_file("native/assets/fonts/Inter-Medium.ttf", &size)},
    {"Inter", 600, false, read_file("native/assets/fonts/Inter-SemiBold.ttf", &size)},
    {"Inter", 700, false, read_file("native/assets/fonts/Inter-Bold.ttf", &size)},
    {"JetBrains Mono", 400, false, read_file("native/assets/fonts/JetBrainsMono-Regular.ttf", &size)},
    {"lucide", 400, false, read_file("native/assets/fonts/lucide.ttf", &size)},
  };
  ui_init(fonts, 6);
  pthread_t thread;
  pthread_create(&thread, 0, js_thread, 0);
  for (int frame = 0; frame < frames; frame++) {
    UiGamepad gamepad = {0};
    if (frame == 60 || frame == 61) gamepad.buttons = 0x0008;
    if (frame == 90 || frame == 91) gamepad.buttons = 0x1000;
    ui_lock();
    ui_commands_apply();
    ui_frame(frame * 16.6667, &gamepad);
    if (ui_needs_render()) ui_render();
    ui_unlock();
    usleep(16000);
    if (frame % 60 == 0) printf("frame %d js iterations %d views %u\n", frame, jsIterations, ui_view_count());
  }
  printf("done\n");
  return 0;
}
