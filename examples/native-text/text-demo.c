#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "Yoga.h"
#include "fonts.h"
#include "gpu.h"
#include "text.h"
#include "xbox.h"

#define ATLAS_SIZE 2048
#define VIEW_CAPACITY 64
#define QUAD_CAPACITY 2048
#define FRAME_COUNT 900

typedef struct {
  YGNodeRef node;
  uint32_t backgroundColor;
  TextRun runs[4];
  uint32_t runCount;
  uint32_t numberOfLines;
} View;

static uint8_t* atlas;
static View views[VIEW_CAPACITY];
static View* timingsText;
static View* paragraphText;
static uint32_t viewCount;
static TextQuad quads[QUAD_CAPACITY];
static uint32_t quadCount;
static char timings[200];

static const TextStyle brand = {.family = "Inter", .weight = 700, .size = 26, .color = 0xFFFFFFFF, .letterSpacing = -0.3f};
static const TextStyle section = {.family = "Inter", .weight = 600, .size = 13, .color = 0x7D8590FF, .letterSpacing = 1.2f};
static const TextStyle menuItem = {.family = "Inter", .weight = 500, .size = 20, .color = 0xC9D1D9FF};
static const TextStyle menuItemSelected = {.family = "Inter", .weight = 600, .size = 20, .color = 0x0D1117FF};
static const TextStyle title = {.family = "Inter", .weight = 700, .size = 44, .color = 0xFFFFFFFF, .letterSpacing = -0.8f};
static const TextStyle subtitle = {.family = "Inter", .weight = 500, .size = 20, .color = 0x9FEF00FF};
static const TextStyle paragraph = {.family = "Inter", .weight = 400, .size = 20, .lineHeight = 30, .color = 0xC9D1D9FF};
static const TextStyle paragraphBold = {.family = "Inter", .weight = 700, .size = 20, .lineHeight = 30, .color = 0xFFFFFFFF};
static const TextStyle paragraphLink = {.family = "Inter", .weight = 400, .size = 20, .lineHeight = 30, .color = 0x58A6FFFF};
static const TextStyle cardTitle = {.family = "Inter", .weight = 600, .size = 18, .color = 0xFFFFFFFF};
static const TextStyle cardBody = {.family = "Inter", .weight = 400, .size = 15, .lineHeight = 21, .color = 0x9AA4B2FF};
static const TextStyle code = {.family = "JetBrains Mono", .weight = 400, .size = 17, .color = 0x7EE787FF};
static const TextStyle hint = {.family = "Inter", .weight = 500, .size = 15, .color = 0x7D8590FF, .textAlign = TextAlignRight};
static const TextStyle stats = {.family = "JetBrains Mono", .weight = 400, .size = 13, .color = 0x7D8590FF};

static uint32_t now_in_microseconds(void) {
  struct timespec time;
  clock_gettime(CLOCK_MONOTONIC, &time);
  return (uint32_t)time.tv_sec * 1000000u + (uint32_t)(time.tv_nsec / 1000);
}

static TextRun run_of(const char* utf8, TextStyle style) {
  return (TextRun){.utf8 = utf8, .byteLength = (uint32_t)strlen(utf8), .style = style};
}

static YGSize measure_text(YGNodeRef node, float width, YGMeasureMode widthMode, float height, YGMeasureMode heightMode) {
  const View* view = YGNodeGetContext(node);
  TextSize size = text_measure(view->runs, view->runCount, widthMode == YGMeasureModeUndefined ? NAN : width, view->numberOfLines);
  return (YGSize){size.width, size.height};
}

static View* view(View* parent, uint32_t backgroundColor) {
  View* created = &views[viewCount++];
  created->node = YGNodeNew();
  created->backgroundColor = backgroundColor;
  YGNodeSetContext(created->node, created);
  if (parent) YGNodeInsertChild(parent->node, created->node, YGNodeGetChildCount(parent->node));
  return created;
}

static View* text(View* parent, const char* utf8, TextStyle style) {
  View* created = view(parent, 0);
  created->runs[0] = run_of(utf8, style);
  created->runCount = 1;
  YGNodeSetMeasureFunc(created->node, measure_text);
  YGNodeSetNodeType(created->node, YGNodeTypeText);
  return created;
}

static void menu_row(View* sidebar, const char* label, bool isSelected) {
  View* row = view(sidebar, isSelected ? 0x9FEF00FF : 0);
  YGNodeStyleSetPadding(row->node, YGEdgeVertical, 10);
  YGNodeStyleSetPadding(row->node, YGEdgeHorizontal, 14);
  text(row, label, isSelected ? menuItemSelected : menuItem);
}

