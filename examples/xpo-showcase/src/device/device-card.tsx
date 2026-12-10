import * as Device from "xpo-device";
import { Card } from "../components/card";
import { ValueRow } from "../components/value-row";
import { usePolled } from "../hooks/use-polled";

const { videoMode } = Device;
const videoModeLabel = `${videoMode.width}x${videoMode.height}${videoMode.isInterlaced ? "i" : "p"} ${Math.round(videoMode.refreshRate)} Hz`;
const videoFlagsLabel = `${videoMode.isWidescreen ? "16:9" : "4:3"} ${videoMode.isHighDefinition ? "HDTV" : "SDTV"} ${videoMode.standard}`;
const titleIdLabel = Device.titleId.toString(16).toUpperCase().padStart(8, "0");

const signInLabels: Record<Device.SignInState, string> = {
  signedOut: "signed out",
  signedInLocally: "local profile",
  signedInToLive: "Xbox Live",
};

function megabytes(bytes: number) {
  return `${Math.round(bytes / (1024 * 1024))} MB`;
}

function linkLabel({ isConnected, speedInMbps, isFullDuplex }: Device.EthernetLinkStatus) {
  if (!isConnected) return "no link";
  return `${speedInMbps ?? "?"} Mbps ${isFullDuplex ? "full" : "half"} duplex`;
}

async function loadDeviceStatus() {
  const [user, freeMemory, link] = await Promise.all([Device.getUserAsync(0), Device.getFreeMemoryAsync(), Device.getEthernetLinkStatusAsync()]);
  return { user, freeMemory, link };
}

export function DeviceCard() {
  const status = usePolled(loadDeviceStatus, 1000);
  if (!status) return <Card title="Device" packageName="xpo-device" status="reading" tone="muted" />;
  const { user, freeMemory, link } = status;

  return (
    <Card title="Device" packageName="xpo-device" status={Device.isEmulator ? "emulator" : "console"}>
      <ValueRow label="Gamertag" value={user.gamertag ?? "none"} />
      <ValueRow label="Profile" value={signInLabels[user.signInState]} />
      <ValueRow label="XUID" value={user.xuid ?? "none"} />
      <ValueRow label="Language" value={`${Device.language}-${Device.region}`} />
      <ValueRow label="Video" value={videoModeLabel} />
      <ValueRow label="Display" value={videoFlagsLabel} />
      <ValueRow label="Kernel" value={Device.kernelVersion} />
      <ValueRow label="Dashboard" value={Device.dashboardVersion ?? "not reported"} />
      <ValueRow label="Memory" value={`${megabytes(freeMemory)} free / ${megabytes(Device.totalMemory)}`} />
      <ValueRow label="Ethernet" value={linkLabel(link)} />
      <ValueRow label="Title ID" value={titleIdLabel} />
    </Card>
  );
}
