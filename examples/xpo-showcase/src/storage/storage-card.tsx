import { useEffect, useState } from "react";
import { AsyncStorage, FileSystem } from "xpo-storage";
import { ActionButton } from "../components/action-button";
import { ActionRow } from "../components/action-row";
import { Card } from "../components/card";
import { Spacer } from "../components/spacer";
import { ValueRow } from "../components/value-row";
import { usePolled } from "../hooks/use-polled";
import { launchCount } from "./launch-count";

type Stored = { launches: number; counter: number };

async function loadStored(): Promise<Stored> {
  return { launches: await launchCount, counter: Number(await AsyncStorage.getItem("counter")) };
}

function loadStorageFile() {
  return FileSystem.getInfoAsync("rnx-storage.json");
}

export function StorageCard() {
  const [stored, setStored] = useState<Stored | null>(null);
  const [error, setError] = useState("");
  const file = usePolled(loadStorageFile, 1000);

  useEffect(() => {
    loadStored().then(setStored, (failure: Error) => setError(failure.message));
  }, []);

  function storeCounter(counter: number) {
    if (!stored) return;
    setStored({ ...stored, counter });
    AsyncStorage.setItem("counter", String(counter)).catch((failure: Error) => setError(failure.message));
  }

  if (error) {
    return (
      <Card title="Storage" packageName="xpo-storage" status="unavailable" tone="warning">
        <ValueRow label="Error" value={error} />
      </Card>
    );
  }
  if (!stored) return <Card title="Storage" packageName="xpo-storage" status="reading" tone="muted" />;

  return (
    <Card title="Storage" packageName="xpo-storage" status="persistent">
      <ValueRow label="Launches" value={stored.launches} />
      <ValueRow label="Counter" value={stored.counter} />
      <ValueRow label="Directory" value={FileSystem.documentDirectory} />
      <ValueRow label="File" value="rnx-storage.json" />
      <ValueRow label="Size" value={file?.exists ? `${file.size} bytes` : "not written"} />
      <Spacer />
      <ActionRow>
        <ActionButton label="Counter +1" onPress={() => storeCounter(stored.counter + 1)} />
        <ActionButton label="Reset" onPress={() => storeCounter(0)} />
      </ActionRow>
    </Card>
  );
}
