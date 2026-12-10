#include "text-font.h"

#include <stdlib.h>
#include <string.h>

#include "text.h"

#define KERNING_CACHE_SIZE 4096

typedef struct {
  uint16_t left;
  uint16_t right;
  uint8_t font;
  bool isCached;
  float kerningInEm;
} KerningEntry;

typedef struct {
  const char* name;
  uint16_t weight;
} NamedWeight;

static TextFont* fonts[TEXT_FONT_CAPACITY];
static uint32_t fontCount;
static KerningEntry kerningCache[KERNING_CACHE_SIZE];

static const NamedWeight namedWeights[] = {
  {"normal", 400}, {"bold", 700},     {"thin", 100},  {"ultralight", 200}, {"light", 300},
  {"regular", 400}, {"medium", 500},  {"semibold", 600}, {"heavy", 800},   {"black", 900},
};

uint16_t text_font_weight(const char* fontWeight) {
  if (!fontWeight) return 400;
  for (uint32_t index = 0; index < sizeof(namedWeights) / sizeof(namedWeights[0]); index++) {
    if (strcmp(fontWeight, namedWeights[index].name) == 0) return namedWeights[index].weight;
  }
  uint32_t weight = 0;
  for (const char* digit = fontWeight; *digit >= '0' && *digit <= '9' && weight < 1000; digit++) weight = weight * 10 + (uint32_t)(*digit - '0');
  if (weight < 1 || weight > 1000) return 400;
  return (uint16_t)weight;
}

bool text_register_font(const char* family, uint16_t weight, bool italic, const uint8_t* ttf) {
  if (fontCount == TEXT_FONT_CAPACITY) return false;
  TextFont* font = malloc(sizeof(TextFont));
  if (!font) return false;
  if (!stbtt_InitFont(&font->info, ttf, stbtt_GetFontOffsetForIndex(ttf, 0))) {
    free(font);
    return false;
  }

  uint32_t length = 0;
  while (family[length] && length < sizeof(font->family) - 1) {
    font->family[length] = family[length];
    length++;
  }
  font->family[length] = 0;
  font->weight = weight;
  font->italic = italic;
  font->hasKerning = font->info.gpos || font->info.kern;

  int ascent, descent, lineGap;
  stbtt_GetFontVMetrics(&font->info, &ascent, &descent, &lineGap);
  font->emPerUnit = stbtt_ScaleForMappingEmToPixels(&font->info, 1.0f);
  font->ascentInEm = (float)ascent * font->emPerUnit;
  font->descentInEm = (float)-descent * font->emPerUnit;
  font->lineGapInEm = (float)lineGap * font->emPerUnit;
  for (uint32_t index = 0; index < TEXT_CODEPOINT_CACHE_SIZE; index++) font->codepoints[index].codepoint = UINT32_MAX;

  fonts[fontCount++] = font;
  return true;
}

uint32_t text_font_count(void) {
  return fontCount;
}

const TextFont* text_font_get(uint8_t font) {
  return fonts[font];
}

static bool is_family_registered(const char* family) {
  if (!family) return false;
  for (uint32_t index = 0; index < fontCount; index++) {
    if (strcmp(fonts[index]->family, family) == 0) return true;
  }
  return false;
}

static uint32_t weight_distance(uint16_t wanted, uint16_t weight) {
  if (wanted >= 400 && wanted <= 500) {
    if (weight >= wanted && weight <= 500) return weight - wanted;
    if (weight < wanted) return 1000 + wanted - weight;
    return 2000 + weight - wanted;
  }
  if (wanted < 400) {
    if (weight <= wanted) return wanted - weight;
    return 1000 + weight - wanted;
  }
  if (weight >= wanted) return weight - wanted;
  return 1000 + wanted - weight;
}

uint8_t text_font_resolve(const char* family, uint16_t weight, bool italic) {
  const char* wantedFamily = is_family_registered(family) ? family : fonts[0]->family;
  uint8_t best = 0;
  uint32_t bestDistance = UINT32_MAX;
  for (uint32_t index = 0; index < fontCount; index++) {
    const TextFont* font = fonts[index];
    if (strcmp(font->family, wantedFamily) != 0) continue;
    uint32_t distance = weight_distance(weight, font->weight) + (font->italic == italic ? 0 : 10000);
    if (distance >= bestDistance) continue;
    best = (uint8_t)index;
    bestDistance = distance;
  }
  return best;
}

static TextGlyph find_glyph(uint8_t preferredFont, uint32_t codepoint) {
  uint8_t font = preferredFont;
  int index = stbtt_FindGlyphIndex(&fonts[font]->info, (int)codepoint);
  for (uint8_t fallback = 0; index == 0 && fallback < fontCount; fallback++) {
    int fallbackIndex = stbtt_FindGlyphIndex(&fonts[fallback]->info, (int)codepoint);
    if (fallbackIndex == 0) continue;
    font = fallback;
    index = fallbackIndex;
  }
  int advance, leftSideBearing;
  stbtt_GetGlyphHMetrics(&fonts[font]->info, index, &advance, &leftSideBearing);
  return (TextGlyph){.index = (uint16_t)index, .font = font, .advanceInEm = (float)advance * fonts[font]->emPerUnit};
}

TextGlyph text_font_glyph(uint8_t font, uint32_t codepoint) {
  TextCodepointEntry* entry = &fonts[font]->codepoints[codepoint % TEXT_CODEPOINT_CACHE_SIZE];
  if (entry->codepoint == codepoint) return entry->glyph;
  entry->codepoint = codepoint;
  entry->glyph = find_glyph(font, codepoint);
  return entry->glyph;
}

float text_font_kerning_in_em(uint8_t font, uint16_t left, uint16_t right) {
  if (!fonts[font]->hasKerning) return 0;
  KerningEntry* entry = &kerningCache[(left * 31u + right * 131u + font) % KERNING_CACHE_SIZE];
  if (entry->isCached && entry->left == left && entry->right == right && entry->font == font) return entry->kerningInEm;
  entry->left = left;
  entry->right = right;
  entry->font = font;
  entry->isCached = true;
  entry->kerningInEm = (float)stbtt_GetGlyphKernAdvance(&fonts[font]->info, left, right) * fonts[font]->emPerUnit;
  return entry->kerningInEm;
}
