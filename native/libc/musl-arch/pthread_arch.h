#include <stdint.h>

uintptr_t libc_thread_pointer(void);

#define __get_tp() libc_thread_pointer()

#define MC_PC gregs[32]
