#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "text.h"

#define ATLAS_SIZE 1024
#define CANVAS_WIDTH 720
#define CANVAS_HEIGHT 660
#define QUAD_CAPACITY 4096

static uint8_t atlas[ATLAS_SIZE * ATLAS_SIZE];
static uint8_t smallAtlas[48 * 48];
static uint8_t canvas[CANVAS_WIDTH * CANVAS_HEIGHT * 3];
static TextQuad quads[QUAD_CAPACITY];
static int failureCount;

static const TextStyle body = {.family = "Inter", .weight = 400, .size = 16, .color = 0xE6E8EBFF};

static const char* paragraph =
  "React Native for the Xbox 360 lays text out with flexbox and a glyph atlas. "
  "Lines break on spaces, long words such as pneumonoultramicroscopicsilicovolcanoconiosis break where they must, "
  "and kerning pairs like AV, To, Ty and WA sit tight. Accents work too: café, naïve, São Paulo, Ångström — “quoted”.";

static void expect(bool condition, const char* name) {
  if (condition) return;
  failureCount++;
  printf("FAIL %s\n", name);
}

static const uint8_t* read_file(const char* directory, const char* name) {
  char path[1024];
  snprintf(path, sizeof(path), "%s/%s", directory, name);
  FILE* file = fopen(path, "rb");
  if (!file) {
    printf("cannot open %s\n", path);
    exit(2);
  }
  fseek(file, 0, SEEK_END);
  long size = ftell(file);
  fseek(file, 0, SEEK_SET);
  uint8_t* bytes = malloc((size_t)size);
  if (fread(bytes, 1, (size_t)size, file) != (size_t)size) exit(2);
  fclose(file);
  return bytes;
}

static TextRun run_of(const char* utf8, TextStyle style) {
  return (TextRun){.utf8 = utf8, .byteLength = (uint32_t)strlen(utf8), .style = style};
}

static TextSize measure(const char* utf8, TextStyle style, float maxWidth, uint32_t numberOfLines) {
  TextRun run = run_of(utf8, style);
  return text_measure(&run, 1, maxWidth, numberOfLines);
}

static TextLayout layout(const char* utf8, TextStyle style, float width, uint32_t numberOfLines) {
  TextRun run = run_of(utf8, style);
  return text_layout(&run, 1, width, numberOfLines, quads, QUAD_CAPACITY);
}

static int32_t quads_left(uint32_t count) {
  int32_t left = INT32_MAX;
  for (uint32_t index = 0; index < count; index++) left = quads[index].x < left ? quads[index].x : left;
  return left;
}

static int32_t quads_right(uint32_t count) {
  int32_t right = INT32_MIN;
  for (uint32_t index = 0; index < count; index++) {
    int32_t edge = quads[index].x + quads[index].width;
    right = edge > right ? edge : right;
  }
  return right;
}

static void test_font_weights(void) {
  expect(text_font_weight("bold") == 700, "weight bold");
  expect(text_font_weight("normal") == 400, "weight normal");
  expect(text_font_weight("600") == 600, "weight 600");
  expect(text_font_weight("500") == 500, "weight 500");
  expect(text_font_weight("wat") == 400, "weight unknown falls back to 400");

  TextStyle heavy = body;
  heavy.weight = 900;
  TextStyle bold = body;
  bold.weight = 700;
  TextStyle light = body;
  light.weight = 100;
  float regularWidth = measure("Hamburgefonstiv", body, NAN, 0).width;
  expect(measure("Hamburgefonstiv", bold, NAN, 0).width > regularWidth, "bold face is wider than regular");
  expect(measure("Hamburgefonstiv", heavy, NAN, 0).width == measure("Hamburgefonstiv", bold, NAN, 0).width, "900 maps to the bold face");
  expect(measure("Hamburgefonstiv", light, NAN, 0).width == regularWidth, "100 maps to the regular face");

  TextStyle unknownFamily = body;
  unknownFamily.family = "Comic Sans";
  expect(measure("Hamburgefonstiv", unknownFamily, NAN, 0).width == regularWidth, "unknown family falls back to the first family");

  TextStyle mono = body;
  mono.family = "JetBrains Mono";
  expect(measure("iiii", mono, NAN, 0).width == measure("MMMM", mono, NAN, 0).width, "monospace advances are equal");
}

