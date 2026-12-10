#include "text-atlas.h"

#include <stdlib.h>
#include <string.h>

#include "text-font.h"
#include "text.h"

#define GLYPH_TABLE_SIZE 8192
#define SHELF_CAPACITY 512
#define GLYPH_PADDING 1

typedef struct {
  uint32_t key;
  uint16_t sizeKey;
  TextAtlasGlyph glyph;
} GlyphEntry;

typedef struct {
  uint16_t y;
  uint16_t height;
  uint16_t nextX;
} Shelf;

static uint8_t* atlasPixels;
static uint32_t atlasPitch;
static uint32_t atlasWidth;
static uint32_t atlasHeight;
static uint32_t atlasGeneration;
static GlyphEntry* glyphTable;
static uint32_t glyphCount;
static Shelf shelves[SHELF_CAPACITY];
static uint32_t shelfCount;
static uint32_t nextShelfY;
static TextAtlasRect dirty;

static void mark_dirty(uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
  if (dirty.width == 0) {
    dirty = (TextAtlasRect){(uint16_t)x, (uint16_t)y, (uint16_t)width, (uint16_t)height};
    return;
  }
  uint32_t left = x < dirty.x ? x : dirty.x;
  uint32_t top = y < dirty.y ? y : dirty.y;
  uint32_t right = x + width > (uint32_t)dirty.x + dirty.width ? x + width : (uint32_t)dirty.x + dirty.width;
  uint32_t bottom = y + height > (uint32_t)dirty.y + dirty.height ? y + height : (uint32_t)dirty.y + dirty.height;
  dirty = (TextAtlasRect){(uint16_t)left, (uint16_t)top, (uint16_t)(right - left), (uint16_t)(bottom - top)};
}

static void reset(void) {
  memset(glyphTable, 0, GLYPH_TABLE_SIZE * sizeof(GlyphEntry));
  glyphCount = 0;
  shelfCount = 0;
  nextShelfY = GLYPH_PADDING;
  for (uint32_t y = 0; y < atlasHeight; y++) memset(atlasPixels + y * atlasPitch, 0, atlasWidth);
  dirty = (TextAtlasRect){0, 0, (uint16_t)atlasWidth, (uint16_t)atlasHeight};
  atlasGeneration++;
}

bool text_atlas_init(uint8_t* pixels, uint32_t pitch, uint32_t width, uint32_t height) {
  if (!glyphTable) glyphTable = malloc(GLYPH_TABLE_SIZE * sizeof(GlyphEntry));
  if (!glyphTable) return false;
  atlasPixels = pixels;
  atlasPitch = pitch;
  atlasWidth = width;
  atlasHeight = height;
  reset();
  return true;
}

uint32_t text_atlas_generation(void) {
  return atlasGeneration;
}

bool text_atlas_take_dirty_rect(TextAtlasRect* rect) {
  if (dirty.width == 0) return false;
  *rect = dirty;
  dirty = (TextAtlasRect){0, 0, 0, 0};
  return true;
}

uint16_t text_atlas_size_key(float size) {
  float steps = size * TEXT_SIZE_STEPS_PER_PIXEL + 0.5f;
  if (!(steps >= 1)) return 1;
  if (steps > 65535) return 65535;
  return (uint16_t)steps;
}

static Shelf* find_shelf(uint32_t width, uint32_t height) {
  Shelf* best = NULL;
  for (uint32_t index = 0; index < shelfCount; index++) {
    Shelf* shelf = &shelves[index];
    if (shelf->height < height || shelf->nextX + width > atlasWidth) continue;
    if (!best || shelf->height < best->height) best = shelf;
  }
  return best;
}

static Shelf* open_shelf(uint32_t height) {
  if (shelfCount == SHELF_CAPACITY || nextShelfY + height > atlasHeight) return NULL;
  Shelf* shelf = &shelves[shelfCount++];
  *shelf = (Shelf){.y = (uint16_t)nextShelfY, .height = (uint16_t)height, .nextX = GLYPH_PADDING};
  nextShelfY += height;
  return shelf;
}

