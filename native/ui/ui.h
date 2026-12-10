#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "prop-ids.h"

#define UI_EVENT_MAX_VALUES 6

#define UI_PAD_UP 0x0001
#define UI_PAD_DOWN 0x0002
#define UI_PAD_LEFT 0x0004
#define UI_PAD_RIGHT 0x0008
#define UI_PAD_START 0x0010
#define UI_PAD_BACK 0x0020
#define UI_PAD_LEFT_THUMB 0x0040
#define UI_PAD_RIGHT_THUMB 0x0080
#define UI_PAD_LEFT_SHOULDER 0x0100
#define UI_PAD_RIGHT_SHOULDER 0x0200
#define UI_PAD_A 0x1000
#define UI_PAD_B 0x2000
#define UI_PAD_X 0x4000
#define UI_PAD_Y 0x8000
#define UI_PAD_LEFT_TRIGGER 0x10000
#define UI_PAD_RIGHT_TRIGGER 0x20000

typedef struct View View;

typedef struct {
  uint32_t tag;
  EventId event;
  float values[UI_EVENT_MAX_VALUES];
  uint32_t valueCount;
  char* text;
} UiEvent;

typedef struct {
  InputButton button;
  bool isPressed;
} UiInput;

typedef struct {
  uint32_t buttons;
  float leftStickX;
  float leftStickY;
  float rightStickX;
  float rightStickY;
  float leftTrigger;
  float rightTrigger;
} UiGamepad;

typedef struct {
  const char* family;
  uint16_t weight;
  bool italic;
  const uint8_t* ttf;
} UiFont;

typedef struct {
  uint32_t id;
  uint32_t width;
  uint32_t height;
  const uint32_t* rgba;
} UiImageAsset;

void ui_init(const UiFont* fonts, uint32_t fontCount);
void ui_register_image(const UiImageAsset* asset);

View* ui_find(uint32_t tag);
void ui_create(uint32_t tag, ViewType type);
void ui_set_number(uint32_t tag, PropId prop, double value);
void ui_set_string(uint32_t tag, PropId prop, const char* value);
void ui_reset_prop(uint32_t tag, PropId prop);
void ui_set_text(uint32_t tag, const char* utf8);
void ui_insert(uint32_t parentTag, uint32_t childTag, uint32_t beforeTag);
void ui_remove(uint32_t parentTag, uint32_t childTag);
void ui_set_root(uint32_t tag);
void ui_commit(void);
void ui_measure(uint32_t tag, float out[6]);
void ui_focus(uint32_t tag);
void ui_scroll_to(uint32_t tag, float x, float y, bool animated);
void ui_show_keyboard(uint32_t tag, const char* title, const char* text);

void ui_frame(double nowMs, const UiGamepad* gamepad);
void ui_set_overlay(const char* text);
uint32_t ui_view_count(void);
void ui_lock(void);
void ui_unlock(void);
bool ui_needs_render(void);
void ui_render(void);

bool ui_take_event(UiEvent* event);
bool ui_take_input(UiInput* input);
void ui_free_event(UiEvent* event);
