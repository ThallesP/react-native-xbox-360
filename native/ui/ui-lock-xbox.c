#include "ui-lock.h"
#include "xbox.h"

_Static_assert(sizeof(UiLock) >= sizeof(X_RTL_CRITICAL_SECTION), "UiLock must fit a critical section");

void ui_lock_init(UiLock* lock) {
  RtlInitializeCriticalSection((X_RTL_CRITICAL_SECTION*)lock->storage);
}

void ui_lock_enter(UiLock* lock) {
  RtlEnterCriticalSection((X_RTL_CRITICAL_SECTION*)lock->storage);
}

void ui_lock_leave(UiLock* lock) {
  RtlLeaveCriticalSection((X_RTL_CRITICAL_SECTION*)lock->storage);
}
