#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "ui-internal.h"

#define BUCKET_COUNT 4096
#define RADIUS_ALL 4

static View* buckets[BUCKET_COUNT];
static uint32_t liveViewCount;

uint32_t ui_view_count(void) {
  return liveViewCount;
}
static YGConfigRef config;

static const YGEdge EDGE_OF_SIDE[] = {YGEdgeAll, YGEdgeTop, YGEdgeRight, YGEdgeBottom, YGEdgeLeft, YGEdgeHorizontal, YGEdgeVertical};

void view_tree_init(void) {
  config = YGConfigNew();
  YGConfigSetPointScaleFactor(config, 1.0f);
}

View* view_lookup(uint32_t tag) {
  for (View* view = buckets[tag % BUCKET_COUNT]; view; view = view->nextInBucket) {
    if (view->tag == tag) return view;
  }
  return 0;
}

bool view_is_layout_node(const View* view) {
  return view->type != VIEW_RAW_TEXT && view->type != VIEW_VIRTUAL_TEXT;
}

static char* copy_string(const char* value) {
  if (!value) return 0;
  size_t length = strlen(value);
  char* copy = malloc(length + 1);
  memcpy(copy, value, length + 1);
  return copy;
}

static void replace_string(char** field, const char* value) {
  free(*field);
  *field = copy_string(value);
}

View* view_text_root(View* view) {
  View* textRoot = 0;
  for (View* current = view; current; current = current->parent) {
    if (current->type == VIEW_TEXT) textRoot = current;
    if (current->type != VIEW_TEXT && current->type != VIEW_VIRTUAL_TEXT && current->type != VIEW_RAW_TEXT) break;
  }
  return textRoot;
}

void view_mark_text_dirty(View* view) {
  View* textRoot = view_text_root(view);
  if (textRoot) {
    YGNodeMarkDirty(textRoot->node);
    textRoot->isTextLayoutDirty = true;
  }
  if (view->node && YGNodeGetMeasureFunc(view->node)) {
    YGNodeMarkDirty(view->node);
    view->isTextLayoutDirty = true;
  }
  ui.isLayoutDirty = true;
}

void ui_create(uint32_t tag, ViewType type) {
  View* view = calloc(1, sizeof(View));
  view->tag = tag;
  view->type = type;
  view->opacity = 1.0f;
  view->scaleX = 1.0f;
  view->scaleY = 1.0f;
  view->isScrollEnabled = true;
  view->isEditable = true;
  view->placeholderColor = 0x71717AFF;
  for (int corner = 0; corner <= RADIUS_ALL; corner++) view->cornerRadii[corner % 4] = 0;
  if (view_is_layout_node(view)) {
    view->node = YGNodeNewWithConfig(config);
    YGNodeSetContext(view->node, view);
  }
  if (type == VIEW_TEXT) {
    YGNodeSetMeasureFunc(view->node, layout_measure_text);
    YGNodeSetNodeType(view->node, YGNodeTypeText);
  }
  if (type == VIEW_IMAGE) YGNodeSetMeasureFunc(view->node, layout_measure_image);
  if (type == VIEW_TEXT_INPUT) YGNodeSetMeasureFunc(view->node, layout_measure_text_input);
  if (type == VIEW_SCROLL_VIEW) {
    YGNodeStyleSetOverflow(view->node, YGOverflowScroll);
    view->isOverflowHidden = true;
  }
  if (type == VIEW_ACTIVITY_INDICATOR) ui.hasAnimations = true;
  view->nextInBucket = buckets[tag % BUCKET_COUNT];
  buckets[tag % BUCKET_COUNT] = view;
  liveViewCount++;
}

static void unlink_bucket(View* view) {
  View** slot = &buckets[view->tag % BUCKET_COUNT];
  while (*slot && *slot != view) slot = &(*slot)->nextInBucket;
  if (*slot) *slot = view->nextInBucket;
}

