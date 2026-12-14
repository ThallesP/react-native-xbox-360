#include <math.h>
#include <stdlib.h>
#include "ui-internal.h"

#define REPEAT_DELAY_MS 380.0f
#define REPEAT_INTERVAL_MS 85.0f
#define LONG_PRESS_MS 550.0
#define STICK_THRESHOLD 0.55f
#define REVEAL_MARGIN 40.0f
#define MAX_SCROLL_VIEWS 256
#define RIGHT_STICK_SPEED 1.6f

typedef struct {
  uint32_t mask;
  InputButton button;
} ButtonMapping;

static const ButtonMapping DIRECTIONS[] = {
  {UI_PAD_UP, BUTTON_UP},
  {UI_PAD_DOWN, BUTTON_DOWN},
  {UI_PAD_LEFT, BUTTON_LEFT},
  {UI_PAD_RIGHT, BUTTON_RIGHT},
};

static const ButtonMapping BUTTONS[] = {
  {UI_PAD_A, BUTTON_SELECT},
  {UI_PAD_B, BUTTON_BACK},
  {UI_PAD_BACK, BUTTON_BACK},
  {UI_PAD_START, BUTTON_MENU},
  {UI_PAD_X, BUTTON_X},
  {UI_PAD_Y, BUTTON_Y},
  {UI_PAD_LEFT_SHOULDER, BUTTON_LEFT_SHOULDER},
  {UI_PAD_RIGHT_SHOULDER, BUTTON_RIGHT_SHOULDER},
  {UI_PAD_LEFT_TRIGGER, BUTTON_LEFT_TRIGGER},
  {UI_PAD_RIGHT_TRIGGER, BUTTON_RIGHT_TRIGGER},
  {UI_PAD_LEFT_THUMB, BUTTON_LEFT_STICK},
  {UI_PAD_RIGHT_THUMB, BUTTON_RIGHT_STICK},
};

static uint32_t previousButtons;
static float repeatTimers[4];
static double selectPressedAt;
static bool isLongPressFired;
static View* pressedView;
static View* scrollViews[MAX_SCROLL_VIEWS];
static uint32_t scrollViewCount;

static void push_simple(View* view, EventId event) {
  float values[] = {0, 0};
  events_push(view, event, values, 0, 0);
}

static bool is_visible(const View* view) {
  for (const View* current = view; current; current = current->parent) {
    if (current->isHidden) return false;
  }
  return true;
}

static bool is_inside(const View* view, const View* ancestor) {
  for (const View* current = view; current; current = current->parent) {
    if (current == ancestor) return true;
  }
  return false;
}

static View* active_scope(View* view, View* scope) {
  if (!view || view->isHidden) return scope;
  if (view->isFocusScope) scope = view;
  for (uint32_t index = 0; index < view->childCount; index++) scope = active_scope(view->children[index], scope);
  return scope;
}

static View* first_focusable(View* view, bool preferredOnly) {
  if (!view || view->isHidden) return 0;
  if (view->isFocusable && (!preferredOnly || view->hasPreferredFocus)) return view;
  for (uint32_t index = 0; index < view->childCount; index++) {
    View* found = first_focusable(view->children[index], preferredOnly);
    if (found) return found;
  }
  return 0;
}

void focus_set(View* view) {
  if (view == ui.focused) return;
  View* previous = ui.focused;
  ui.focused = view;
  if (previous) {
    previous->isFocused = false;
    if (previous == pressedView) pressedView = 0;
    push_simple(previous, EVENT_BLUR);
  }
  if (!view) return;
  view->isFocused = true;
  push_simple(view, EVENT_FOCUS);
  scroll_reveal(view);
  ui.isRenderDirty = true;
}

void ui_focus(uint32_t tag) {
  focus_set(view_lookup(tag));
}

void focus_view_removed(View* view) {
  if (view == ui.preferredFocus) ui.preferredFocus = 0;
  if (view == pressedView) pressedView = 0;
  for (uint32_t index = 0; index < scrollViewCount; index++) {
    if (scrollViews[index] != view) continue;
    scrollViews[index] = scrollViews[--scrollViewCount];
    break;
  }
  if (view != ui.focused) return;
  ui.focused = 0;
}

static float center_x(Rect rect) {
  return rect.x + rect.width / 2;
}

