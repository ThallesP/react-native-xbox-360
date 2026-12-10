import { Pressable } from "./pressable";
import { View } from "./view";

export type SwitchProps = {
  value?: boolean;
  onValueChange?: (value: boolean) => void;
  disabled?: boolean;
  trackColor?: { false?: string; true?: string };
  thumbColor?: string;
};

export function Switch({ value = false, onValueChange, disabled = false, trackColor = {}, thumbColor = "#ffffff" }: SwitchProps) {
  const { false: offColor = "#3f3f46", true: onColor = "#4f46e5" } = trackColor;
  return (
    <Pressable
      disabled={disabled}
      onPress={() => onValueChange?.(!value)}
      style={({ focused }) => ({
        width: 44,
        height: 24,
        borderRadius: 12,
        padding: 2,
        backgroundColor: value ? onColor : offColor,
        borderWidth: focused ? 2 : 0,
        borderColor: "#ffffff",
        justifyContent: "center",
        alignItems: value ? "flex-end" : "flex-start",
      })}
    >
      <View style={{ width: 20, height: 20, borderRadius: 10, backgroundColor: thumbColor }} />
    </Pressable>
  );
}