static void test_single_line(void) {
  TextSize size = measure("Hello Xbox", body, NAN, 0);
  expect(size.lineCount == 1, "single line count");
  expect(size.width > 60 && size.width < 100, "single line width is plausible");
  expect(size.height == 20, "Inter 16 natural line height is 20");

  TextStyle tall = body;
  tall.lineHeight = 28;
  expect(measure("Hello Xbox", tall, NAN, 0).height == 28, "explicit line height");
  expect(measure("", body, NAN, 0).height == 0, "empty text has no height");

  TextStyle spaced = body;
  spaced.letterSpacing = 2;
  expect(measure("Hello", spaced, NAN, 0).width > measure("Hello", body, NAN, 0).width + 8, "letter spacing widens the line");
  expect(measure("AV", body, NAN, 0).width < measure("A", body, NAN, 0).width + measure("V", body, NAN, 0).width, "AV is kerned");
}

static void test_wrapping(void) {
  TextSize wrapped = measure(paragraph, body, 300, 0);
  expect(wrapped.lineCount > 4, "paragraph wraps");
  expect(wrapped.width <= 300, "wrapped lines fit the max width");
  expect(wrapped.height == (float)wrapped.lineCount * 20, "wrapped height is line count times line height");

  TextLayout laidOut = layout(paragraph, body, wrapped.width, 0);
  expect(laidOut.size.lineCount == wrapped.lineCount, "layout at the measured width keeps the same lines");
  expect(quads_left(laidOut.quadCount) >= -1, "glyphs start inside the box");
  expect(quads_right(laidOut.quadCount) <= 301, "glyphs end inside the box");

  expect(measure("one\ntwo\nthree", body, NAN, 0).lineCount == 3, "newlines break lines");
  expect(measure("one\n\nthree", body, NAN, 0).height == 60, "empty lines keep their height");

  TextSize longWord = measure("Donaudampfschifffahrtsgesellschaftskapitaen", body, 100, 0);
  expect(longWord.lineCount > 2, "long word breaks");
  expect(longWord.width <= 100, "long word pieces fit");

  expect(measure("a   b", body, 12, 0).lineCount == 2, "spaces at a break are dropped");
  expect(measure("well-known", body, 60, 0).lineCount == 2, "hyphen is a break opportunity");
  expect(measure("Label: ", body, NAN, 0).width > measure("Label:", body, NAN, 0).width, "trailing space of the last line has width");
  expect(measure("one two three four five six", body, 60, 0).width <= 60, "trailing spaces at a wrap have no width");
  expect(measure("x -5", body, 18, 0).lineCount == 2, "minus sign stays with its number");
}

static void test_truncation(void) {
  TextLayout full = layout(paragraph, body, 300, 0);
  TextLayout truncated = layout(paragraph, body, 300, 2);
  expect(truncated.size.lineCount == 2, "numberOfLines limits lines");
  expect(truncated.size.isTruncated, "truncated flag");
  expect(!full.size.isTruncated, "untruncated flag");
  expect(truncated.size.width <= 300, "ellipsis fits the max width");
  expect(truncated.quadCount < full.quadCount, "truncated text has fewer quads");
  expect(truncated.size.height == 40, "truncated height");

  TextSize fits = measure("short", body, 300, 2);
  expect(!fits.isTruncated && fits.lineCount == 1, "short text is not truncated");
  expect(measure("one\ntwo\nthree", body, NAN, 2).isTruncated, "hard breaks truncate too");
  expect(!measure("one\ntwo\n", body, NAN, 2).isTruncated, "trailing newline does not truncate");
}

