#pragma once

#include <stdint.h>

typedef struct {
  uint64_t storage[8];
} UiLock;

void ui_lock_init(UiLock* lock);
void ui_lock_enter(UiLock* lock);
void ui_lock_leave(UiLock* lock);
