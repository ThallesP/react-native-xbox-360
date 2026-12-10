#include <stdint.h>

#define TWO_POW_63 9223372036854775808.0

static double unsigned_to_double(uint64_t value) {
  if ((int64_t)value >= 0) return (double)(int64_t)value;
  return (double)(int64_t)(value >> 1 | (value & 1)) * 2.0;
}

double __floatundidf(uint64_t value) {
  return unsigned_to_double(value);
}

float __floatundisf(uint64_t value) {
  if (value < (1ull << 53)) return (float)(double)(int64_t)value;
  uint64_t rounded = value >> 11 | ((value & 0x7FF) != 0);
  return (float)((double)(int64_t)rounded * 2048.0);
}

float __floatdisf(int64_t value) {
  if (value >= 0) return __floatundisf(value);
  return -__floatundisf(-(uint64_t)value);
}

uint64_t __fixunsdfdi(double value) {
  if (!(value > 0)) return 0;
  if (value < TWO_POW_63) return (uint64_t)(int64_t)value;
  return (uint64_t)(int64_t)(value - TWO_POW_63) | 1ull << 63;
}

uint64_t __fixunssfdi(float value) {
  return __fixunsdfdi(value);
}