static void test_alignment(void) {
  TextStyle centered = body;
  centered.textAlign = TextAlignCenter;
  TextStyle right = body;
  right.textAlign = TextAlignRight;
  float width = measure("Aligned", body, NAN, 0).width;

  TextLayout leftLayout = layout("Aligned", body, 400, 0);
  expect(quads_left(leftLayout.quadCount) <= 2, "left aligned starts at the left edge");
  TextLayout centerLayout = layout("Aligned", centered, 400, 0);
  float middle = (float)(quads_left(centerLayout.quadCount) + quads_right(centerLayout.quadCount)) / 2;
  expect(fabsf(middle - 200) <= 2, "centered text is centered");
  TextLayout rightLayout = layout("Aligned", right, 400, 0);
  expect(quads_right(rightLayout.quadCount) >= 398 && quads_right(rightLayout.quadCount) <= 401, "right aligned ends at the right edge");
  expect(quads_left(rightLayout.quadCount) >= 400 - (int32_t)width - 2, "right aligned keeps its width");
}

static void test_utf8(void) {
  expect(layout("caf\xC3\xA9", body, NAN, 0).quadCount == 4, "two byte sequence is one glyph");
  expect(layout("\xE2\x80\x9Cq\xE2\x80\x9D", body, NAN, 0).quadCount == 3, "three byte sequences");
  expect(layout("\xFF\xFE", body, NAN, 0).quadCount == 2, "invalid bytes draw replacement glyphs");
  expect(layout("\xF0\x9F\x98\x80", body, NAN, 0).quadCount == 1, "missing codepoint draws the fallback glyph");
  expect(layout("a\xE2\x80\x8B" "b", body, NAN, 0).quadCount == 2, "zero width space is invisible");
  expect(measure("a\xE2\x80\x8B" "b", body, 12, 0).lineCount == 2, "zero width space allows a break");

  TextStyle mono = body;
  mono.family = "JetBrains Mono";
  expect(layout("\xE2\x86\x92", body, NAN, 0).quadCount == 1, "arrow renders");
  expect(measure("\xE2\x94\x80", body, NAN, 0).width == measure("\xE2\x94\x80", mono, NAN, 0).width, "glyph missing in Inter falls back to another font");
}

static void test_runs(void) {
  TextStyle bold = body;
  bold.weight = 700;
  TextStyle large = body;
  large.size = 32;
  TextRun mixed[] = {run_of("Hello ", body), run_of("bold", bold), run_of(" world", body)};
  float parts = measure("Hello ", body, NAN, 0).width + measure("bold", bold, NAN, 0).width + measure(" world", body, NAN, 0).width;
  TextSize size = text_measure(mixed, 3, NAN, 0);
  expect(size.lineCount == 1, "runs share a line");
  expect(fabsf(size.width - parts) <= 3, "run widths add up");

  TextRun sized[] = {run_of("small ", body), run_of("LARGE", large)};
  expect(text_measure(sized, 2, NAN, 0).height == measure("LARGE", large, NAN, 0).height, "line height follows the largest run");

  TextRun colored[] = {run_of("a", body), run_of("b", bold)};
  colored[1].style.color = 0xFF0000FF;
  TextLayout laidOut = text_layout(colored, 2, NAN, 0, quads, QUAD_CAPACITY);
  expect(laidOut.quadCount == 2 && quads[0].color == 0xE6E8EBFF && quads[1].color == 0xFF0000FF, "quads carry their run color");
}

static void test_atlas(void) {
  TextAtlasRect rect;
  TextStyle unusual = body;
  unusual.size = 23;
  text_atlas_take_dirty_rect(&rect);
  TextLayout first = layout("Dirty rect", unusual, NAN, 0);
  expect(text_atlas_take_dirty_rect(&rect), "new glyphs mark the atlas dirty");
  expect(rect.width > 0 && rect.height > 0 && rect.x + rect.width <= ATLAS_SIZE && rect.y + rect.height <= ATLAS_SIZE, "dirty rect is inside the atlas");
  expect(!text_atlas_take_dirty_rect(&rect), "dirty rect is taken once");
  TextQuad firstQuad = quads[0];
  TextLayout second = layout("Dirty rect", unusual, NAN, 0);
  expect(!text_atlas_take_dirty_rect(&rect), "cached glyphs do not touch the atlas");
  expect(second.quadCount == first.quadCount && quads[0].atlasX == firstQuad.atlasX && quads[0].atlasY == firstQuad.atlasY, "cached glyphs keep their atlas position");

  TextLayout counted = text_layout(&(TextRun){"count", 5, body}, 1, NAN, 0, quads, 2);
  expect(counted.quadCount == 5, "quad count reports what the text needs beyond the capacity");

  uint32_t generation = text_atlas_generation();
  text_init(smallAtlas, 48, 48, 48);
  expect(text_atlas_generation() == generation + 1, "init starts a new generation");
  TextStyle huge = body;
  huge.size = 40;
  TextLayout overflowing = layout("ABCDEFGH", huge, NAN, 0);
  expect(overflowing.quadCount > 0, "overflowing atlas still lays out");
  expect(text_atlas_generation() > generation + 1, "full atlas starts a new generation");
  generation = text_atlas_generation();
  huge.size = 300;
  expect(layout("W", huge, NAN, 0).quadCount == 0, "glyph larger than the atlas is skipped");
  expect(text_atlas_generation() == generation, "glyph larger than the atlas keeps the generation");
  text_init(atlas, ATLAS_SIZE, ATLAS_SIZE, ATLAS_SIZE);
}

