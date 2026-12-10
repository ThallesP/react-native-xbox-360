import { StyleSheet, Text, View } from "react-native";
import { colors, fonts } from "../theme/colors";

export type ValueRowProps = { label: string; value: string | number };

export function ValueRow({ label, value }: ValueRowProps) {
  return (
    <View style={styles.row}>
      <Text style={styles.label}>{label}</Text>
      <Text style={styles.value} numberOfLines={1}>
        {value}
      </Text>
    </View>
  );
}

const styles = StyleSheet.create({
  row: { flexDirection: "row", alignItems: "center", gap: 8 },
  label: { fontSize: 12, color: colors.muted },
  value: { flex: 1, fontSize: 12, color: colors.foreground, fontFamily: fonts.mono, textAlign: "right" },
});
