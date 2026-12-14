import { StyleSheet, Text, type TextProps } from "react-native";

export function ScreenCalibrationTitle({ style, ...props }: TextProps) {
  return <Text style={[styles.title, style]} {...props} />;
}

const styles = StyleSheet.create({
  title: { fontSize: 28, fontWeight: "600", color: "#FFFFFF", textAlign: "center" },
});
