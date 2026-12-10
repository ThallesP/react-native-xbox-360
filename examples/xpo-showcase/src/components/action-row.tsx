import type { ReactNode } from "react";
import { StyleSheet, View } from "react-native";

export type ActionRowProps = { children: ReactNode };

export function ActionRow({ children }: ActionRowProps) {
  return <View style={styles.row}>{children}</View>;
}

const styles = StyleSheet.create({
  row: { flexDirection: "row", gap: 6 },
});
