import { StyleSheet, View } from "react-native";
import type { Stick as StickPosition } from "xpo-controller";
import { colors } from "../theme/colors";

export type StickProps = { position: StickPosition; isPressed: boolean };

const SIZE = 56;
const KNOB = 14;
const TRAVEL = (SIZE - KNOB) / 2;

export function Stick({ position, isPressed }: StickProps) {
  const knobPosition = { left: TRAVEL + position.x * TRAVEL, top: TRAVEL - position.y * TRAVEL };
  return (
    <View style={styles.well}>
      <View style={[styles.knob, knobPosition, isPressed && styles.pressed]} />
    </View>
  );
}

const styles = StyleSheet.create({
  well: { width: SIZE, height: SIZE, borderRadius: SIZE / 2, backgroundColor: colors.raised, borderWidth: 1, borderColor: colors.border },
  knob: { position: "absolute", width: KNOB, height: KNOB, borderRadius: KNOB / 2, backgroundColor: colors.focus },
  pressed: { backgroundColor: colors.success },
});
