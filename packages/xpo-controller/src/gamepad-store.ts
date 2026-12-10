import { disconnectedGamepad, gamepadFromRaw, type Gamepad } from "./gamepad";

type RawListener = (
  userIndex: number,
  isConnected: boolean,
  buttons: number,
  leftTrigger: number,
  rightTrigger: number,
  leftX: number,
  leftY: number,
  rightX: number,
  rightY: number,
) => void;

type GamepadStoreNative = { controllerSetListener(listener: RawListener | null): void };

declare const __xpo: GamepadStoreNative;

export type GamepadListener = (gamepad: Gamepad) => void;

const listeners = new Set<GamepadListener>();
let gamepads = [0, 1, 2, 3].map(disconnectedGamepad);

function isSameInput(previous: Gamepad, next: Gamepad) {
  return JSON.stringify(previous) === JSON.stringify(next);
}

const handleRawState: RawListener = (userIndex, ...raw) => {
  const gamepad = gamepadFromRaw(userIndex, ...raw);
  if (isSameInput(gamepads[userIndex], gamepad)) return;
  gamepads = gamepads.with(userIndex, gamepad);
  for (const listener of listeners) listener(gamepad);
};

export function addGamepadListener(listener: GamepadListener) {
  if (listeners.size === 0) __xpo.controllerSetListener(handleRawState);
  listeners.add(listener);
  return {
    remove() {
      listeners.delete(listener);
      if (listeners.size === 0) __xpo.controllerSetListener(null);
    },
  };
}

export function subscribeToGamepads(onChange: () => void) {
  const { remove } = addGamepadListener(onChange);
  return remove;
}

export function currentGamepads() {
  return gamepads;
}
