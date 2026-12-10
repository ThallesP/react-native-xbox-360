import { getStatusAsync } from "xpo-microphone";
import { Card } from "../components/card";
import { ValueRow } from "../components/value-row";
import { usePolled } from "../hooks/use-polled";

function loadMicrophoneStatus() {
  return getStatusAsync(0);
}

function hex(value: number) {
  return `0x${value.toString(16).toUpperCase().padStart(8, "0")}`;
}

export function MicrophoneCard() {
  const status = usePolled(loadMicrophoneStatus, 2000);
  if (!status) return <Card title="Microphone" packageName="xpo-microphone" status="reading" tone="muted" />;
  const isAvailable = status.isHeadsetConnected || status.isMicArrayConnected;

  return (
    <Card title="Microphone" packageName="xpo-microphone" status={isAvailable ? "available" : "not available"} tone={isAvailable ? "success" : "muted"}>
      <ValueRow label="Headset" value={status.isHeadsetConnected ? "connected" : "not connected"} />
      <ValueRow label="Controller voice port" value={status.isControllerVoiceCapable ? "yes" : "no"} />
      <ValueRow label="Kinect mic array" value={status.isMicArrayConnected ? "connected" : "not connected"} />
      <ValueRow label="Voice channel" value={status.voiceError === null ? "open" : `closed ${hex(status.voiceError)}`} />
    </Card>
  );
}