static uint32_t shelf_height_for(uint32_t height) {
  return (height + GLYPH_PADDING + 3) & ~3u;
}

static bool fits_empty_atlas(uint32_t width, uint32_t height) {
  return width + 2 * GLYPH_PADDING <= atlasWidth && GLYPH_PADDING + shelf_height_for(height) <= atlasHeight;
}

static bool allocate(uint32_t width, uint32_t height, uint16_t* x, uint16_t* y) {
  uint32_t paddedWidth = width + GLYPH_PADDING;
  uint32_t shelfHeight = shelf_height_for(height);
  Shelf* shelf = find_shelf(paddedWidth, shelfHeight);
  bool isTightFit = shelf && shelf->height <= shelfHeight + shelfHeight / 4;
  if (!isTightFit) {
    Shelf* opened = open_shelf(shelfHeight);
    if (opened) shelf = opened;
  }
  if (!shelf) return false;
  *x = shelf->nextX;
  *y = shelf->y;
  shelf->nextX = (uint16_t)(shelf->nextX + paddedWidth);
  return true;
}

static GlyphEntry* find_entry(uint32_t key, uint16_t sizeKey) {
  uint32_t slot = ((key * 2654435761u) ^ (sizeKey * 40503u)) % GLYPH_TABLE_SIZE;
  for (;;) {
    GlyphEntry* entry = &glyphTable[slot];
    if (entry->sizeKey == 0 || (entry->key == key && entry->sizeKey == sizeKey)) return entry;
    slot = (slot + 1) % GLYPH_TABLE_SIZE;
  }
}

static TextAtlasGlyph glyph_box(const TextFont* font, uint16_t glyphIndex, float scale, float shiftX) {
  int left, top, right, bottom;
  stbtt_GetGlyphBitmapBoxSubpixel(&font->info, glyphIndex, scale, scale, shiftX, 0, &left, &top, &right, &bottom);
  if (right <= left || bottom <= top) return (TextAtlasGlyph){0};
  return (TextAtlasGlyph){.width = (uint16_t)(right - left), .height = (uint16_t)(bottom - top), .offsetX = (int16_t)left, .offsetY = (int16_t)top};
}

const TextAtlasGlyph* text_atlas_glyph(uint8_t font, uint16_t glyph, uint16_t sizeKey, uint8_t subpixelStep) {
  uint32_t key = (uint32_t)font << 24 | (uint32_t)subpixelStep << 16 | glyph;
  GlyphEntry* entry = find_entry(key, sizeKey);
  if (entry->sizeKey != 0) return &entry->glyph;

  const TextFont* textFont = text_font_get(font);
  float scale = (float)sizeKey / TEXT_SIZE_STEPS_PER_PIXEL * textFont->emPerUnit;
  float shiftX = (float)subpixelStep / TEXT_SUBPIXEL_STEPS;
  TextAtlasGlyph box = glyph_box(textFont, glyph, scale, shiftX);
  bool hasPixels = box.width > 0;
  if (hasPixels && !fits_empty_atlas(box.width, box.height)) return NULL;

  bool isTableFull = glyphCount >= GLYPH_TABLE_SIZE / 4 * 3;
  if (isTableFull || (hasPixels && !allocate(box.width, box.height, &box.atlasX, &box.atlasY))) {
    reset();
    entry = find_entry(key, sizeKey);
    if (hasPixels) allocate(box.width, box.height, &box.atlasX, &box.atlasY);
  }
  if (hasPixels) {
    uint8_t* target = atlasPixels + box.atlasY * atlasPitch + box.atlasX;
    stbtt_MakeGlyphBitmapSubpixel(&textFont->info, target, box.width, box.height, (int)atlasPitch, scale, scale, shiftX, 0, glyph);
    mark_dirty(box.atlasX, box.atlasY, box.width, box.height);
  }
  entry->key = key;
  entry->sizeKey = sizeKey;
  entry->glyph = box;
  glyphCount++;
  return &entry->glyph;
}
