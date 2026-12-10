#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Yoga.h"
#include "text.h"

#define ATLAS_SIZE 512

typedef struct {
  const char* utf8;
  TextStyle style;
  uint32_t numberOfLines;
  uint32_t measureCount;
} Paragraph;

static uint8_t atlas[ATLAS_SIZE * ATLAS_SIZE];
static int failureCount;

static void expect(bool condition, const char* name) {
  if (condition) return;
  failureCount++;
  printf("FAIL %s\n", name);
}

static void expect_frame(YGNodeRef node, float left, float top, float width, float height, const char* name) {
  float actual[] = {YGNodeLayoutGetLeft(node), YGNodeLayoutGetTop(node), YGNodeLayoutGetWidth(node), YGNodeLayoutGetHeight(node)};
  float expected[] = {left, top, width, height};
  if (memcmp(actual, expected, sizeof(actual)) == 0) return;
  failureCount++;
  printf("FAIL %s: got (%g, %g, %g, %g), expected (%g, %g, %g, %g)\n", name, actual[0], actual[1], actual[2], actual[3], left, top, width, height);
}

static YGNodeRef view(YGNodeRef parent) {
  YGNodeRef node = YGNodeNew();
  if (parent) YGNodeInsertChild(parent, node, YGNodeGetChildCount(parent));
  return node;
}

static YGNodeRef box(YGNodeRef parent, float width, float height) {
  YGNodeRef node = view(parent);
  YGNodeStyleSetWidth(node, width);
  YGNodeStyleSetHeight(node, height);
  return node;
}

static YGNodeRef row(YGNodeRef parent) {
  YGNodeRef node = view(parent);
  YGNodeStyleSetFlexDirection(node, YGFlexDirectionRow);
  return node;
}

static YGSize measure_paragraph(YGNodeRef node, float width, YGMeasureMode widthMode, float height, YGMeasureMode heightMode) {
  Paragraph* paragraph = YGNodeGetContext(node);
  paragraph->measureCount++;
  TextRun run = {paragraph->utf8, (uint32_t)strlen(paragraph->utf8), paragraph->style};
  TextSize size = text_measure(&run, 1, widthMode == YGMeasureModeUndefined ? NAN : width, paragraph->numberOfLines);
  return (YGSize){size.width, size.height};
}

static YGNodeRef text(YGNodeRef parent, Paragraph* paragraph) {
  YGNodeRef node = view(parent);
  YGNodeSetContext(node, paragraph);
  YGNodeSetMeasureFunc(node, measure_paragraph);
  YGNodeSetNodeType(node, YGNodeTypeText);
  return node;
}

static void layout_screen(YGNodeRef root) {
  YGNodeCalculateLayout(root, 1280, 720, YGDirectionLTR);
}

static void test_row_with_flex_children(void) {
  YGNodeRef root = row(NULL);
  YGNodeRef sidebar = view(root);
  YGNodeStyleSetWidth(sidebar, 240);
  YGNodeRef first = view(root);
  YGNodeStyleSetFlex(first, 1);
  YGNodeRef second = view(root);
  YGNodeStyleSetFlex(second, 3);
  layout_screen(root);
  expect_frame(root, 0, 0, 1280, 720, "row root");
  expect_frame(sidebar, 0, 0, 240, 720, "fixed sidebar stretches on the cross axis");
  expect_frame(first, 240, 0, 260, 720, "flex 1 takes a quarter of the rest");
  expect_frame(second, 500, 0, 780, 720, "flex 3 takes three quarters of the rest");
  YGNodeFreeRecursive(root);
}

static void test_column_defaults(void) {
  YGNodeRef root = view(NULL);
  YGNodeStyleSetPadding(root, YGEdgeAll, 16);
  YGNodeStyleSetPadding(root, YGEdgeTop, 40);
  YGNodeRef header = view(root);
  YGNodeStyleSetHeight(header, 64);
  YGNodeStyleSetMargin(header, YGEdgeBottom, 8);
  YGNodeRef body = view(root);
  YGNodeStyleSetFlexGrow(body, 1);
  YGNodeStyleSetBorder(body, YGEdgeAll, 2);
  YGNodeRef inner = view(body);
  YGNodeStyleSetFlex(inner, 1);
  YGNodeStyleSetMargin(inner, YGEdgeHorizontal, 10);
  layout_screen(root);
  expect_frame(header, 16, 40, 1248, 64, "header is inset by padding");
  expect_frame(body, 16, 112, 1248, 592, "flexGrow fills the column after margins");
  expect_frame(inner, 12, 2, 1224, 588, "child sits inside border and horizontal margin");
  expect(YGNodeLayoutGetBorder(body, YGEdgeLeft) == 2 && YGNodeLayoutGetPadding(root, YGEdgeTop) == 40, "computed border and padding are readable");
  YGNodeFreeRecursive(root);
}

