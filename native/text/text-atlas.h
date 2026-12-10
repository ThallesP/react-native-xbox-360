#pragma once

#include <stdbool.h>
#include <stdint.h>

#define TEXT_SUBPIXEL_STEPS 4
#define TEXT_SIZE_STEPS_PER_PIXEL 4

typedef struct {
  uint16_t atlasX;
  uint16_t atlasY;
  uint16_t width;
  uint16_t height;
  int16_t offsetX;
  int16_t offsetY;
} TextAtlasGlyph;

bool text_atlas_init(uint8_t* pixels, uint32_t pitch, uint32_t width, uint32_t height);
uint16_t text_atlas_size_key(float size);
const TextAtlasGlyph* text_atlas_glyph(uint8_t font, uint16_t glyph, uint16_t sizeKey, uint8_t subpixelStep);
