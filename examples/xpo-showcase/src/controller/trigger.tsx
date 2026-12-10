import { StyleSheet, View } from "react-native";
import { colors } from "../theme/colors";

export type TriggerProps = { value: number };

export function Trigger({ value }: TriggerProps) {
  return (
    <View style={styles.track}>
      <View style={[styles.fill, { height: `${Math.round(value * 100)}%` }]} />
    </View>
  );
}

const styles = StyleSheet.create({
  track: { width: 10, height: 56, borderRadius: 5, backgroundColor: colors.raised, justifyContent: "flex-end", overflow: "hidden" },
  fill: { width: 10, backgroundColor: colors.warning },
});
