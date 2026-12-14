#include <string.h>
#include <time.h>
#include "net-platform.h"
#include "net-socket.h"
#include "net-xam.h"

#define TLS_THREAD_STACK (256u * 1024)
#define TLS_THREAD_PROCESSOR_MASK (1u << 5)
#define RANDOM_CHUNK_SIZE 64

_Static_assert(sizeof(NetLock) >= sizeof(X_RTL_CRITICAL_SECTION), "NetLock must fit a critical section");

uint64_t libc_timebase(void);
void net_tls_thread_entry(void* context);

void net_lock_init(NetLock* lock) {
  RtlInitializeCriticalSection((X_RTL_CRITICAL_SECTION*)lock->storage);
}

void net_lock_enter(NetLock* lock) {
  RtlEnterCriticalSection((X_RTL_CRITICAL_SECTION*)lock->storage);
}

void net_lock_leave(NetLock* lock) {
  RtlLeaveCriticalSection((X_RTL_CRITICAL_SECTION*)lock->storage);
}

bool net_tls_thread_start(void) {
  HANDLE thread;
  uint32_t threadId;
  if (ExCreateThread(&thread, TLS_THREAD_STACK, &threadId, 0, net_tls_thread_entry, 0, 0) < 0) return false;
  void* threadObject = 0;
  if (ObReferenceObjectByHandle(thread, 0, &threadObject) != 0) return true;
  uint32_t previousAffinity = 0;
  KeSetAffinityThread(threadObject, TLS_THREAD_PROCESSOR_MASK, &previousAffinity);
  ObDereferenceObject(threadObject);
  return true;
}

static bool is_all_zero(const uint8_t* bytes, uint32_t length) {
  uint8_t combined = 0;
  for (uint32_t index = 0; index < length; index++) combined |= bytes[index];
  return combined == 0;
}

static bool random_chunk(uint8_t* bytes, uint32_t length) {
  uint8_t fromKernel[RANDOM_CHUNK_SIZE] = {0};
  uint8_t fromNetwork[RANDOM_CHUNK_SIZE] = {0};
  XeCryptRandom(fromKernel, RANDOM_CHUNK_SIZE);
  if (net_socket_startup()) NetDll_XNetRandom(XNCALLER_TITLE, fromNetwork, RANDOM_CHUNK_SIZE);
  if (is_all_zero(fromKernel, RANDOM_CHUNK_SIZE) && is_all_zero(fromNetwork, RANDOM_CHUNK_SIZE)) return false;
  uint64_t ticks = libc_timebase();
  for (uint32_t index = 0; index < length; index++) bytes[index] = fromKernel[index] ^ fromNetwork[index] ^ (uint8_t)(ticks >> (index % 8 * 8));
  return true;
}

bool net_random_bytes(uint8_t* bytes, uint32_t length) {
  for (uint32_t offset = 0; offset < length; offset += RANDOM_CHUNK_SIZE) {
    uint32_t chunkLength = length - offset < RANDOM_CHUNK_SIZE ? length - offset : RANDOM_CHUNK_SIZE;
    if (!random_chunk(bytes + offset, chunkLength)) return false;
  }
  return true;
}

int64_t net_unix_time(void) {
  return time(NULL);
}

void net_log(const char* line) {
  DbgPrint("RNX: net: %s\n", line);
}
