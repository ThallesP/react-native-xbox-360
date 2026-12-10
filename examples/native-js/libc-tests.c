#include "libc-tests.h"

#include <errno.h>
#include <inttypes.h>
#include <math.h>
#include <setjmp.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <wchar.h>
#include "xbox.h"

#define WORKER_COUNT 3
#define WORKER_ROUNDS 40000
#define WORKER_SLOTS 64

void libc_tests_worker_entry(void);

static int failureCount;
static uint32_t randomState = 99;
static jmp_buf jumpBuffer;
static volatile int workerCorruptions;
static volatile int finishedWorkers;
static volatile int workerErrno[WORKER_COUNT];

static void check(const char* name, int isOk) {
  if (!isOk) failureCount++;
  printf("%s %s\n", isOk ? "PASS" : "FAIL", name);
}

static void check_text(const char* name, const char* actual, const char* expected) {
  int isEqual = strcmp(actual, expected) == 0;
  if (!isEqual) printf("INFO %s: got [%s], expected [%s]\n", name, actual, expected);
  check(name, isEqual);
}

static uint32_t random32(void) {
  randomState = randomState * 1664525u + 1013904223u;
  return randomState;
}

static uint64_t random64(void) {
  uint64_t high = random32();
  return high << 32 | random32();
}

static uint64_t divide_bitwise(uint64_t dividend, uint64_t divisor, uint64_t* remainder) {
  uint64_t quotient = 0;
  uint64_t rest = 0;
  for (int bit = 63; bit >= 0; bit--) {
    rest = rest << 1 | (dividend >> bit & 1);
    if (rest < divisor) continue;
    rest -= divisor;
    quotient |= 1ull << bit;
  }
  *remainder = rest;
  return quotient;
}

static void test_int64(void) {
  int mismatches = 0;
  for (int round = 0; round < 20000; round++) {
    volatile uint64_t dividend = random64() >> (random32() % 64);
    volatile uint64_t divisor = random64() >> (random32() % 64) | 1;
    uint64_t remainder;
    uint64_t quotient = divide_bitwise(dividend, divisor, &remainder);
    if (dividend / divisor != quotient || dividend % divisor != remainder) mismatches++;
    volatile int64_t signedDividend = -(int64_t)(dividend >> 1);
    volatile int64_t signedDivisor = (int64_t)(divisor >> 1 | 1);
    quotient = divide_bitwise(dividend >> 1, divisor >> 1 | 1, &remainder);
    if (signedDividend / signedDivisor != -(int64_t)quotient || signedDividend % signedDivisor != -(int64_t)remainder) mismatches++;
    if (signedDividend / -signedDivisor != (int64_t)quotient || signedDividend % -signedDivisor != -(int64_t)remainder) mismatches++;
  }
  check("int64 division and modulo", mismatches == 0);

  volatile uint64_t low = 0xFFFFFFFFull;
  volatile uint64_t value = 0x123456789ABCDEFull;
  volatile int64_t negative = -0x123456789ABCDEFll;
  volatile int shift = 36;
  check("int64 carry, shifts, multiply", low + 1 == 0x100000000ull && value << shift == 0x9ABCDEF000000000ull && value >> shift == 0x123456 && negative >> shift == -0x123457 && value * 1000003ull == 0x7530ECA8640F838Dull);

  volatile double large = 1e18;
  volatile int64_t wide = 1234567890123456789ll;
  volatile uint64_t unsignedWide = 0xFFFFFFFFFFFFF800ull;
  volatile double beyondSigned = 9.3e18;
  check("int64 and double conversions", (int64_t)large == 1000000000000000000ll && (double)wide == 1234567890123456789.0 && (double)unsignedWide == 18446744073709549568.0 && (float)unsignedWide == 18446744073709551616.0f && (uint64_t)beyondSigned == 9300000000000000000ull);
}

