/// <reference path="./react-reconciler.d.ts" />
import { DiscreteEventPriority } from "react-reconciler/constants";
import type { AnyProps } from "./encode-props";
import { HANDLER_PROP, toReactEvent } from "./event-props";
import { EVENT_NAMES, type EventName } from "./prop-names";
import { runWithPriority } from "./priority";

export type NativeEvent = {
  type: EventName;
  target: number;
  values: number[];
  text: string;
};

type EventTarget = { props: AnyProps };

const targetsByTag = new Map<number, EventTarget>();

export function registerEventTarget(tag: number, target: EventTarget) {
  targetsByTag.set(tag, target);
}

export function unregisterEventTarget(tag: number) {
  targetsByTag.delete(tag);
}

globalThis.__rnxDispatchEvent = (tag, event, values, text) => {
  const type = EVENT_NAMES[event];
  const handler = targetsByTag.get(tag)?.props[HANDLER_PROP[type]];
  if (typeof handler !== "function") return;
  const nativeEvent: NativeEvent = { type, target: tag, values, text };
  runWithPriority(DiscreteEventPriority, () => handler(toReactEvent[type](nativeEvent)));
};
