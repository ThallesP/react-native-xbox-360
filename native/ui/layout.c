#include <math.h>
#include <string.h>
#include "ui-internal.h"

#define MAX_RUNS 128
#define UNBOUNDED_WIDTH 100000.0f

static const TextAlign ALIGN_OF[] = {TextAlignLeft, TextAlignLeft, TextAlignCenter, TextAlignRight, TextAlignLeft};

static void merge_text_props(TextStyle* style, const TextProps* props) {
  if (props->setMask & TEXT_STYLE_HAS_COLOR) style->color = props->color;
  if (props->setMask & TEXT_STYLE_HAS_SIZE) style->size = props->size;
  if (props->setMask & TEXT_STYLE_HAS_WEIGHT) style->weight = props->weight;
  if (props->setMask & TEXT_STYLE_HAS_FAMILY) style->family = props->family;
  if (props->setMask & TEXT_STYLE_HAS_ITALIC) style->italic = props->italic;
  if (props->setMask & TEXT_STYLE_HAS_LINE_HEIGHT) style->lineHeight = props->lineHeight;
  if (props->setMask & TEXT_STYLE_HAS_LETTER_SPACING) style->letterSpacing = props->letterSpacing;
  if (props->setMask & TEXT_STYLE_HAS_ALIGN) style->textAlign = ALIGN_OF[props->align % 5];
}

TextStyle text_style_of(View* textView) {
  TextStyle style = {"Inter", 400, false, 14.0f, 0.0f, 0.0f, TextAlignLeft, 0x000000FF};
  merge_text_props(&style, &textView->text);
  return style;
}

static uint32_t collect_runs(View* view, TextStyle style, TextRun* runs, uint32_t count, uint32_t capacity) {
  for (uint32_t index = 0; index < view->childCount && count < capacity; index++) {
    View* child = view->children[index];
    if (child->type == VIEW_RAW_TEXT && child->rawText && child->rawText[0]) {
      runs[count++] = (TextRun){child->rawText, (uint32_t)strlen(child->rawText), style};
      continue;
    }
    if (child->type != VIEW_VIRTUAL_TEXT) continue;
    TextStyle childStyle = style;
    merge_text_props(&childStyle, &child->text);
    count = collect_runs(child, childStyle, runs, count, capacity);
  }
  return count;
}

uint32_t text_runs_of(View* textView, TextRun* runs, uint32_t capacity) {
  return collect_runs(textView, text_style_of(textView), runs, 0, capacity);
}

static float resolve_axis(float measured, float available, YGMeasureMode mode) {
  if (mode == YGMeasureModeExactly) return available;
  if (mode == YGMeasureModeAtMost) return fminf(measured, available);
  return measured;
}

YGSize layout_measure_text(YGNodeRef node, float width, YGMeasureMode widthMode, float height, YGMeasureMode heightMode) {
  View* view = YGNodeGetContext(node);
  TextRun runs[MAX_RUNS];
  uint32_t runCount = text_runs_of(view, runs, MAX_RUNS);
  float maxWidth = widthMode == YGMeasureModeUndefined ? UNBOUNDED_WIDTH : width;
  TextSize size = text_measure(runs, runCount, maxWidth, view->numberOfLines);
  return (YGSize){resolve_axis(ceilf(size.width), width, widthMode), resolve_axis(ceilf(size.height), height, heightMode)};
}

YGSize layout_measure_text_input(YGNodeRef node, float width, YGMeasureMode widthMode, float height, YGMeasureMode heightMode) {
  View* view = YGNodeGetContext(node);
  const char* content = view->value && view->value[0] ? view->value : (view->placeholder ? view->placeholder : " ");
  TextRun run = {content, (uint32_t)strlen(content), text_style_of(view)};
  float maxWidth = widthMode == YGMeasureModeUndefined ? UNBOUNDED_WIDTH : width;
  TextSize size = text_measure(&run, 1, maxWidth, view->isMultiline ? 0 : 1);
  return (YGSize){resolve_axis(ceilf(size.width), width, widthMode), resolve_axis(ceilf(size.height), height, heightMode)};
}

YGSize layout_measure_image(YGNodeRef node, float width, YGMeasureMode widthMode, float height, YGMeasureMode heightMode) {
  View* view = YGNodeGetContext(node);
  const GpuTexture* image = view->source ? images_find(view->source) : 0;
  float imageWidth = image ? (float)image->width : 0;
  float imageHeight = image ? (float)image->height : 0;
  return (YGSize){resolve_axis(imageWidth, width, widthMode), resolve_axis(imageHeight, height, heightMode)};
}

static bool rect_differs(Rect a, Rect b) {
  return a.x != b.x || a.y != b.y || a.width != b.width || a.height != b.height;
}

static void update_frames(View* view) {
  if (!view->node) return;
  view->frame = (Rect){
    YGNodeLayoutGetLeft(view->node),
    YGNodeLayoutGetTop(view->node),
    YGNodeLayoutGetWidth(view->node),
    YGNodeLayoutGetHeight(view->node),
  };
  if (events_wants(view, EVENT_LAYOUT) && rect_differs(view->frame, view->lastReportedFrame)) {
    view->lastReportedFrame = view->frame;
    float values[] = {view->frame.x, view->frame.y, view->frame.width, view->frame.height};
    events_push(view, EVENT_LAYOUT, values, 4, 0);
  }
  for (uint32_t index = 0; index < view->childCount; index++) update_frames(view->children[index]);
}

static void update_screen_rects(View* view, float originX, float originY) {
  if (!view->node) return;
  view->screen = (Rect){originX + view->frame.x + view->translateX, originY + view->frame.y + view->translateY, view->frame.width, view->frame.height};
  float childOriginX = view->screen.x - view->scrollX;
  float childOriginY = view->screen.y - view->scrollY;
  for (uint32_t index = 0; index < view->childCount; index++) update_screen_rects(view->children[index], childOriginX, childOriginY);
}

void layout_update(void) {
  if (!ui.root) return;
  if (ui.isLayoutDirty) {
    YGNodeCalculateLayout(ui.root->node, GPU_WIDTH, GPU_HEIGHT, YGDirectionLTR);
    update_frames(ui.root);
    ui.isLayoutDirty = false;
    ui.isRenderDirty = true;
  }
  update_screen_rects(ui.root, 0, 0);
}

void ui_measure(uint32_t tag, float out[6]) {
  View* view = view_lookup(tag);
  if (!view) {
    memset(out, 0, sizeof(float) * 6);
    return;
  }
  out[0] = view->frame.x;
  out[1] = view->frame.y;
  out[2] = view->frame.width;
  out[3] = view->frame.height;
  out[4] = view->screen.x;
  out[5] = view->screen.y;
}
