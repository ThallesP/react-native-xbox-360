import { readdirSync } from "node:fs";
import { join, resolve } from "node:path";
import type { NativeSource } from "../../toolchain/build-native";
import { jsIncludeDirs, jsSources } from "../js/js";
import { layoutIncludeDirs, layoutSources } from "../layout/layout";
import { libcIncludeDirs, libcSources } from "../libc/libc";
import { netIncludeDirs, netSources } from "../net/net";
import { textIncludeDirs, textSources } from "../text/text";

const NATIVE_ROOT = resolve(import.meta.dir, "..");

function sourcesIn(directory: string, exclude: string[] = []) {
  return readdirSync(join(NATIVE_ROOT, directory))
    .filter((file) => (file.endsWith(".c") || file.endsWith(".S")) && !exclude.includes(file))
    .map((file) => join(NATIVE_ROOT, directory, file));
}

export const runtimeIncludeDirs = [
  ...libcIncludeDirs,
  join(NATIVE_ROOT, "kernel"),
  join(NATIVE_ROOT, "gpu"),
  join(NATIVE_ROOT, "ui"),
  join(NATIVE_ROOT, "runtime"),
  join(NATIVE_ROOT, "xpo"),
  ...netIncludeDirs,
  ...jsIncludeDirs,
  ...layoutIncludeDirs,
  ...textIncludeDirs,
];

export const runtimeSources: NativeSource[] = [
  join(NATIVE_ROOT, "crt/start.S"),
  join(NATIVE_ROOT, "crt/start.c"),
  join(NATIVE_ROOT, "crt/callbacks.S"),
  ...libcSources,
  ...jsSources,
  ...layoutSources.map((path) => ({ path, flags: ["-w"] })),
  ...textSources,
  ...sourcesIn("gpu", ["gpu-host.c"]),
  ...sourcesIn("ui", ["keyboard-host.c", "ui-lock-host.c"]),
  ...sourcesIn("runtime"),
  ...sourcesIn("xpo"),
  ...netSources,
];
