#include "ui-lock.h"
#include <stdlib.h>
#include <string.h>
#include "ui-commands.h"
#include "ui.h"

typedef enum {
  COMMAND_CREATE,
  COMMAND_SET_NUMBER,
  COMMAND_SET_STRING,
  COMMAND_RESET,
  COMMAND_SET_TEXT,
  COMMAND_INSERT,
  COMMAND_REMOVE,
  COMMAND_SET_ROOT,
  COMMAND_COMMIT,
  COMMAND_FOCUS,
  COMMAND_SCROLL_TO,
  COMMAND_SHOW_KEYBOARD,
} CommandType;

typedef struct {
  CommandType type;
  uint32_t first;
  uint32_t second;
  uint32_t third;
  double number;
  double otherNumber;
  char* text;
  char* otherText;
} Command;

typedef struct Batch Batch;

struct Batch {
  Command* commands;
  uint32_t count;
  uint32_t capacity;
  Batch* next;
};

static Batch* building;
static Batch* publishedHead;
static Batch* publishedTail;
static UiLock publishedLock;

void ui_commands_init(void) {
  ui_lock_init(&publishedLock);
}

static char* copy_text(const char* text) {
  if (!text) return 0;
  size_t length = strlen(text);
  char* copy = malloc(length + 1);
  memcpy(copy, text, length + 1);
  return copy;
}

static Command* push(CommandType type, uint32_t first, uint32_t second, uint32_t third) {
  if (!building) building = calloc(1, sizeof(Batch));
  if (building->count == building->capacity) {
    building->capacity = building->capacity ? building->capacity * 2 : 256;
    building->commands = realloc(building->commands, building->capacity * sizeof(Command));
  }
  Command* command = &building->commands[building->count++];
  *command = (Command){type, first, second, third, 0, 0, 0, 0};
  return command;
}

void ui_command_create(uint32_t tag, ViewType type) {
  push(COMMAND_CREATE, tag, type, 0);
}

void ui_command_set_number(uint32_t tag, PropId prop, double value) {
  push(COMMAND_SET_NUMBER, tag, prop, 0)->number = value;
}

void ui_command_set_string(uint32_t tag, PropId prop, const char* value) {
  push(COMMAND_SET_STRING, tag, prop, 0)->text = copy_text(value);
}

void ui_command_reset(uint32_t tag, PropId prop) {
  push(COMMAND_RESET, tag, prop, 0);
}

void ui_command_set_text(uint32_t tag, const char* text) {
  push(COMMAND_SET_TEXT, tag, 0, 0)->text = copy_text(text);
}

void ui_command_insert(uint32_t parent, uint32_t child, uint32_t before) {
  push(COMMAND_INSERT, parent, child, before);
}

void ui_command_remove(uint32_t parent, uint32_t child) {
  push(COMMAND_REMOVE, parent, child, 0);
}

void ui_command_set_root(uint32_t tag) {
  push(COMMAND_SET_ROOT, tag, 0, 0);
}

void ui_command_commit(void) {
  push(COMMAND_COMMIT, 0, 0, 0);
}

void ui_command_focus(uint32_t tag) {
  push(COMMAND_FOCUS, tag, 0, 0);
}

void ui_command_scroll_to(uint32_t tag, double x, double y, bool animated) {
  Command* command = push(COMMAND_SCROLL_TO, tag, animated, 0);
  command->number = x;
  command->otherNumber = y;
}

void ui_command_show_keyboard(uint32_t tag, const char* title, const char* text) {
  Command* command = push(COMMAND_SHOW_KEYBOARD, tag, 0, 0);
  command->text = copy_text(title);
  command->otherText = copy_text(text);
}

void ui_commands_publish(void) {
  if (!building || building->count == 0) return;
  ui_lock_enter(&publishedLock);
  if (publishedTail) publishedTail->next = building;
  else publishedHead = building;
  publishedTail = building;
  ui_lock_leave(&publishedLock);
  building = 0;
}

static void apply(const Command* command) {
  switch (command->type) {
    case COMMAND_CREATE:
      ui_create(command->first, (ViewType)command->second);
      break;
    case COMMAND_SET_NUMBER:
      ui_set_number(command->first, (PropId)command->second, command->number);
      break;
    case COMMAND_SET_STRING:
      ui_set_string(command->first, (PropId)command->second, command->text);
      break;
    case COMMAND_RESET:
      ui_reset_prop(command->first, (PropId)command->second);
      break;
    case COMMAND_SET_TEXT:
      ui_set_text(command->first, command->text);
      break;
    case COMMAND_INSERT:
      ui_insert(command->first, command->second, command->third);
      break;
    case COMMAND_REMOVE:
      ui_remove(command->first, command->second);
      break;
    case COMMAND_SET_ROOT:
      ui_set_root(command->first);
      break;
    case COMMAND_COMMIT:
      ui_commit();
      break;
    case COMMAND_FOCUS:
      ui_focus(command->first);
      break;
    case COMMAND_SCROLL_TO:
      ui_scroll_to(command->first, (float)command->number, (float)command->otherNumber, command->second != 0);
      break;
    case COMMAND_SHOW_KEYBOARD:
      ui_show_keyboard(command->first, command->text, command->otherText);
      break;
  }
}

uint32_t ui_commands_apply(void) {
  ui_lock_enter(&publishedLock);
  Batch* batch = publishedHead;
  publishedHead = 0;
  publishedTail = 0;
  ui_lock_leave(&publishedLock);
  uint32_t applied = 0;
  while (batch) {
    for (uint32_t index = 0; index < batch->count; index++) {
      apply(&batch->commands[index]);
      free(batch->commands[index].text);
      free(batch->commands[index].otherText);
    }
    applied += batch->count;
    Batch* next = batch->next;
    free(batch->commands);
    free(batch);
    batch = next;
  }
  return applied;
}
