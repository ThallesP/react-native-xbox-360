#include "ui-internal.h"

void keyboard_open(View* view, const char* title, const char* text) {
  events_push(view, EVENT_CHANGE_TEXT, 0, 0, "typed on host");
  events_push(view, EVENT_SUBMIT_EDITING, 0, 0, "typed on host");
}

void ui_show_keyboard(uint32_t tag, const char* title, const char* text) {
  View* view = view_lookup(tag);
  if (view) keyboard_open(view, title, text);
}

bool keyboard_is_open(void) {
  return false;
}

void keyboard_frame(void) {}
