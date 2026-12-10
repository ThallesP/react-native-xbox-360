import { Pressable, StyleSheet, Text } from "react-native";
import { colors } from "../theme/colors";

export type ActionButtonProps = { label: string; onPress: () => void; hasTVPreferredFocus?: boolean };

export function ActionButton({ label, onPress, hasTVPreferredFocus = false }: ActionButtonProps) {
  return (
    <Pressable
      onPress={onPress}
      hasTVPreferredFocus={hasTVPreferredFocus}
      style={({ focused, pressed }) => [styles.button, focused && styles.focused, pressed && styles.pressed]}
    >
      <Text style={styles.label} numberOfLines={1}>
        {label}
      </Text>
    </Pressable>
  );
}

const styles = StyleSheet.create({
  button: { flex: 1, height: 30, borderRadius: 8, borderWidth: 1.5, borderColor: "transparent", backgroundColor: colors.raised, alignItems: "center", justifyContent: "center", paddingHorizontal: 6 },
  focused: { borderColor: colors.focus, backgroundColor: "#1d2740" },
  pressed: { backgroundColor: colors.primary },
  label: { fontSize: 12, fontWeight: "500", color: colors.foreground },
});
