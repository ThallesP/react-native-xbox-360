import { StyleSheet, View, type ViewProps } from "react-native";
import { useCalibratedInsets } from "./use-calibrated-insets";

export function ScreenCalibrationFrame({ style, ...props }: ViewProps) {
  const insets = useCalibratedInsets();
  return <View style={[styles.frame, insets, style]} {...props} />;
}

const styles = StyleSheet.create({
  frame: { position: "absolute", borderWidth: 2, borderColor: "#FFFFFF" },
});