static float center_y(Rect rect) {
  return rect.y + rect.height / 2;
}

static bool is_in_direction(Rect source, Rect candidate, InputButton direction) {
  switch (direction) {
    case BUTTON_UP:
      return candidate.y + candidate.height <= source.y + 1 || (center_y(candidate) < center_y(source) && candidate.y < source.y);
    case BUTTON_DOWN:
      return candidate.y >= source.y + source.height - 1 || (center_y(candidate) > center_y(source) && candidate.y + candidate.height > source.y + source.height);
    case BUTTON_LEFT:
      return candidate.x + candidate.width <= source.x + 1 || (center_x(candidate) < center_x(source) && candidate.x < source.x);
    default:
      return candidate.x >= source.x + source.width - 1 || (center_x(candidate) > center_x(source) && candidate.x + candidate.width > source.x + source.width);
  }
}

static float overlap(float startA, float endA, float startB, float endB) {
  return fminf(endA, endB) - fmaxf(startA, startB);
}

static float score_of(Rect source, Rect candidate, InputButton direction) {
  bool isVertical = direction == BUTTON_UP || direction == BUTTON_DOWN;
  float major = 0;
  if (direction == BUTTON_UP) major = source.y - (candidate.y + candidate.height);
  if (direction == BUTTON_DOWN) major = candidate.y - (source.y + source.height);
  if (direction == BUTTON_LEFT) major = source.x - (candidate.x + candidate.width);
  if (direction == BUTTON_RIGHT) major = candidate.x - (source.x + source.width);
  major = fmaxf(0, major);
  float sourceCenter = isVertical ? center_x(source) : center_y(source);
  float candidateStart = isVertical ? candidate.x : candidate.y;
  float candidateEnd = candidateStart + (isVertical ? candidate.width : candidate.height);
  float minor = sourceCenter < candidateStart ? candidateStart - sourceCenter : (sourceCenter > candidateEnd ? sourceCenter - candidateEnd : 0);
  float beam = isVertical ? overlap(source.x, source.x + source.width, candidate.x, candidate.x + candidate.width)
                          : overlap(source.y, source.y + source.height, candidate.y, candidate.y + candidate.height);
  float score = 13.0f * major * major + minor * minor;
  return beam > 0 ? score : score + 1.0e8f;
}

static void collect_best(View* view, View* from, InputButton direction, View** best, float* bestScore) {
  if (view->isHidden) return;
  if (view->isFocusable && view != from && is_in_direction(from->screen, view->screen, direction)) {
    float score = score_of(from->screen, view->screen, direction);
    if (score < *bestScore) {
      *bestScore = score;
      *best = view;
    }
  }
  for (uint32_t index = 0; index < view->childCount; index++) collect_best(view->children[index], from, direction, best, bestScore);
}

static View* find_next(View* from, InputButton direction) {
  uint32_t explicitTag = from->nextFocus[direction - BUTTON_UP];
  View* explicitView = explicitTag ? view_lookup(explicitTag) : 0;
  if (explicitView && is_visible(explicitView)) return explicitView;
  View* scope = active_scope(ui.root, ui.root);
  View* best = 0;
  float bestScore = INFINITY;
  collect_best(scope, from, direction, &best, &bestScore);
  return best;
}

static void ensure_focus(void) {
  View* scope = active_scope(ui.root, ui.root);
  bool isFocusUsable = ui.focused && is_visible(ui.focused) && is_inside(ui.focused, scope);
  if (isFocusUsable) return;
  View* preferred = first_focusable(scope, true);
  focus_set(preferred ? preferred : first_focusable(scope, false));
}

static void move_focus(InputButton direction) {
  if (!ui.focused || ui.isLayoutDirty || ui.isRenderDirty) ensure_focus();
  if (!ui.focused) return;
  View* next = find_next(ui.focused, direction);
  if (next) focus_set(next);
}

static uint32_t buttons_of(const UiGamepad* gamepad) {
  uint32_t buttons = gamepad->buttons;
  if (gamepad->leftStickY > STICK_THRESHOLD) buttons |= UI_PAD_UP;
  if (gamepad->leftStickY < -STICK_THRESHOLD) buttons |= UI_PAD_DOWN;
  if (gamepad->leftStickX < -STICK_THRESHOLD) buttons |= UI_PAD_LEFT;
  if (gamepad->leftStickX > STICK_THRESHOLD) buttons |= UI_PAD_RIGHT;
  if (gamepad->leftTrigger > 0.5f) buttons |= UI_PAD_LEFT_TRIGGER;
  if (gamepad->rightTrigger > 0.5f) buttons |= UI_PAD_RIGHT_TRIGGER;
  return buttons;
}

