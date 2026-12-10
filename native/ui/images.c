#include <stdlib.h>
#include <string.h>
#include "ui-internal.h"

#define MAX_IMAGES 256

typedef struct {
  uint32_t id;
  GpuTexture texture;
} ImageEntry;

static ImageEntry images[MAX_IMAGES];
static uint32_t imageCount;

void ui_register_image(const UiImageAsset* asset) {
  if (imageCount == MAX_IMAGES) return;
  GpuTexture texture = gpu_create_texture(asset->width, asset->height, GPU_TEXTURE_RGBA8);
  for (uint32_t row = 0; row < asset->height; row++) {
    memcpy(texture.pixels + row * texture.pitchInBytes, asset->rgba + row * asset->width, asset->width * 4);
  }
  gpu_texture_changed(&texture);
  images[imageCount++] = (ImageEntry){asset->id, texture};
}

const GpuTexture* images_find(const char* source) {
  if (strncmp(source, "asset:", 6) != 0) return 0;
  uint32_t id = (uint32_t)strtoul(source + 6, 0, 10);
  for (uint32_t index = 0; index < imageCount; index++) {
    if (images[index].id == id) return &images[index].texture;
  }
  return 0;
}
