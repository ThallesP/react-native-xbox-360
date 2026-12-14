#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "ui-internal.h"

#define BATCH_VERTICES 24000
#define MAX_RUNS 128
#define MAX_SORTED_CHILDREN 512
#define MAX_BATCHES 64

typedef struct {
  float scaleX;
  float scaleY;
  float offsetX;
  float offsetY;
  float opacity;
  Rect clip;
} Transform;

typedef struct {
  const GpuTexture* texture;
  GpuVertex* vertices;
  uint32_t count;
} Batch;

static const GpuTexture* batchTexture;
static GpuVertex* batch;
static uint32_t batchCount;
static Batch pending[MAX_BATCHES];
static uint32_t pendingCount;

static void flush(void) {
  if (batch && batchCount && pendingCount < MAX_BATCHES) pending[pendingCount++] = (Batch){batchTexture, batch, batchCount};
  batch = 0;
  batchCount = 0;
}

static GpuVertex* reserve(const GpuTexture* texture, uint32_t count) {
  if (texture != batchTexture || !batch || batchCount + count > BATCH_VERTICES) {
    flush();
    batch = gpu_allocate_vertices(BATCH_VERTICES);
    batchTexture = texture;
  }
  if (!batch) return 0;
  GpuVertex* vertices = batch + batchCount;
  batchCount += count;
  return vertices;
}

static uint32_t premultiply(uint32_t rgba, float opacity) {
  float alpha = (rgba & 0xFF) * opacity;
  if (alpha <= 0) return 0;
  float factor = alpha / 255.0f;
  uint32_t red = (uint32_t)(((rgba >> 24) & 0xFF) * factor + 0.5f);
  uint32_t green = (uint32_t)(((rgba >> 16) & 0xFF) * factor + 0.5f);
  uint32_t blue = (uint32_t)(((rgba >> 8) & 0xFF) * factor + 0.5f);
  return (red << 24) | (green << 16) | (blue << 8) | (uint32_t)(alpha + 0.5f);
}

static Rect intersect(Rect a, Rect b) {
  float left = fmaxf(a.x, b.x);
  float top = fmaxf(a.y, b.y);
  float right = fminf(a.x + a.width, b.x + b.width);
  float bottom = fminf(a.y + a.height, b.y + b.height);
  return (Rect){left, top, fmaxf(0, right - left), fmaxf(0, bottom - top)};
}

static void quad_uv(const GpuTexture* texture, Rect rect, float u0, float v0, float u1, float v1, uint32_t color, Rect clip) {
  if (!color || rect.width <= 0 || rect.height <= 0) return;
  Rect visible = intersect(rect, clip);
  if (visible.width <= 0 || visible.height <= 0) return;
  float du = (u1 - u0) / rect.width;
  float dv = (v1 - v0) / rect.height;
  float left = u0 + (visible.x - rect.x) * du;
  float top = v0 + (visible.y - rect.y) * dv;
  float right = left + visible.width * du;
  float bottom = top + visible.height * dv;
  GpuVertex* vertices = reserve(texture, 6);
  if (!vertices) return;
  float x0 = visible.x;
  float y0 = visible.y;
  float x1 = visible.x + visible.width;
  float y1 = visible.y + visible.height;
  vertices[0] = (GpuVertex){x0, y0, left, top, color};
  vertices[1] = (GpuVertex){x1, y0, right, top, color};
  vertices[2] = (GpuVertex){x0, y1, left, bottom, color};
  vertices[3] = (GpuVertex){x0, y1, left, bottom, color};
  vertices[4] = (GpuVertex){x1, y0, right, top, color};
  vertices[5] = (GpuVertex){x1, y1, right, bottom, color};
}

static void atlas_quad(Rect rect, TextAtlasRect atlas, bool flipX, bool flipY, uint32_t color, Rect clip) {
  float inverseWidth = 1.0f / ui.atlas.width;
  float inverseHeight = 1.0f / ui.atlas.height;
  float u0 = atlas.x * inverseWidth;
  float v0 = atlas.y * inverseHeight;
  float u1 = (atlas.x + atlas.width) * inverseWidth;
  float v1 = (atlas.y + atlas.height) * inverseHeight;
  quad_uv(&ui.atlas, rect, flipX ? u1 : u0, flipY ? v1 : v0, flipX ? u0 : u1, flipY ? v0 : v1, color, clip);
}

