// Ported from xsdk's src/display.c (https://github.com/xenosworks/xsdk), MIT License, Copyright (c) 2026 Mena.

#include <stdio.h>
#include <string.h>
#include "gpu-display.h"
#include "gpu-ring.h"
#include "xbox.h"

enum {
  REG_UNKNOWN_0A10 = 0x0A10,
  REG_UNKNOWN_0A11 = 0x0A11,
  REG_D1CRTC_DOUBLE_BUFFER_CONTROL = 0x183B,
  REG_D1GRPH_PRIMARY_SURFACE_ADDRESS = 0x1844,
  REG_D1GRPH_PITCH = 0x1848,
  REG_D1GRPH_X_END = 0x184D,
  REG_D1GRPH_Y_END = 0x184E,
  REG_DC_LUT_RW_MODE = 0x1921,
  REG_DC_LUT_RW_INDEX = 0x1922,
  REG_DC_LUT_WRITE_EN_MASK = 0x1927,
  REG_DC_LUT_AUTOFILL = 0x1928,
  REG_DC_LUTA_CONTROL = 0x1930,
  REG_R500_D1MODE_V_COUNTER = 0x194C,
  REG_AVIVO_D1MODE_VIEWPORT_SIZE = 0x1961,
  REG_AVIVO_D1SCL_SCALER_ENABLE = 0x1964,
  REG_AVIVO_D1SCL_SCALER_TAP_CONTROL = 0x1965,
  REG_UNKNOWN_196C = 0x196C,
  REG_UNKNOWN_196D = 0x196D,
  REG_UNKNOWN_196E = 0x196E,
  REG_UNKNOWN_1970 = 0x1970,
  REG_UNKNOWN_1971 = 0x1971,
  REG_UNKNOWN_1972 = 0x1972,
  REG_AVIVO_D1SCL_UPDATE = 0x1973,
  REG_UNKNOWN_197A = 0x197A,
};

enum {
  WAIT_TIMEOUT_MS = 100,
  FLIP_POLLS = 1000,
  AUTOFILL_DONE = 2,
  LUT_ALL_CHANNELS = 7,
  SCALE_ONE_LOG2 = 24,
  TWO_TAPS = 0x101,
  TAPS = 2,
  BUILT_IN_FILTER = 0x100,
  SCALER_UPDATE_LOCK = 0x10000,
  SCALER_TAKE_TIMEOUT_MS = 50,
  EVENT_DISPLAY = 1,
};

enum {
  SCALER_ENABLE,
  SCALER_TAP_CONTROL,
  VIEWPORT_SIZE,
  VIEWPORT_WIDTH_QUARTER,
  HORIZONTAL_FILTER,
  HORIZONTAL_SCALE,
  HORIZONTAL_PHASE,
  VERTICAL_FILTER,
  VERTICAL_SCALE,
  VERTICAL_PHASE,
};

typedef struct {
  uint16_t frontWidth;
  uint16_t frontHeight;
  uint16_t outputWidth;
  uint16_t outputHeight;
  uint32_t left;
  uint32_t top;
  uint32_t right;
  uint32_t bottom;
  uint32_t scaledWidth;
  uint32_t scaledHeight;
  uint32_t filters[8];
} DisplayDescription;

static const uint32_t scalerRegisters[GPU_DISPLAY_SCALER_REGISTERS] = {
  REG_AVIVO_D1SCL_SCALER_ENABLE, REG_AVIVO_D1SCL_SCALER_TAP_CONTROL, REG_AVIVO_D1MODE_VIEWPORT_SIZE, REG_UNKNOWN_197A,
  REG_UNKNOWN_196C, REG_UNKNOWN_196D, REG_UNKNOWN_196E, REG_UNKNOWN_1970, REG_UNKNOWN_1971, REG_UNKNOWN_1972,
};

static uint32_t originalScaler[GPU_DISPLAY_SCALER_REGISTERS];
static uint32_t originalSurfaceAddress;
static GpuDisplaySize originalSize;
static uint32_t outputWidth;
static uint32_t outputHeight;
static GpuDisplaySize shownSize;
static bool isScalerApplied;

static void fill_lut(void) {
  gpu_register_write(REG_DC_LUTA_CONTROL, 0);
  gpu_register_write(REG_DC_LUT_RW_INDEX, 0);
  gpu_register_write(REG_DC_LUT_RW_MODE, 0);
  gpu_register_write(REG_DC_LUT_WRITE_EN_MASK, LUT_ALL_CHANNELS);
  gpu_register_write(REG_DC_LUT_AUTOFILL, 1);
  for (uint32_t waited = 0; waited < WAIT_TIMEOUT_MS && !(gpu_register_read(REG_DC_LUT_AUTOFILL) & AUTOFILL_DONE); waited++) {
    gpu_sleep_milliseconds(1);
  }
}

static uint32_t scale(uint32_t source, uint32_t output) {
  return (uint32_t)(((uint64_t)source << SCALE_ONE_LOG2) / output);
}

static uint32_t phase(uint32_t scale824) {
  return ((TAPS + 1) << 15) + (scale824 >> 9);
}

