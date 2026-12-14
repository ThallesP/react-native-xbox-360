#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gpu.h"

#define ARENA_VERTICES (2 * 1024 * 1024)

static float framebuffer[GPU_HEIGHT][GPU_WIDTH][4];
static GpuVertex* arena;
static uint32_t arenaUsed;
static uint32_t frameCount;
static GpuFrontBuffer cpuFrontBuffer;

void gpu_init_with_microcode(const uint32_t* pfpMicrocode, const uint32_t* meMicrocode) {
  gpu_init();
}

void gpu_shutdown(void) {
}

bool gpu_is_system_ui_drawing(void) {
  return false;
}

bool gpu_finish(uint32_t timeoutMs) {
  return true;
}

void gpu_init(void) {
  arena = malloc(ARENA_VERTICES * sizeof(GpuVertex));
  cpuFrontBuffer.pixels = malloc(GPU_WIDTH * GPU_HEIGHT * 4);
}

void gpu_wait_vblank(void) {}

uint32_t gpu_vblank_count(void) {
  return frameCount;
}

GpuFrontBuffer* gpu_back_buffer(void) {
  return &cpuFrontBuffer;
}

void gpu_present(void) {}

GpuTexture gpu_create_texture(uint32_t width, uint32_t height, GpuTextureFormat format) {
  uint32_t bytesPerPixel = format == GPU_TEXTURE_ALPHA8 ? 1 : 4;
  uint32_t pitchInBytes = (width * bytesPerPixel + 255) & ~255u;
  uint8_t* pixels = calloc(pitchInBytes, height);
  return (GpuTexture){pixels, 0, width, height, pitchInBytes, format};
}

void gpu_texture_changed(const GpuTexture* texture) {}

uint32_t gpu_frames_in_flight(void) {
  return 0;
}

uint32_t gpu_take_fence_wait_microseconds(void) {
  return 0;
}

void gpu_begin_frame(uint32_t clearRgba) {
  arenaUsed = 0;
  float clear[4] = {(clearRgba >> 24) / 255.0f, ((clearRgba >> 16) & 0xFF) / 255.0f, ((clearRgba >> 8) & 0xFF) / 255.0f, (clearRgba & 0xFF) / 255.0f};
  for (uint32_t y = 0; y < GPU_HEIGHT; y++) {
    for (uint32_t x = 0; x < GPU_WIDTH; x++) memcpy(framebuffer[y][x], clear, sizeof(clear));
  }
}

GpuVertex* gpu_allocate_vertices(uint32_t count) {
  if (arenaUsed + count > ARENA_VERTICES) return 0;
  GpuVertex* vertices = arena + arenaUsed;
  arenaUsed += count;
  return vertices;
}

static float texel(const GpuTexture* texture, int x, int y, int channel) {
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  if (x >= (int)texture->width) x = texture->width - 1;
  if (y >= (int)texture->height) y = texture->height - 1;
  if (texture->format == GPU_TEXTURE_ALPHA8) return texture->pixels[y * texture->pitchInBytes + x] / 255.0f;
  return texture->pixels[y * texture->pitchInBytes + x * 4 + channel] / 255.0f;
}

static void sample(const GpuTexture* texture, float u, float v, float out[4]) {
  float x = u * texture->width - 0.5f;
  float y = v * texture->height - 0.5f;
  int x0 = (int)floorf(x);
  int y0 = (int)floorf(y);
  float fx = x - x0;
  float fy = y - y0;
  for (int channel = 0; channel < 4; channel++) {
    float top = texel(texture, x0, y0, channel) * (1 - fx) + texel(texture, x0 + 1, y0, channel) * fx;
    float bottom = texel(texture, x0, y0 + 1, channel) * (1 - fx) + texel(texture, x0 + 1, y0 + 1, channel) * fx;
    out[channel] = top * (1 - fy) + bottom * fy;
  }
  if (texture->format == GPU_TEXTURE_ALPHA8) out[1] = out[2] = out[3] = out[0];
}

static float edge(const GpuVertex* a, const GpuVertex* b, float x, float y) {
  return (b->x - a->x) * (y - a->y) - (b->y - a->y) * (x - a->x);
}

static void draw_triangle(const GpuTexture* texture, const GpuVertex* a, const GpuVertex* b, const GpuVertex* c) {
  float area = edge(a, b, c->x, c->y);
  if (fabsf(area) < 1e-6f) return;
  int minX = (int)fmaxf(0, floorf(fminf(a->x, fminf(b->x, c->x))));
  int maxX = (int)fminf(GPU_WIDTH - 1, ceilf(fmaxf(a->x, fmaxf(b->x, c->x))));
  int minY = (int)fmaxf(0, floorf(fminf(a->y, fminf(b->y, c->y))));
  int maxY = (int)fminf(GPU_HEIGHT - 1, ceilf(fmaxf(a->y, fmaxf(b->y, c->y))));
  for (int y = minY; y <= maxY; y++) {
    for (int x = minX; x <= maxX; x++) {
      float px = x + 0.5f;
      float py = y + 0.5f;
      float w0 = edge(b, c, px, py) / area;
      float w1 = edge(c, a, px, py) / area;
      float w2 = edge(a, b, px, py) / area;
      if (w0 < 0 || w1 < 0 || w2 < 0) continue;
      if ((w0 == 0 || w1 == 0 || w2 == 0) && (px >= fmaxf(a->x, fmaxf(b->x, c->x)) || py >= fmaxf(a->y, fmaxf(b->y, c->y)))) continue;
      float u = w0 * a->u + w1 * b->u + w2 * c->u;
      float v = w0 * a->v + w1 * b->v + w2 * c->v;
      float texelColor[4];
      sample(texture, u, v, texelColor);
      const GpuVertex* vertices[3] = {a, b, c};
      float weights[3] = {w0, w1, w2};
      float source[4] = {0, 0, 0, 0};
      for (int index = 0; index < 3; index++) {
        uint32_t rgba = vertices[index]->rgba;
        source[0] += weights[index] * (rgba >> 24) / 255.0f;
        source[1] += weights[index] * ((rgba >> 16) & 0xFF) / 255.0f;
        source[2] += weights[index] * ((rgba >> 8) & 0xFF) / 255.0f;
        source[3] += weights[index] * (rgba & 0xFF) / 255.0f;
      }
      float* destination = framebuffer[y][x];
      float alpha = source[3] * texelColor[3];
      for (int channel = 0; channel < 4; channel++) {
        float value = source[channel] * texelColor[channel];
        destination[channel] = value + destination[channel] * (1 - alpha);
      }
    }
  }
}

void gpu_draw_triangles(const GpuTexture* texture, const GpuVertex* vertices, uint32_t count) {
  for (uint32_t index = 0; index + 2 < count; index += 3) draw_triangle(texture, &vertices[index], &vertices[index + 1], &vertices[index + 2]);
}

void gpu_end_frame(void) {
  frameCount++;
  const char* path = getenv("RNX_HOST_FRAME");
  if (!path) return;
  FILE* file = fopen(path, "wb");
  fprintf(file, "P6\n%d %d\n255\n", GPU_WIDTH, GPU_HEIGHT);
  for (uint32_t y = 0; y < GPU_HEIGHT; y++) {
    for (uint32_t x = 0; x < GPU_WIDTH; x++) {
      for (int channel = 0; channel < 3; channel++) {
        float value = framebuffer[y][x][channel];
        fputc((int)(fminf(fmaxf(value, 0), 1) * 255.0f + 0.5f), file);
      }
    }
  }
  fclose(file);
}
