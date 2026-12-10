#include <stdbool.h>
#include <stdint.h>

static volatile int atomicLock;

static void atomic_acquire(void) {
  while (__sync_lock_test_and_set(&atomicLock, 1)) {}
}

static void atomic_release(void) {
  __sync_lock_release(&atomicLock);
}

uint64_t __atomic_load_8(const volatile uint64_t* target, int order) {
  atomic_acquire();
  uint64_t value = *target;
  atomic_release();
  return value;
}

void __atomic_store_8(volatile uint64_t* target, uint64_t value, int order) {
  atomic_acquire();
  *target = value;
  atomic_release();
}

uint64_t __atomic_exchange_8(volatile uint64_t* target, uint64_t value, int order) {
  atomic_acquire();
  uint64_t previous = *target;
  *target = value;
  atomic_release();
  return previous;
}

bool __atomic_compare_exchange_8(volatile uint64_t* target, uint64_t* expected, uint64_t desired, int successOrder, int failureOrder) {
  atomic_acquire();
  uint64_t current = *target;
  bool isEqual = current == *expected;
  if (isEqual) *target = desired;
  atomic_release();
  *expected = current;
  return isEqual;
}

#define ATOMIC_FETCH(name, operator) \
  uint64_t __atomic_fetch_##name##_8(volatile uint64_t* target, uint64_t value, int order) { \
    atomic_acquire(); \
    uint64_t previous = *target; \
    *target = previous operator value; \
    atomic_release(); \
    return previous; \
  }

ATOMIC_FETCH(add, +)
ATOMIC_FETCH(sub, -)
ATOMIC_FETCH(and, &)
ATOMIC_FETCH(or, |)
ATOMIC_FETCH(xor, ^)