static void test_centered_content(void) {
  YGNodeRef root = view(NULL);
  YGNodeStyleSetJustifyContent(root, YGJustifyCenter);
  YGNodeStyleSetAlignItems(root, YGAlignCenter);
  YGNodeRef card = box(root, 400, 200);
  YGNodeRef pinned = box(root, 100, 50);
  YGNodeStyleSetAlignSelf(pinned, YGAlignFlexEnd);
  layout_screen(root);
  expect_frame(card, 440, 235, 400, 200, "card is centered on both axes");
  expect_frame(pinned, 1180, 435, 100, 50, "alignSelf overrides alignItems");
  YGNodeFreeRecursive(root);
}

static void test_absolute_overlay(void) {
  YGNodeRef root = view(NULL);
  YGNodeStyleSetPadding(root, YGEdgeAll, 20);
  YGNodeRef content = view(root);
  YGNodeStyleSetFlex(content, 1);
  YGNodeRef overlay = view(root);
  YGNodeStyleSetPositionType(overlay, YGPositionTypeAbsolute);
  for (YGEdge edge = YGEdgeLeft; edge <= YGEdgeBottom; edge++) YGNodeStyleSetPosition(overlay, edge, 0);
  YGNodeRef toast = box(root, 300, 60);
  YGNodeStyleSetPositionType(toast, YGPositionTypeAbsolute);
  YGNodeStyleSetPosition(toast, YGEdgeRight, 24);
  YGNodeStyleSetPosition(toast, YGEdgeBottom, 32);
  YGNodeRef badge = view(content);
  YGNodeStyleSetPositionType(badge, YGPositionTypeAbsolute);
  YGNodeStyleSetPosition(badge, YGEdgeTop, 10);
  YGNodeStyleSetPositionPercent(badge, YGEdgeLeft, 50);
  YGNodeStyleSetWidthPercent(badge, 25);
  YGNodeStyleSetHeight(badge, 30);
  layout_screen(root);
  expect_frame(content, 20, 20, 1240, 680, "content ignores absolute siblings");
  expect_frame(overlay, 0, 0, 1280, 720, "overlay with all insets covers the parent");
  expect_frame(toast, 956, 628, 300, 60, "toast is anchored to right and bottom");
  expect_frame(badge, 620, 10, 310, 30, "percent inset and width resolve against the parent");
  YGNodeFreeRecursive(root);
}

static void test_wrap(void) {
  YGNodeRef root = row(NULL);
  YGNodeStyleSetFlexWrap(root, YGWrapWrap);
  YGNodeStyleSetWidth(root, 500);
  YGNodeRef tiles[5];
  for (int index = 0; index < 5; index++) tiles[index] = box(root, 200, 100);
  YGNodeCalculateLayout(root, YGUndefined, YGUndefined, YGDirectionLTR);
  expect_frame(root, 0, 0, 500, 300, "wrap container grows to three lines");
  expect_frame(tiles[1], 200, 0, 200, 100, "second tile stays on the first line");
  expect_frame(tiles[2], 0, 100, 200, 100, "third tile wraps");
  expect_frame(tiles[4], 0, 200, 200, 100, "fifth tile starts the third line");
  YGNodeFreeRecursive(root);
}

