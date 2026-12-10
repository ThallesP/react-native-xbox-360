export type ControllerKind = "gamepad" | "wheel" | "arcadeStick" | "flightStick" | "dancePad" | "guitar" | "drumKit" | "unknown";

export type BatteryLevel = "empty" | "low" | "medium" | "full";

export type BatteryKind = "disconnected" | "wired" | "alkaline" | "nimh" | "unknown";

export type Battery = { level: BatteryLevel; kind: BatteryKind };

export type ControllerInfo = {
  userIndex: number;
  kind: ControllerKind;
  isWireless: boolean;
  isVoiceCapable: boolean;
  battery: Battery | null;
  signalStrength: number | null;
};

export type VibrationOptions = { left?: number; right?: number; durationMs?: number };

type ControllerNative = {
  controllerInfo(userIndex: number): {
    type: number;
    subType: number;
    flags: number;
    batteryLevel: number | null;
    batteryType: number | null;
    signalStrength: number | null;
  } | null;
  vibrateUser(userIndex: number, left: number, right: number, durationMs: number): void;
};

declare const __xpo: ControllerNative;

const CAPABILITY_WIRELESS = 0x0002;
const CAPABILITY_VOICE = 0x0004;

const controllerKinds: Record<number, ControllerKind> = {
  1: "gamepad",
  2: "wheel",
  3: "arcadeStick",
  4: "flightStick",
  5: "dancePad",
  6: "guitar",
  7: "guitar",
  8: "drumKit",
  11: "guitar",
};

const batteryLevels: BatteryLevel[] = ["empty", "low", "medium", "full"];
const batteryKinds: BatteryKind[] = ["disconnected", "wired", "alkaline", "nimh"];

function batteryFrom(level: number | null, kind: number | null): Battery | null {
  if (level === null || kind === null) return null;
  return { level: batteryLevels[level] ?? "empty", kind: batteryKinds[kind] ?? "unknown" };
}

export async function getControllerInfoAsync(userIndex = 0): Promise<ControllerInfo | null> {
  const info = __xpo.controllerInfo(userIndex);
  if (!info) return null;
  const { subType, flags, batteryLevel, batteryType, signalStrength } = info;
  return {
    userIndex,
    kind: controllerKinds[subType] ?? "unknown",
    isWireless: (flags & CAPABILITY_WIRELESS) !== 0,
    isVoiceCapable: (flags & CAPABILITY_VOICE) !== 0,
    battery: batteryFrom(batteryLevel, batteryType),
    signalStrength,
  };
}

export async function getConnectedControllersAsync() {
  const controllers = await Promise.all([0, 1, 2, 3].map(getControllerInfoAsync));
  return controllers.filter((controller) => controller !== null);
}

export async function isAvailableAsync() {
  const controllers = await getConnectedControllersAsync();
  return controllers.length > 0;
}

export async function vibrateAsync(userIndex: number, { left = 0.5, right = 0.5, durationMs = 200 }: VibrationOptions = {}) {
  __xpo.vibrateUser(userIndex, left, right, durationMs);
}
