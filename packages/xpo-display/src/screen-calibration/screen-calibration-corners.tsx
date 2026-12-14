import { StyleSheet, View, type StyleProp, type ViewStyle } from "react-native";
import { useCalibratedInsets } from "./use-calibrated-insets";

export type ScreenCalibrationCornersProps = {
  size?: number;
  thickness?: number;
  color?: string;
  style?: StyleProp<ViewStyle>;
};

export function ScreenCalibrationCorners({ size = 56, thickness = 6, color = "#FFFFFF", style }: ScreenCalibrationCornersProps) {
  const insets = useCalibratedInsets();
  const corner = { width: size, height: size, borderColor: color };
  return (
    <View pointerEvents="none" style={[styles.area, insets]}>
      <View style={[styles.corner, corner, { top: 0, left: 0, borderTopWidth: thickness, borderLeftWidth: thickness }, style]} />
      <View style={[styles.corner, corner, { top: 0, right: 0, borderTopWidth: thickness, borderRightWidth: thickness }, style]} />
      <View style={[styles.corner, corner, { bottom: 0, left: 0, borderBottomWidth: thickness, borderLeftWidth: thickness }, style]} />
      <View style={[styles.corner, corner, { bottom: 0, right: 0, borderBottomWidth: thickness, borderRightWidth: thickness }, style]} />
    </View>
  );
}

const styles = StyleSheet.create({
  area: { position: "absolute" },
  corner: { position: "absolute" },
});
