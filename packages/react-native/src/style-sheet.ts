type DimensionValue = number | `${number}%` | "auto";
type ColorValue = string;
type FlexAlign = "auto" | "flex-start" | "center" | "flex-end" | "stretch" | "baseline" | "space-between" | "space-around";

export type TransformEntry =
  | { translateX: number }
  | { translateY: number }
  | { scale: number }
  | { scaleX: number }
  | { scaleY: number };

export type ViewStyle = {
  display?: "flex" | "none";
  flexDirection?: "row" | "column" | "row-reverse" | "column-reverse";
  flexWrap?: "wrap" | "nowrap" | "wrap-reverse";
  justifyContent?: "flex-start" | "center" | "flex-end" | "space-between" | "space-around" | "space-evenly";
  alignItems?: FlexAlign;
  alignSelf?: FlexAlign;
  alignContent?: FlexAlign;
  flex?: number;
  flexGrow?: number;
  flexShrink?: number;
  flexBasis?: DimensionValue;
  position?: "relative" | "absolute";
  top?: DimensionValue;
  right?: DimensionValue;
  bottom?: DimensionValue;
  left?: DimensionValue;
  width?: DimensionValue;
  height?: DimensionValue;
  minWidth?: DimensionValue;
  minHeight?: DimensionValue;
  maxWidth?: DimensionValue;
  maxHeight?: DimensionValue;
  margin?: DimensionValue;
  marginTop?: DimensionValue;
  marginRight?: DimensionValue;
  marginBottom?: DimensionValue;
  marginLeft?: DimensionValue;
  marginHorizontal?: DimensionValue;
  marginVertical?: DimensionValue;
  padding?: DimensionValue;
  paddingTop?: DimensionValue;
  paddingRight?: DimensionValue;
  paddingBottom?: DimensionValue;
  paddingLeft?: DimensionValue;
  paddingHorizontal?: DimensionValue;
  paddingVertical?: DimensionValue;
  borderWidth?: number;
  borderTopWidth?: number;
  borderRightWidth?: number;
  borderBottomWidth?: number;
  borderLeftWidth?: number;
  gap?: number;
  rowGap?: number;
  columnGap?: number;
  aspectRatio?: number;
  overflow?: "visible" | "hidden" | "scroll";
  zIndex?: number;
  backgroundColor?: ColorValue;
  borderColor?: ColorValue;
  borderTopColor?: ColorValue;
  borderRightColor?: ColorValue;
  borderBottomColor?: ColorValue;
  borderLeftColor?: ColorValue;
  borderRadius?: number;
  borderTopLeftRadius?: number;
  borderTopRightRadius?: number;
  borderBottomLeftRadius?: number;
  borderBottomRightRadius?: number;
  opacity?: number;
  transform?: TransformEntry[];
};

export type TextStyle = ViewStyle & {
  color?: ColorValue;
  fontSize?: number;
  fontWeight?: "normal" | "bold" | "100" | "200" | "300" | "400" | "500" | "600" | "700" | "800" | "900" | number;
  fontFamily?: string;
  fontStyle?: "normal" | "italic";
  lineHeight?: number;
  letterSpacing?: number;
  textAlign?: "auto" | "left" | "center" | "right" | "justify";
  textDecorationLine?: "none" | "underline" | "line-through" | "underline line-through";
};

export type ImageStyle = ViewStyle & {
  tintColor?: ColorValue;
  resizeMode?: "cover" | "contain" | "stretch" | "center";
};

export type StyleProp<T> = T | null | undefined | false | readonly StyleProp<T>[];

type NamedStyles<T> = { [P in keyof T]: ViewStyle | TextStyle | ImageStyle };

export function flattenStyle(style: unknown): Record<string, unknown> {
  if (!style) return {};
  if (!Array.isArray(style)) return typeof style === "object" ? { ...style } : {};
  return style.reduce<Record<string, unknown>>((merged, entry) => Object.assign(merged, flattenStyle(entry)), {});
}

const absoluteFill = { position: "absolute", left: 0, right: 0, top: 0, bottom: 0 } satisfies ViewStyle;

export const StyleSheet = {
  hairlineWidth: 1,
  absoluteFill,
  absoluteFillObject: absoluteFill,
  create<T extends NamedStyles<T>>(styles: T & NamedStyles<T>): T {
    return styles;
  },
  flatten<T>(style: StyleProp<T>): T {
    return flattenStyle(style) as T;
  },
  compose<T>(first: StyleProp<T>, second: StyleProp<T>): StyleProp<T> {
    if (first && second) return [first, second];
    return first || second;
  },
};