static void solid(Rect rect, uint32_t color, Rect clip) {
  TextAtlasRect white = shapes_white();
  float u = (white.x + 1.0f) / ui.atlas.width;
  float v = (white.y + 1.0f) / ui.atlas.height;
  quad_uv(&ui.atlas, rect, u, v, u, v, color, clip);
}

static Rect map_rect(const Transform* transform, float x, float y, float width, float height) {
  return (Rect){transform->offsetX + x * transform->scaleX, transform->offsetY + y * transform->scaleY, width * transform->scaleX, height * transform->scaleY};
}

static void rounded_fill(const Transform* transform, float width, float height, const float radii[4], uint32_t color) {
  float maxRadius = fminf(width, height) / 2;
  float tl = fminf(radii[0], maxRadius);
  float tr = fminf(radii[1], maxRadius);
  float br = fminf(radii[2], maxRadius);
  float bl = fminf(radii[3], maxRadius);
  float top = fmaxf(tl, tr);
  float bottom = fmaxf(bl, br);
  solid(map_rect(transform, 0, top, width, height - top - bottom), color, transform->clip);
  solid(map_rect(transform, tl, 0, width - tl - tr, top), color, transform->clip);
  solid(map_rect(transform, bl, height - bottom, width - bl - br, bottom), color, transform->clip);
  if (tl < top) solid(map_rect(transform, 0, tl, tl, top - tl), color, transform->clip);
  if (tr < top) solid(map_rect(transform, width - tr, tr, tr, top - tr), color, transform->clip);
  if (bl < bottom) solid(map_rect(transform, 0, height - bottom, bl, bottom - bl), color, transform->clip);
  if (br < bottom) solid(map_rect(transform, width - br, height - bottom, br, bottom - br), color, transform->clip);
  if (tl > 0) atlas_quad(map_rect(transform, 0, 0, tl, tl), shapes_corner(tl, 0), false, false, color, transform->clip);
  if (tr > 0) atlas_quad(map_rect(transform, width - tr, 0, tr, tr), shapes_corner(tr, 0), true, false, color, transform->clip);
  if (bl > 0) atlas_quad(map_rect(transform, 0, height - bl, bl, bl), shapes_corner(bl, 0), false, true, color, transform->clip);
  if (br > 0) atlas_quad(map_rect(transform, width - br, height - br, br, br), shapes_corner(br, 0), true, true, color, transform->clip);
}

static void rounded_border(const Transform* transform, float width, float height, const float radii[4], const float borders[4], const uint32_t colors[4]) {
  float maxRadius = fminf(width, height) / 2;
  float tl = fminf(radii[0], maxRadius);
  float tr = fminf(radii[1], maxRadius);
  float br = fminf(radii[2], maxRadius);
  float bl = fminf(radii[3], maxRadius);
  float top = borders[0];
  float right = borders[1];
  float bottom = borders[2];
  float left = borders[3];
  solid(map_rect(transform, tl, 0, width - tl - tr, top), colors[0], transform->clip);
  solid(map_rect(transform, width - right, tr, right, height - tr - br), colors[1], transform->clip);
  solid(map_rect(transform, bl, height - bottom, width - bl - br, bottom), colors[2], transform->clip);
  solid(map_rect(transform, 0, tl, left, height - tl - bl), colors[3], transform->clip);
  if (tl > 0) atlas_quad(map_rect(transform, 0, 0, tl, tl), shapes_corner(tl, fmaxf(top, left)), false, false, colors[0], transform->clip);
  if (tr > 0) atlas_quad(map_rect(transform, width - tr, 0, tr, tr), shapes_corner(tr, fmaxf(top, right)), true, false, colors[0], transform->clip);
  if (bl > 0) atlas_quad(map_rect(transform, 0, height - bl, bl, bl), shapes_corner(bl, fmaxf(bottom, left)), false, true, colors[2], transform->clip);
  if (br > 0) atlas_quad(map_rect(transform, width - br, height - br, br, br), shapes_corner(br, fmaxf(bottom, right)), true, true, colors[2], transform->clip);
}