static void handle_select(bool isDown, bool isUp) {
  if (isDown) {
    ensure_focus();
    pressedView = ui.focused;
    selectPressedAt = ui.nowMs;
    isLongPressFired = false;
    if (!pressedView) return;
    pressedView->isPressed = true;
    push_simple(pressedView, EVENT_PRESS_IN);
    return;
  }
  if (pressedView && !isUp && !isLongPressFired && ui.nowMs - selectPressedAt > LONG_PRESS_MS && events_wants(pressedView, EVENT_LONG_PRESS)) {
    isLongPressFired = true;
    push_simple(pressedView, EVENT_LONG_PRESS);
    return;
  }
  if (!isUp || !pressedView) return;
  View* view = pressedView;
  pressedView = 0;
  view->isPressed = false;
  push_simple(view, EVENT_PRESS_OUT);
  if (isLongPressFired) return;
  if (view->type == VIEW_TEXT_INPUT && view->isEditable) {
    keyboard_open(view, view->keyboardTitle ? view->keyboardTitle : (view->placeholder ? view->placeholder : ""), view->value ? view->value : "");
    return;
  }
  push_simple(view, EVENT_PRESS);
}

static View* scroll_target_for(View* view) {
  for (View* current = view; current; current = current->parent) {
    if (current->type == VIEW_SCROLL_VIEW && current->isScrollEnabled) return current;
  }
  return scrollViewCount ? scrollViews[0] : 0;
}

static void clamp_target(View* scrollView);

static void handle_right_stick(const UiGamepad* gamepad, float deltaMs) {
  float x = fabsf(gamepad->rightStickX) > 0.2f ? gamepad->rightStickX : 0;
  float y = fabsf(gamepad->rightStickY) > 0.2f ? gamepad->rightStickY : 0;
  if (x == 0 && y == 0) return;
  View* scrollView = scroll_target_for(ui.focused);
  if (!scrollView) return;
  float speed = RIGHT_STICK_SPEED * deltaMs;
  if (scrollView->isHorizontal) scrollView->targetScrollX += (x != 0 ? x : -y) * speed;
  else scrollView->targetScrollY -= y * speed;
  clamp_target(scrollView);
}

void focus_frame(const UiGamepad* gamepad, float deltaMs) {
  if (!ui.root) return;
  uint32_t buttons = buttons_of(gamepad);
  uint32_t pressed = buttons & ~previousButtons;
  uint32_t released = previousButtons & ~buttons;
  if (ui.preferredFocus && is_visible(ui.preferredFocus)) focus_set(ui.preferredFocus);
  ui.preferredFocus = 0;
  if (!ui.focused || ui.isLayoutDirty || ui.isRenderDirty) ensure_focus();

  for (int index = 0; index < 4; index++) {
    const ButtonMapping* mapping = &DIRECTIONS[index];
    if (pressed & mapping->mask) {
      events_push_input(mapping->button, true);
      move_focus(mapping->button);
      repeatTimers[index] = REPEAT_DELAY_MS;
      continue;
    }
    if (released & mapping->mask) events_push_input(mapping->button, false);
    if (!(buttons & mapping->mask)) continue;
    repeatTimers[index] -= deltaMs;
    if (repeatTimers[index] > 0) continue;
    repeatTimers[index] += REPEAT_INTERVAL_MS;
    move_focus(mapping->button);
  }

  for (uint32_t index = 0; index < sizeof(BUTTONS) / sizeof(BUTTONS[0]); index++) {
    const ButtonMapping* mapping = &BUTTONS[index];
    if (pressed & mapping->mask) events_push_input(mapping->button, true);
    if (released & mapping->mask) events_push_input(mapping->button, false);
  }

  handle_select((pressed & UI_PAD_A) != 0, (released & UI_PAD_A) != 0);
  handle_right_stick(gamepad, deltaMs);
  previousButtons = buttons;
}