static void test_printf(void) {
  char text[256];
  snprintf(text, sizeof text, "%d %5d|%-5d|%05d %u %x %X %#o %c %s %10.3s|", -42, 42, 42, 42, 4000000000u, 0xbeef, 0xBEEF, 8, 'x', "str", "truncate");
  check_text("printf integers", text, "-42    42|42   |00042 4000000000 beef BEEF 010 x str        tru|");
  snprintf(text, sizeof text, "%lld %llu %llx %zu %td %" PRId64 " %p", -9223372036854775807ll - 1, 18446744073709551615ull, 0x123456789abcdefull, (size_t)123, (ptrdiff_t)-5, (int64_t)1 << 40, (void*)0x82000000);
  check_text("printf 64-bit", text, "-9223372036854775808 18446744073709551615 123456789abcdef 123 -5 1099511627776 0x82000000");
  snprintf(text, sizeof text, "%f %.2f %e %g %g %g %.17g %a %10.4f|%-10.1f|%+.0f", 3.14159265358979, -0.005, 12345.6789, 0.0001, 1e20, 123456789.0, 0.1, 1.0, 2.5, 2.5, 2.5);
  check_text("printf floats", text, "3.141593 -0.01 1.234568e+04 0.0001 1e+20 1.23457e+08 0.10000000000000001 0x1p+0     2.5000|2.5       |+2");
  snprintf(text, sizeof text, "%.0f %.0f %.0f %.0f %.1f %#.0f %5.0f|%.0e", 62.4, 62.5, 63.5, 0.4, 62.44, 62.4, 7.6, 62.4);
  check_text("printf without decimals", text, "62 62 64 0 62.4 62.     8|6e+01");
  snprintf(text, sizeof text, "%g %g %g %f %Lf %.3Lg", INFINITY, -INFINITY, NAN, 1e15, (long double)1.5, (long double)2.0 / 3);
  check_text("printf special floats and long double", text, "inf -inf nan 1000000000000000.000000 1.500000 0.667");
  snprintf(text, sizeof text, "%ls|%lc", L"wide é世", (wint_t)0x1F3AE);
  check_text("printf wide strings as UTF-8", text, "wide \xc3\xa9\xe4\xb8\x96|\xf0\x9f\x8e\xae");
  int length = snprintf(text, 8, "%s", "0123456789");
  check("snprintf truncation", length == 10 && strcmp(text, "0123456") == 0);
}

static int compare_ints(const void* left, const void* right) {
  int a = *(const int*)left;
  int b = *(const int*)right;
  return (a > b) - (a < b);
}

