import { useState, type ReactNode } from "react";
import type { StyleProp, ViewStyle } from "../style-sheet";
import { View, type PressEvent, type ViewProps } from "./view";

export type PressableState = { pressed: boolean; focused: boolean };

export type PressableProps = Omit<ViewProps, "style" | "children"> & {
  style?: StyleProp<ViewStyle> | ((state: PressableState) => StyleProp<ViewStyle>);
  children?: ReactNode | ((state: PressableState) => ReactNode);
  disabled?: boolean;
};

export function Pressable({
  style,
  children,
  disabled = false,
  focusable = true,
  onPress,
  onPressIn,
  onPressOut,
  onLongPress,
  onFocus,
  onBlur,
  ...props
}: PressableProps) {
  const [pressed, setPressed] = useState(false);
  const [focused, setFocused] = useState(false);
  const state = { pressed, focused };

  function handlePressIn(event: PressEvent) {
    setPressed(true);
    onPressIn?.(event);
  }

  function handlePressOut(event: PressEvent) {
    setPressed(false);
    onPressOut?.(event);
  }

  function handleFocus(event: PressEvent) {
    setFocused(true);
    onFocus?.(event);
  }

  function handleBlur(event: PressEvent) {
    setFocused(false);
    setPressed(false);
    onBlur?.(event);
  }

  return (
    <View
      {...props}
      onPress={disabled ? undefined : onPress}
      onLongPress={disabled ? undefined : onLongPress}
      onPressIn={handlePressIn}
      onPressOut={handlePressOut}
      focusable={focusable && !disabled}
      onFocus={handleFocus}
      onBlur={handleBlur}
      style={typeof style === "function" ? style(state) : style}
    >
      {typeof children === "function" ? children(state) : children}
    </View>
  );
}