static void draw_box(View* view, const Transform* transform) {
  float width = view->frame.width;
  float height = view->frame.height;
  float borders[4] = {
    YGNodeLayoutGetBorder(view->node, YGEdgeTop),
    YGNodeLayoutGetBorder(view->node, YGEdgeRight),
    YGNodeLayoutGetBorder(view->node, YGEdgeBottom),
    YGNodeLayoutGetBorder(view->node, YGEdgeLeft),
  };
  uint32_t colors[4];
  for (int side = 0; side < 4; side++) colors[side] = borders[side] > 0 ? premultiply(view->borderColors[side], transform->opacity) : 0;
  uint32_t background = premultiply(view->backgroundColor, transform->opacity);
  bool hasRadius = view->cornerRadii[0] > 0 || view->cornerRadii[1] > 0 || view->cornerRadii[2] > 0 || view->cornerRadii[3] > 0;
  bool hasBorder = colors[0] || colors[1] || colors[2] || colors[3];
  if (!hasRadius) {
    if (background) solid(map_rect(transform, 0, 0, width, height), background, transform->clip);
    if (!hasBorder) return;
    solid(map_rect(transform, 0, 0, width, borders[0]), colors[0], transform->clip);
    solid(map_rect(transform, width - borders[1], borders[0], borders[1], height - borders[0] - borders[2]), colors[1], transform->clip);
    solid(map_rect(transform, 0, height - borders[2], width, borders[2]), colors[2], transform->clip);
    solid(map_rect(transform, 0, borders[0], borders[3], height - borders[0] - borders[2]), colors[3], transform->clip);
    return;
  }
  if (background) rounded_fill(transform, width, height, view->cornerRadii, background);
  if (hasBorder) rounded_border(transform, width, height, view->cornerRadii, borders, colors);
}

static void content_origin(View* view, float* x, float* y) {
  *x = YGNodeLayoutGetBorder(view->node, YGEdgeLeft) + YGNodeLayoutGetPadding(view->node, YGEdgeLeft);
  *y = YGNodeLayoutGetBorder(view->node, YGEdgeTop) + YGNodeLayoutGetPadding(view->node, YGEdgeTop);
}

static float content_width(View* view) {
  return view->frame.width - YGNodeLayoutGetBorder(view->node, YGEdgeLeft) - YGNodeLayoutGetBorder(view->node, YGEdgeRight) -
         YGNodeLayoutGetPadding(view->node, YGEdgeLeft) - YGNodeLayoutGetPadding(view->node, YGEdgeRight);
}

static void layout_text_quads(View* view, const TextRun* runs, uint32_t runCount, float width, uint32_t numberOfLines) {
  uint32_t generation = text_atlas_generation();
  if (!view->isTextLayoutDirty && view->textLayoutWidth == width && view->textQuads && view->textAtlasGeneration == generation) return;
  view->textAtlasGeneration = generation;
  uint32_t capacity = 64;
  for (uint32_t index = 0; index < runCount; index++) capacity += runs[index].byteLength;
  free(view->textQuads);
  view->textQuads = malloc(capacity * sizeof(TextQuad));
  TextLayout layout = text_layout(runs, runCount, width, numberOfLines, view->textQuads, capacity);
  view->textQuadCount = layout.quadCount;
  view->textLayoutWidth = width;
  view->isTextLayoutDirty = false;
}

static void draw_text_quads(View* view, const Transform* transform) {
  float originX = 0;
  float originY = 0;
  content_origin(view, &originX, &originY);
  uint32_t offsetY = shapes_atlas_offset_y();
  for (uint32_t index = 0; index < view->textQuadCount; index++) {
    TextQuad* quad = &view->textQuads[index];
    TextAtlasRect atlas = {quad->atlasX, (uint16_t)(quad->atlasY + offsetY), quad->width, quad->height};
    Rect rect = map_rect(transform, originX + quad->x, originY + quad->y, quad->width, quad->height);
    atlas_quad(rect, atlas, false, false, premultiply(quad->color, transform->opacity), transform->clip);
  }
}

static void draw_text(View* view, const Transform* transform) {
  TextRun runs[MAX_RUNS];
  uint32_t runCount = text_runs_of(view, runs, MAX_RUNS);
  layout_text_quads(view, runs, runCount, content_width(view), view->numberOfLines);
  draw_text_quads(view, transform);
}

static void draw_text_input(View* view, const Transform* transform) {
  bool hasValue = view->value && view->value[0];
  const char* content = hasValue ? view->value : (view->placeholder ? view->placeholder : "");
  char masked[256];
  if (hasValue && view->isSecure) {
    size_t length = strlen(content);
    if (length > sizeof(masked) - 1) length = sizeof(masked) - 1;
    memset(masked, '*', length);
    masked[length] = 0;
    content = masked;
  }
  TextRun run = {content, (uint32_t)strlen(content), text_style_of(view)};
  if (!hasValue) run.style.color = view->placeholderColor;
  layout_text_quads(view, &run, 1, content_width(view), view->isMultiline ? 0 : 1);
  draw_text_quads(view, transform);
}

