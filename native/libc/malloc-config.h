#pragma once

#include <stddef.h>
#include "xbox.h"

void* libc_heap_grow(ptrdiff_t increment);

#define HAVE_MMAP 0
#define HAVE_MREMAP 0
#define HAVE_MORECORE 1
#define MORECORE libc_heap_grow
#define MORECORE_CONTIGUOUS 1
#define MORECORE_CANNOT_TRIM 1
#define NO_MALLOC_STATS 1
#define LACKS_SYS_MMAN_H 1
#define LACKS_FCNTL_H 1
#define LACKS_SYS_PARAM_H 1
#define LACKS_SCHED_H 1
#define malloc_getpagesize 65536

#define USE_LOCKS 2
#define MLOCK_T X_RTL_CRITICAL_SECTION
#define INITIAL_LOCK(lock) (RtlInitializeCriticalSection(lock), 0)
#define DESTROY_LOCK(lock) 0
#define ACQUIRE_LOCK(lock) (RtlEnterCriticalSection(lock), 0)
#define RELEASE_LOCK(lock) RtlLeaveCriticalSection(lock)
#define TRY_LOCK(lock) RtlTryEnterCriticalSection(lock)

static MLOCK_T malloc_global_mutex;

__attribute__((constructor(101))) static void malloc_global_mutex_init(void) {
  RtlInitializeCriticalSection(&malloc_global_mutex);
}
