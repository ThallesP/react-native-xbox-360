#include <stdio.h>
#include <stdlib.h>
#include "gpu.h"
#include "ui.h"

static uint8_t* read_file(const char* path) {
  FILE* file = fopen(path, "rb");
  if (!file) return 0;
  fseek(file, 0, SEEK_END);
  long size = ftell(file);
  fseek(file, 0, SEEK_SET);
  uint8_t* bytes = malloc(size);
  fread(bytes, 1, size, file);
  fclose(file);
  return bytes;
}

static void view(uint32_t tag, ViewType type, uint32_t parent) {
  ui_create(tag, type);
  if (parent) ui_insert(parent, tag, 0);
}

static void text(uint32_t tag, uint32_t parent, const char* content, float size, uint32_t color, uint32_t weight) {
  view(tag, VIEW_TEXT, parent);
  ui_set_number(tag, PROP_FONT_SIZE, size);
  ui_set_number(tag, PROP_COLOR, color);
  ui_set_number(tag, PROP_FONT_WEIGHT, weight);
  view(tag + 1, VIEW_RAW_TEXT, tag);
  ui_set_text(tag + 1, content);
}

int main(void) {
  gpu_init();
  UiFont fonts[] = {
    {"Inter", 400, false, read_file("native/assets/fonts/Inter-Regular.ttf")},
    {"Inter", 500, false, read_file("native/assets/fonts/Inter-Medium.ttf")},
    {"Inter", 600, false, read_file("native/assets/fonts/Inter-SemiBold.ttf")},
    {"JetBrains Mono", 400, false, read_file("native/assets/fonts/JetBrainsMono-Regular.ttf")},
  };
  ui_init(fonts, 4);
  view(1, VIEW_VIEW, 0);
  ui_set_root(1);
  ui_set_number(1, PROP_BACKGROUND_COLOR, 0x09090BFF);
  ui_set_number(1, PROP_FLEX_DIRECTION, 2);

  view(10, VIEW_VIEW, 1);
  ui_set_number(10, PROP_WIDTH, 280);
  ui_set_number(10, PROP_BACKGROUND_COLOR, 0x18181BFF);
  ui_set_number(10, PROP_BORDER_RIGHT_WIDTH, 1);
  ui_set_number(10, PROP_BORDER_COLOR, 0xFFFFFF14);
  ui_set_number(10, PROP_PADDING, 12);
  ui_set_number(10, PROP_GAP, 4);
  text(11, 10, "Threads", 13, 0xA1A1AAFF, 500);
  for (uint32_t index = 0; index < 6; index++) {
    uint32_t tag = 20 + index * 10;
    view(tag, VIEW_VIEW, 10);
    ui_set_number(tag, PROP_PADDING_HORIZONTAL, 10);
    ui_set_number(tag, PROP_PADDING_VERTICAL, 8);
    ui_set_number(tag, PROP_BORDER_RADIUS, 8);
    ui_set_number(tag, PROP_FOCUSABLE, 1);
    if (index == 1) ui_set_number(tag, PROP_BACKGROUND_COLOR, 0xFFFFFF10);
    if (index == 2) {
      ui_set_number(tag, PROP_BORDER_WIDTH, 2);
      ui_set_number(tag, PROP_BORDER_COLOR, 0x6366F1FF);
    }
    const char* names[] = {"Port React Native to Xbox 360", "Fix the XEX packer", "Hand-assemble Xenos shaders", "Write the focus engine", "Recreate t3code", "Ship it"};
    text(tag + 1, tag, names[index], 14, 0xFAFAFAFF, 400);
  }

  view(100, VIEW_VIEW, 1);
  ui_set_number(100, PROP_FLEX, 1);
  ui_set_number(100, PROP_PADDING, 32);
  ui_set_number(100, PROP_GAP, 16);
  text(101, 100, "React Native on the Xbox 360", 28, 0xFAFAFAFF, 600);
  text(103, 100, "This paragraph is laid out by Yoga and shaped by the text engine. It should wrap across multiple lines inside the main column, which is a flex: 1 child of a row.", 16, 0xD4D4D8FF, 400);
  view(105, VIEW_VIEW, 100);
  ui_set_number(105, PROP_BACKGROUND_COLOR, 0x4F46E5FF);
  ui_set_number(105, PROP_BORDER_RADIUS, 999);
  ui_set_number(105, PROP_PADDING_HORIZONTAL, 20);
  ui_set_number(105, PROP_PADDING_VERTICAL, 10);
  ui_set_number(105, PROP_ALIGN_SELF, 1);
  text(106, 105, "Send message", 15, 0xFFFFFFFF, 600);
  view(110, VIEW_VIEW, 100);
  ui_set_number(110, PROP_BACKGROUND_COLOR, 0x18181BFF);
  ui_set_number(110, PROP_BORDER_RADIUS, 12);
  ui_set_number(110, PROP_BORDER_WIDTH, 1);
  ui_set_number(110, PROP_BORDER_COLOR, 0xFFFFFF1F);
  ui_set_number(110, PROP_PADDING, 16);
  text(111, 110, "const view = ui_create(tag, VIEW_TEXT);", 14, 0x86EFACFF, 400);
  ui_set_string(111, PROP_FONT_FAMILY, "JetBrains Mono");
  view(120, VIEW_ACTIVITY_INDICATOR, 100);
  ui_set_number(120, PROP_WIDTH, 32);
  ui_set_number(120, PROP_HEIGHT, 32);
  ui_set_number(120, PROP_COLOR, 0xA1A1AAFF);

  UiGamepad pad = {0};
  ui_frame(16, &pad);
  pad.buttons = UI_PAD_DOWN;
  ui_frame(32, &pad);
  pad.buttons = 0;
  ui_frame(48, &pad);
  UiEvent event;
  while (ui_take_event(&event)) printf("event tag=%u id=%d\n", event.tag, event.event);
  ui_render();
  printf("rendered\n");
  return 0;
}
