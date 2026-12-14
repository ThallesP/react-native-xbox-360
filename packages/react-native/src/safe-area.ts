import { useSyncExternalStore } from "react";
import { useWindowDimensions } from "./platform";

export type EdgeInsets = { top: number; right: number; bottom: number; left: number };

export type SafeAreaMargins = { horizontal: number; vertical: number };

const DEFAULT_MARGINS: SafeAreaMargins = { horizontal: 0.025, vertical: 0.025 };

let margins = DEFAULT_MARGINS;
const listeners = new Set<() => void>();

function subscribe(listener: () => void) {
  listeners.add(listener);
  return () => listeners.delete(listener);
}

function getMargins() {
  return margins;
}

export const SafeArea = {
  defaultMargins: DEFAULT_MARGINS,
  getMargins,
  setMargins(next: SafeAreaMargins) {
    margins = next;
    for (const listener of listeners) listener();
  },
  addChangeListener(listener: () => void) {
    const unsubscribe = subscribe(listener);
    return { remove: unsubscribe };
  },
};

export function insetsFor(width: number, height: number, { horizontal, vertical }: SafeAreaMargins): EdgeInsets {
  const left = Math.round(width * horizontal);
  const top = Math.round(height * vertical);
  return { top, right: left, bottom: top, left };
}

export function useSafeAreaInsets(): EdgeInsets {
  const { width, height } = useWindowDimensions();
  const current = useSyncExternalStore(subscribe, getMargins);
  return insetsFor(width, height, current);
}
