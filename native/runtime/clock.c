#include <stdint.h>
#include "clock.h"
#include "xbox.h"

static double ticksPerMs;
static uint64_t startTicks;

static uint64_t timebase(void) {
  uint32_t upper;
  uint32_t lower;
  uint32_t check;
  do {
    __asm__ volatile("mftbu %0" : "=r"(upper));
    __asm__ volatile("mftb %0" : "=r"(lower));
    __asm__ volatile("mftbu %0" : "=r"(check));
  } while (upper != check);
  return ((uint64_t)upper << 32) | lower;
}

void clock_init(void) {
  ticksPerMs = KeQueryPerformanceFrequency() / 1000.0;
  startTicks = timebase();
}

double clock_now_ms(void) {
  uint64_t elapsed = timebase() - startTicks;
  double ticks = (double)(uint32_t)(elapsed >> 32) * 4294967296.0 + (double)(uint32_t)elapsed;
  return ticks / ticksPerMs;
}