void view_destroy(View* view) {
  for (uint32_t index = 0; index < view->childCount; index++) {
    view->children[index]->parent = 0;
    view_destroy(view->children[index]);
  }
  focus_view_removed(view);
  unlink_bucket(view);
  if (view->node) {
    YGNodeRemoveAllChildren(view->node);
    YGNodeFree(view->node);
  }
  free(view->children);
  free(view->textQuads);
  free(view->text.family);
  free(view->rawText);
  free(view->source);
  free(view->value);
  free(view->placeholder);
  free(view->keyboardTitle);
  free(view);
  liveViewCount--;
}

static uint32_t layout_index_of(View* parent, uint32_t childIndex) {
  uint32_t layoutIndex = 0;
  for (uint32_t index = 0; index < childIndex; index++) {
    if (parent->children[index]->node) layoutIndex++;
  }
  return layoutIndex;
}

static bool hosts_layout_children(const View* parent) {
  return parent->node && parent->type != VIEW_TEXT && parent->type != VIEW_TEXT_INPUT && parent->type != VIEW_IMAGE;
}

static void detach(View* child) {
  View* parent = child->parent;
  if (!parent) return;
  uint32_t index = 0;
  while (index < parent->childCount && parent->children[index] != child) index++;
  if (index == parent->childCount) return;
  memmove(parent->children + index, parent->children + index + 1, (parent->childCount - index - 1) * sizeof(View*));
  parent->childCount--;
  if (child->node && hosts_layout_children(parent)) YGNodeRemoveChild(parent->node, child->node);
  child->parent = 0;
  view_mark_text_dirty(parent);
}

void ui_insert(uint32_t parentTag, uint32_t childTag, uint32_t beforeTag) {
  View* parent = view_lookup(parentTag);
  View* child = view_lookup(childTag);
  if (!parent || !child) return;
  detach(child);
  uint32_t index = parent->childCount;
  for (uint32_t candidate = 0; beforeTag && candidate < parent->childCount; candidate++) {
    if (parent->children[candidate]->tag == beforeTag) index = candidate;
  }
  if (parent->childCount == parent->childCapacity) {
    parent->childCapacity = parent->childCapacity ? parent->childCapacity * 2 : 4;
    parent->children = realloc(parent->children, parent->childCapacity * sizeof(View*));
  }
  memmove(parent->children + index + 1, parent->children + index, (parent->childCount - index) * sizeof(View*));
  parent->children[index] = child;
  parent->childCount++;
  child->parent = parent;
  if (child->node && hosts_layout_children(parent)) YGNodeInsertChild(parent->node, child->node, layout_index_of(parent, index));
  view_mark_text_dirty(child);
  ui.isLayoutDirty = true;
}

void ui_remove(uint32_t parentTag, uint32_t childTag) {
  View* child = view_lookup(childTag);
  if (!child || !child->parent || child->parent->tag != parentTag) return;
  detach(child);
  view_destroy(child);
  ui.isLayoutDirty = true;
}

void ui_set_root(uint32_t tag) {
  ui.root = view_lookup(tag);
  YGNodeStyleSetWidth(ui.root->node, GPU_WIDTH);
  YGNodeStyleSetHeight(ui.root->node, GPU_HEIGHT);
  ui.isLayoutDirty = true;
}

void ui_set_text(uint32_t tag, const char* utf8) {
  View* view = view_lookup(tag);
  if (!view) return;
  replace_string(&view->rawText, utf8);
  view_mark_text_dirty(view);
}

View* ui_find(uint32_t tag) {
  return view_lookup(tag);
}

