#include "text.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "text-atlas.h"
#include "text-font.h"

#define TAB 0x09
#define NEWLINE 0x0A
#define SPACE 0x20
#define HYPHEN 0x2D
#define PERIOD 0x2E
#define DELETE 0x7F
#define SOFT_HYPHEN 0xAD
#define ZERO_WIDTH_SPACE 0x200B
#define ZERO_WIDTH_NON_JOINER 0x200C
#define RIGHT_TO_LEFT_MARK 0x200F
#define ELLIPSIS 0x2026
#define FIRST_VARIATION_SELECTOR 0xFE00
#define LAST_VARIATION_SELECTOR 0xFE0F
#define BYTE_ORDER_MARK 0xFEFF
#define REPLACEMENT_CHARACTER 0xFFFD

typedef struct {
  uint8_t leadMask;
  uint8_t leadBits;
  uint8_t continuationCount;
  uint32_t smallestCodepoint;
} Utf8Sequence;

static const Utf8Sequence utf8Sequences[] = {
  {.leadMask = 0xE0, .leadBits = 0xC0, .continuationCount = 1, .smallestCodepoint = 0x80},
  {.leadMask = 0xF0, .leadBits = 0xE0, .continuationCount = 2, .smallestCodepoint = 0x800},
  {.leadMask = 0xF8, .leadBits = 0xF0, .continuationCount = 3, .smallestCodepoint = 0x10000},
};

typedef struct {
  uint8_t font;
  uint16_t sizeKey;
  float size;
  float letterSpacing;
  int32_t above;
  int32_t below;
  uint32_t color;
} RunMetrics;

typedef struct {
  uint32_t codepoint;
  uint32_t run;
  TextGlyph glyph;
  float advance;
  float kerning;
} Item;

typedef struct {
  uint32_t start;
  uint32_t end;
  float width;
  int32_t above;
  int32_t below;
  bool hasEllipsis;
  uint32_t ellipsisRun;
} Line;

typedef struct {
  TextGlyph glyph;
  uint32_t count;
  float advance;
} Ellipsis;

typedef struct {
  TextQuad* quads;
  uint32_t capacity;
  uint32_t count;
} QuadList;

static RunMetrics* runMetrics;
static uint32_t runCapacity;
static Item* items;
static uint32_t itemCapacity;
static uint32_t itemCount;
static Line* lines;
static uint32_t lineCapacity;
static uint32_t lineCount;

bool text_init(uint8_t* atlasPixels, uint32_t atlasPitch, uint32_t atlasWidth, uint32_t atlasHeight) {
  return text_atlas_init(atlasPixels, atlasPitch, atlasWidth, atlasHeight);
}

static bool reserve(void* bufferPointer, uint32_t* capacity, uint32_t count, uint32_t elementSize) {
  if (count <= *capacity) return true;
  void** buffer = bufferPointer;
  uint32_t grown = *capacity * 2 > count ? *capacity * 2 : count;
  void* resized = realloc(*buffer, (size_t)grown * elementSize);
  if (!resized) return false;
  *buffer = resized;
  *capacity = grown;
  return true;
}

static uint32_t decode_utf8(const uint8_t* bytes, uint32_t byteLength, uint32_t* offset) {
  uint32_t lead = bytes[(*offset)++];
  if (lead < 0x80) return lead;

  const Utf8Sequence* sequence = NULL;
  for (uint32_t index = 0; index < sizeof(utf8Sequences) / sizeof(utf8Sequences[0]); index++) {
    if ((lead & utf8Sequences[index].leadMask) == utf8Sequences[index].leadBits) sequence = &utf8Sequences[index];
  }
  if (!sequence) return REPLACEMENT_CHARACTER;

  uint32_t codepoint = lead & ~sequence->leadMask & 0xFF;
  for (uint32_t index = 0; index < sequence->continuationCount; index++) {
    if (*offset >= byteLength || (bytes[*offset] & 0xC0) != 0x80) return REPLACEMENT_CHARACTER;
    codepoint = codepoint << 6 | (bytes[(*offset)++] & 0x3F);
  }
  bool isSurrogate = codepoint >= 0xD800 && codepoint <= 0xDFFF;
  if (codepoint < sequence->smallestCodepoint || codepoint > 0x10FFFF || isSurrogate) return REPLACEMENT_CHARACTER;
  return codepoint;
}

