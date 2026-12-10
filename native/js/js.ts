import { readFileSync } from "node:fs";
import { join, resolve } from "node:path";
import type { NativeSource } from "../../toolchain/build-native";

const JS_ROOT = import.meta.dir;

export const QUICKJS_ROOT = resolve(JS_ROOT, "../vendor/quickjs");

export const quickjsVersion = readFileSync(join(QUICKJS_ROOT, "VERSION"), "utf8").trim();

export const quickjsFlags = [
  "-D_GNU_SOURCE",
  `-DCONFIG_VERSION="${quickjsVersion}"`,
  "-fwrapv",
  "-ffp-contract=off",
  "-include",
  "malloc.h",
  "-w",
];

export const jsIncludeDirs = [JS_ROOT, QUICKJS_ROOT];

export const jsSources: NativeSource[] = [
  ...["quickjs.c", "libregexp.c", "libunicode.c", "cutils.c", "dtoa.c"].map((file) => ({
    path: join(QUICKJS_ROOT, file),
    flags: quickjsFlags,
  })),
  join(JS_ROOT, "js-runtime.c"),
  { path: join(JS_ROOT, "js-prelude.S"), flags: [`-I${JS_ROOT}`] },
];
