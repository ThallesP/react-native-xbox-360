#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
  uint64_t storage[8];
} NetLock;

void net_lock_init(NetLock* lock);
void net_lock_enter(NetLock* lock);
void net_lock_leave(NetLock* lock);

void net_tls_thread(void* context);
bool net_tls_thread_start(void);

bool net_random_bytes(uint8_t* bytes, uint32_t length);
int64_t net_unix_time(void);
void net_log(const char* line);
