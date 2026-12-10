import { encodeDiff, nativePropsOf, type AnyProps } from "./encode-props";
import { nativeUI } from "./native";

export type ScrollToOptions = { x?: number; y?: number; animated?: boolean };

export type NativeMethods = {
  tag: number;
  focus(): void;
  blur(): void;
  measure(callback: (x: number, y: number, width: number, height: number, pageX: number, pageY: number) => void): void;
  measureInWindow(callback: (x: number, y: number, width: number, height: number) => void): void;
  scrollTo(options: ScrollToOptions): void;
  scrollToEnd(options?: { animated?: boolean }): void;
  setNativeProps(props: AnyProps): void;
};

export function createNativeMethods(tag: number): NativeMethods {
  return {
    tag,
    focus() {
      nativeUI().focus(tag);
    },
    blur() {},
    measure(callback) {
      const [x, y, width, height, pageX, pageY] = nativeUI().measure(tag);
      callback(x, y, width, height, pageX, pageY);
    },
    measureInWindow(callback) {
      const [, , width, height, pageX, pageY] = nativeUI().measure(tag);
      callback(pageX, pageY, width, height);
    },
    scrollTo({ x = 0, y = 0, animated = true }) {
      nativeUI().scrollTo(tag, x, y, animated);
    },
    scrollToEnd({ animated = true } = {}) {
      nativeUI().scrollTo(tag, 0, Number.MAX_SAFE_INTEGER, animated);
    },
    setNativeProps(props) {
      nativeUI().setProps(tag, encodeDiff({}, nativePropsOf(props)));
    },
  };
}
