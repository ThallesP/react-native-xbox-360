import { expect, test } from "bun:test";
import { installFakeNativeUI } from "./fake-native-ui";

const fake = installFakeNativeUI();
const { render, View, Text, Pressable, StyleSheet } = await import("../src/index");
const { useState } = await import("react");

const styles = StyleSheet.create({
  root: { flex: 1, backgroundColor: "#09090b", padding: 16 },
  title: { color: "#fafafa", fontSize: 24, fontWeight: "600" },
});

function Counter() {
  const [count, setCount] = useState(0);
  return (
    <View style={styles.root}>
      <Text style={styles.title}>
        Count: <Text style={{ color: "red" }}>{count}</Text>
      </Text>
      <Pressable onPress={() => setCount(count + 1)} style={({ focused }) => ({ opacity: focused ? 1 : 0.5 })}>
        <Text>Increment</Text>
      </Pressable>
    </View>
  );
}

test("renders a tree and handles a press", async () => {
  render(<Counter />);
  await new Promise((resolve) => setTimeout(resolve, 20));
  console.log(fake.tree());
  expect(fake.tree()).toContain('"Count: "');
  expect(fake.tree()).toContain("VirtualText");
  const pressable = [...fake.nodes.values()].find((node) => node.props.focusable === 1);
  expect(pressable).toBeDefined();
  globalThis.__rnxDispatchEvent(pressable!.tag, 4, [], "");
  globalThis.__rnxDispatchEvent(pressable!.tag, 0, [], "");
  await new Promise((resolve) => setTimeout(resolve, 20));
  console.log(fake.tree());
  expect(fake.tree()).toContain('"1"');
  expect(fake.tree()).toContain("opacity=1");
});
