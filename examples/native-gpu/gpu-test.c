#include "gpu.h"
#include "xbox.h"

static void quad(GpuVertex* out, float x, float y, float w, float h, float u0, float v0, float u1, float v1, uint32_t rgba) {
  GpuVertex a = {x, y, u0, v0, rgba};
  GpuVertex b = {x + w, y, u1, v0, rgba};
  GpuVertex c = {x, y + h, u0, v1, rgba};
  GpuVertex d = {x + w, y + h, u1, v1, rgba};
  out[0] = a;
  out[1] = b;
  out[2] = c;
  out[3] = c;
  out[4] = b;
  out[5] = d;
}

static uint32_t premultiply(uint32_t rgba) {
  uint32_t a = rgba & 0xFF;
  uint32_t r = ((rgba >> 24) & 0xFF) * a / 255;
  uint32_t g = ((rgba >> 16) & 0xFF) * a / 255;
  uint32_t b = ((rgba >> 8) & 0xFF) * a / 255;
  return (r << 24) | (g << 16) | (b << 8) | a;
}

static bool check(const char* stage) {
  bool landed = gpu_finish(1000);
  DbgPrint("RNX: stage %s %s\n", stage, landed ? "landed" : "timed out");
  return landed;
}

static bool run_stages(const GpuTexture* mask, const GpuTexture* image) {
  float white = 4.0f / 256.0f;
  gpu_begin_frame(0x101014FF);
  gpu_end_frame();
  if (!check("resolve and swap")) return false;

  gpu_begin_frame(0x101014FF);
  GpuVertex* bar = gpu_allocate_vertices(6);
  quad(bar, 40, 120, 200, 120, white, white, white, white, premultiply(0x4F46E5FF));
  gpu_draw_triangles(mask, bar, 6);
  gpu_end_frame();
  if (!check("one alpha quad")) return false;

  gpu_begin_frame(0x101014FF);
  GpuVertex* both = gpu_allocate_vertices(12);
  quad(both, 40, 120, 200, 120, white, white, white, white, premultiply(0x4F46E5FF));
  quad(both + 6, 600, 80, 192, 192, 0.0f, 0.0f, 1.0f, 1.0f, 0xFFFFFFFF);
  gpu_draw_triangles(mask, both, 6);
  gpu_draw_triangles(image, both + 6, 6);
  gpu_end_frame();
  return check("pixel shader swap");
}

int main(void) {
  gpu_init();
  GpuTexture mask = gpu_create_texture(256, 256, GPU_TEXTURE_ALPHA8);
  for (uint32_t y = 0; y < 256; y++) {
    for (uint32_t x = 0; x < 256; x++) {
      uint8_t value = 0;
      if (x < 8 && y < 8) value = 255;
      int dx = (int)x - 192;
      int dy = (int)y - 64;
      if (x >= 128 && y < 128 && dx * dx + dy * dy < 60 * 60) value = 255;
      if (y >= 128) value = ((x / 16 + y / 16) % 2) ? 255 : 40;
      mask.pixels[y * mask.pitchInBytes + x] = value;
    }
  }
  gpu_texture_changed(&mask);

  GpuTexture image = gpu_create_texture(64, 64, GPU_TEXTURE_RGBA8);
  for (uint32_t y = 0; y < 64; y++) {
    uint32_t* row = (uint32_t*)(image.pixels + y * image.pitchInBytes);
    for (uint32_t x = 0; x < 64; x++) row[x] = ((x * 4) << 24) | ((y * 4) << 16) | (0x80 << 8) | 0xFF;
  }
  gpu_texture_changed(&image);

  if (!run_stages(&mask, &image)) {
    DbgPrint("RNX: stopping, the GPU is wedged\n");
    for (;;) gpu_wait_vblank();
  }

  uint32_t startVblank = gpu_vblank_count();
  float white = 4.0f / 256.0f;
  for (uint32_t frame = 0; frame < 600; frame++) {
    gpu_begin_frame(0x101014FF);
    uint32_t quadCount = 1003;
    GpuVertex* vertices = gpu_allocate_vertices(quadCount * 6);
    quad(vertices, 0, 0, 1280, 56, white, white, white, white, premultiply(0x18181BFF));
    quad(vertices + 6, 40 + (frame % 200) * 4, 120, 200, 120, white, white, white, white, premultiply(0x4F46E5FF));
    quad(vertices + 12, 300, 300, 256, 256, 0.5f, 0.0f, 1.0f, 0.5f, premultiply(0xF59E0BFF));
    for (uint32_t index = 0; index < 1000; index++) {
      float x = 640 + (index % 50) * 12;
      float y = 300 + (index / 50) * 12;
      quad(vertices + 18 + index * 6, x, y, 10, 10, white, white, white, white, premultiply(0x22C55E80 | ((index * 7) & 0xFF) << 8));
    }
    gpu_draw_triangles(&mask, vertices, quadCount * 6);

    GpuVertex* checker = gpu_allocate_vertices(6);
    quad(checker, 40, 560, 512, 128, 0.0f, 0.5f, 1.0f, 1.0f, premultiply(0xFFFFFFFF));
    gpu_draw_triangles(&mask, checker, 6);

    GpuVertex* picture = gpu_allocate_vertices(6);
    quad(picture, 600, 80, 192, 192, 0.0f, 0.0f, 1.0f, 1.0f, 0xFFFFFFFF);
    gpu_draw_triangles(&image, picture, 6);

    gpu_end_frame();
    gpu_wait_vblank();
    if (frame % 120 == 119) DbgPrint("RNX: gpu frame %u vblanks %u inflight %u\n", frame + 1, gpu_vblank_count() - startVblank, gpu_frames_in_flight());
  }
  gpu_shutdown();
  DbgPrint("RNX: gpu handed back\n");
  XamLoaderTerminateTitle();
  return 0;
}