static void card(View* parent, const char* heading, const char* body) {
  View* created = view(parent, 0x161B22FF);
  YGNodeStyleSetFlex(created->node, 1);
  YGNodeStyleSetPadding(created->node, YGEdgeAll, 18);
  YGNodeStyleSetGap(created->node, YGGutterRow, 6);
  View* headingText = text(created, heading, cardTitle);
  headingText->numberOfLines = 1;
  View* bodyText = text(created, body, cardBody);
  bodyText->numberOfLines = 2;
}

static View* build_screen(void) {
  View* root = view(NULL, 0x0D1117FF);
  YGNodeStyleSetFlexDirection(root->node, YGFlexDirectionRow);

  View* sidebar = view(root, 0x161B22FF);
  YGNodeStyleSetWidth(sidebar->node, 240);
  YGNodeStyleSetPadding(sidebar->node, YGEdgeHorizontal, 16);
  YGNodeStyleSetPadding(sidebar->node, YGEdgeVertical, 40);
  YGNodeStyleSetGap(sidebar->node, YGGutterRow, 6);
  View* brandText = text(sidebar, "Xbox 360", brand);
  YGNodeStyleSetMargin(brandText->node, YGEdgeLeft, 14);
  YGNodeStyleSetMargin(brandText->node, YGEdgeBottom, 22);
  View* sectionText = text(sidebar, "LIBRARY", section);
  YGNodeStyleSetMargin(sectionText->node, YGEdgeLeft, 14);
  YGNodeStyleSetMargin(sectionText->node, YGEdgeBottom, 4);
  menu_row(sidebar, "Home", true);
  menu_row(sidebar, "Games", false);
  menu_row(sidebar, "Apps & Media", false);
  menu_row(sidebar, "Settings", false);

  View* main = view(root, 0);
  YGNodeStyleSetFlex(main->node, 1);
  YGNodeStyleSetPadding(main->node, YGEdgeHorizontal, 56);
  YGNodeStyleSetPadding(main->node, YGEdgeVertical, 40);
  YGNodeStyleSetGap(main->node, YGGutterRow, 14);
  text(main, "React Native, on Xenon", title);
  text(main, "Flexbox by Yoga \xC2\xB7 glyphs by stb_truetype \xC2\xB7 Inter & JetBrains Mono", subtitle);

  View* body = text(main, "This screen is laid out by the same flexbox engine React Native uses and drawn from a glyph atlas that is ", paragraph);
  body->runs[1] = run_of("rasterized on the console", paragraphBold);
  body->runs[2] = run_of(" the first time each glyph is needed. Lines wrap at spaces, kerning pairs such as AV, To and Ty sit tight, and nested spans like ", paragraph);
  body->runs[3] = run_of("this link", paragraphLink);
  body->runCount = 4;
  paragraphText = body;
  YGNodeStyleSetMargin(body->node, YGEdgeTop, 8);

  View* codeBlock = view(main, 0x161B22FF);
  YGNodeStyleSetPadding(codeBlock->node, YGEdgeVertical, 14);
  YGNodeStyleSetPadding(codeBlock->node, YGEdgeHorizontal, 18);
  YGNodeStyleSetBorder(codeBlock->node, YGEdgeLeft, 4);
  text(codeBlock, "const xex = await buildNative({ name: \"text\", titleId: 0x52580004 });", code);

  View* cards = view(main, 0);
  YGNodeStyleSetFlexDirection(cards->node, YGFlexDirectionRow);
  YGNodeStyleSetGap(cards->node, YGGutterColumn, 16);
  YGNodeStyleSetMargin(cards->node, YGEdgeTop, 8);
  card(cards, "Measured text", "The layout engine asks the text engine how tall a paragraph is at the width it offers.");
  card(cards, "A heading that is far too long for its card", "Two lines at most, then an ellipsis takes over from the rest of the sentence.");
  card(cards, "Accents", "S\xC3\xA3o Paulo, Z\xC3\xBCrich, Krak\xC3\xB3w, \xC3\x85ngstr\xC3\xB6m, na\xC3\xAFve caf\xC3\xA9 \xE2\x80\x94 \xE2\x80\x9Cquoted\xE2\x80\x9D.");

  View* footer = view(main, 0);
  YGNodeStyleSetPositionType(footer->node, YGPositionTypeAbsolute);
  YGNodeStyleSetPosition(footer->node, YGEdgeLeft, 56);
  YGNodeStyleSetPosition(footer->node, YGEdgeRight, 56);
  YGNodeStyleSetPosition(footer->node, YGEdgeBottom, 36);
  YGNodeStyleSetFlexDirection(footer->node, YGFlexDirectionRow);
  YGNodeStyleSetAlignItems(footer->node, YGAlignCenter);
  YGNodeStyleSetJustifyContent(footer->node, YGJustifySpaceBetween);
  timingsText = text(footer, timings, stats);
  View* hintText = text(footer, "A  Select      B  Back", hint);
  YGNodeStyleSetWidth(hintText->node, 220);
  return root;
}

