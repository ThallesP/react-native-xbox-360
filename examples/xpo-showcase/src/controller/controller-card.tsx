import { StyleSheet, View } from "react-native";
import { getConnectedControllersAsync, isButtonPressed, pressedButtons, useGamepad, type ControllerInfo, type Stick as StickPosition } from "xpo-controller";
import { Card } from "../components/card";
import { ValueRow } from "../components/value-row";
import { usePolled } from "../hooks/use-polled";
import { Stick } from "./stick";
import { Trigger } from "./trigger";

function stickLabel({ x, y }: StickPosition) {
  return `${x.toFixed(2)}, ${y.toFixed(2)}`;
}

function controllerLabel({ userIndex, kind, isWireless, battery }: ControllerInfo) {
  const connection = isWireless ? "wireless" : "wired";
  return `P${userIndex + 1} ${kind} ${connection} ${battery ? battery.level : "battery n/a"}`;
}

export function ControllerCard() {
  const gamepad = useGamepad(0);
  const controllers = usePolled(getConnectedControllersAsync, 2000);
  const pressed = pressedButtons(gamepad);

  return (
    <Card title="Controller" packageName="xpo-controller" status={gamepad.isConnected ? "player 1 live" : "no controller"} tone={gamepad.isConnected ? "success" : "warning"}>
      <View style={styles.sticks}>
        <Trigger value={gamepad.leftTrigger} />
        <Stick position={gamepad.leftStick} isPressed={isButtonPressed(gamepad, "leftStick")} />
        <Stick position={gamepad.rightStick} isPressed={isButtonPressed(gamepad, "rightStick")} />
        <Trigger value={gamepad.rightTrigger} />
      </View>
      <ValueRow label="Left stick" value={stickLabel(gamepad.leftStick)} />
      <ValueRow label="Right stick" value={stickLabel(gamepad.rightStick)} />
      <ValueRow label="Triggers" value={`${gamepad.leftTrigger.toFixed(2)}, ${gamepad.rightTrigger.toFixed(2)}`} />
      <ValueRow label="Buttons" value={pressed.length ? pressed.join(" ") : "none"} />
      <ValueRow label="Connected" value={controllers ? controllers.length : "reading"} />
      {controllers?.map((controller) => <ValueRow key={controller.userIndex} label="" value={controllerLabel(controller)} />)}
    </Card>
  );
}

const styles = StyleSheet.create({
  sticks: { flexDirection: "row", alignItems: "center", justifyContent: "center", gap: 14, marginBottom: 4 },
});
