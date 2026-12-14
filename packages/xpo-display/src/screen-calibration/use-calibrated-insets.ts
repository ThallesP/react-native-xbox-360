import { insetsFor, useWindowDimensions } from "react-native";
import { useScreenCalibration } from "./screen-calibration-context";

export function useCalibratedInsets() {
  const { width, height } = useWindowDimensions();
  const { margins } = useScreenCalibration();
  return insetsFor(width, height, margins);
}