static void test_stdlib(void) {
  char* end;
  check("strtol, strtoul, strtoll", strtol("  -123abc", &end, 10) == -123 && *end == 'a' && strtoul("0xFFFFFFFF", NULL, 0) == 0xFFFFFFFFul && strtoll("-9223372036854775808", NULL, 10) == -9223372036854775807ll - 1 && strtol("zz", NULL, 36) == 1295 && atoi("77") == 77);
  errno = 0;
  check("strtol overflow sets errno", strtol("99999999999", NULL, 10) == 2147483647 && errno == ERANGE);
  check("strtod", strtod("3.141592653589793", NULL) == 3.141592653589793 && strtod("-1.5e-10x", &end) == -1.5e-10 && *end == 'x' && strtod("0x1.8p1", NULL) == 3.0 && strtod("1e400", NULL) == INFINITY && isnan(strtod("nan", NULL)) && strtod("4.9406564584124654e-324", NULL) == 4.9406564584124654e-324 && strtod("0.1", NULL) + strtod("0.2", NULL) == 0.30000000000000004);

  char text[64];
  int roundTripFailures = 0;
  for (int round = 0; round < 2000; round++) {
    union {
      uint64_t bits;
      double value;
    } sample = {random64()};
    if (!isfinite(sample.value)) continue;
    snprintf(text, sizeof text, "%.17g", sample.value);
    if (strtod(text, NULL) != sample.value) roundTripFailures++;
  }
  check("double print and parse round-trip", roundTripFailures == 0);

  static int values[5000];
  for (int index = 0; index < 5000; index++) values[index] = (int)(random32() % 100000) - 50000;
  qsort(values, 5000, sizeof(int), compare_ints);
  int unsortedPairs = 0;
  for (int index = 1; index < 5000; index++) unsortedPairs += values[index - 1] > values[index];
  int* found = bsearch(&values[1234], values, 5000, sizeof(int), compare_ints);
  check("qsort and bsearch", unsortedPairs == 0 && found && *found == values[1234]);

  int number;
  unsigned hex;
  double real;
  char word[16];
  long long wide;
  int fields = sscanf("12 0x1f 2.5e3 hello -9000000000", "%d %x %lf %15s %lld", &number, &hex, &real, word, &wide);
  check("sscanf", fields == 5 && number == 12 && hex == 31 && real == 2500.0 && strcmp(word, "hello") == 0 && wide == -9000000000ll);
  check("string functions", strlen("hello") == 5 && strcmp("abc", "abd") < 0 && strncmp("abcd", "abcf", 3) == 0 && strchr("hello", 'l') - "hello" == 2 && strrchr("hello", 'l') - "hello" == 3 && strstr("needle in haystack", "hay") && strcasecmp("HeLLo", "hello") == 0 && memchr("abc", 'c', 3) && strspn("aabbc", "ab") == 4 && strcspn("hello world", " ") == 5);

  char* copy = strdup("duplicate");
  copy = realloc(copy, 4096);
  void* aligned = NULL;
  check("strdup, realloc, posix_memalign", strcmp(copy, "duplicate") == 0 && posix_memalign(&aligned, 4096, 10000) == 0 && ((uintptr_t)aligned & 4095) == 0);
  free(copy);
  free(aligned);
}

__attribute__((noinline)) static void jump_back(int value) {
  longjmp(jumpBuffer, value);
}

static void test_setjmp(void) {
  volatile int stage = 0;
  volatile double scale = 2;
  double preserved = 21.0 * scale;
  int value = setjmp(jumpBuffer);
  if (value == 0) {
    stage = 1;
    jump_back(7);
  }
  check("setjmp and longjmp", value == 7 && stage == 1 && preserved == 42.0);
  value = setjmp(jumpBuffer);
  if (value == 0) jump_back(0);
  check("longjmp with 0 returns 1", value == 1);
}

static void test_math(void) {
  volatile double half = 0.5;
  volatile double two = 2.0;
  volatile double negative = -7.5;
  check("libm double", fabs(sin(half) - 0.479425538604203) < 1e-15 && fabs(cos(half) - 0.8775825618903728) < 1e-15 && fabs(tan(half) - 0.5463024898437905) < 1e-15 && fabs(atan2(half, two) - 0.24497866312686414) < 1e-15 && pow(two, 10) == 1024 && fabs(exp(half) - 1.6487212707001282) < 1e-15 && fabs(log(two) - 0.6931471805599453) < 1e-15 && fmod(negative, two) == -1.5 && floor(negative) == -8 && ceil(negative) == -7 && round(negative) == -8 && trunc(negative) == -7 && sqrt(two) == 1.4142135623730951 && cbrt(27.0) == 3.0 && hypot(3.0, 4.0) == 5.0);
  volatile float halfFloat = 0.5f;
  check("libm float and rounding", fabsf(sinf(halfFloat) - 0.47942555f) < 1e-7f && sqrtf(2.0f) == 1.41421354f && lrint(2.5) == 2 && lrint(3.5) == 4 && llround(-2.5) == -3 && rint(-0.4) == 0 && ldexp(1.5, 4) == 24 && fma(two, 3.0, 1.0) == 7.0 && isnan(sqrt(-two)) && isinf(1.0 / (half - 0.5)) && log2(8.0) == 3 && log10(1000.0) == 3 && fabs(erf(half) - 0.5204998778130465) < 1e-15 && fabs(tgamma(5.5) - 52.34277778455352) < 1e-12 && nextafter(1.0, two) == 1.0000000000000002 && copysign(3.0, -0.0) == -3.0 && fmin(1.0, NAN) == 1.0);
  int exponent;
  double whole;
  double fraction = frexp(48.0, &exponent);
  check("frexp, modf, scalbn", fraction == 0.75 && exponent == 6 && modf(-3.25, &whole) == -0.25 && whole == -3 && scalbn(1.0, -1074) == 4.9406564584124654e-324);
}