static bool is_invisible(uint32_t codepoint) {
  return codepoint == NEWLINE || codepoint == ZERO_WIDTH_SPACE;
}

static bool is_ignored(uint32_t codepoint) {
  if (codepoint == NEWLINE || codepoint == TAB) return false;
  if (codepoint < SPACE || codepoint == DELETE) return true;
  if (codepoint == SOFT_HYPHEN || codepoint == BYTE_ORDER_MARK) return true;
  if (codepoint >= FIRST_VARIATION_SELECTOR && codepoint <= LAST_VARIATION_SELECTOR) return true;
  return codepoint >= ZERO_WIDTH_NON_JOINER && codepoint <= RIGHT_TO_LEFT_MARK;
}

static bool is_letter_or_digit(uint32_t codepoint) {
  if (codepoint >= '0' && codepoint <= '9') return true;
  if ((codepoint | 0x20) >= 'a' && (codepoint | 0x20) <= 'z') return true;
  return codepoint >= 0xC0;
}

static RunMetrics measure_run(const TextStyle* style) {
  uint8_t font = text_font_resolve(style->family, style->weight, style->italic);
  const TextFont* textFont = text_font_get(font);
  uint16_t sizeKey = text_atlas_size_key(style->size);
  float size = (float)sizeKey / TEXT_SIZE_STEPS_PER_PIXEL;
  int32_t ascent = (int32_t)floorf(textFont->ascentInEm * size + 0.5f);
  int32_t descent = (int32_t)floorf(textFont->descentInEm * size + 0.5f);
  int32_t lineGap = (int32_t)floorf(textFont->lineGapInEm * size + 0.5f);
  int32_t lineHeight = style->lineHeight > 0 ? (int32_t)ceilf(style->lineHeight) : ascent + descent + lineGap;
  int32_t above = ascent + (int32_t)floorf((float)(lineHeight - ascent - descent) / 2);
  return (RunMetrics){
    .font = font,
    .sizeKey = sizeKey,
    .size = size,
    .letterSpacing = style->letterSpacing,
    .above = above,
    .below = lineHeight - above,
    .color = style->color,
  };
}

static void shape_run(const TextRun* run, uint32_t runIndex) {
  const RunMetrics* metrics = &runMetrics[runIndex];
  const uint8_t* bytes = (const uint8_t*)run->utf8;
  uint32_t offset = 0;
  while (offset < run->byteLength) {
    uint32_t codepoint = decode_utf8(bytes, run->byteLength, &offset);
    if (is_ignored(codepoint)) continue;
    if (codepoint == TAB) codepoint = SPACE;

    Item* item = &items[itemCount];
    *item = (Item){.codepoint = codepoint, .run = runIndex};
    itemCount++;
    if (is_invisible(codepoint)) continue;

    item->glyph = text_font_glyph(metrics->font, codepoint);
    item->advance = item->glyph.advanceInEm * metrics->size + metrics->letterSpacing;
    if (itemCount < 2) continue;
    const Item* previous = item - 1;
    bool isSameFace = !is_invisible(previous->codepoint) && previous->glyph.font == item->glyph.font && runMetrics[previous->run].size == metrics->size;
    if (isSameFace) item->kerning = text_font_kerning_in_em(item->glyph.font, previous->glyph.index, item->glyph.index) * metrics->size;
  }
}

static bool shape(const TextRun* runs, uint32_t runCount) {
  itemCount = 0;
  lineCount = 0;
  if (text_font_count() == 0) return false;
  uint32_t byteLength = 0;
  for (uint32_t index = 0; index < runCount; index++) byteLength += runs[index].byteLength;
  if (!reserve(&runMetrics, &runCapacity, runCount, sizeof(RunMetrics))) return false;
  if (!reserve(&items, &itemCapacity, byteLength, sizeof(Item))) return false;
  for (uint32_t index = 0; index < runCount; index++) {
    runMetrics[index] = measure_run(&runs[index].style);
    shape_run(&runs[index], index);
  }
  return itemCount > 0;
}

