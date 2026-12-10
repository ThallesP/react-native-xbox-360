import { useState } from "react";
import { getStatusAsync, getTiltAngleAsync, setTiltAngleAsync } from "xpo-camera";
import { ActionButton } from "../components/action-button";
import { ActionRow } from "../components/action-row";
import { Card } from "../components/card";
import { Spacer } from "../components/spacer";
import { ValueRow } from "../components/value-row";
import { usePolled } from "../hooks/use-polled";

const TILT_STEP_IN_DEGREES = 9;

function hex(value: number) {
  return `0x${value.toString(16).toUpperCase().padStart(8, "0")}`;
}

async function tiltBy(degrees: number) {
  const angle = await getTiltAngleAsync();
  return setTiltAngleAsync(angle + degrees);
}

export function CameraCard() {
  const status = usePolled(getStatusAsync, 2000);
  const [tilt, setTilt] = useState("not moved");

  function handleTilt(degrees: number) {
    tiltBy(degrees).then(
      (angle) => setTilt(`${angle} degrees`),
      (error: Error) => setTilt(error.message),
    );
  }

  if (!status) return <Card title="Camera" packageName="xpo-camera" status="reading" tone="muted" />;
  const isAvailable = status.isKinectReady || status.liveVisionState === "connected";

  return (
    <Card title="Camera" packageName="xpo-camera" status={isAvailable ? "available" : "not available"} tone={isAvailable ? "success" : "muted"}>
      <ValueRow label="Kinect" value={status.isKinectReady ? "ready" : "not ready"} />
      <ValueRow label="Kinect status" value={hex(status.kinectResult)} />
      <ValueRow label="Live Vision" value={status.liveVisionState} />
      <ValueRow label="Tilt" value={tilt} />
      <Spacer />
      <ActionRow>
        <ActionButton label="Tilt up" onPress={() => handleTilt(TILT_STEP_IN_DEGREES)} />
        <ActionButton label="Tilt down" onPress={() => handleTilt(-TILT_STEP_IN_DEGREES)} />
      </ActionRow>
    </Card>
  );
}
