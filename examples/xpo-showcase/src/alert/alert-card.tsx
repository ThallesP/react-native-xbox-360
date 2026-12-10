import { useState } from "react";
import { Alert } from "react-native";
import { alertAsync, dismissedButtonIndex } from "xpo-alert";
import { ActionButton } from "../components/action-button";
import { ActionRow } from "../components/action-row";
import { Card } from "../components/card";
import { Spacer } from "../components/spacer";
import { ValueRow } from "../components/value-row";

const BUTTONS = ["Sounds good", "Not now"];

export function AlertCard() {
  const [result, setResult] = useState("no alert shown");

  function handleAlert() {
    setResult("message box open");
    alertAsync("Xpo alert", "This is the console's own message box, opened with XamShowMessageBoxUI.", { buttons: BUTTONS, icon: "alert" }).then(
      (pressedIndex) => setResult(pressedIndex === dismissedButtonIndex ? "dismissed" : `pressed "${BUTTONS[pressedIndex]}"`),
      (error: Error) => setResult(error.message),
    );
  }

  function handleReactNativeAlert() {
    setResult("Alert.alert open");
    Alert.alert("React Native Alert", "Alert.alert goes through the same message box.", [
      { text: "OK", onPress: () => setResult("Alert.alert pressed OK") },
      { text: "Cancel", style: "cancel", onPress: () => setResult("Alert.alert pressed Cancel") },
    ]);
  }

  return (
    <Card title="Alert" packageName="xpo-alert" status="system UI">
      <ValueRow label="Result" value={result} />
      <ValueRow label="Buttons" value="up to 3" />
      <Spacer />
      <ActionRow>
        <ActionButton label="alertAsync" onPress={handleAlert} />
        <ActionButton label="Alert.alert" onPress={handleReactNativeAlert} />
      </ActionRow>
    </Card>
  );
}
