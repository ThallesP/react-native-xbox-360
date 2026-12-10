#include <stdlib.h>
#include "xbox.h"

_Noreturn void _Exit(int status) {
  XamLoaderTerminateTitle();
  for (;;) {}
}

_Noreturn void exit(int status) {
  _Exit(status);
}

_Noreturn void abort(void) {
  DbgPrint("RNX: abort\n");
  _Exit(1);
}

_Noreturn void __assert_fail(const char* expression, const char* file, int line, const char* function) {
  DbgPrint("RNX: assertion failed: %s (%s:%d %s)\n", expression, file, line, function);
  abort();
}

int atexit(void (*function)(void)) {
  return 0;
}

char* getenv(const char* name) {
  return 0;
}
