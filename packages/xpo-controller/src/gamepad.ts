export const GAMEPAD_BUTTONS = {
  dpadUp: 0x0001,
  dpadDown: 0x0002,
  dpadLeft: 0x0004,
  dpadRight: 0x0008,
  start: 0x0010,
  back: 0x0020,
  leftStick: 0x0040,
  rightStick: 0x0080,
  leftShoulder: 0x0100,
  rightShoulder: 0x0200,
  a: 0x1000,
  b: 0x2000,
  x: 0x4000,
  y: 0x8000,
} as const;

export type GamepadButton = keyof typeof GAMEPAD_BUTTONS;

export type Stick = { x: number; y: number };

export type Gamepad = {
  userIndex: number;
  isConnected: boolean;
  buttons: number;
  leftStick: Stick;
  rightStick: Stick;
  leftTrigger: number;
  rightTrigger: number;
};

const LEFT_STICK_DEAD_ZONE = 7849;
const RIGHT_STICK_DEAD_ZONE = 8689;
const STICK_RANGE = 32767;

function stickAxis(value: number, deadZone: number) {
  const magnitude = Math.abs(value);
  if (magnitude < deadZone) return 0;
  const normalized = Math.min((magnitude - deadZone) / (STICK_RANGE - deadZone), 1);
  return Math.round(Math.sign(value) * normalized * 100) / 100;
}

export function disconnectedGamepad(userIndex: number): Gamepad {
  return { userIndex, isConnected: false, buttons: 0, leftStick: { x: 0, y: 0 }, rightStick: { x: 0, y: 0 }, leftTrigger: 0, rightTrigger: 0 };
}

export function gamepadFromRaw(
  userIndex: number,
  isConnected: boolean,
  buttons: number,
  leftTrigger: number,
  rightTrigger: number,
  leftX: number,
  leftY: number,
  rightX: number,
  rightY: number,
): Gamepad {
  return {
    userIndex,
    isConnected,
    buttons,
    leftStick: { x: stickAxis(leftX, LEFT_STICK_DEAD_ZONE), y: stickAxis(leftY, LEFT_STICK_DEAD_ZONE) },
    rightStick: { x: stickAxis(rightX, RIGHT_STICK_DEAD_ZONE), y: stickAxis(rightY, RIGHT_STICK_DEAD_ZONE) },
    leftTrigger: Math.round((leftTrigger / 255) * 100) / 100,
    rightTrigger: Math.round((rightTrigger / 255) * 100) / 100,
  };
}

export function isButtonPressed({ buttons }: Gamepad, button: GamepadButton) {
  return (buttons & GAMEPAD_BUTTONS[button]) !== 0;
}

export function pressedButtons({ buttons }: Gamepad) {
  return Object.entries(GAMEPAD_BUTTONS)
    .filter(([, mask]) => buttons & mask)
    .map(([button]) => button);
}
