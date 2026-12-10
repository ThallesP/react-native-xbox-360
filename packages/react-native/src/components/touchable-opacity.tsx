import { Pressable, type PressableProps } from "./pressable";
import type { StyleProp, ViewStyle } from "../style-sheet";

export type TouchableOpacityProps = Omit<PressableProps, "style"> & {
  style?: StyleProp<ViewStyle>;
  activeOpacity?: number;
};

export function TouchableOpacity({ style, activeOpacity = 0.2, ...props }: TouchableOpacityProps) {
  return <Pressable {...props} style={({ pressed, focused }) => [style, focused && { transform: [{ scale: 1.05 }] }, pressed && { opacity: activeOpacity }]} />;
}
