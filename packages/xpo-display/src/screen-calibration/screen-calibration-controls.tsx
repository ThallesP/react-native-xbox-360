import { StyleSheet, Text, type TextProps } from "react-native";

export function ScreenCalibrationControls({ style, children, ...props }: TextProps) {
  return (
    <Text style={[styles.controls, style]} {...props}>
      {children ?? "← → width   ↑ ↓ height   A save   B cancel   X reset"}
    </Text>
  );
}

const styles = StyleSheet.create({
  controls: { fontSize: 14, color: "#A1A1AA", textAlign: "center" },
});
