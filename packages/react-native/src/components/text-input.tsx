import { createElement, type Ref } from "react";
import type { NativeMethods } from "../native-methods";
import type { StyleProp, TextStyle } from "../style-sheet";
import type { PressEvent } from "./view";

export type TextInputProps = {
  ref?: Ref<NativeMethods>;
  value?: string;
  defaultValue?: string;
  placeholder?: string;
  placeholderTextColor?: string;
  multiline?: boolean;
  editable?: boolean;
  secureTextEntry?: boolean;
  maxLength?: number;
  numberOfLines?: number;
  autoFocus?: boolean;
  keyboardTitle?: string;
  style?: StyleProp<TextStyle>;
  selectionColor?: string;
  testID?: string;
  onChangeText?: (text: string) => void;
  onSubmitEditing?: (event: { nativeEvent: { text: string } }) => void;
  onFocus?: (event: PressEvent) => void;
  onBlur?: (event: PressEvent) => void;
};

export function TextInput({ value, defaultValue, autoFocus = false, editable = true, ...props }: TextInputProps) {
  return createElement("RCTTextInput", {
    ...props,
    editable,
    value: value ?? defaultValue ?? "",
    focusable: editable,
    hasTVPreferredFocus: autoFocus,
  });
}
