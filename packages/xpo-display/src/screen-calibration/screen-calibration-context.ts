import { createContext, useContext } from "react";
import type { SafeAreaMargins } from "react-native";

export type ScreenCalibrationState = {
  margins: SafeAreaMargins;
  adjust: (widerSteps: number, tallerSteps: number) => void;
  reset: () => void;
  save: () => void;
  cancel: () => void;
};

export const ScreenCalibrationContext = createContext<ScreenCalibrationState | null>(null);

export function useScreenCalibration() {
  const state = useContext(ScreenCalibrationContext);
  if (!state) throw new Error("useScreenCalibration must be used inside <ScreenCalibration>");
  return state;
}