static void fill(int32_t x, int32_t y, int32_t width, int32_t height, uint32_t color) {
  for (int32_t row = y; row < y + height; row++) {
    for (int32_t column = x; column < x + width; column++) {
      if (row < 0 || row >= CANVAS_HEIGHT || column < 0 || column >= CANVAS_WIDTH) continue;
      uint8_t* pixel = canvas + (row * CANVAS_WIDTH + column) * 3;
      pixel[0] = (uint8_t)(color >> 24);
      pixel[1] = (uint8_t)(color >> 16);
      pixel[2] = (uint8_t)(color >> 8);
    }
  }
}

static void blend_quad(const TextQuad* quad, int32_t originX, int32_t originY) {
  for (int32_t row = 0; row < quad->height; row++) {
    for (int32_t column = 0; column < quad->width; column++) {
      int32_t x = originX + quad->x + column;
      int32_t y = originY + quad->y + row;
      if (x < 0 || x >= CANVAS_WIDTH || y < 0 || y >= CANVAS_HEIGHT) continue;
      uint32_t alpha = atlas[(quad->atlasY + row) * ATLAS_SIZE + quad->atlasX + column];
      uint8_t* pixel = canvas + (y * CANVAS_WIDTH + x) * 3;
      for (uint32_t channel = 0; channel < 3; channel++) {
        uint32_t source = (quad->color >> (24 - channel * 8)) & 0xFF;
        pixel[channel] = (uint8_t)((source * alpha + pixel[channel] * (255 - alpha) + 127) / 255);
      }
    }
  }
}

static int32_t draw(const TextRun* runs, uint32_t runCount, int32_t x, int32_t y, float width, uint32_t numberOfLines) {
  TextLayout laidOut = text_layout(runs, runCount, width, numberOfLines, quads, QUAD_CAPACITY);
  fill(x, y, (int32_t)(isnan(width) ? laidOut.size.width : width), (int32_t)laidOut.size.height, 0x1C2128FF);
  for (uint32_t index = 0; index < laidOut.quadCount && index < QUAD_CAPACITY; index++) blend_quad(&quads[index], x, y);
  return y + (int32_t)laidOut.size.height + 12;
}

static void write_image(const char* path, const uint8_t* pixels, uint32_t width, uint32_t height, uint32_t channels) {
  FILE* file = fopen(path, "wb");
  if (!file) {
    printf("cannot write %s\n", path);
    exit(2);
  }
  fprintf(file, "P%d\n%u %u\n255\n", channels == 3 ? 6 : 5, width, height);
  fwrite(pixels, 1, (size_t)width * height * channels, file);
  fclose(file);
}

