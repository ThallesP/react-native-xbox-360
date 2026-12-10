#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "stb_truetype.h"

#define TEXT_FONT_CAPACITY 16
#define TEXT_CODEPOINT_CACHE_SIZE 256

typedef struct {
  uint16_t index;
  uint8_t font;
  float advanceInEm;
} TextGlyph;

typedef struct {
  uint32_t codepoint;
  TextGlyph glyph;
} TextCodepointEntry;

typedef struct {
  char family[32];
  uint16_t weight;
  bool italic;
  bool hasKerning;
  stbtt_fontinfo info;
  float emPerUnit;
  float ascentInEm;
  float descentInEm;
  float lineGapInEm;
  TextCodepointEntry codepoints[TEXT_CODEPOINT_CACHE_SIZE];
} TextFont;

uint32_t text_font_count(void);
const TextFont* text_font_get(uint8_t font);
uint8_t text_font_resolve(const char* family, uint16_t weight, bool italic);
TextGlyph text_font_glyph(uint8_t font, uint32_t codepoint);
float text_font_kerning_in_em(uint8_t font, uint16_t left, uint16_t right);
