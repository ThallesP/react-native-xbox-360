#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "prop-ids.h"

void ui_command_create(uint32_t tag, ViewType type);
void ui_command_set_number(uint32_t tag, PropId prop, double value);
void ui_command_set_string(uint32_t tag, PropId prop, const char* value);
void ui_command_reset(uint32_t tag, PropId prop);
void ui_command_set_text(uint32_t tag, const char* text);
void ui_command_insert(uint32_t parent, uint32_t child, uint32_t before);
void ui_command_remove(uint32_t parent, uint32_t child);
void ui_command_set_root(uint32_t tag);
void ui_command_commit(void);
void ui_command_focus(uint32_t tag);
void ui_command_scroll_to(uint32_t tag, double x, double y, bool animated);
void ui_command_show_keyboard(uint32_t tag, const char* title, const char* text);

void ui_commands_init(void);
void ui_commands_publish(void);
uint32_t ui_commands_apply(void);
