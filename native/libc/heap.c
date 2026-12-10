#include <stddef.h>
#include <stdint.h>
#include "xbox.h"

#ifndef LIBC_HEAP_SIZE_IN_BYTES
#define LIBC_HEAP_SIZE_IN_BYTES (128u << 20)
#endif

#define HEAP_COMMIT_STEP_IN_BYTES (1u << 20)

static uint8_t* heapBase;
static uint32_t heapUsedBytes;
static uint32_t heapCommittedBytes;

void* libc_heap_grow(ptrdiff_t increment) {
  void* const failure = (void*)-1;
  if (increment < 0) return failure;
  if (!heapBase) {
    void* base = 0;
    uint32_t size = LIBC_HEAP_SIZE_IN_BYTES;
    if (NtAllocateVirtualMemory(&base, &size, MEM_RESERVE | MEM_LARGE_PAGES, PAGE_READWRITE, 0) < 0) return failure;
    heapBase = base;
  }
  if ((uint32_t)increment > LIBC_HEAP_SIZE_IN_BYTES - heapUsedBytes) return failure;
  uint32_t usedBytes = heapUsedBytes + increment;
  if (usedBytes > heapCommittedBytes) {
    void* address = heapBase + heapCommittedBytes;
    uint32_t missingBytes = usedBytes - heapCommittedBytes;
    uint32_t size = (missingBytes + HEAP_COMMIT_STEP_IN_BYTES - 1) & ~(HEAP_COMMIT_STEP_IN_BYTES - 1);
    if (size > LIBC_HEAP_SIZE_IN_BYTES - heapCommittedBytes) size = LIBC_HEAP_SIZE_IN_BYTES - heapCommittedBytes;
    if (NtAllocateVirtualMemory(&address, &size, MEM_COMMIT | MEM_LARGE_PAGES, PAGE_READWRITE, 0) < 0) return failure;
    heapCommittedBytes += size;
  }
  void* previousBreak = heapBase + heapUsedBytes;
  heapUsedBytes = usedBytes;
  return previousBreak;
}

uint32_t libc_heap_committed_bytes(void) {
  return heapCommittedBytes;
}
