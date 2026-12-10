import { createElement } from "react";
import type { ImageStyle, StyleProp } from "../style-sheet";
import type { LayoutEvent } from "./view";

export type ImageSource = number | { uri: string; width?: number; height?: number };

export type ImageProps = {
  source: ImageSource;
  style?: StyleProp<ImageStyle>;
  resizeMode?: "cover" | "contain" | "stretch" | "center";
  tintColor?: string;
  testID?: string;
  onLayout?: (event: LayoutEvent) => void;
};

function sourceUri(source: ImageSource) {
  if (typeof source === "number") return `asset:${source}`;
  return source.uri;
}

export function Image({ source, ...props }: ImageProps) {
  return createElement("RCTImage", { ...props, source: sourceUri(source) });
}
