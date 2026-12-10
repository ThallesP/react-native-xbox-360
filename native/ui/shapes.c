#include <math.h>
#include <string.h>
#include "ui-internal.h"

#define SHAPES_REGION_HEIGHT 512
#define MAX_CORNERS 256
#define MAX_RADIUS 256

typedef struct {
  uint16_t radiusKey;
  uint16_t borderKey;
  TextAtlasRect rect;
} CornerMask;

static CornerMask corners[MAX_CORNERS];
static uint32_t cornerCount;
static uint32_t shelfX;
static uint32_t shelfY;
static uint32_t shelfHeight;

uint32_t shapes_atlas_offset_y(void) {
  return SHAPES_REGION_HEIGHT;
}

static uint8_t* pixel_at(uint32_t x, uint32_t y) {
  return ui.atlas.pixels + y * ui.atlas.pitchInBytes + x;
}

void shapes_init(void) {
  for (uint32_t y = 0; y < 4; y++) memset(pixel_at(0, y), 0xFF, 4);
  shelfX = 8;
  shelfY = 0;
  shelfHeight = 4;
}

TextAtlasRect shapes_white(void) {
  return (TextAtlasRect){1, 1, 2, 2};
}

static bool reserve(uint32_t size, uint32_t* x, uint32_t* y) {
  if (shelfX + size + 1 > ui.atlas.width) {
    shelfX = 0;
    shelfY += shelfHeight + 1;
    shelfHeight = 0;
  }
  if (shelfY + size > SHAPES_REGION_HEIGHT) return false;
  *x = shelfX;
  *y = shelfY;
  shelfX += size + 1;
  if (size > shelfHeight) shelfHeight = size;
  return true;
}

static float coverage(float radius, float distance) {
  float value = radius - distance + 0.5f;
  return value < 0 ? 0 : (value > 1 ? 1 : value);
}

static void draw_corner(uint32_t atlasX, uint32_t atlasY, uint32_t size, float radius, float borderWidth) {
  float innerRadius = radius - borderWidth;
  for (uint32_t row = 0; row < size; row++) {
    for (uint32_t column = 0; column < size; column++) {
      float dx = radius - (column + 0.5f);
      float dy = radius - (row + 0.5f);
      float distance = sqrtf(dx * dx + dy * dy);
      float value = coverage(radius, distance);
      if (borderWidth > 0 && innerRadius > 0) value -= coverage(innerRadius, distance);
      if (value < 0) value = 0;
      *pixel_at(atlasX + 1 + column, atlasY + 1 + row) = (uint8_t)(value * 255.0f + 0.5f);
    }
  }
  for (uint32_t row = 1; row <= size; row++) {
    *pixel_at(atlasX, atlasY + row) = *pixel_at(atlasX + 1, atlasY + row);
    *pixel_at(atlasX + size + 1, atlasY + row) = *pixel_at(atlasX + size, atlasY + row);
  }
  memcpy(pixel_at(atlasX, atlasY), pixel_at(atlasX, atlasY + 1), size + 2);
  memcpy(pixel_at(atlasX, atlasY + size + 1), pixel_at(atlasX, atlasY + size), size + 2);
}

TextAtlasRect shapes_corner(float radius, float borderWidth) {
  if (radius > MAX_RADIUS) radius = MAX_RADIUS;
  uint16_t radiusKey = (uint16_t)(radius * 2 + 0.5f);
  uint16_t borderKey = (uint16_t)(borderWidth * 2 + 0.5f);
  for (uint32_t index = 0; index < cornerCount; index++) {
    if (corners[index].radiusKey == radiusKey && corners[index].borderKey == borderKey) return corners[index].rect;
  }
  uint32_t size = (uint32_t)ceilf(radius);
  uint32_t x = 0;
  uint32_t y = 0;
  if (size == 0 || cornerCount == MAX_CORNERS || !reserve(size + 2, &x, &y)) return shapes_white();
  draw_corner(x, y, size, radius, borderWidth);
  TextAtlasRect rect = {(uint16_t)(x + 1), (uint16_t)(y + 1), (uint16_t)size, (uint16_t)size};
  corners[cornerCount++] = (CornerMask){radiusKey, borderKey, rect};
  gpu_texture_changed(&ui.atlas);
  return rect;
}