static Ellipsis ellipsis_for(uint32_t run) {
  const RunMetrics* metrics = &runMetrics[run];
  TextGlyph glyph = text_font_glyph(metrics->font, ELLIPSIS);
  uint32_t count = 1;
  if (glyph.index == 0) {
    glyph = text_font_glyph(metrics->font, PERIOD);
    count = 3;
  }
  return (Ellipsis){.glyph = glyph, .count = count, .advance = glyph.advanceInEm * metrics->size + metrics->letterSpacing};
}

static bool can_break_after(uint32_t index) {
  if (items[index].codepoint != HYPHEN) return false;
  if (index == 0 || index + 1 >= itemCount) return false;
  return is_letter_or_digit(items[index - 1].codepoint) && is_letter_or_digit(items[index + 1].codepoint) &&
         !(items[index + 1].codepoint >= '0' && items[index + 1].codepoint <= '9');
}

static bool has_visible_content_from(uint32_t start) {
  for (uint32_t index = start; index < itemCount; index++) {
    if (!is_invisible(items[index].codepoint) && items[index].codepoint != SPACE) return true;
  }
  return false;
}

static uint32_t scan_line(Line* line, float maxWidth) {
  bool isWrapping = !isnan(maxWidth);
  float pen = 0;
  bool hasBreak = false;
  uint32_t breakEnd = 0;
  uint32_t breakNext = 0;
  float breakWidth = 0;
  line->end = line->start;
  line->width = 0;

  for (uint32_t index = line->start; index < itemCount; index++) {
    const Item* item = &items[index];
    if (item->codepoint == NEWLINE) return index + 1;

    bool isBreakingSpace = item->codepoint == SPACE || item->codepoint == ZERO_WIDTH_SPACE;
    float kerning = index > line->start ? item->kerning : 0;
    bool isOverflowing = isWrapping && !isBreakingSpace && index > line->start && pen + kerning + item->advance > maxWidth;
    if (isOverflowing && hasBreak) {
      line->end = breakEnd;
      line->width = breakWidth;
      return breakNext;
    }
    if (isOverflowing) return index;

    pen += kerning + item->advance;
    if (!isBreakingSpace) {
      line->end = index + 1;
      line->width = pen;
    }
    if (isBreakingSpace || can_break_after(index)) {
      hasBreak = true;
      breakEnd = line->end;
      breakWidth = line->width;
      breakNext = index + 1;
    }
  }
  bool isTrailingSpaceFitting = !isWrapping || pen <= maxWidth;
  if (isTrailingSpaceFitting) line->width = pen;
  return UINT32_MAX;
}

static void truncate_line(Line* line, float maxWidth) {
  bool isWrapping = !isnan(maxWidth);
  uint32_t fallbackRun = line->start < itemCount ? items[line->start].run : items[itemCount - 1].run;
  float pen = 0;
  line->hasEllipsis = true;
  line->ellipsisRun = fallbackRun;
  line->end = line->start;
  line->width = ellipsis_for(fallbackRun).advance * (float)ellipsis_for(fallbackRun).count;

  for (uint32_t index = line->start; index < itemCount; index++) {
    const Item* item = &items[index];
    if (item->codepoint == NEWLINE) return;
    pen += (index > line->start ? item->kerning : 0) + item->advance;
    if (item->codepoint == SPACE || item->codepoint == ZERO_WIDTH_SPACE) continue;
    Ellipsis ellipsis = ellipsis_for(item->run);
    float width = pen + ellipsis.advance * (float)ellipsis.count;
    if (isWrapping && width > maxWidth) return;
    line->end = index + 1;
    line->width = width;
    line->ellipsisRun = item->run;
  }
}

static void measure_line(Line* line) {
  uint32_t fallbackItem = line->start < itemCount ? line->start : itemCount - 1;
  const RunMetrics* fallback = &runMetrics[items[fallbackItem].run];
  line->above = fallback->above;
  line->below = fallback->below;
  for (uint32_t index = line->start; index < line->end; index++) {
    const RunMetrics* metrics = &runMetrics[items[index].run];
    if (metrics->above > line->above) line->above = metrics->above;
    if (metrics->below > line->below) line->below = metrics->below;
  }
}

