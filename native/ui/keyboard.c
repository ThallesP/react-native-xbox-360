#include <stdlib.h>
#include <string.h>
#include "ui-internal.h"
#include "xbox.h"

#define KEYBOARD_MAX_CHARS 1024
#define ERROR_IO_INCOMPLETE 996

static uint16_t title[256];
static uint16_t defaultText[KEYBOARD_MAX_CHARS];
static uint16_t result[KEYBOARD_MAX_CHARS + 1];
static XOVERLAPPED overlapped;
static uint32_t targetTag;
static bool isOpen;

static void utf8_to_utf16(const char* source, uint16_t* destination, uint32_t capacity) {
  uint32_t length = 0;
  const uint8_t* bytes = (const uint8_t*)source;
  while (*bytes && length + 1 < capacity) {
    uint32_t codepoint = *bytes++;
    if (codepoint >= 0xF0) {
      codepoint = ((codepoint & 0x07) << 18) | ((bytes[0] & 0x3F) << 12) | ((bytes[1] & 0x3F) << 6) | (bytes[2] & 0x3F);
      bytes += 3;
    } else if (codepoint >= 0xE0) {
      codepoint = ((codepoint & 0x0F) << 12) | ((bytes[0] & 0x3F) << 6) | (bytes[1] & 0x3F);
      bytes += 2;
    } else if (codepoint >= 0xC0) {
      codepoint = ((codepoint & 0x1F) << 6) | (bytes[0] & 0x3F);
      bytes += 1;
    }
    destination[length++] = codepoint > 0xFFFF ? '?' : (uint16_t)codepoint;
  }
  destination[length] = 0;
}

static char* utf16_to_utf8(const uint16_t* source) {
  uint32_t length = 0;
  while (source[length]) length++;
  char* text = malloc(length * 3 + 1);
  char* cursor = text;
  for (uint32_t index = 0; index < length; index++) {
    uint32_t codepoint = source[index];
    if (codepoint < 0x80) {
      *cursor++ = (char)codepoint;
    } else if (codepoint < 0x800) {
      *cursor++ = (char)(0xC0 | (codepoint >> 6));
      *cursor++ = (char)(0x80 | (codepoint & 0x3F));
    } else {
      *cursor++ = (char)(0xE0 | (codepoint >> 12));
      *cursor++ = (char)(0x80 | ((codepoint >> 6) & 0x3F));
      *cursor++ = (char)(0x80 | (codepoint & 0x3F));
    }
  }
  *cursor = 0;
  return text;
}

void keyboard_open(View* view, const char* keyboardTitle, const char* text) {
  if (isOpen) return;
  utf8_to_utf16(keyboardTitle, title, 256);
  utf8_to_utf16(text, defaultText, KEYBOARD_MAX_CHARS);
  memset(&overlapped, 0, sizeof(overlapped));
  memset(result, 0, sizeof(result));
  uint32_t maxLength = view->maxLength && view->maxLength < KEYBOARD_MAX_CHARS ? view->maxLength : KEYBOARD_MAX_CHARS;
  uint32_t status = XamShowKeyboardUI(0, 0, defaultText, title, title, result, maxLength, &overlapped);
  if (status != 0 && status != 997) return;
  targetTag = view->tag;
  isOpen = true;
}

void ui_show_keyboard(uint32_t tag, const char* keyboardTitle, const char* text) {
  View* view = view_lookup(tag);
  if (view) keyboard_open(view, keyboardTitle, text);
}

bool keyboard_is_open(void) {
  return isOpen;
}

void keyboard_frame(void) {
  if (!isOpen) return;
  uint32_t transferred = 0;
  uint32_t status = XamGetOverlappedResult(&overlapped, &transferred, 0);
  if (status == ERROR_IO_INCOMPLETE || status == 997) return;
  isOpen = false;
  View* view = view_lookup(targetTag);
  if (!view || status != 0) return;
  char* text = utf16_to_utf8(result);
  float none[] = {0};
  events_push(view, EVENT_CHANGE_TEXT, none, 0, text);
  events_push(view, EVENT_SUBMIT_EDITING, none, 0, text);
  free(text);
}