static void set_length(View* view, PropId prop, float value, YGUnit unit) {
  YGNodeRef node = view->node;
  bool isPercent = unit == YGUnitPercent;
  bool isAuto = unit == YGUnitAuto;
  bool isUndefined = unit == YGUnitUndefined;
  if (!node) return;
  if (prop >= PROP_MARGIN && prop <= PROP_MARGIN_VERTICAL) {
    YGEdge edge = EDGE_OF_SIDE[prop - PROP_MARGIN];
    if (isAuto) YGNodeStyleSetMarginAuto(node, edge);
    else if (isPercent) YGNodeStyleSetMarginPercent(node, edge, value);
    else YGNodeStyleSetMargin(node, edge, isUndefined ? YGUndefined : value);
    return;
  }
  if (prop >= PROP_PADDING && prop <= PROP_PADDING_VERTICAL) {
    YGEdge edge = EDGE_OF_SIDE[prop - PROP_PADDING];
    if (isPercent) YGNodeStyleSetPaddingPercent(node, edge, value);
    else YGNodeStyleSetPadding(node, edge, isUndefined ? YGUndefined : value);
    return;
  }
  if (prop >= PROP_TOP && prop <= PROP_LEFT) {
    YGEdge edges[] = {YGEdgeTop, YGEdgeRight, YGEdgeBottom, YGEdgeLeft};
    YGEdge edge = edges[prop - PROP_TOP];
    if (isPercent) YGNodeStyleSetPositionPercent(node, edge, value);
    else YGNodeStyleSetPosition(node, edge, isUndefined ? YGUndefined : value);
    return;
  }
  switch (prop) {
    case PROP_WIDTH:
      if (isAuto || isUndefined) YGNodeStyleSetWidthAuto(node);
      else if (isPercent) YGNodeStyleSetWidthPercent(node, value);
      else YGNodeStyleSetWidth(node, value);
      break;
    case PROP_HEIGHT:
      if (isAuto || isUndefined) YGNodeStyleSetHeightAuto(node);
      else if (isPercent) YGNodeStyleSetHeightPercent(node, value);
      else YGNodeStyleSetHeight(node, value);
      break;
    case PROP_MIN_WIDTH:
      if (isPercent) YGNodeStyleSetMinWidthPercent(node, value);
      else YGNodeStyleSetMinWidth(node, isUndefined || isAuto ? YGUndefined : value);
      break;
    case PROP_MIN_HEIGHT:
      if (isPercent) YGNodeStyleSetMinHeightPercent(node, value);
      else YGNodeStyleSetMinHeight(node, isUndefined || isAuto ? YGUndefined : value);
      break;
    case PROP_MAX_WIDTH:
      if (isPercent) YGNodeStyleSetMaxWidthPercent(node, value);
      else YGNodeStyleSetMaxWidth(node, isUndefined || isAuto ? YGUndefined : value);
      break;
    case PROP_MAX_HEIGHT:
      if (isPercent) YGNodeStyleSetMaxHeightPercent(node, value);
      else YGNodeStyleSetMaxHeight(node, isUndefined || isAuto ? YGUndefined : value);
      break;
    case PROP_FLEX_BASIS:
      if (isAuto || isUndefined) YGNodeStyleSetFlexBasisAuto(node);
      else if (isPercent) YGNodeStyleSetFlexBasisPercent(node, value);
      else YGNodeStyleSetFlexBasis(node, value);
      break;
    default:
      break;
  }
}

static bool is_length_prop(PropId prop) {
  return (prop >= PROP_FLEX_BASIS && prop <= PROP_PADDING_VERTICAL && prop != PROP_POSITION);
}

static void set_text_prop(View* view, uint32_t flag) {
  view->text.setMask |= flag;
  view_mark_text_dirty(view);
}

static void set_border_width(View* view, YGEdge edge, float width) {
  if (view->node) YGNodeStyleSetBorder(view->node, edge, width);
}

static void set_radius(View* view, PropId prop, float radius) {
  if (prop == PROP_BORDER_RADIUS) {
    for (int corner = 0; corner < 4; corner++) view->cornerRadii[corner] = radius;
    return;
  }
  view->cornerRadii[prop - PROP_BORDER_TOP_LEFT_RADIUS] = radius;
}

static void set_border_color(View* view, PropId prop, uint32_t color) {
  if (prop == PROP_BORDER_COLOR) {
    for (int side = 0; side < 4; side++) view->borderColors[side] = color;
    return;
  }
  view->borderColors[prop - PROP_BORDER_TOP_COLOR] = color;
}

