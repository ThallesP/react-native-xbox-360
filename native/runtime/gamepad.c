#include "gamepad.h"
#include "xbox.h"

#define USER_COUNT 4
#define STICK_DEAD_ZONE 7849.0f
#define TRIGGER_THRESHOLD 30

static float stick_axis(int16_t value) {
  float magnitude = value < 0 ? -(float)value : (float)value;
  if (magnitude < STICK_DEAD_ZONE) return 0;
  float normalized = (magnitude - STICK_DEAD_ZONE) / (32767.0f - STICK_DEAD_ZONE);
  if (normalized > 1) normalized = 1;
  return value < 0 ? -normalized : normalized;
}

static float stronger(float current, float candidate) {
  float currentMagnitude = current < 0 ? -current : current;
  float candidateMagnitude = candidate < 0 ? -candidate : candidate;
  return candidateMagnitude > currentMagnitude ? candidate : current;
}

void gamepad_read(UiGamepad* gamepad) {
  *gamepad = (UiGamepad){0};
  for (uint32_t user = 0; user < USER_COUNT; user++) {
    XINPUT_STATE state;
    if (XamInputGetState(user, 1, &state) != 0) continue;
    XINPUT_GAMEPAD* pad = &state.Gamepad;
    gamepad->buttons |= pad->wButtons;
    if (pad->bLeftTrigger > TRIGGER_THRESHOLD) gamepad->buttons |= UI_PAD_LEFT_TRIGGER;
    if (pad->bRightTrigger > TRIGGER_THRESHOLD) gamepad->buttons |= UI_PAD_RIGHT_TRIGGER;
    gamepad->leftStickX = stronger(gamepad->leftStickX, stick_axis(pad->sThumbLX));
    gamepad->leftStickY = stronger(gamepad->leftStickY, stick_axis(pad->sThumbLY));
    gamepad->rightStickX = stronger(gamepad->rightStickX, stick_axis(pad->sThumbRX));
    gamepad->rightStickY = stronger(gamepad->rightStickY, stick_axis(pad->sThumbRY));
    gamepad->leftTrigger = stronger(gamepad->leftTrigger, pad->bLeftTrigger / 255.0f);
    gamepad->rightTrigger = stronger(gamepad->rightTrigger, pad->bRightTrigger / 255.0f);
  }
}

void gamepad_vibrate(float left, float right) {
  XINPUT_VIBRATION vibration = {(uint16_t)(left * 65535.0f), (uint16_t)(right * 65535.0f)};
  for (uint32_t user = 0; user < USER_COUNT; user++) XamInputSetState(user, 0, &vibration);
}
