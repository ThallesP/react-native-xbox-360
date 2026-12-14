import { StyleSheet, Text, type TextProps } from "react-native";

export function ScreenCalibrationDescription({ style, ...props }: TextProps) {
  return <Text style={[styles.description, style]} {...props} />;
}

const styles = StyleSheet.create({
  description: { fontSize: 16, color: "#A1A1AA", textAlign: "center", maxWidth: 560 },
});