void view_apply_number(View* view, PropId prop, double number) {
  float value = (float)number;
  uint32_t integer = (uint32_t)(int64_t)number;
  YGNodeRef node = view->node;
  ui.isRenderDirty = true;
  if (is_length_prop(prop)) {
    set_length(view, prop, value, YGUnitPoint);
    ui.isLayoutDirty = true;
    return;
  }
  if (prop >= PROP_BORDER_WIDTH && prop <= PROP_BORDER_LEFT_WIDTH) {
    YGEdge edges[] = {YGEdgeAll, YGEdgeTop, YGEdgeRight, YGEdgeBottom, YGEdgeLeft};
    set_border_width(view, edges[prop - PROP_BORDER_WIDTH], value);
    ui.isLayoutDirty = true;
    return;
  }
  if (prop >= PROP_BORDER_COLOR && prop <= PROP_BORDER_LEFT_COLOR) {
    set_border_color(view, prop, integer);
    return;
  }
  if (prop >= PROP_BORDER_RADIUS && prop <= PROP_BORDER_BOTTOM_RIGHT_RADIUS) {
    set_radius(view, prop, value);
    return;
  }
  switch (prop) {
    case PROP_DISPLAY:
      view->isHidden = integer == 1;
      if (node) YGNodeStyleSetDisplay(node, view->isHidden ? YGDisplayNone : YGDisplayFlex);
      ui.isLayoutDirty = true;
      break;
    case PROP_FLEX_DIRECTION:
      if (node) YGNodeStyleSetFlexDirection(node, (YGFlexDirection)integer);
      ui.isLayoutDirty = true;
      break;
    case PROP_FLEX_WRAP:
      if (node) YGNodeStyleSetFlexWrap(node, (YGWrap)integer);
      ui.isLayoutDirty = true;
      break;
    case PROP_JUSTIFY_CONTENT:
      if (node) YGNodeStyleSetJustifyContent(node, (YGJustify)integer);
      ui.isLayoutDirty = true;
      break;
    case PROP_ALIGN_ITEMS:
      if (node) YGNodeStyleSetAlignItems(node, (YGAlign)integer);
      ui.isLayoutDirty = true;
      break;
    case PROP_ALIGN_SELF:
      if (node) YGNodeStyleSetAlignSelf(node, (YGAlign)integer);
      ui.isLayoutDirty = true;
      break;
    case PROP_ALIGN_CONTENT:
      if (node) YGNodeStyleSetAlignContent(node, (YGAlign)integer);
      ui.isLayoutDirty = true;
      break;
    case PROP_FLEX:
      if (node) YGNodeStyleSetFlex(node, value);
      ui.isLayoutDirty = true;
      break;
    case PROP_FLEX_GROW:
      if (node) YGNodeStyleSetFlexGrow(node, value);
      ui.isLayoutDirty = true;
      break;
    case PROP_FLEX_SHRINK:
      if (node) YGNodeStyleSetFlexShrink(node, value);
      ui.isLayoutDirty = true;
      break;
    case PROP_POSITION:
      if (node) YGNodeStyleSetPositionType(node, (YGPositionType)integer);
      ui.isLayoutDirty = true;
      break;
    case PROP_GAP:
      if (node) YGNodeStyleSetGap(node, YGGutterAll, value);
      ui.isLayoutDirty = true;
      break;
    case PROP_ROW_GAP:
      if (node) YGNodeStyleSetGap(node, YGGutterRow, value);
      ui.isLayoutDirty = true;
      break;
    case PROP_COLUMN_GAP:
      if (node) YGNodeStyleSetGap(node, YGGutterColumn, value);
      ui.isLayoutDirty = true;
      break;
    case PROP_ASPECT_RATIO:
      if (node) YGNodeStyleSetAspectRatio(node, value);
      ui.isLayoutDirty = true;
      break;
    case PROP_OVERFLOW:
      view->isOverflowHidden = integer != 0 || view->type == VIEW_SCROLL_VIEW;
      if (node && view->type != VIEW_SCROLL_VIEW) YGNodeStyleSetOverflow(node, (YGOverflow)integer);
      ui.isLayoutDirty = true;
      break;
    case PROP_Z_INDEX:
      view->zIndex = (int32_t)number;
      break;
    case PROP_BACKGROUND_COLOR:
      view->backgroundColor = integer;
      break;
    case PROP_OPACITY:
      view->opacity = value;
      break;
    case PROP_TRANSLATE_X:
      view->translateX = value;
      break;
    case PROP_TRANSLATE_Y:
      view->translateY = value;
      break;
    case PROP_SCALE:
      view->scaleX = value;
      view->scaleY = value;
      break;
    case PROP_SCALE_X:
      view->scaleX = value;
      break;
    case PROP_SCALE_Y:
      view->scaleY = value;
      break;
    case PROP_COLOR:
      view->text.color = integer;
      set_text_prop(view, TEXT_STYLE_HAS_COLOR);
      break;
    case PROP_FONT_SIZE:
      view->text.size = value;
      set_text_prop(view, TEXT_STYLE_HAS_SIZE);
      break;
    case PROP_FONT_WEIGHT:
      view->text.weight = (uint16_t)integer;
      set_text_prop(view, TEXT_STYLE_HAS_WEIGHT);
      break;
    case PROP_FONT_STYLE:
      view->text.italic = integer == 1;
      set_text_prop(view, TEXT_STYLE_HAS_ITALIC);
      break;
    case PROP_LINE_HEIGHT:
      view->text.lineHeight = value;
      set_text_prop(view, TEXT_STYLE_HAS_LINE_HEIGHT);
      break;
    case PROP_LETTER_SPACING:
      view->text.letterSpacing = value;
      set_text_prop(view, TEXT_STYLE_HAS_LETTER_SPACING);
      break;
    case PROP_TEXT_ALIGN:
      view->text.align = (uint8_t)integer;
      set_text_prop(view, TEXT_STYLE_HAS_ALIGN);
      break;
    case PROP_TEXT_DECORATION_LINE:
      view->text.decoration = (uint8_t)integer;
      set_text_prop(view, TEXT_STYLE_HAS_DECORATION);
      break;
    case PROP_NUMBER_OF_LINES:
      view->numberOfLines = integer;
      view_mark_text_dirty(view);
      break;
    case PROP_TINT_COLOR:
      view->tintColor = integer;
      break;
    case PROP_RESIZE_MODE:
      view->resizeMode = (uint8_t)integer;
      break;
    case PROP_FOCUSABLE:
      view->isFocusable = integer != 0;
      break;
    case PROP_HAS_TV_PREFERRED_FOCUS:
      view->hasPreferredFocus = integer != 0;
      if (view->hasPreferredFocus) ui.preferredFocus = view;
      break;
    case PROP_FOCUS_SCOPE:
      view->isFocusScope = integer != 0;
      break;
    case PROP_EVENTS:
      view->eventMask = integer;
      break;
    case PROP_HORIZONTAL:
      view->isHorizontal = integer != 0;
      if (node) YGNodeStyleSetFlexDirection(node, view->isHorizontal ? YGFlexDirectionRow : YGFlexDirectionColumn);
      ui.isLayoutDirty = true;
      break;
    case PROP_SCROLL_ENABLED:
      view->isScrollEnabled = integer != 0;
      break;
    case PROP_PLACEHOLDER_TEXT_COLOR:
      view->placeholderColor = integer;
      break;
    case PROP_SELECTION_COLOR:
      view->selectionColor = integer;
      break;
    case PROP_MULTILINE:
      view->isMultiline = integer != 0;
      view_mark_text_dirty(view);
      break;
    case PROP_EDITABLE:
      view->isEditable = integer != 0;
      break;
    case PROP_SECURE_TEXT_ENTRY:
      view->isSecure = integer != 0;
      view_mark_text_dirty(view);
      break;
    case PROP_MAX_LENGTH:
      view->maxLength = integer;
      break;
    case PROP_NEXT_FOCUS_UP:
    case PROP_NEXT_FOCUS_DOWN:
    case PROP_NEXT_FOCUS_LEFT:
    case PROP_NEXT_FOCUS_RIGHT:
      view->nextFocus[prop - PROP_NEXT_FOCUS_UP] = integer;
      break;
    case PROP_POINTER_EVENTS:
      view->pointerEvents = (uint8_t)integer;
      break;
    default:
      break;
  }
}

