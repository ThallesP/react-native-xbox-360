import { useState } from "react";
import { getStatsAsync, playToneAsync } from "xpo-audio";
import { ActionButton } from "../components/action-button";
import { ActionRow } from "../components/action-row";
import { Card } from "../components/card";
import { Spacer } from "../components/spacer";
import { ValueRow } from "../components/value-row";
import { usePolled } from "../hooks/use-polled";
import { chime } from "./sounds";

const NOTES = [523.25, 659.25, 783.99, 1046.5];

async function playChime() {
  const sound = await chime;
  return sound.playToEndAsync();
}

export function AudioCard() {
  const stats = usePolled(getStatsAsync, 250);
  const [toneCount, setToneCount] = useState(0);
  const [lastEvent, setLastEvent] = useState("nothing played");

  function handleTone() {
    const frequency = NOTES[toneCount % NOTES.length];
    setToneCount(toneCount + 1);
    setLastEvent(`tone ${frequency} Hz playing`);
    playToneAsync({ frequency, durationMs: 600, volume: 0.6 }).then(
      () => setLastEvent(`tone ${frequency} Hz finished`),
      (error: Error) => setLastEvent(error.message),
    );
  }

  function handleChime() {
    setLastEvent("chime.wav playing");
    playChime().then(
      () => setLastEvent("chime.wav finished"),
      (error: Error) => setLastEvent(error.message),
    );
  }

  if (!stats) return <Card title="Audio" packageName="xpo-audio" status="reading" tone="muted" />;

  return (
    <Card title="Audio" packageName="xpo-audio" status={stats.isRunning ? "48 kHz 5.1 driver" : "driver idle"} tone={stats.isRunning ? "success" : "muted"}>
      <ValueRow label="Frames submitted" value={stats.submittedFrameCount} />
      <ValueRow label="Driver callbacks" value={stats.callbackCount} />
      <ValueRow label="Voices" value={stats.activeVoiceCount} />
      <ValueRow label="Peak" value={stats.peakLevel.toFixed(3)} />
      <ValueRow label="Last" value={lastEvent} />
      <Spacer />
      <ActionRow>
        <ActionButton label="Play tone" onPress={handleTone} hasTVPreferredFocus />
        <ActionButton label="Play chime.wav" onPress={handleChime} />
      </ActionRow>
    </Card>
  );
}
