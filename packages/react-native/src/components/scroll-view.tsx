import { createElement, type ReactNode, type Ref } from "react";
import type { NativeMethods } from "../native-methods";
import type { StyleProp, ViewStyle } from "../style-sheet";
import { View, type ViewProps } from "./view";

export type ScrollEvent = {
  nativeEvent: {
    contentOffset: { x: number; y: number };
    contentSize: { width: number; height: number };
    layoutMeasurement: { width: number; height: number };
  };
};

export type ScrollViewProps = Omit<ViewProps, "ref"> & {
  ref?: Ref<NativeMethods>;
  horizontal?: boolean;
  contentContainerStyle?: StyleProp<ViewStyle>;
  scrollEnabled?: boolean;
  showsVerticalScrollIndicator?: boolean;
  showsHorizontalScrollIndicator?: boolean;
  keyboardShouldPersistTaps?: string;
  onScroll?: (event: ScrollEvent) => void;
  scrollEventThrottle?: number;
  children?: ReactNode;
};

export function ScrollView({ horizontal = false, contentContainerStyle, children, ...props }: ScrollViewProps) {
  const contentStyle = [horizontal ? { flexDirection: "row" as const } : null, contentContainerStyle];
  return createElement("RCTScrollView", { ...props, horizontal }, <View style={contentStyle}>{children}</View>);
}