static void test_time(void) {
  struct timespec start;
  struct timespec end;
  clock_gettime(CLOCK_MONOTONIC, &start);
  usleep(50000);
  clock_gettime(CLOCK_MONOTONIC, &end);
  double elapsedMs = (end.tv_sec - start.tv_sec) * 1000.0 + (end.tv_nsec - start.tv_nsec) / 1e6;
  check("monotonic clock and usleep", elapsedMs >= 49 && elapsedMs < 400);

  time_t now = time(NULL);
  struct tm date;
  gmtime_r(&now, &date);
  check("wall clock is plausible", date.tm_year + 1900 >= 2024 && date.tm_year + 1900 < 2100);
  time_t launchDay = 1132644600;
  gmtime_r(&launchDay, &date);
  check("gmtime, timegm, mktime", date.tm_year == 105 && date.tm_mon == 10 && date.tm_mday == 22 && date.tm_hour == 7 && date.tm_min == 30 && date.tm_wday == 2 && timegm(&date) == launchDay && mktime(&date) == launchDay);
}

void libc_tests_worker(void* context) {
  int worker = (int)(uintptr_t)context;
  uint32_t state = 1000 + worker;
  uint8_t* blocks[WORKER_SLOTS] = {0};
  uint32_t sizes[WORKER_SLOTS] = {0};
  errno = 100 + worker;
  for (int round = 0; round < WORKER_ROUNDS; round++) {
    state = state * 1664525u + 1013904223u;
    int slot = (state >> 8) % WORKER_SLOTS;
    uint8_t tag = (uint8_t)(worker * WORKER_SLOTS + slot);
    if (!blocks[slot]) {
      sizes[slot] = 1 + (state >> 14) % 2000;
      blocks[slot] = malloc(sizes[slot]);
      memset(blocks[slot], tag, sizes[slot]);
      continue;
    }
    for (uint32_t offset = 0; offset < sizes[slot]; offset += 17) {
      if (blocks[slot][offset] == tag) continue;
      __sync_fetch_and_add(&workerCorruptions, 1);
      break;
    }
    free(blocks[slot]);
    blocks[slot] = NULL;
  }
  for (int slot = 0; slot < WORKER_SLOTS; slot++) free(blocks[slot]);
  workerErrno[worker] = errno;
  __sync_fetch_and_add(&finishedWorkers, 1);
}

static void test_threads(void) {
  for (int worker = 1; worker < WORKER_COUNT; worker++) {
    HANDLE thread;
    uint32_t threadId;
    ExCreateThread(&thread, 256 * 1024, &threadId, NULL, libc_tests_worker_entry, (void*)(uintptr_t)worker, 0);
  }
  libc_tests_worker(NULL);
  for (int waitedMs = 0; finishedWorkers < WORKER_COUNT && waitedMs < 20000; waitedMs++) usleep(1000);
  int isErrnoPerThread = 1;
  for (int worker = 0; worker < WORKER_COUNT; worker++) isErrnoPerThread &= workerErrno[worker] == 100 + worker;
  check("malloc and free from 3 threads", finishedWorkers == WORKER_COUNT && workerCorruptions == 0);
  check("errno is per thread", isErrnoPerThread);
}

int libc_tests_run(void) {
  test_int64();
  test_printf();
  test_stdlib();
  test_setjmp();
  test_math();
  test_time();
  test_threads();
  fprintf(stderr, "LIBC %d failed\n", failureCount);
  return failureCount;
}
