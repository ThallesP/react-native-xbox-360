import { StyleSheet, Text, View } from "react-native";
import { AlertCard } from "./alert/alert-card";
import { AudioCard } from "./audio/audio-card";
import { CameraCard } from "./camera/camera-card";
import { ControllerCard } from "./controller/controller-card";
import { DeviceCard } from "./device/device-card";
import { HapticsCard } from "./haptics/haptics-card";
import { MicrophoneCard } from "./microphone/microphone-card";
import { StorageCard } from "./storage/storage-card";
import { colors } from "./theme/colors";

export function App() {
  return (
    <View style={styles.screen}>
      <View style={styles.header}>
        <Text style={styles.title}>Xpo</Text>
        <Text style={styles.subtitle}>Hardware modules for React Native on Xbox 360</Text>
        <Text style={styles.hint}>D-pad moves, A presses</Text>
      </View>
      <View style={styles.row}>
        <DeviceCard />
        <ControllerCard />
        <AudioCard />
        <StorageCard />
      </View>
      <View style={styles.row}>
        <HapticsCard />
        <AlertCard />
        <MicrophoneCard />
        <CameraCard />
      </View>
    </View>
  );
}

const styles = StyleSheet.create({
  screen: { flex: 1, backgroundColor: colors.background, paddingHorizontal: 40, paddingTop: 26, paddingBottom: 30, gap: 14 },
  header: { flexDirection: "row", alignItems: "baseline", gap: 12 },
  title: { fontSize: 26, fontWeight: "700", color: colors.foreground },
  subtitle: { flex: 1, fontSize: 14, color: colors.muted },
  hint: { fontSize: 12, color: colors.subtle },
  row: { flex: 1, flexDirection: "row", gap: 14 },
});
