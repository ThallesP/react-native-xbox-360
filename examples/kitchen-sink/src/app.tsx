import { useState } from "react";
import { ActivityIndicator, FlatList, Image, Modal, Pressable, StyleSheet, Switch, Text, TextInput, TouchableOpacity, View } from "react-native";
import logo from "./logo.png";

const rows = Array.from({ length: 30 }, (_, index) => ({ id: String(index), title: `Row ${index + 1}` }));

export function App() {
  const [isOn, setOn] = useState(true);
  const [count, setCount] = useState(0);
  const [isModalOpen, setModalOpen] = useState(false);
  const [name, setName] = useState("");

  return (
    <View style={styles.screen}>
      <View style={styles.column}>
        <Image source={logo} style={styles.logo} />
        <Text style={styles.title}>
          Kitchen <Text style={styles.accent}>Sink</Text>
        </Text>
        <TouchableOpacity hasTVPreferredFocus onPress={() => setCount(count + 1)} style={styles.button}>
          <Text style={styles.buttonLabel}>Pressed {count} times</Text>
        </TouchableOpacity>
        <View style={styles.row}>
          <Text style={styles.label}>Switch</Text>
          <Switch value={isOn} onValueChange={setOn} />
        </View>
        <TextInput value={name} onChangeText={setName} placeholder="Your name" placeholderTextColor="#71717a" style={styles.input} />
        <Pressable onPress={() => setModalOpen(true)} style={({ focused }) => [styles.button, focused && styles.focused]}>
          <Text style={styles.buttonLabel}>Open modal</Text>
        </Pressable>
        <ActivityIndicator size="large" color="#a1a1aa" />
      </View>
      <FlatList
        style={styles.list}
        data={rows}
        keyExtractor={(row) => row.id}
        ItemSeparatorComponent={() => <View style={styles.separator} />}
        renderItem={({ item }) => (
          <Pressable style={({ focused }) => [styles.listRow, focused && styles.focused]}>
            <Text style={styles.label}>{item.title}</Text>
          </Pressable>
        )}
      />
      <Modal visible={isModalOpen} transparent onRequestClose={() => setModalOpen(false)}>
        <View style={styles.backdrop}>
          <View style={styles.dialog}>
            <Text style={styles.title}>A modal</Text>
            <Text style={styles.label}>Focus stays inside until it closes.</Text>
            <Pressable hasTVPreferredFocus onPress={() => setModalOpen(false)} style={({ focused }) => [styles.button, focused && styles.focused]}>
              <Text style={styles.buttonLabel}>Close</Text>
            </Pressable>
          </View>
        </View>
      </Modal>
    </View>
  );
}

const styles = StyleSheet.create({
  screen: { flex: 1, flexDirection: "row", backgroundColor: "#09090b", padding: 32, gap: 32 },
  column: { width: 360, gap: 16 },
  logo: { width: 64, height: 64, borderRadius: 14 },
  title: { fontSize: 28, fontWeight: "700", color: "#fafafa" },
  accent: { color: "#34d399" },
  button: { paddingHorizontal: 18, paddingVertical: 10, borderRadius: 10, backgroundColor: "#27272a", borderWidth: 2, borderColor: "transparent", alignSelf: "flex-start" },
  focused: { borderColor: "#5b8cff" },
  buttonLabel: { fontSize: 15, color: "#fafafa", fontWeight: "600" },
  row: { flexDirection: "row", alignItems: "center", justifyContent: "space-between" },
  label: { fontSize: 15, color: "#d4d4d8" },
  input: { height: 40, paddingHorizontal: 12, paddingTop: 10, borderRadius: 8, backgroundColor: "#18181b", borderWidth: 1, borderColor: "#3f3f46", color: "#fafafa", fontSize: 15 },
  list: { flex: 1, backgroundColor: "#18181b", borderRadius: 12 },
  listRow: { paddingHorizontal: 16, paddingVertical: 12, borderRadius: 8, borderWidth: 2, borderColor: "transparent" },
  separator: { height: 1, backgroundColor: "#27272a", marginHorizontal: 12 },
  backdrop: { flex: 1, backgroundColor: "rgba(0,0,0,0.6)", alignItems: "center", justifyContent: "center" },
  dialog: { width: 420, padding: 24, gap: 12, borderRadius: 16, backgroundColor: "#18181b", borderWidth: 1, borderColor: "#3f3f46" },
});
