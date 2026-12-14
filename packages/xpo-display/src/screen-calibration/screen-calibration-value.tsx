import type { ReactNode } from "react";
import { StyleSheet, Text, type SafeAreaMargins, type TextProps } from "react-native";
import { useScreenCalibration } from "./screen-calibration-context";

export type ScreenCalibrationValueProps = Omit<TextProps, "children"> & {
  children?: (margins: SafeAreaMargins) => ReactNode;
};

function percent(margin: number) {
  return `${(100 - margin * 200).toFixed(0)}%`;
}

export function ScreenCalibrationValue({ children, style, ...props }: ScreenCalibrationValueProps) {
  const { margins } = useScreenCalibration();
  return (
    <Text style={[styles.value, style]} {...props}>
      {children ? children(margins) : `${percent(margins.horizontal)} wide · ${percent(margins.vertical)} tall`}
    </Text>
  );
}

const styles = StyleSheet.create({
  value: { fontSize: 18, fontFamily: "JetBrains Mono", color: "#FFFFFF", textAlign: "center" },
});
