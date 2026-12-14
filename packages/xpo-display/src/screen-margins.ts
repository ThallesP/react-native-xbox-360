import { SafeArea, type SafeAreaMargins } from "react-native";
import { FileSystem } from "xpo-storage";

const MARGINS_FILE = `${FileSystem.sharedDirectory}screen.json`;

export const MAXIMUM_MARGIN = 0.1;

export function clampMargin(value: number) {
  return Math.min(MAXIMUM_MARGIN, Math.max(0, Math.round(value * 1000) / 1000));
}

function parseMargins(contents: string): SafeAreaMargins {
  const saved: unknown = JSON.parse(contents);
  if (typeof saved !== "object" || saved === null || !("horizontal" in saved) || !("vertical" in saved)) return SafeArea.defaultMargins;
  const { horizontal, vertical } = saved;
  if (typeof horizontal !== "number" || typeof vertical !== "number") return SafeArea.defaultMargins;
  return { horizontal: clampMargin(horizontal), vertical: clampMargin(vertical) };
}

export async function loadScreenMarginsAsync() {
  const info = await FileSystem.getInfoAsync(MARGINS_FILE);
  if (!info.exists) return SafeArea.getMargins();
  const margins = parseMargins(await FileSystem.readAsStringAsync(MARGINS_FILE));
  SafeArea.setMargins(margins);
  return margins;
}

export async function saveScreenMarginsAsync(margins: SafeAreaMargins) {
  SafeArea.setMargins(margins);
  await FileSystem.writeAsStringAsync(MARGINS_FILE, JSON.stringify(margins));
}
