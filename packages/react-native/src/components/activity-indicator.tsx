import { createElement } from "react";
import type { StyleProp, ViewStyle } from "../style-sheet";

export type ActivityIndicatorProps = {
  size?: "small" | "large" | number;
  color?: string;
  animating?: boolean;
  style?: StyleProp<ViewStyle>;
};

const SIZES = { small: 20, large: 36 };

export function ActivityIndicator({ size = "small", color = "#999999", animating = true, style }: ActivityIndicatorProps) {
  const dimension = typeof size === "number" ? size : SIZES[size];
  if (!animating) return null;
  return createElement("RCTActivityIndicator", { style: [{ width: dimension, height: dimension, color }, style] });
}
