import type { ReactNode } from "react";
import { useSafeAreaInsets, View, type ViewProps } from "react-native";

export { useSafeAreaInsets, type EdgeInsets } from "react-native";

export type Edge = "top" | "right" | "bottom" | "left";

export type SafeAreaViewProps = ViewProps & { edges?: Edge[] };

export function SafeAreaProvider({ children }: { children?: ReactNode }) {
  return children;
}

export function SafeAreaView({ edges = ["top", "right", "bottom", "left"], style, ...props }: SafeAreaViewProps) {
  const insets = useSafeAreaInsets();
  const padding = {
    paddingTop: edges.includes("top") ? insets.top : undefined,
    paddingRight: edges.includes("right") ? insets.right : undefined,
    paddingBottom: edges.includes("bottom") ? insets.bottom : undefined,
    paddingLeft: edges.includes("left") ? insets.left : undefined,
  };
  return <View {...props} style={[style, padding]} />;
}