static void test_gap(void) {
  YGNodeRef root = row(NULL);
  YGNodeStyleSetWidth(root, 500);
  YGNodeStyleSetHeight(root, 100);
  YGNodeStyleSetGap(root, YGGutterAll, 20);
  YGNodeRef fixed = box(root, 100, 50);
  YGNodeRef first = view(root);
  YGNodeStyleSetFlex(first, 1);
  YGNodeRef second = view(root);
  YGNodeStyleSetFlex(second, 1);
  YGNodeCalculateLayout(root, YGUndefined, YGUndefined, YGDirectionLTR);
  expect_frame(fixed, 0, 0, 100, 50, "gap does not move the first child");
  expect_frame(first, 120, 0, 180, 100, "flex children share what the gaps leave");
  expect_frame(second, 320, 0, 180, 100, "gap separates flex children");
  YGNodeFreeRecursive(root);

  YGNodeRef column = view(NULL);
  YGNodeStyleSetGap(column, YGGutterRow, 12);
  YGNodeStyleSetGap(column, YGGutterColumn, 99);
  YGNodeStyleSetPadding(column, YGEdgeAll, 10);
  YGNodeStyleSetAlignItems(column, YGAlignFlexStart);
  YGNodeRef items[3];
  for (int index = 0; index < 3; index++) items[index] = box(column, 80, 40);
  YGNodeRef hidden = box(column, 80, 40);
  YGNodeStyleSetDisplay(hidden, YGDisplayNone);
  YGNodeRef floating = box(column, 10, 10);
  YGNodeStyleSetPositionType(floating, YGPositionTypeAbsolute);
  YGNodeCalculateLayout(column, YGUndefined, YGUndefined, YGDirectionLTR);
  expect_frame(column, 0, 0, 100, 164, "auto sized column counts gaps between children only");
  expect_frame(items[2], 10, 114, 80, 40, "rowGap spaces a column");
  YGNodeFreeRecursive(column);

  YGNodeRef grid = row(NULL);
  YGNodeStyleSetFlexWrap(grid, YGWrapWrap);
  YGNodeStyleSetWidth(grid, 320);
  YGNodeStyleSetGap(grid, YGGutterColumn, 10);
  YGNodeStyleSetGap(grid, YGGutterRow, 30);
  YGNodeRef cells[5];
  for (int index = 0; index < 5; index++) cells[index] = box(grid, 100, 50);
  YGNodeCalculateLayout(grid, YGUndefined, YGUndefined, YGDirectionLTR);
  expect_frame(grid, 0, 0, 320, 130, "wrapped grid height includes the row gap");
  expect_frame(cells[2], 220, 0, 100, 50, "three cells and two gaps fit one line exactly");
  expect_frame(cells[3], 0, 80, 100, 50, "next line starts after the row gap");
  expect_frame(cells[4], 110, 80, 100, 50, "column gap applies on every line");
  YGNodeFreeRecursive(grid);

  YGNodeRef spread = row(NULL);
  YGNodeStyleSetWidth(spread, 400);
  YGNodeStyleSetGap(spread, YGGutterAll, 10);
  YGNodeStyleSetJustifyContent(spread, YGJustifySpaceBetween);
  YGNodeRef left = box(spread, 50, 50);
  YGNodeRef middle = box(spread, 50, 50);
  YGNodeRef right = box(spread, 50, 50);
  YGNodeCalculateLayout(spread, YGUndefined, YGUndefined, YGDirectionLTR);
  expect_frame(left, 0, 0, 50, 50, "space-between keeps the first child at the start");
  expect_frame(middle, 175, 0, 50, 50, "space-between centers the middle child");
  expect_frame(right, 350, 0, 50, 50, "space-between keeps the last child at the end");
  YGNodeStyleSetJustifyContent(spread, YGJustifySpaceEvenly);
  YGNodeStyleSetGap(spread, YGGutterAll, 0);
  YGNodeCalculateLayout(spread, YGUndefined, YGUndefined, YGDirectionLTR);
  expect_frame(left, 63, 0, 50, 50, "space-evenly leaves equal space before the first child");
  expect_frame(right, 288, 0, 50, 50, "space-evenly leaves equal space after the last child");
  YGNodeFreeRecursive(spread);
}

static void test_scroll_content(void) {
  YGNodeRef root = view(NULL);
  YGNodeRef scroll = view(root);
  YGNodeStyleSetFlex(scroll, 1);
  YGNodeStyleSetOverflow(scroll, YGOverflowScroll);
  YGNodeRef content = view(scroll);
  YGNodeStyleSetGap(content, YGGutterAll, 10);
  for (int index = 0; index < 20; index++) {
    YGNodeRef item = view(content);
    YGNodeStyleSetHeight(item, 90);
  }
  layout_screen(root);
  expect_frame(scroll, 0, 0, 1280, 720, "scroll view keeps the viewport size");
  expect_frame(content, 0, 0, 1280, 1990, "scroll content is taller than its parent");
  expect_frame(YGNodeGetChild(content, 19), 0, 1900, 1280, 90, "last item sits below the viewport");
  YGNodeFreeRecursive(root);
}

static void test_sizes(void) {
  YGNodeRef root = row(NULL);
  YGNodeStyleSetAlignItems(root, YGAlignFlexStart);
  YGNodeRef half = view(root);
  YGNodeStyleSetWidthPercent(half, 50);
  YGNodeStyleSetHeightPercent(half, 25);
  YGNodeRef clamped = view(root);
  YGNodeStyleSetFlex(clamped, 1);
  YGNodeStyleSetMaxWidth(clamped, 300);
  YGNodeStyleSetMinHeight(clamped, 120);
  YGNodeRef poster = view(root);
  YGNodeStyleSetWidth(poster, 160);
  YGNodeStyleSetAspectRatio(poster, 2.0f / 3.0f);
  layout_screen(root);
  expect_frame(half, 0, 0, 640, 180, "percent width and height");
  expect_frame(clamped, 640, 0, 300, 120, "maxWidth caps flex growth and minHeight applies");
  expect_frame(poster, 940, 0, 160, 240, "aspectRatio derives the height");
  YGNodeFreeRecursive(root);

  YGNodeRef shrink = row(NULL);
  YGNodeStyleSetWidth(shrink, 300);
  YGNodeRef rigid = box(shrink, 200, 40);
  YGNodeRef flexible = box(shrink, 200, 40);
  YGNodeStyleSetFlexShrink(flexible, 1);
  YGNodeRef basis = view(shrink);
  YGNodeStyleSetFlexBasis(basis, 0);
  YGNodeCalculateLayout(shrink, YGUndefined, YGUndefined, YGDirectionLTR);
  expect_frame(rigid, 0, 0, 200, 40, "flexShrink defaults to zero");
  expect_frame(flexible, 200, 0, 100, 40, "flexShrink 1 absorbs the overflow");
  YGNodeFreeRecursive(shrink);
}

