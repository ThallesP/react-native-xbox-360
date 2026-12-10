import { useSyncExternalStore } from "react";
import { currentGamepads, subscribeToGamepads } from "./gamepad-store";

export function useGamepads() {
  return useSyncExternalStore(subscribeToGamepads, currentGamepads);
}

export function useGamepad(userIndex = 0) {
  return useSyncExternalStore(subscribeToGamepads, () => currentGamepads()[userIndex]);
}
