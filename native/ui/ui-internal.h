#pragma once

#include "../text/text.h"
#include "../vendor/yoga/Yoga.h"
#include "gpu.h"
#include "ui.h"

#define TEXT_STYLE_HAS_COLOR (1u << 0)
#define TEXT_STYLE_HAS_SIZE (1u << 1)
#define TEXT_STYLE_HAS_WEIGHT (1u << 2)
#define TEXT_STYLE_HAS_FAMILY (1u << 3)
#define TEXT_STYLE_HAS_ITALIC (1u << 4)
#define TEXT_STYLE_HAS_LINE_HEIGHT (1u << 5)
#define TEXT_STYLE_HAS_LETTER_SPACING (1u << 6)
#define TEXT_STYLE_HAS_ALIGN (1u << 7)
#define TEXT_STYLE_HAS_DECORATION (1u << 8)

typedef struct {
  uint32_t setMask;
  uint32_t color;
  float size;
  uint16_t weight;
  bool italic;
  char* family;
  float lineHeight;
  float letterSpacing;
  uint8_t align;
  uint8_t decoration;
} TextProps;

typedef struct {
  float x;
  float y;
  float width;
  float height;
} Rect;

struct View {
  uint32_t tag;
  ViewType type;
  View* parent;
  View** children;
  uint32_t childCount;
  uint32_t childCapacity;
  View* nextInBucket;
  YGNodeRef node;

  uint32_t backgroundColor;
  uint32_t borderColors[4];
  float borderWidths[4];
  float cornerRadii[4];
  float opacity;
  float translateX;
  float translateY;
  float scaleX;
  float scaleY;
  int32_t zIndex;
  bool isOverflowHidden;
  bool isHidden;
  uint8_t pointerEvents;

  TextProps text;
  uint32_t numberOfLines;
  char* rawText;

  bool isFocusable;
  bool hasPreferredFocus;
  bool isFocusScope;
  bool isFocused;
  bool isPressed;
  uint32_t eventMask;
  uint32_t nextFocus[4];

  bool isHorizontal;
  bool isScrollEnabled;
  float scrollX;
  float scrollY;
  float targetScrollX;
  float targetScrollY;
  double lastScrolledAtMs;

  char* source;
  uint32_t tintColor;
  uint8_t resizeMode;

  char* value;
  char* placeholder;
  uint32_t placeholderColor;
  uint32_t selectionColor;
  bool isMultiline;
  bool isEditable;
  bool isSecure;
  uint32_t maxLength;
  char* keyboardTitle;

  Rect frame;
  Rect screen;
  Rect lastReportedFrame;

  TextQuad* textQuads;
  uint32_t textQuadCount;
  float textLayoutWidth;
  uint32_t textAtlasGeneration;
  bool isTextLayoutDirty;
};

typedef struct {
  View* root;
  bool isLayoutDirty;
  bool isRenderDirty;
  bool hasAnimations;
  View* focused;
  View* preferredFocus;
  double nowMs;
  GpuTexture atlas;
} UiState;

extern UiState ui;

void view_tree_init(void);
View* view_lookup(uint32_t tag);
void view_destroy(View* view);
void view_apply_number(View* view, PropId prop, double value);
void view_apply_string(View* view, PropId prop, const char* value);
void view_reset(View* view, PropId prop);
View* view_text_root(View* view);
bool view_is_layout_node(const View* view);
void view_mark_text_dirty(View* view);

void layout_update(void);
YGSize layout_measure_text(YGNodeRef node, float width, YGMeasureMode widthMode, float height, YGMeasureMode heightMode);
YGSize layout_measure_image(YGNodeRef node, float width, YGMeasureMode widthMode, float height, YGMeasureMode heightMode);
YGSize layout_measure_text_input(YGNodeRef node, float width, YGMeasureMode widthMode, float height, YGMeasureMode heightMode);
uint32_t text_runs_of(View* textView, TextRun* runs, uint32_t capacity);
TextStyle text_style_of(View* textView);

void shapes_init(void);
TextAtlasRect shapes_corner(float radius, float borderWidth);
TextAtlasRect shapes_white(void);
uint32_t shapes_atlas_offset_y(void);

void render_frame(void);
const GpuTexture* images_find(const char* source);

void focus_frame(const UiGamepad* gamepad, float deltaMs);
void focus_set(View* view);
void focus_view_removed(View* view);
void scroll_frame(float deltaMs);
void scroll_reveal(View* view);
void keyboard_open(View* view, const char* title, const char* text);
void keyboard_frame(void);
bool keyboard_is_open(void);

void events_init(void);
void ui_locks_init(void);
void events_push(View* view, EventId event, const float* values, uint32_t valueCount, const char* text);
void events_push_input(InputButton button, bool isPressed);
bool events_wants(const View* view, EventId event);