static TextSize break_lines(float maxWidth, uint32_t numberOfLines) {
  TextSize size = {0};
  uint32_t start = 0;
  while (start != UINT32_MAX) {
    if (!reserve(&lines, &lineCapacity, lineCount + 1, sizeof(Line))) return size;
    Line* line = &lines[lineCount++];
    *line = (Line){.start = start};
    start = scan_line(line, maxWidth);

    bool isLastAllowedLine = numberOfLines != 0 && lineCount == numberOfLines;
    if (isLastAllowedLine && start != UINT32_MAX && has_visible_content_from(start)) {
      truncate_line(line, maxWidth);
      size.isTruncated = true;
    }
    measure_line(line);
    if (line->width > size.width) size.width = line->width;
    size.height += (float)(line->above + line->below);
    if (isLastAllowedLine) break;
  }
  size.width = ceilf(size.width);
  size.lineCount = lineCount;
  return size;
}

static void emit_glyph(QuadList* list, const RunMetrics* metrics, TextGlyph glyph, float x, int32_t baseline) {
  float steps = floorf(x * TEXT_SUBPIXEL_STEPS + 0.5f);
  float pixel = floorf(steps / TEXT_SUBPIXEL_STEPS);
  uint8_t subpixelStep = (uint8_t)(steps - pixel * TEXT_SUBPIXEL_STEPS);
  const TextAtlasGlyph* cached = text_atlas_glyph(glyph.font, glyph.index, metrics->sizeKey, subpixelStep);
  if (!cached || cached->width == 0) return;
  if (list->count < list->capacity) {
    list->quads[list->count] = (TextQuad){
      .x = (int32_t)pixel + cached->offsetX,
      .y = baseline + cached->offsetY,
      .width = cached->width,
      .height = cached->height,
      .atlasX = cached->atlasX,
      .atlasY = cached->atlasY,
      .color = metrics->color,
    };
  }
  list->count++;
}

static void emit_line(QuadList* list, const Line* line, float x, int32_t baseline) {
  for (uint32_t index = line->start; index < line->end; index++) {
    const Item* item = &items[index];
    if (index > line->start) x += item->kerning;
    if (!is_invisible(item->codepoint) && item->codepoint != SPACE) emit_glyph(list, &runMetrics[item->run], item->glyph, x, baseline);
    x += item->advance;
  }
  if (!line->hasEllipsis) return;
  Ellipsis ellipsis = ellipsis_for(line->ellipsisRun);
  for (uint32_t index = 0; index < ellipsis.count; index++) {
    emit_glyph(list, &runMetrics[line->ellipsisRun], ellipsis.glyph, x, baseline);
    x += ellipsis.advance;
  }
}

static uint32_t emit_lines(float width, TextAlign textAlign, TextQuad* quads, uint32_t quadCapacity) {
  static const float alignFactors[] = {[TextAlignLeft] = 0, [TextAlignCenter] = 0.5f, [TextAlignRight] = 1};
  QuadList list = {.quads = quads, .capacity = quadCapacity};
  int32_t top = 0;
  for (uint32_t index = 0; index < lineCount; index++) {
    const Line* line = &lines[index];
    float x = floorf((width - line->width) * alignFactors[textAlign]);
    emit_line(&list, line, x, top + line->above);
    top += line->above + line->below;
  }
  return list.count;
}

TextSize text_measure(const TextRun* runs, uint32_t runCount, float maxWidth, uint32_t numberOfLines) {
  if (!shape(runs, runCount)) return (TextSize){0};
  return break_lines(maxWidth, numberOfLines);
}

TextLayout text_layout(const TextRun* runs, uint32_t runCount, float width, uint32_t numberOfLines, TextQuad* quads, uint32_t quadCapacity) {
  TextLayout layout = {.size = text_measure(runs, runCount, width, numberOfLines)};
  if (lineCount == 0) return layout;
  float boxWidth = isnan(width) ? layout.size.width : width;
  uint32_t generation = text_atlas_generation();
  layout.quadCount = emit_lines(boxWidth, runs[0].style.textAlign, quads, quadCapacity);
  if (text_atlas_generation() != generation) layout.quadCount = emit_lines(boxWidth, runs[0].style.textAlign, quads, quadCapacity);
  return layout;
}
