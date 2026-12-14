#pragma once

#include <stdbool.h>
#include <stdint.h>

#define GPU_DISPLAY_SCALER_REGISTERS 10

typedef struct {
  uint32_t width;
  uint32_t height;
  uint32_t pitch;
  uint32_t scaler[GPU_DISPLAY_SCALER_REGISTERS];
} GpuDisplaySize;

void gpu_display_open(uint32_t width, uint32_t height);
void gpu_display_plan(uint32_t width, uint32_t height, uint32_t pitch, GpuDisplaySize* size);
void gpu_display_show(uint32_t physicalAddress, const GpuDisplaySize* size);
void gpu_display_flip(uint32_t physicalAddress, const GpuDisplaySize* size);
void gpu_display_describe(uint32_t width, uint32_t height);
void gpu_display_close(void);
uint32_t gpu_display_line(void);
