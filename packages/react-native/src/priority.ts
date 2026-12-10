/// <reference path="./react-reconciler.d.ts" />
import { DefaultEventPriority, NoEventPriority } from "react-reconciler/constants";

let currentPriority: number = NoEventPriority;

export function setCurrentUpdatePriority(priority: number) {
  currentPriority = priority;
}

export function getCurrentUpdatePriority() {
  return currentPriority;
}

export function resolveUpdatePriority() {
  return currentPriority || DefaultEventPriority;
}

export function runWithPriority<T>(priority: number, run: () => T) {
  const previous = currentPriority;
  currentPriority = priority;
  try {
    return run();
  } finally {
    currentPriority = previous;
  }
}
