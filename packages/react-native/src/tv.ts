import { useEffect, useRef } from "react";
import "./native";

export const TV_BUTTONS = [
  "up",
  "down",
  "left",
  "right",
  "select",
  "back",
  "menu",
  "x",
  "y",
  "leftShoulder",
  "rightShoulder",
  "leftTrigger",
  "rightTrigger",
  "leftStick",
  "rightStick",
] as const;

export type TVButton = (typeof TV_BUTTONS)[number];

export type HWEvent = { eventType: TVButton; eventKeyAction: 0 | 1 };

type TVListener = (event: HWEvent) => void;
type BackListener = () => boolean | null | undefined;

const tvListeners = new Set<TVListener>();
const backListeners: BackListener[] = [];

globalThis.__rnxDispatchInput = (button, isPressed) => {
  const eventType = TV_BUTTONS[button];
  const event: HWEvent = { eventType, eventKeyAction: isPressed ? 0 : 1 };
  for (const listener of tvListeners) listener(event);
  if (eventType !== "back" || !isPressed) return;
  for (const listener of [...backListeners].reverse()) {
    if (listener()) return;
  }
};

export const TVEventHandler = {
  addListener(listener: TVListener) {
    tvListeners.add(listener);
    return { remove: () => tvListeners.delete(listener) };
  },
};

export function useTVEventHandler(listener: TVListener) {
  const listenerRef = useRef(listener);
  listenerRef.current = listener;
  useEffect(() => {
    const subscription = TVEventHandler.addListener((event) => listenerRef.current(event));
    return () => {
      subscription.remove();
    };
  }, []);
}

export const BackHandler = {
  addEventListener(_eventName: "hardwareBackPress", listener: BackListener) {
    backListeners.push(listener);
    return {
      remove() {
        const index = backListeners.indexOf(listener);
        if (index >= 0) backListeners.splice(index, 1);
      },
    };
  },
  exitApp() {},
};
