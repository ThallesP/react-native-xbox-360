#include "ui-lock.h"
#include <string.h>
#include "ui-commands.h"
#include "ui-internal.h"

#define ATLAS_SIZE 2048

UiState ui;

static UiLock treeLock;

void ui_locks_init(void) {
  ui_lock_init(&treeLock);
}

void ui_lock(void) {
  ui_lock_enter(&treeLock);
}

void ui_unlock(void) {
  ui_lock_leave(&treeLock);
}

void ui_init(const UiFont* fonts, uint32_t fontCount) {
  ui_locks_init();
  events_init();
  ui_commands_init();
  ui.atlas = gpu_create_texture(ATLAS_SIZE, ATLAS_SIZE, GPU_TEXTURE_ALPHA8);
  memset(ui.atlas.pixels, 0, ui.atlas.pitchInBytes * ui.atlas.height);
  shapes_init();
  uint32_t textOffset = shapes_atlas_offset_y();
  text_init(ui.atlas.pixels + textOffset * ui.atlas.pitchInBytes, ui.atlas.pitchInBytes, ATLAS_SIZE, ATLAS_SIZE - textOffset);
  for (uint32_t index = 0; index < fontCount; index++) {
    text_register_font(fonts[index].family, fonts[index].weight, fonts[index].italic, fonts[index].ttf);
  }
  gpu_texture_changed(&ui.atlas);
  view_tree_init();
}

void ui_commit(void) {
  ui.isRenderDirty = true;
}

static bool has_spinner(View* view) {
  if (!view || view->isHidden) return false;
  if (view->type == VIEW_ACTIVITY_INDICATOR) return true;
  for (uint32_t index = 0; index < view->childCount; index++) {
    if (has_spinner(view->children[index])) return true;
  }
  return false;
}

void ui_frame(double nowMs, const UiGamepad* gamepad) {
  float deltaMs = ui.nowMs > 0 ? (float)(nowMs - ui.nowMs) : 16.0f;
  if (deltaMs > 100) deltaMs = 100;
  ui.nowMs = nowMs;
  if (!ui.root) return;
  layout_update();
  focus_frame(gamepad, deltaMs);
  keyboard_frame();
  scroll_frame(deltaMs);
  layout_update();
  if (ui.isRenderDirty) ui.hasAnimations = has_spinner(ui.root);
}

bool ui_needs_render(void) {
  return ui.root && (ui.isRenderDirty || ui.isLayoutDirty || ui.hasAnimations);
}

void ui_render(void) {
  layout_update();
  if (ui.isRenderDirty) ui.hasAnimations = has_spinner(ui.root);
  uint32_t clearColor = ui.root->backgroundColor ? ui.root->backgroundColor | 0xFF : 0x000000FF;
  gpu_begin_frame(clearColor);
  render_frame();
  gpu_end_frame();
  ui.isRenderDirty = false;
}
