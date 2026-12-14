#pragma once

#include <stdbool.h>
#include <stdint.h>

#define GPU_WIDTH 1280
#define GPU_HEIGHT 720

typedef struct {
  uint32_t* pixels;
  uint32_t physicalAddress;
} GpuFrontBuffer;

typedef struct {
  float x;
  float y;
  float u;
  float v;
  uint32_t rgba;
} GpuVertex;

typedef enum {
  GPU_TEXTURE_ALPHA8,
  GPU_TEXTURE_RGBA8,
} GpuTextureFormat;

typedef struct {
  uint8_t* pixels;
  uint32_t physicalAddress;
  uint32_t width;
  uint32_t height;
  uint32_t pitchInBytes;
  GpuTextureFormat format;
} GpuTexture;

void gpu_init(void);
void gpu_init_with_microcode(const uint32_t* pfpMicrocode, const uint32_t* meMicrocode);
void gpu_shutdown(void);
bool gpu_finish(uint32_t timeoutMs);
bool gpu_is_system_ui_drawing(void);
void gpu_wait_vblank(void);
uint32_t gpu_vblank_count(void);

GpuFrontBuffer* gpu_back_buffer(void);
void gpu_present(void);

GpuTexture gpu_create_texture(uint32_t width, uint32_t height, GpuTextureFormat format);
void gpu_texture_changed(const GpuTexture* texture);
void gpu_begin_frame(uint32_t clearRgba);
GpuVertex* gpu_allocate_vertices(uint32_t count);
void gpu_draw_triangles(const GpuTexture* texture, const GpuVertex* vertices, uint32_t count);
void gpu_end_frame(void);
uint32_t gpu_frames_in_flight(void);
uint32_t gpu_take_fence_wait_microseconds(void);
