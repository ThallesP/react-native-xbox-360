import type { EncodedProps } from "./encode-props";

export type NativeUI = {
  create(tag: number, type: number): void;
  setProps(tag: number, props: EncodedProps): void;
  setText(tag: number, text: string): void;
  insert(parent: number, child: number, before: number): void;
  remove(parent: number, child: number): void;
  setRoot(tag: number): void;
  commit(): void;
  measure(tag: number): number[];
  focus(tag: number): void;
  scrollTo(tag: number, x: number, y: number, animated: boolean): void;
  showKeyboard(tag: number, title: string, text: string): void;
};

declare global {
  var __rnxUI: NativeUI;
  var __rnxDispatchEvent: (tag: number, event: number, values: number[], text: string) => void;
  var __rnxDispatchInput: (button: number, isPressed: boolean) => void;
}

export function nativeUI() {
  return globalThis.__rnxUI;
}
