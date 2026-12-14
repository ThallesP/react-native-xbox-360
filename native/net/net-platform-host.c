#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include "net-platform.h"

_Static_assert(sizeof(NetLock) >= sizeof(pthread_mutex_t), "NetLock must fit a pthread mutex");

void net_lock_init(NetLock* lock) {
  pthread_mutex_init((pthread_mutex_t*)lock->storage, 0);
}

void net_lock_enter(NetLock* lock) {
  pthread_mutex_lock((pthread_mutex_t*)lock->storage);
}

void net_lock_leave(NetLock* lock) {
  pthread_mutex_unlock((pthread_mutex_t*)lock->storage);
}

static void* thread_main(void* context) {
  net_tls_thread(context);
  return NULL;
}

bool net_tls_thread_start(void) {
  pthread_t thread;
  return pthread_create(&thread, NULL, thread_main, NULL) == 0;
}

bool net_random_bytes(uint8_t* bytes, uint32_t length) {
  for (uint32_t offset = 0; offset < length; offset += 256) {
    if (getentropy(bytes + offset, length - offset < 256 ? length - offset : 256) != 0) return false;
  }
  return true;
}

int64_t net_unix_time(void) {
  const char* pretended = getenv("RNX_NET_TEST_UNIX_TIME");
  return pretended ? atoll(pretended) : time(NULL);
}

void net_log(const char* line) {
  if (getenv("RNX_NET_TEST_LOG")) fprintf(stderr, "net: %s\n", line);
}
