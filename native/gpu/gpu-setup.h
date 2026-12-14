#pragma once

#include <stdbool.h>

#define GPU_SETUP_MAX_DWORDS 1536

void gpu_setup_save_registers(void);
void gpu_setup_emit(bool startsCommandProcessor);
void gpu_setup_emit_put_back(void);