static void render_sample(const char* outputDirectory) {
  TextStyle title = {.family = "Inter", .weight = 700, .size = 34, .color = 0xFFFFFFFF, .letterSpacing = -0.5f};
  TextStyle subtitle = {.family = "Inter", .weight = 600, .size = 20, .color = 0x9FEF00FF};
  TextStyle relaxed = body;
  relaxed.lineHeight = 24;
  TextStyle small = {.family = "Inter", .weight = 500, .size = 12, .color = 0x9AA4B2FF};
  TextStyle mono = {.family = "JetBrains Mono", .weight = 400, .size = 14, .color = 0x7EE787FF};
  TextStyle centered = body;
  centered.textAlign = TextAlignCenter;
  TextStyle right = body;
  right.textAlign = TextAlignRight;
  TextStyle bold = relaxed;
  bold.weight = 700;
  bold.color = 0xFFFFFFFF;
  TextStyle accent = relaxed;
  accent.color = 0x58A6FFFF;
  TextStyle inlineCode = relaxed;
  inlineCode.family = "JetBrains Mono";
  inlineCode.size = 14;
  inlineCode.color = 0xFFA657FF;

  fill(0, 0, CANVAS_WIDTH, CANVAS_HEIGHT, 0x0D1117FF);
  int32_t y = 20;
  y = draw(&(TextRun){"Typography on Xenon", 19, title}, 1, 24, y, NAN, 0);
  y = draw(&(TextRun){"Wrapped paragraph, 16 / 24", 26, subtitle}, 1, 24, y, NAN, 0);
  TextRun wrapped = run_of(paragraph, relaxed);
  y = draw(&wrapped, 1, 24, y, 620, 0);
  y = draw(&(TextRun){"Two lines, then an ellipsis", 27, subtitle}, 1, 24, y, NAN, 0);
  TextRun truncated = run_of(paragraph, body);
  y = draw(&truncated, 1, 24, y, 420, 2);
  TextRun spans[] = {
    run_of("Nested spans: ", relaxed),
    run_of("bold", bold),
    run_of(", ", relaxed),
    run_of("colored", accent),
    run_of(" and ", relaxed),
    run_of("inline.code()", inlineCode),
    run_of(" share one paragraph and wrap together across lines.", relaxed),
  };
  y = draw(spans, 7, 24, y, 380, 0);
  TextRun centeredRun = run_of("Centered line\nand a second one", centered);
  y = draw(&centeredRun, 1, 24, y, 300, 0);
  TextRun rightRun = run_of("Right aligned", right);
  y = draw(&rightRun, 1, 24, y, 300, 0);
  TextRun monoRun = run_of("const xex = await buildNative({ name: \"text\" }); // 0O 1lI", mono);
  y = draw(&monoRun, 1, 24, y, NAN, 0);
  TextRun smallRun = run_of("12px medium \xC2\xB7 fallback \xF0\x9F\x98\x80 \xC2\xB7 box drawing \xE2\x94\x8C\xE2\x94\x80\xE2\x94\x90 from the mono face", small);
  draw(&smallRun, 1, 24, y, NAN, 0);

  char path[1024];
  snprintf(path, sizeof(path), "%s/text-sample.ppm", outputDirectory);
  write_image(path, canvas, CANVAS_WIDTH, CANVAS_HEIGHT, 3);
  snprintf(path, sizeof(path), "%s/text-atlas.pgm", outputDirectory);
  write_image(path, atlas, ATLAS_SIZE, ATLAS_SIZE, 1);
}

int main(int argumentCount, char** arguments) {
  if (argumentCount != 3) {
    printf("usage: text-test <fonts directory> <output directory>\n");
    return 2;
  }
  const char* fonts = arguments[1];
  expect(text_init(atlas, ATLAS_SIZE, ATLAS_SIZE, ATLAS_SIZE), "init");
  expect(text_register_font("Inter", 400, false, read_file(fonts, "Inter-Regular.ttf")), "register Inter 400");
  expect(text_register_font("Inter", 500, false, read_file(fonts, "Inter-Medium.ttf")), "register Inter 500");
  expect(text_register_font("Inter", 600, false, read_file(fonts, "Inter-SemiBold.ttf")), "register Inter 600");
  expect(text_register_font("Inter", 700, false, read_file(fonts, "Inter-Bold.ttf")), "register Inter 700");
  expect(text_register_font("JetBrains Mono", 400, false, read_file(fonts, "JetBrainsMono-Regular.ttf")), "register JetBrains Mono");

  test_font_weights();
  test_single_line();
  test_wrapping();
  test_truncation();
  test_alignment();
  test_utf8();
  test_runs();
  test_atlas();
  render_sample(arguments[2]);

  printf("%d failed\n", failureCount);
  return failureCount == 0 ? 0 : 1;
}
