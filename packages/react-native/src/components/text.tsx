import { createElement, type ReactNode, type Ref } from "react";
import type { NativeMethods } from "../native-methods";
import type { StyleProp, TextStyle } from "../style-sheet";
import type { LayoutEvent, PressEvent } from "./view";

export type TextProps = {
  ref?: Ref<NativeMethods>;
  style?: StyleProp<TextStyle>;
  children?: ReactNode;
  numberOfLines?: number;
  ellipsizeMode?: "head" | "middle" | "tail" | "clip";
  selectable?: boolean;
  testID?: string;
  accessibilityRole?: string;
  onPress?: (event: PressEvent) => void;
  onLayout?: (event: LayoutEvent) => void;
};

export function Text(props: TextProps) {
  return createElement("RCTText", props);
}
