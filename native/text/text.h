#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
  TextAlignLeft,
  TextAlignCenter,
  TextAlignRight,
} TextAlign;

typedef struct {
  const char* family;
  uint16_t weight;
  bool italic;
  float size;
  float lineHeight;
  float letterSpacing;
  TextAlign textAlign;
  uint32_t color;
} TextStyle;

typedef struct {
  const char* utf8;
  uint32_t byteLength;
  TextStyle style;
} TextRun;

typedef struct {
  float width;
  float height;
  uint32_t lineCount;
  bool isTruncated;
} TextSize;

typedef struct {
  int32_t x;
  int32_t y;
  uint16_t width;
  uint16_t height;
  uint16_t atlasX;
  uint16_t atlasY;
  uint32_t color;
} TextQuad;

typedef struct {
  TextSize size;
  uint32_t quadCount;
} TextLayout;

typedef struct {
  uint16_t x;
  uint16_t y;
  uint16_t width;
  uint16_t height;
} TextAtlasRect;

bool text_init(uint8_t* atlasPixels, uint32_t atlasPitch, uint32_t atlasWidth, uint32_t atlasHeight);
bool text_register_font(const char* family, uint16_t weight, bool italic, const uint8_t* ttf);
uint16_t text_font_weight(const char* fontWeight);
TextSize text_measure(const TextRun* runs, uint32_t runCount, float maxWidth, uint32_t numberOfLines);
TextLayout text_layout(const TextRun* runs, uint32_t runCount, float width, uint32_t numberOfLines, TextQuad* quads, uint32_t quadCapacity);
bool text_atlas_take_dirty_rect(TextAtlasRect* rect);
uint32_t text_atlas_generation(void);
