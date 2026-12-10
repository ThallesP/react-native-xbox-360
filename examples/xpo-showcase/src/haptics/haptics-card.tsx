import { useState } from "react";
import * as Haptics from "xpo-haptics";
import { ActionButton } from "../components/action-button";
import { ActionRow } from "../components/action-row";
import { Card } from "../components/card";
import { Spacer } from "../components/spacer";
import { ValueRow } from "../components/value-row";
import { usePolled } from "../hooks/use-polled";

export function HapticsCard() {
  const isAvailable = usePolled(Haptics.isAvailableAsync, 2000);
  const [lastEffect, setLastEffect] = useState("none");

  function playImpact(style: Haptics.ImpactFeedbackStyle) {
    setLastEffect(`impact ${style}`);
    Haptics.impactAsync(style);
  }

  function playNotification(type: Haptics.NotificationFeedbackType) {
    setLastEffect(`notification ${type}`);
    Haptics.notificationAsync(type);
  }

  return (
    <Card title="Haptics" packageName="xpo-haptics" status={isAvailable ? "rumble ready" : "no controller"} tone={isAvailable ? "success" : "warning"}>
      <ValueRow label="Last effect" value={lastEffect} />
      <ValueRow label="Motors" value="left low, right high" />
      <Spacer />
      <ActionRow>
        <ActionButton label="Light" onPress={() => playImpact(Haptics.ImpactFeedbackStyle.Light)} />
        <ActionButton label="Medium" onPress={() => playImpact(Haptics.ImpactFeedbackStyle.Medium)} />
        <ActionButton label="Heavy" onPress={() => playImpact(Haptics.ImpactFeedbackStyle.Heavy)} />
      </ActionRow>
      <ActionRow>
        <ActionButton label="Success" onPress={() => playNotification(Haptics.NotificationFeedbackType.Success)} />
        <ActionButton label="Error" onPress={() => playNotification(Haptics.NotificationFeedbackType.Error)} />
      </ActionRow>
    </Card>
  );
}