static void draw_image(View* view, const Transform* transform) {
  const GpuTexture* image = view->source ? images_find(view->source) : 0;
  if (!image) return;
  float width = view->frame.width;
  float height = view->frame.height;
  float x = 0;
  float y = 0;
  float drawWidth = width;
  float drawHeight = height;
  float imageAspect = (float)image->width / image->height;
  if (view->resizeMode == 1) {
    drawWidth = fminf(width, height * imageAspect);
    drawHeight = drawWidth / imageAspect;
    x = (width - drawWidth) / 2;
    y = (height - drawHeight) / 2;
  }
  uint32_t color = view->tintColor ? premultiply(view->tintColor, transform->opacity) : premultiply(0xFFFFFFFF, transform->opacity);
  Rect clip = intersect(transform->clip, map_rect(transform, 0, 0, width, height));
  quad_uv(image, map_rect(transform, x, y, drawWidth, drawHeight), 0, 0, 1, 1, color, clip);
}

static void draw_spinner(View* view, const Transform* transform) {
  float size = fminf(view->frame.width, view->frame.height);
  float dot = size / 6.5f;
  float radius = size / 2 - dot / 2;
  uint32_t color = view->text.setMask & TEXT_STYLE_HAS_COLOR ? view->text.color : 0x999999FF;
  float phase = (float)fmod(ui.nowMs / 900.0, 1.0) * 8;
  for (int index = 0; index < 8; index++) {
    float angle = index * 0.785398f;
    float age = fmodf(phase - index + 8, 8);
    float alpha = 1.0f - age / 8.0f;
    float centerX = view->frame.width / 2 + sinf(angle) * radius;
    float centerY = view->frame.height / 2 - cosf(angle) * radius;
    float radii[4] = {dot / 2, dot / 2, dot / 2, dot / 2};
    Transform dotTransform = *transform;
    dotTransform.offsetX += (centerX - dot / 2) * transform->scaleX;
    dotTransform.offsetY += (centerY - dot / 2) * transform->scaleY;
    rounded_fill(&dotTransform, dot, dot, radii, premultiply(color, transform->opacity * (0.25f + 0.75f * alpha)));
  }
}

static void draw_scroll_indicator(View* view, const Transform* transform) {
  if (!view->childCount || !view->children[0]->node) return;
  View* content = view->children[0];
  float viewport = view->isHorizontal ? view->frame.width : view->frame.height;
  float extent = view->isHorizontal ? content->frame.width : content->frame.height;
  if (extent <= viewport + 1) return;
  float offset = view->isHorizontal ? view->scrollX : view->scrollY;
  float sinceScroll = (float)(ui.nowMs - view->lastScrolledAtMs);
  float visibility = sinceScroll < 600 ? 1.0f : fmaxf(0, 1.0f - (sinceScroll - 600) / 300);
  if (visibility <= 0) return;
  if (visibility < 1) ui.hasAnimations = true;
  float length = fmaxf(24, viewport * viewport / extent);
  float position = (viewport - length) * offset / (extent - viewport);
  float radii[4] = {2, 2, 2, 2};
  Transform bar = *transform;
  if (view->isHorizontal) {
    bar.offsetX += position * transform->scaleX;
    bar.offsetY += (view->frame.height - 6) * transform->scaleY;
    rounded_fill(&bar, length, 4, radii, premultiply(0xFFFFFF40, transform->opacity * visibility));
    return;
  }
  bar.offsetX += (view->frame.width - 6) * transform->scaleX;
  bar.offsetY += position * transform->scaleY;
  rounded_fill(&bar, 4, length, radii, premultiply(0xFFFFFF40, transform->opacity * visibility));
}

static Transform compose(const Transform* parent, View* view) {
  Transform transform = *parent;
  float width = view->frame.width;
  float height = view->frame.height;
  transform.scaleX = parent->scaleX * view->scaleX;
  transform.scaleY = parent->scaleY * view->scaleY;
  transform.offsetX = parent->offsetX + parent->scaleX * (view->frame.x + width / 2 + view->translateX - view->scaleX * width / 2);
  transform.offsetY = parent->offsetY + parent->scaleY * (view->frame.y + height / 2 + view->translateY - view->scaleY * height / 2);
  transform.opacity = parent->opacity * view->opacity;
  return transform;
}

static int compare_z_index(const void* first, const void* second) {
  const View* a = *(View* const*)first;
  const View* b = *(View* const*)second;
  return (a->zIndex > b->zIndex) - (a->zIndex < b->zIndex);
}

