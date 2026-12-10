import { createElement, type ReactNode, type Ref } from "react";
import type { NativeMethods } from "../native-methods";
import type { StyleProp, ViewStyle } from "../style-sheet";

export type LayoutEvent = { nativeEvent: { layout: { x: number; y: number; width: number; height: number } } };
export type PressEvent = { nativeEvent: { target: number }; target: number };

export type ViewProps = {
  ref?: Ref<NativeMethods>;
  style?: StyleProp<ViewStyle>;
  children?: ReactNode;
  focusable?: boolean;
  hasTVPreferredFocus?: boolean;
  pointerEvents?: "auto" | "none" | "box-none" | "box-only";
  nextFocusUp?: number;
  nextFocusDown?: number;
  nextFocusLeft?: number;
  nextFocusRight?: number;
  focusScope?: boolean;
  testID?: string;
  nativeID?: string;
  accessible?: boolean;
  accessibilityLabel?: string;
  accessibilityRole?: string;
  onLayout?: (event: LayoutEvent) => void;
  onFocus?: (event: PressEvent) => void;
  onBlur?: (event: PressEvent) => void;
  onPress?: (event: PressEvent) => void;
  onPressIn?: (event: PressEvent) => void;
  onPressOut?: (event: PressEvent) => void;
  onLongPress?: (event: PressEvent) => void;
};

export function View(props: ViewProps) {
  return createElement("RCTView", props);
}
