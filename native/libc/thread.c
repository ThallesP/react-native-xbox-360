#include <sched.h>
#include <time.h>
#include "locale_impl.h"
#include "pthread_impl.h"
#include "xbox.h"

enum { SLOT_UNALLOCATED, SLOT_ALLOCATING, SLOT_READY };

static volatile int threadSlotState;
static uint32_t threadSlot;
static volatile int threadCount;

static void thread_relax(void) {
  LARGE_INTEGER oneMillisecond = {-10000};
  KeDelayExecutionThread(0, 0, &oneMillisecond);
}

static uint32_t thread_slot(void) {
  while (threadSlotState != SLOT_READY) {
    if (a_cas(&threadSlotState, SLOT_UNALLOCATED, SLOT_ALLOCATING) != SLOT_UNALLOCATED) {
      thread_relax();
      continue;
    }
    threadSlot = KeTlsAlloc();
    libc.threaded = 1;
    libc.need_locks = 1;
    a_store(&threadSlotState, SLOT_READY);
  }
  return threadSlot;
}

uintptr_t libc_thread_pointer(void) {
  uint32_t slot = thread_slot();
  struct pthread* self = (struct pthread*)KeTlsGetValue(slot);
  if (self) return (uintptr_t)self;
  self = calloc(1, sizeof(struct pthread));
  if (!self) a_crash();
  self->self = self;
  self->tid = a_fetch_add(&threadCount, 1) + 1;
  self->locale = (locale_t)&__c_dot_utf8_locale;
  KeTlsSetValue(slot, (uint32_t)self);
  return (uintptr_t)self;
}

long libc_syscall(long number, long a, long b, long c, long d, long e, long f) {
  if (number != SYS_futex) return -ENOSYS;
  if ((b & ~FUTEX_PRIVATE) == FUTEX_WAIT && *(volatile int*)a == (int)c) thread_relax();
  return 0;
}

int sched_yield(void) {
  NtYieldExecution();
  return 0;
}

int pthread_mutex_init(pthread_mutex_t* restrict mutex, const pthread_mutexattr_t* restrict attributes) {
  *mutex = (pthread_mutex_t){0};
  return 0;
}

int pthread_mutex_destroy(pthread_mutex_t* mutex) {
  return 0;
}

int pthread_mutex_trylock(pthread_mutex_t* mutex) {
  return a_cas(&mutex->_m_lock, 0, 1) ? EBUSY : 0;
}

int pthread_mutex_lock(pthread_mutex_t* mutex) {
  while (a_cas(&mutex->_m_lock, 0, 1)) thread_relax();
  return 0;
}

int pthread_mutex_unlock(pthread_mutex_t* mutex) {
  a_store(&mutex->_m_lock, 0);
  return 0;
}

int pthread_cond_init(pthread_cond_t* restrict condition, const pthread_condattr_t* restrict attributes) {
  *condition = (pthread_cond_t){0};
  return 0;
}

int pthread_cond_destroy(pthread_cond_t* condition) {
  return 0;
}

int pthread_cond_broadcast(pthread_cond_t* condition) {
  a_inc(&condition->_c_seq);
  return 0;
}

int pthread_cond_signal(pthread_cond_t* condition) {
  return pthread_cond_broadcast(condition);
}

static int deadline_passed(const struct timespec* deadline) {
  struct timespec now;
  clock_gettime(CLOCK_REALTIME, &now);
  return now.tv_sec > deadline->tv_sec || (now.tv_sec == deadline->tv_sec && now.tv_nsec >= deadline->tv_nsec);
}

int pthread_cond_timedwait(pthread_cond_t* restrict condition, pthread_mutex_t* restrict mutex, const struct timespec* restrict deadline) {
  int sequence = condition->_c_seq;
  int result = 0;
  pthread_mutex_unlock(mutex);
  while (condition->_c_seq == sequence) {
    if (deadline && deadline_passed(deadline)) {
      result = ETIMEDOUT;
      break;
    }
    thread_relax();
  }
  pthread_mutex_lock(mutex);
  return result;
}

int pthread_cond_wait(pthread_cond_t* restrict condition, pthread_mutex_t* restrict mutex) {
  return pthread_cond_timedwait(condition, mutex, 0);
}
