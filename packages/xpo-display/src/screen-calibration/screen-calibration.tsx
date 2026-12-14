import { useEffect, useRef, useState } from "react";
import { BackHandler, SafeArea, StyleSheet, useTVEventHandler, View, type HWEvent, type SafeAreaMargins, type ViewProps } from "react-native";
import { clampMargin, saveScreenMarginsAsync } from "../screen-margins";
import { ScreenCalibrationContext } from "./screen-calibration-context";

const DEFAULT_STEP = 0.005;

const STEPS_BY_BUTTON: Partial<Record<HWEvent["eventType"], [number, number]>> = {
  right: [1, 0],
  left: [-1, 0],
  up: [0, 1],
  down: [0, -1],
};

export type ScreenCalibrationProps = ViewProps & {
  onSave?: (margins: SafeAreaMargins) => void;
  onCancel?: () => void;
  step?: number;
};

export function ScreenCalibration({ onSave, onCancel, step = DEFAULT_STEP, style, children, ...props }: ScreenCalibrationProps) {
  const [margins, setMargins] = useState(SafeArea.getMargins);
  const marginsRef = useRef(margins);
  marginsRef.current = margins;

  function adjust(widerSteps: number, tallerSteps: number) {
    setMargins((current) => ({
      horizontal: clampMargin(current.horizontal - widerSteps * step),
      vertical: clampMargin(current.vertical - tallerSteps * step),
    }));
  }

  function reset() {
    setMargins(SafeArea.defaultMargins);
  }

  function save() {
    void saveScreenMarginsAsync(marginsRef.current);
    onSave?.(marginsRef.current);
  }

  function cancel() {
    onCancel?.();
  }

  useTVEventHandler((event) => {
    if (event.eventKeyAction !== 0) return;
    if (event.eventType === "x") return reset();
    const steps = STEPS_BY_BUTTON[event.eventType];
    if (steps) adjust(steps[0], steps[1]);
  });

  const cancelRef = useRef(cancel);
  cancelRef.current = cancel;
  useEffect(() => {
    const subscription = BackHandler.addEventListener("hardwareBackPress", () => {
      cancelRef.current();
      return true;
    });
    return () => subscription.remove();
  }, []);

  return (
    <ScreenCalibrationContext.Provider value={{ margins, adjust, reset, save, cancel }}>
      <View focusable hasTVPreferredFocus focusScope onPress={save} style={[styles.screen, style]} {...props}>
        {children}
      </View>
    </ScreenCalibrationContext.Provider>
  );
}

const styles = StyleSheet.create({
  screen: { ...StyleSheet.absoluteFillObject, backgroundColor: "#000000" },
});