void gpu_display_plan(uint32_t width, uint32_t height, uint32_t pitch, GpuDisplaySize* size) {
  uint32_t horizontal = scale(width, outputWidth);
  uint32_t vertical = scale(height, outputHeight);
  size->width = width;
  size->height = height;
  size->pitch = pitch;
  size->scaler[SCALER_ENABLE] = horizontal != 1u << SCALE_ONE_LOG2 || vertical != 1u << SCALE_ONE_LOG2;
  size->scaler[SCALER_TAP_CONTROL] = TWO_TAPS;
  size->scaler[VIEWPORT_SIZE] = width << 16 | height;
  size->scaler[VIEWPORT_WIDTH_QUARTER] = width / 4 - 1;
  size->scaler[HORIZONTAL_FILTER] = originalScaler[HORIZONTAL_FILTER] | BUILT_IN_FILTER;
  size->scaler[HORIZONTAL_SCALE] = horizontal;
  size->scaler[HORIZONTAL_PHASE] = phase(horizontal);
  size->scaler[VERTICAL_FILTER] = originalScaler[VERTICAL_FILTER] | BUILT_IN_FILTER;
  size->scaler[VERTICAL_SCALE] = vertical;
  size->scaler[VERTICAL_PHASE] = phase(vertical);
}

void gpu_display_open(uint32_t width, uint32_t height) {
  fill_lut();
  for (uint32_t index = 0; index < GPU_DISPLAY_SCALER_REGISTERS; index++) originalScaler[index] = gpu_register_read(scalerRegisters[index]);
  originalSurfaceAddress = gpu_register_read(REG_D1GRPH_PRIMARY_SURFACE_ADDRESS);
  originalSize.pitch = gpu_register_read(REG_D1GRPH_PITCH);
  originalSize.width = gpu_register_read(REG_D1GRPH_X_END);
  originalSize.height = gpu_register_read(REG_D1GRPH_Y_END);
  XVIDEO_MODE mode;
  memset(&mode, 0, sizeof mode);
  VdQueryVideoMode(&mode);
  bool hasOutput = mode.DisplayWidth && mode.DisplayHeight && !mode.IsInterlaced;
  outputWidth = hasOutput ? mode.DisplayWidth : width;
  outputHeight = hasOutput ? mode.DisplayHeight : height;
  isScalerApplied = false;
  char line[96];
  snprintf(line, sizeof line, "RNX: display %ux%u output %ux%u interlaced %u\n", width, height, mode.DisplayWidth, mode.DisplayHeight, mode.IsInterlaced);
  DbgPrint("%s", line);
}

static void write_scaler(const uint32_t* values) {
  gpu_register_write(REG_AVIVO_D1SCL_UPDATE, SCALER_UPDATE_LOCK);
  for (uint32_t index = 0; index < GPU_DISPLAY_SCALER_REGISTERS; index++) gpu_register_write(scalerRegisters[index], values[index]);
  gpu_register_write(REG_AVIVO_D1SCL_UPDATE, 0);
}

static void write_surface_size(const GpuDisplaySize* size) {
  gpu_register_write(REG_UNKNOWN_0A11, size->pitch);
  gpu_register_write(REG_D1GRPH_PITCH, size->pitch);
  gpu_register_write(REG_D1GRPH_X_END, size->pitch);
  gpu_register_write(REG_D1GRPH_Y_END, size->height);
}

static void apply(uint32_t physicalAddress, const GpuDisplaySize* size) {
  gpu_register_write(REG_UNKNOWN_0A10, physicalAddress);
  gpu_register_write(REG_D1GRPH_PRIMARY_SURFACE_ADDRESS, physicalAddress);
  write_surface_size(size);
  gpu_register_write(REG_D1CRTC_DOUBLE_BUFFER_CONTROL, 1);
  for (uint32_t waited = 0; waited < WAIT_TIMEOUT_MS && gpu_register_read(REG_D1CRTC_DOUBLE_BUFFER_CONTROL); waited++) {
    gpu_sleep_milliseconds(1);
  }
  gpu_register_write(REG_D1CRTC_DOUBLE_BUFFER_CONTROL, 0);
}

void gpu_display_show(uint32_t physicalAddress, const GpuDisplaySize* size) {
  write_scaler(size->scaler);
  shownSize = *size;
  isScalerApplied = true;
  apply(physicalAddress, size);
  for (uint32_t waited = 0; waited < SCALER_TAKE_TIMEOUT_MS && gpu_register_read(REG_R500_D1MODE_V_COUNTER) < size->height; waited++) {
    gpu_sleep_milliseconds(1);
  }
}

void gpu_display_flip(uint32_t physicalAddress, const GpuDisplaySize* size) {
  if (isScalerApplied && memcmp(&shownSize, size, sizeof *size) != 0) {
    write_scaler(size->scaler);
    write_surface_size(size);
    shownSize = *size;
  }
  gpu_register_write(REG_UNKNOWN_0A10, physicalAddress);
  gpu_register_write(REG_D1GRPH_PRIMARY_SURFACE_ADDRESS, physicalAddress);
  gpu_register_write(REG_D1CRTC_DOUBLE_BUFFER_CONTROL, 1);
  for (uint32_t polls = 0; polls < FLIP_POLLS && gpu_register_read(REG_D1CRTC_DOUBLE_BUFFER_CONTROL); polls++) {
  }
  gpu_register_write(REG_D1CRTC_DOUBLE_BUFFER_CONTROL, 0);
}

void gpu_display_describe(uint32_t width, uint32_t height) {
  DisplayDescription description;
  memset(&description, 0, sizeof description);
  description.frontWidth = (uint16_t)width;
  description.frontHeight = (uint16_t)height;
  description.outputWidth = (uint16_t)outputWidth;
  description.outputHeight = (uint16_t)outputHeight;
  description.right = width;
  description.bottom = height;
  description.scaledWidth = outputWidth;
  description.scaledHeight = outputHeight;
  VdCallGraphicsNotificationRoutines(EVENT_DISPLAY, &description);
}

void gpu_display_close(void) {
  if (isScalerApplied) write_scaler(originalScaler);
  isScalerApplied = false;
  apply(originalSurfaceAddress, &originalSize);
}

uint32_t gpu_display_line(void) {
  return gpu_register_read(REG_R500_D1MODE_V_COUNTER);
}