static void fill_rect(uint32_t* pixels, int32_t x, int32_t y, int32_t width, int32_t height, uint32_t color) {
  int32_t left = x < 0 ? 0 : x;
  int32_t top = y < 0 ? 0 : y;
  int32_t right = x + width > GPU_WIDTH ? GPU_WIDTH : x + width;
  int32_t bottom = y + height > GPU_HEIGHT ? GPU_HEIGHT : y + height;
  for (int32_t row = top; row < bottom; row++) {
    uint32_t* target = pixels + row * GPU_WIDTH;
    for (int32_t column = left; column < right; column++) target[column] = color;
  }
}

static uint32_t blend_channel(uint32_t source, uint32_t target, uint32_t alpha) {
  uint32_t mixed = source * alpha + target * (255 - alpha) + 128;
  return (mixed + (mixed >> 8)) >> 8;
}

static void blend_quad(uint32_t* pixels, const TextQuad* quad, int32_t originX, int32_t originY) {
  uint32_t colorAlpha = quad->color & 0xFF;
  for (int32_t row = 0; row < quad->height; row++) {
    int32_t y = originY + quad->y + row;
    if (y < 0 || y >= GPU_HEIGHT) continue;
    const uint8_t* coverage = atlas + (quad->atlasY + row) * ATLAS_SIZE + quad->atlasX;
    uint32_t* target = pixels + y * GPU_WIDTH;
    for (int32_t column = 0; column < quad->width; column++) {
      int32_t x = originX + quad->x + column;
      uint32_t alpha = blend_channel(coverage[column], 0, colorAlpha);
      if (alpha == 0 || x < 0 || x >= GPU_WIDTH) continue;
      uint32_t under = target[x];
      uint32_t red = blend_channel(quad->color >> 24, under >> 24, alpha);
      uint32_t green = blend_channel((quad->color >> 16) & 0xFF, (under >> 16) & 0xFF, alpha);
      uint32_t blue = blend_channel((quad->color >> 8) & 0xFF, (under >> 8) & 0xFF, alpha);
      target[x] = red << 24 | green << 16 | blue << 8 | 0xFF;
    }
  }
}

static void draw_view(uint32_t* pixels, const View* drawn, float parentX, float parentY) {
  float x = parentX + YGNodeLayoutGetLeft(drawn->node);
  float y = parentY + YGNodeLayoutGetTop(drawn->node);
  float width = YGNodeLayoutGetWidth(drawn->node);
  float height = YGNodeLayoutGetHeight(drawn->node);
  if (drawn->backgroundColor) fill_rect(pixels, (int32_t)x, (int32_t)y, (int32_t)width, (int32_t)height, drawn->backgroundColor);
  float border = YGNodeLayoutGetBorder(drawn->node, YGEdgeLeft);
  if (border > 0) fill_rect(pixels, (int32_t)x, (int32_t)y, (int32_t)border, (int32_t)height, 0x9FEF00FF);

  if (drawn->runCount > 0) {
    TextLayout layout = text_layout(drawn->runs, drawn->runCount, width, drawn->numberOfLines, quads, QUAD_CAPACITY);
    uint32_t drawnCount = layout.quadCount < QUAD_CAPACITY ? layout.quadCount : QUAD_CAPACITY;
    for (uint32_t index = 0; index < drawnCount; index++) blend_quad(pixels, &quads[index], (int32_t)x, (int32_t)y);
    quadCount += drawnCount;
  }
  for (uint32_t index = 0; index < YGNodeGetChildCount(drawn->node); index++) {
    draw_view(pixels, YGNodeGetContext(YGNodeGetChild(drawn->node, index)), x, y);
  }
}

static uint32_t draw_screen(const View* root) {
  uint32_t started = now_in_microseconds();
  quadCount = 0;
  draw_view(gpu_back_buffer()->pixels, root, 0, 0);
  return now_in_microseconds() - started;
}

