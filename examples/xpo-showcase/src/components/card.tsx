import type { ReactNode } from "react";
import { StyleSheet, Text, View } from "react-native";
import { colors } from "../theme/colors";

export type CardTone = "success" | "warning" | "muted";

export type CardProps = { title: string; packageName: string; status: string; tone?: CardTone; children?: ReactNode };

const toneColors: Record<CardTone, string> = { success: colors.success, warning: colors.warning, muted: colors.subtle };

export function Card({ title, packageName, status, tone = "success", children }: CardProps) {
  return (
    <View style={styles.card}>
      <View style={styles.header}>
        <Text style={styles.title}>{title}</Text>
        <View style={[styles.dot, { backgroundColor: toneColors[tone] }]} />
        <Text style={[styles.status, { color: toneColors[tone] }]}>{status}</Text>
      </View>
      <Text style={styles.packageName}>{packageName}</Text>
      <View style={styles.body}>{children}</View>
    </View>
  );
}

const styles = StyleSheet.create({
  card: { flex: 1, backgroundColor: colors.card, borderRadius: 12, borderWidth: 1, borderColor: colors.border, paddingHorizontal: 14, paddingVertical: 12 },
  header: { flexDirection: "row", alignItems: "center", gap: 6 },
  title: { flex: 1, fontSize: 16, fontWeight: "600", color: colors.foreground },
  dot: { width: 6, height: 6, borderRadius: 3 },
  status: { fontSize: 11, fontWeight: "500" },
  packageName: { fontSize: 11, color: colors.subtle, fontFamily: "JetBrains Mono", marginTop: 1 },
  body: { flex: 1, marginTop: 10, gap: 5 },
});
