#define _GNU_SOURCE
#include <errno.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include "xbox.h"

uint64_t libc_timebase(void);

const char __utc[] = "UTC";

static uint64_t unix_time_in_100ns(void) {
  LARGE_INTEGER systemTime;
  KeQuerySystemTime(&systemTime);
  return (uint64_t)systemTime.QuadPart - 116444736000000000ULL;
}

static uint64_t timebase_frequency(void) {
  static uint32_t frequency;
  if (!frequency) frequency = KeQueryPerformanceFrequency();
  return frequency;
}

int clock_gettime(clockid_t clock, struct timespec* time) {
  if (clock == CLOCK_REALTIME) {
    uint64_t now = unix_time_in_100ns();
    time->tv_sec = now / 10000000;
    time->tv_nsec = (now % 10000000) * 100;
    return 0;
  }
  uint64_t ticks = libc_timebase();
  uint64_t frequency = timebase_frequency();
  time->tv_sec = ticks / frequency;
  time->tv_nsec = (ticks % frequency) * 1000000000ULL / frequency;
  return 0;
}

int gettimeofday(struct timeval* restrict time, void* restrict zone) {
  if (!time) return 0;
  uint64_t now = unix_time_in_100ns();
  time->tv_sec = now / 10000000;
  time->tv_usec = (now % 10000000) / 10;
  return 0;
}

time_t time(time_t* result) {
  time_t now = unix_time_in_100ns() / 10000000;
  if (result) *result = now;
  return now;
}

clock_t clock(void) {
  uint64_t ticks = libc_timebase();
  uint64_t frequency = timebase_frequency();
  return ticks / frequency * CLOCKS_PER_SEC + ticks % frequency * CLOCKS_PER_SEC / frequency;
}

struct tm* localtime_r(const time_t* restrict time, struct tm* restrict result) {
  return gmtime_r(time, result);
}

struct tm* localtime(const time_t* time) {
  return gmtime(time);
}

time_t mktime(struct tm* time) {
  return timegm(time);
}

int nanosleep(const struct timespec* duration, struct timespec* remaining) {
  LARGE_INTEGER interval = {-((int64_t)duration->tv_sec * 10000000 + duration->tv_nsec / 100)};
  KeDelayExecutionThread(0, 0, &interval);
  if (remaining) *remaining = (struct timespec){0};
  return 0;
}

int usleep(unsigned microseconds) {
  return nanosleep(&(struct timespec){microseconds / 1000000, microseconds % 1000000 * 1000}, 0);
}

unsigned sleep(unsigned seconds) {
  nanosleep(&(struct timespec){seconds, 0}, 0);
  return 0;
}
