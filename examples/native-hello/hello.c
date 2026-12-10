#include "xbox.h"

int main(void) {
  DbgPrint("RNX: hello from react-native-xbox-360 (%d)\n", 360);
  LARGE_INTEGER interval = {-10000LL * 1000};
  for (int tick = 0; tick < 3; tick++) {
    DbgPrint("RNX: tick %d\n", tick);
    KeDelayExecutionThread(1, 0, &interval);
  }
  XamLoaderTerminateTitle();
  return 0;
}