static void register_scroll_view(View* view) {
  for (uint32_t index = 0; index < scrollViewCount; index++) {
    if (scrollViews[index] == view) return;
  }
  if (scrollViewCount < MAX_SCROLL_VIEWS) scrollViews[scrollViewCount++] = view;
}

static void content_size(View* scrollView, float* width, float* height) {
  View* content = scrollView->childCount ? scrollView->children[0] : 0;
  *width = content && content->node ? content->frame.width : 0;
  *height = content && content->node ? content->frame.height : 0;
}

static void clamp_target(View* scrollView) {
  float width = 0;
  float height = 0;
  content_size(scrollView, &width, &height);
  float maxX = fmaxf(0, width - scrollView->frame.width);
  float maxY = fmaxf(0, height - scrollView->frame.height);
  scrollView->targetScrollX = fminf(fmaxf(scrollView->targetScrollX, 0), maxX);
  scrollView->targetScrollY = fminf(fmaxf(scrollView->targetScrollY, 0), maxY);
  scrollView->scrollX = fminf(fmaxf(scrollView->scrollX, 0), maxX);
  scrollView->scrollY = fminf(fmaxf(scrollView->scrollY, 0), maxY);
}

void scroll_reveal(View* view) {
  for (View* scrollView = view->parent; scrollView; scrollView = scrollView->parent) {
    if (scrollView->type != VIEW_SCROLL_VIEW) continue;
    register_scroll_view(scrollView);
    float top = view->screen.y - scrollView->screen.y + scrollView->scrollY;
    float left = view->screen.x - scrollView->screen.x + scrollView->scrollX;
    if (scrollView->isHorizontal) {
      if (left - REVEAL_MARGIN < scrollView->targetScrollX) scrollView->targetScrollX = left - REVEAL_MARGIN;
      if (left + view->screen.width + REVEAL_MARGIN > scrollView->targetScrollX + scrollView->frame.width) {
        scrollView->targetScrollX = left + view->screen.width + REVEAL_MARGIN - scrollView->frame.width;
      }
    } else {
      if (top - REVEAL_MARGIN < scrollView->targetScrollY) scrollView->targetScrollY = top - REVEAL_MARGIN;
      if (top + view->screen.height + REVEAL_MARGIN > scrollView->targetScrollY + scrollView->frame.height) {
        scrollView->targetScrollY = top + view->screen.height + REVEAL_MARGIN - scrollView->frame.height;
      }
    }
    clamp_target(scrollView);
  }
}

void ui_scroll_to(uint32_t tag, float x, float y, bool animated) {
  View* scrollView = view_lookup(tag);
  if (!scrollView) return;
  register_scroll_view(scrollView);
  scrollView->targetScrollX = x;
  scrollView->targetScrollY = y;
  if (animated) return;
  scrollView->scrollX = scrollView->targetScrollX;
  scrollView->scrollY = scrollView->targetScrollY;
  ui.isRenderDirty = true;
}

static void collect_scroll_views(View* view) {
  if (view->type == VIEW_SCROLL_VIEW) register_scroll_view(view);
  for (uint32_t index = 0; index < view->childCount; index++) collect_scroll_views(view->children[index]);
}

void scroll_frame(float deltaMs) {
  if (!ui.root) return;
  if (ui.isRenderDirty) collect_scroll_views(ui.root);
  float blend = 1.0f - expf(-deltaMs / 70.0f);
  for (uint32_t index = 0; index < scrollViewCount; index++) {
    View* scrollView = scrollViews[index];
    clamp_target(scrollView);
    float dx = scrollView->targetScrollX - scrollView->scrollX;
    float dy = scrollView->targetScrollY - scrollView->scrollY;
    if (fabsf(dx) < 0.25f && fabsf(dy) < 0.25f) {
      if (dx == 0 && dy == 0) continue;
      scrollView->scrollX = scrollView->targetScrollX;
      scrollView->scrollY = scrollView->targetScrollY;
    } else {
      scrollView->scrollX += dx * blend;
      scrollView->scrollY += dy * blend;
    }
    ui.isRenderDirty = true;
    scrollView->lastScrolledAtMs = ui.nowMs;
    float width = 0;
    float height = 0;
    content_size(scrollView, &width, &height);
    float values[] = {scrollView->scrollX, scrollView->scrollY, width, height, scrollView->frame.width, scrollView->frame.height};
    events_push(scrollView, EVENT_SCROLL, values, 6, 0);
  }
}