static uint32_t layout_screen(const View* root) {
  uint32_t started = now_in_microseconds();
  for (uint32_t index = 0; index < viewCount; index++) {
    if (views[index].runCount > 0) YGNodeMarkDirty(views[index].node);
  }
  YGNodeCalculateLayout(root->node, GPU_WIDTH, GPU_HEIGHT, YGDirectionLTR);
  return now_in_microseconds() - started;
}

static uint32_t rasterize_alphabet(uint32_t* glyphCount) {
  TextStyle unseenSize = paragraph;
  unseenSize.size = 23;
  TextRun alphabet = run_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ abcdefghijklmnopqrstuvwxyz 0123456789", unseenSize);
  uint32_t started = now_in_microseconds();
  *glyphCount = text_layout(&alphabet, 1, NAN, 0, quads, QUAD_CAPACITY).quadCount;
  return now_in_microseconds() - started;
}

static uint32_t measure_paragraph(const View* measured) {
  uint32_t started = now_in_microseconds();
  for (uint32_t pass = 0; pass < 100; pass++) text_measure(measured->runs, measured->runCount, 928, 0);
  return (now_in_microseconds() - started) / 100;
}

int main(void) {
  gpu_init();

  uint32_t started = now_in_microseconds();
  atlas = malloc(ATLAS_SIZE * ATLAS_SIZE);
  text_init(atlas, ATLAS_SIZE, ATLAS_SIZE, ATLAS_SIZE);
  text_register_font("Inter", 400, false, font_inter_regular);
  text_register_font("Inter", 500, false, font_inter_medium);
  text_register_font("Inter", 600, false, font_inter_semibold);
  text_register_font("Inter", 700, false, font_inter_bold);
  text_register_font("JetBrains Mono", 400, false, font_jetbrains_mono_regular);
  uint32_t initMicroseconds = now_in_microseconds() - started;
  TextAtlasRect dirty = {0};
  text_atlas_take_dirty_rect(&dirty);

  snprintf(timings, sizeof(timings), "layout 000 us \xC2\xB7 paragraph measure 00 us \xC2\xB7 00 glyphs rasterized in 0000 us \xC2\xB7 frame 0000 us");
  View* root = build_screen();
  uint32_t firstLayoutMicroseconds = layout_screen(root);
  uint32_t layoutMicroseconds = layout_screen(root);
  uint32_t firstDrawMicroseconds = draw_screen(root);
  uint32_t drawnQuadCount = quadCount;
  uint32_t drawMicroseconds = draw_screen(root);
  text_atlas_take_dirty_rect(&dirty);
  uint32_t alphabetGlyphCount = 0;
  uint32_t rasterizeMicroseconds = rasterize_alphabet(&alphabetGlyphCount);
  uint32_t measureMicroseconds = measure_paragraph(paragraphText);

  DbgPrint("RNX: text init + 5 fonts %u us\n", initMicroseconds);
  DbgPrint("RNX: layout %u views first %u us, again %u us\n", viewCount, firstLayoutMicroseconds, layoutMicroseconds);
  DbgPrint("RNX: draw %u quads first (rasterizes the screen's glyphs) %u us, again %u us\n", drawnQuadCount, firstDrawMicroseconds, drawMicroseconds);
  DbgPrint("RNX: rasterize %u new glyphs at 23px %u us\n", alphabetGlyphCount, rasterizeMicroseconds);
  DbgPrint("RNX: measure 4-run paragraph at 928px %u us\n", measureMicroseconds);
  DbgPrint("RNX: atlas dirty rect %ux%u at %u,%u generation %u\n", dirty.width, dirty.height, dirty.x, dirty.y, text_atlas_generation());
  snprintf(timings, sizeof(timings), "layout %u us \xC2\xB7 paragraph measure %u us \xC2\xB7 %u glyphs rasterized in %u us \xC2\xB7 frame %u us", layoutMicroseconds,
           measureMicroseconds, alphabetGlyphCount, rasterizeMicroseconds, drawMicroseconds);
  timingsText->runs[0] = run_of(timings, stats);
  layout_screen(root);

  uint32_t frameMicroseconds = 0;
  for (uint32_t frame = 1; frame <= FRAME_COUNT; frame++) {
    frameMicroseconds += draw_screen(root);
    gpu_present();
    gpu_wait_vblank();
    if (frame % 120 != 0) continue;
    DbgPrint("RNX: frame %u, draw avg %u us\n", frame, frameMicroseconds / 120);
    frameMicroseconds = 0;
  }
  XamLoaderTerminateTitle();
  return 0;
}
