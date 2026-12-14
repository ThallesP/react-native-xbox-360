import { useEffect, useState } from "react";
import { AppRegistry, ScrollView, StyleSheet, Text, View } from "react-native";
import { runNetChecks } from "../../tests/net/net-checks";
import server from "./server.json";

function NetCheck() {
  const [lines, setLines] = useState<string[]>([]);

  useEffect(() => {
    function report(line: string) {
      console.log(`net-check: ${line}`);
      setLines((current) => [...current, line]);
    }
    runNetChecks(server, report).catch((error: Error) => report(`FAIL crashed ${error.message}`));
  }, []);

  return (
    <View style={styles.screen}>
      <Text style={styles.title}>Networking on the Xbox 360</Text>
      <Text style={styles.subtitle}>{`${server.host}:${server.port}`}</Text>
      <ScrollView style={styles.list}>
        {lines.slice(-20).map((line, index) => (
          <Text key={index} style={line.startsWith("FAIL") ? styles.failed : styles.line}>
            {line}
          </Text>
        ))}
      </ScrollView>
    </View>
  );
}

const styles = StyleSheet.create({
  screen: { flex: 1, backgroundColor: "#09090b", padding: 48 },
  title: { color: "#fafafa", fontSize: 28, fontWeight: "700" },
  subtitle: { color: "#a1a1aa", fontSize: 16, marginTop: 4, marginBottom: 16 },
  list: { flex: 1 },
  line: { color: "#d4d4d8", fontSize: 16, fontFamily: "JetBrains Mono", lineHeight: 26 },
  failed: { color: "#f87171", fontSize: 16, fontFamily: "JetBrains Mono", lineHeight: 26 },
});

AppRegistry.registerComponent("net-check", () => NetCheck);