static void draw_view(View* view, const Transform* parent);

static void draw_children(View* view, const Transform* transform) {
  bool hasZIndex = false;
  for (uint32_t index = 0; index < view->childCount; index++) hasZIndex |= view->children[index]->zIndex != 0;
  if (!hasZIndex || view->childCount > MAX_SORTED_CHILDREN) {
    for (uint32_t index = 0; index < view->childCount; index++) draw_view(view->children[index], transform);
    return;
  }
  View* sorted[MAX_SORTED_CHILDREN];
  memcpy(sorted, view->children, view->childCount * sizeof(View*));
  for (uint32_t index = 1; index < view->childCount; index++) {
    View* current = sorted[index];
    uint32_t position = index;
    while (position > 0 && compare_z_index(&sorted[position - 1], &current) > 0) {
      sorted[position] = sorted[position - 1];
      position--;
    }
    sorted[position] = current;
  }
  for (uint32_t index = 0; index < view->childCount; index++) draw_view(sorted[index], transform);
}

static void draw_view(View* view, const Transform* parent) {
  if (view->isHidden || !view->node) return;
  Transform transform = compose(parent, view);
  if (transform.opacity <= 0.004f) return;
  Rect bounds = map_rect(&transform, 0, 0, view->frame.width, view->frame.height);
  Rect visible = intersect(bounds, transform.clip);
  if (view->isOverflowHidden && (visible.width <= 0 || visible.height <= 0)) return;

  draw_box(view, &transform);
  if (view->type == VIEW_TEXT) draw_text(view, &transform);
  if (view->type == VIEW_TEXT_INPUT) draw_text_input(view, &transform);
  if (view->type == VIEW_IMAGE) draw_image(view, &transform);
  if (view->type == VIEW_ACTIVITY_INDICATOR) draw_spinner(view, &transform);

  Transform children = transform;
  if (view->isOverflowHidden) children.clip = visible;
  children.offsetX -= view->scrollX * transform.scaleX;
  children.offsetY -= view->scrollY * transform.scaleY;
  draw_children(view, &children);
  if (view->type == VIEW_SCROLL_VIEW) draw_scroll_indicator(view, &transform);
}

#define SAFE_X 32
#define SAFE_Y 18

static char overlayText[128];

void ui_set_overlay(const char* text) {
  if (strcmp(overlayText, text) == 0) return;
  strncpy(overlayText, text, sizeof(overlayText) - 1);
  ui.isRenderDirty = true;
}

static void draw_overlay(void) {
  if (!overlayText[0]) return;
  TextStyle style = {"JetBrains Mono", 400, false, 11.0f, 0.0f, 0.0f, TextAlignLeft, 0xD4D4D8FF};
  TextRun run = {overlayText, (uint32_t)strlen(overlayText), style};
  TextQuad quads[128];
  TextLayout layout = text_layout(&run, 1, 600, 1, quads, 128);
  float width = ceilf(layout.size.width) + 16;
  float height = ceilf(layout.size.height) + 8;
  Transform transform = {1, 1, GPU_WIDTH - width - SAFE_X, GPU_HEIGHT - height - SAFE_Y, 1, {0, 0, GPU_WIDTH, GPU_HEIGHT}};
  float radii[4] = {6, 6, 6, 6};
  rounded_fill(&transform, width, height, radii, premultiply(0x000000C0, 1));
  uint32_t offsetY = shapes_atlas_offset_y();
  for (uint32_t index = 0; index < layout.quadCount; index++) {
    TextQuad* quad = &quads[index];
    TextAtlasRect atlas = {quad->atlasX, (uint16_t)(quad->atlasY + offsetY), quad->width, quad->height};
    atlas_quad(map_rect(&transform, 8 + quad->x, 4 + quad->y, quad->width, quad->height), atlas, false, false, premultiply(quad->color, 1), transform.clip);
  }
}

void render_frame(void) {
  Transform root = {1, 1, 0, 0, 1, {0, 0, GPU_WIDTH, GPU_HEIGHT}};
  root.offsetX = -ui.root->frame.x;
  root.offsetY = -ui.root->frame.y;
  pendingCount = 0;
  draw_view(ui.root, &root);
  draw_overlay();
  flush();
  TextAtlasRect dirty;
  if (text_atlas_take_dirty_rect(&dirty)) gpu_texture_changed(&ui.atlas);
  for (uint32_t index = 0; index < pendingCount; index++) gpu_draw_triangles(pending[index].texture, pending[index].vertices, pending[index].count);
}
