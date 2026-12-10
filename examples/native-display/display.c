#include "gpu.h"
#include "xbox.h"

int main(void) {
  gpu_init();
  uint32_t startVblank = gpu_vblank_count();
  for (uint32_t frame = 0; frame < 600; frame++) {
    GpuFrontBuffer* buffer = gpu_back_buffer();
    uint32_t color = ((frame * 2) & 0xFF) << 24 | 0x40 << 16 | (255 - ((frame * 2) & 0xFF)) << 8 | 0xFF;
    for (uint32_t y = 0; y < GPU_HEIGHT; y++) {
      uint32_t* row = buffer->pixels + y * GPU_WIDTH;
      for (uint32_t x = 0; x < GPU_WIDTH; x++) row[x] = (x / 160 + y / 160 + frame / 30) % 2 ? color : 0x202020FF;
    }
    gpu_present();
    gpu_wait_vblank();
    if (frame % 120 == 119) DbgPrint("RNX: frame %u vblanks %u\n", frame + 1, gpu_vblank_count() - startVblank);
  }
  XamLoaderTerminateTitle();
  return 0;
}