static bool parse_dimension(const char* value, float* number, YGUnit* unit) {
  if (strcmp(value, "auto") == 0) {
    *number = 0;
    *unit = YGUnitAuto;
    return true;
  }
  char* end = 0;
  *number = strtof(value, &end);
  if (end == value) return false;
  *unit = *end == '%' ? YGUnitPercent : YGUnitPoint;
  return true;
}

void view_apply_string(View* view, PropId prop, const char* value) {
  ui.isRenderDirty = true;
  float number = 0;
  YGUnit unit = YGUnitUndefined;
  if (is_length_prop(prop) && parse_dimension(value, &number, &unit)) {
    set_length(view, prop, number, unit);
    ui.isLayoutDirty = true;
    return;
  }
  switch (prop) {
    case PROP_FONT_FAMILY:
      replace_string(&view->text.family, value);
      set_text_prop(view, TEXT_STYLE_HAS_FAMILY);
      break;
    case PROP_SOURCE:
      replace_string(&view->source, value);
      view_mark_text_dirty(view);
      break;
    case PROP_VALUE:
      replace_string(&view->value, value);
      view_mark_text_dirty(view);
      break;
    case PROP_PLACEHOLDER:
      replace_string(&view->placeholder, value);
      view_mark_text_dirty(view);
      break;
    case PROP_KEYBOARD_TITLE:
      replace_string(&view->keyboardTitle, value);
      break;
    default:
      break;
  }
}