static void test_text_measure(void) {
  Paragraph title = {.utf8 = "Settings", .style = {.family = "Inter", .weight = 700, .size = 32}};
  Paragraph body = {
    .utf8 = "Flexbox positions this paragraph and the text engine reports how tall it gets once it wraps at the width the column gives it.",
    .style = {.family = "Inter", .weight = 400, .size = 16, .lineHeight = 24},
  };
  Paragraph clipped = body;
  clipped.numberOfLines = 2;
  Paragraph label = {.utf8 = "Label", .style = {.family = "Inter", .weight = 500, .size = 16}};
  float labelWidth = text_measure(&(TextRun){label.utf8, 5, label.style}, 1, NAN, 0).width;
  float unwrappedWidth = text_measure(&(TextRun){body.utf8, (uint32_t)strlen(body.utf8), body.style}, 1, NAN, 0).width;

  YGNodeRef root = view(NULL);
  YGNodeStyleSetWidth(root, 400);
  YGNodeStyleSetPadding(root, YGEdgeAll, 20);
  YGNodeRef titleNode = text(root, &title);
  YGNodeRef bodyNode = text(root, &body);
  YGNodeRef clippedNode = text(root, &clipped);
  YGNodeRef line = row(root);
  YGNodeStyleSetAlignItems(line, YGAlignCenter);
  YGNodeRef labelNode = text(line, &label);
  YGNodeRef fill = view(line);
  YGNodeStyleSetFlex(fill, 1);
  YGNodeStyleSetHeight(fill, 40);
  YGNodeCalculateLayout(root, YGUndefined, YGUndefined, YGDirectionLTR);

  float bodyLines = YGNodeLayoutGetHeight(bodyNode) / 24;
  expect(unwrappedWidth > 360, "paragraph is wider than the column when unwrapped");
  expect_frame(titleNode, 20, 20, 360, 39, "title stretches to the column and is one line tall");
  expect(YGNodeLayoutGetWidth(bodyNode) == 360 && bodyLines >= 3 && bodyLines == floorf(bodyLines), "paragraph wraps inside the column");
  expect(YGNodeLayoutGetTop(bodyNode) == 59, "paragraph follows the title");
  expect(YGNodeLayoutGetHeight(clippedNode) == 48, "numberOfLines caps the measured height");
  expect_frame(labelNode, 0, 10, labelWidth, 20, "text in a row is as wide as its content");
  expect_frame(fill, labelWidth, 0, 360 - labelWidth, 40, "flex sibling takes what the text leaves");
  expect(YGNodeLayoutGetHeight(root) == 20 + 39 + YGNodeLayoutGetHeight(bodyNode) + 48 + 40 + 20, "column height is the sum of its children");

  uint32_t measureCount = body.measureCount;
  YGNodeCalculateLayout(root, YGUndefined, YGUndefined, YGDirectionLTR);
  expect(body.measureCount == measureCount, "clean text is not measured again");
  body.utf8 = "Short now.";
  YGNodeMarkDirty(bodyNode);
  YGNodeCalculateLayout(root, YGUndefined, YGUndefined, YGDirectionLTR);
  expect(YGNodeLayoutGetHeight(bodyNode) == 24, "dirty text is measured again");
  YGNodeFreeRecursive(root);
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

int main(int argumentCount, char** arguments) {
  if (argumentCount != 2) {
    printf("usage: layout-test <fonts directory>\n");
    return 2;
  }
  text_init(atlas, ATLAS_SIZE, ATLAS_SIZE, ATLAS_SIZE);
  text_register_font("Inter", 400, false, read_file(arguments[1], "Inter-Regular.ttf"));
  text_register_font("Inter", 500, false, read_file(arguments[1], "Inter-Medium.ttf"));
  text_register_font("Inter", 700, false, read_file(arguments[1], "Inter-Bold.ttf"));

  test_row_with_flex_children();
  test_column_defaults();
  test_centered_content();
  test_absolute_overlay();
  test_wrap();
  test_gap();
  test_scroll_content();
  test_sizes();
  test_text_measure();

  expect(YGNodeGetInstanceCount() == 0, "every node is freed");
  printf("%d failed\n", failureCount);
  return failureCount == 0 ? 0 : 1;
}
