#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "gpu.h"
#include "js-runtime.h"
#include "ui-binding.h"
#include "ui-commands.h"
#include "ui.h"
#include "ui-internal.h"

static uint8_t* read_file(const char* path, long* size) {
  FILE* file = fopen(path, "rb");
  if (!file) {
    fprintf(stderr, "missing %s\n", path);
    exit(1);
  }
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

static uint32_t button_mask(const char* name) {
  const char* names[] = {"up", "down", "left", "right", "start", "back", "ls", "rs", "lb", "rb", "", "", "a", "b", "x", "y"};
  for (uint32_t index = 0; index < 16; index++) {
    if (strcmp(names[index], name) == 0) return 1u << index;
  }
  return 0;
}

int main(int argc, char** argv) {
  long size = 0;
  char* bundle = (char*)read_file(argv[1], &size);
  const char* script = argc > 2 ? argv[2] : "";
  int frames = argc > 3 ? atoi(argv[3]) : 120;
  gpu_init();
  long fontSize = 0;
  UiFont fonts[] = {
    {"Inter", 400, false, read_file("native/assets/fonts/Inter-Regular.ttf", &fontSize)},
    {"Inter", 500, false, read_file("native/assets/fonts/Inter-Medium.ttf", &fontSize)},
    {"Inter", 600, false, read_file("native/assets/fonts/Inter-SemiBold.ttf", &fontSize)},
    {"Inter", 700, false, read_file("native/assets/fonts/Inter-Bold.ttf", &fontSize)},
    {"JetBrains Mono", 400, false, read_file("native/assets/fonts/JetBrainsMono-Regular.ttf", &fontSize)},
    {"lucide", 400, false, read_file("native/assets/fonts/lucide.ttf", &fontSize)},
  };
  ui_init(fonts, 6);
  JsRuntime* runtime = js_runtime_create((JsRuntimeOptions){256u * 1024 * 1024, 1024u * 1024});
  JSContext* context = js_runtime_context(runtime);
  ui_binding_install(context);
  if (!js_runtime_eval(runtime, bundle, size, "index.bundle.js")) printf("bundle failed\n");
  ui_commands_publish();
  double now = 0;
  for (int frame = 0; frame < frames; frame++) {
    now = frame * 16.6667;
    UiGamepad gamepad = {0};
    char step[32];
    const char* cursor = script;
    while (*cursor) {
      int at = 0;
      int consumed = 0;
      if (sscanf(cursor, "%d:%31[^,]%n", &at, step, &consumed) < 2) break;
      if (frame >= at && frame < at + 6) gamepad.buttons |= button_mask(step);
      cursor += consumed;
      if (*cursor == ',') cursor++;
    }
    ui_commands_apply();
    ui_frame(now, &gamepad);
    if (ui_needs_render()) ui_render();
    ui_binding_dispatch(context);
    js_runtime_tick(runtime, js_runtime_now());
    ui_commands_publish();
  }
  printf("done after %d frames\n", frames);
  if (getenv("RNX_DUMP_INPUTS")) {
    for (uint32_t tag = 1; tag < 2000; tag++) {
      View* view = ui_find(tag);
      if (view && view->type == VIEW_TEXT_INPUT) printf("input #%u focusable=%d editable=%d hidden=%d screen=(%.0f,%.0f %.0fx%.0f)\n", tag, view->isFocusable, view->isEditable, view->isHidden, view->screen.x, view->screen.y, view->screen.width, view->screen.height);
    }
  }
  if (getenv("RNX_DUMP")) {
    View* stack[64];
    int depths[64];
    int top = 0;
    if (ui.root) {
      stack[top] = ui.root;
      depths[top++] = 0;
    }
    int printed = 0;
    while (top > 0 && printed < 40) {
      View* view = stack[--top];
      int depth = depths[top];
      printf("%*s#%u type=%d frame=(%.0f,%.0f %.0fx%.0f) scroll=(%.0f,%.0f) hidden=%d opacity=%.2f bg=%08X children=%u focused=%d\n", depth * 2, "", view->tag, view->type, view->frame.x, view->frame.y, view->frame.width, view->frame.height, view->scrollX, view->scrollY, view->isHidden, view->opacity, view->backgroundColor, view->childCount, view->isFocused);
      printed++;
      for (int index = (int)view->childCount - 1; index >= 0 && top < 64; index--) {
        stack[top] = view->children[index];
        depths[top++] = depth + 1;
      }
    }
    printf("focused=%u\n", ui.focused ? ui.focused->tag : 0);
  }
  return 0;
}
