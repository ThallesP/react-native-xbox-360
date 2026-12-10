#include <pthread.h>
#include "ui-lock.h"

_Static_assert(sizeof(UiLock) >= sizeof(pthread_mutex_t), "UiLock must fit a pthread mutex");

void ui_lock_init(UiLock* lock) {
  pthread_mutex_init((pthread_mutex_t*)lock->storage, 0);
}

void ui_lock_enter(UiLock* lock) {
  pthread_mutex_lock((pthread_mutex_t*)lock->storage);
}

void ui_lock_leave(UiLock* lock) {
  pthread_mutex_unlock((pthread_mutex_t*)lock->storage);
}