void view_reset(View* view, PropId prop) {
  ui.isRenderDirty = true;
  if (is_length_prop(prop)) {
    set_length(view, prop, 0, YGUnitUndefined);
    ui.isLayoutDirty = true;
    return;
  }
  if (prop >= PROP_COLOR && prop <= PROP_TEXT_DECORATION_LINE) {
    uint32_t flags[] = {
      TEXT_STYLE_HAS_COLOR, TEXT_STYLE_HAS_SIZE, TEXT_STYLE_HAS_WEIGHT, TEXT_STYLE_HAS_FAMILY, TEXT_STYLE_HAS_ITALIC,
      TEXT_STYLE_HAS_LINE_HEIGHT, TEXT_STYLE_HAS_LETTER_SPACING, TEXT_STYLE_HAS_ALIGN, TEXT_STYLE_HAS_DECORATION,
    };
    view->text.setMask &= ~flags[prop - PROP_COLOR];
    view_mark_text_dirty(view);
    return;
  }
  switch (prop) {
    case PROP_OPACITY:
    case PROP_SCALE:
    case PROP_SCALE_X:
    case PROP_SCALE_Y:
      view_apply_number(view, prop, 1.0);
      break;
    case PROP_FLEX_SHRINK:
      if (view->node) YGNodeStyleSetFlexShrink(view->node, 0);
      ui.isLayoutDirty = true;
      break;
    case PROP_ASPECT_RATIO:
      if (view->node) YGNodeStyleSetAspectRatio(view->node, YGUndefined);
      ui.isLayoutDirty = true;
      break;
    case PROP_ALIGN_ITEMS:
      view_apply_number(view, prop, YGAlignStretch);
      break;
    case PROP_ALIGN_CONTENT:
      view_apply_number(view, prop, YGAlignFlexStart);
      break;
    case PROP_BORDER_WIDTH:
    case PROP_BORDER_TOP_WIDTH:
    case PROP_BORDER_RIGHT_WIDTH:
    case PROP_BORDER_BOTTOM_WIDTH:
    case PROP_BORDER_LEFT_WIDTH:
      view_apply_number(view, prop, 0);
      break;
    case PROP_FONT_FAMILY:
    case PROP_SOURCE:
    case PROP_VALUE:
    case PROP_PLACEHOLDER:
    case PROP_KEYBOARD_TITLE:
      view_apply_string(view, prop, "");
      break;
    case PROP_SCROLL_ENABLED:
    case PROP_EDITABLE:
      view_apply_number(view, prop, 1);
      break;
    case PROP_PLACEHOLDER_TEXT_COLOR:
      view->placeholderColor = 0x71717AFF;
      break;
    default:
      view_apply_number(view, prop, 0);
      break;
  }
}

void ui_set_number(uint32_t tag, PropId prop, double value) {
  View* view = view_lookup(tag);
  if (view) view_apply_number(view, prop, value);
}

void ui_set_string(uint32_t tag, PropId prop, const char* value) {
  View* view = view_lookup(tag);
  if (view) view_apply_string(view, prop, value);
}

void ui_reset_prop(uint32_t tag, PropId prop) {
  View* view = view_lookup(tag);
  if (view) view_reset(view, prop);
}
