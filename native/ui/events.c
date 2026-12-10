#include "ui-lock.h"
#include <stdlib.h>
#include <string.h>
#include "ui-internal.h"

#define EVENT_QUEUE_SIZE 1024
#define INPUT_QUEUE_SIZE 256

static UiEvent events[EVENT_QUEUE_SIZE];
static uint32_t eventHead;
static uint32_t eventTail;
static UiInput inputs[INPUT_QUEUE_SIZE];
static UiLock queueLock;

void events_init(void) {
  ui_lock_init(&queueLock);
}
static uint32_t inputHead;
static uint32_t inputTail;

bool events_wants(const View* view, EventId event) {
  return (view->eventMask & (1u << event)) != 0;
}

void events_push(View* view, EventId event, const float* values, uint32_t valueCount, const char* text) {
  if (!events_wants(view, event)) return;
  ui_lock_enter(&queueLock);
  uint32_t next = (eventTail + 1) % EVENT_QUEUE_SIZE;
  if (next == eventHead) {
    ui_lock_leave(&queueLock);
    return;
  }
  UiEvent* slot = &events[eventTail];
  slot->tag = view->tag;
  slot->event = event;
  slot->valueCount = valueCount > UI_EVENT_MAX_VALUES ? UI_EVENT_MAX_VALUES : valueCount;
  for (uint32_t index = 0; index < slot->valueCount; index++) slot->values[index] = values[index];
  slot->text = 0;
  if (text) {
    size_t length = strlen(text);
    slot->text = malloc(length + 1);
    memcpy(slot->text, text, length + 1);
  }
  eventTail = next;
  ui_lock_leave(&queueLock);
}

void events_push_input(InputButton button, bool isPressed) {
  ui_lock_enter(&queueLock);
  uint32_t next = (inputTail + 1) % INPUT_QUEUE_SIZE;
  if (next != inputHead) {
    inputs[inputTail] = (UiInput){button, isPressed};
    inputTail = next;
  }
  ui_lock_leave(&queueLock);
}

bool ui_take_event(UiEvent* event) {
  ui_lock_enter(&queueLock);
  bool hasEvent = eventHead != eventTail;
  if (hasEvent) {
    *event = events[eventHead];
    eventHead = (eventHead + 1) % EVENT_QUEUE_SIZE;
  }
  ui_lock_leave(&queueLock);
  return hasEvent;
}

void ui_free_event(UiEvent* event) {
  free(event->text);
  event->text = 0;
}

bool ui_take_input(UiInput* input) {
  ui_lock_enter(&queueLock);
  bool hasInput = inputHead != inputTail;
  if (hasInput) {
    *input = inputs[inputHead];
    inputHead = (inputHead + 1) % INPUT_QUEUE_SIZE;
  }
  ui_lock_leave(&queueLock);
  return hasInput;
}
