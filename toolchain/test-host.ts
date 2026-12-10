import { mkdirSync } from "node:fs";
import { join, resolve } from "node:path";
import { $ } from "bun";
import { layoutIncludeDirs, layoutSources } from "../native/layout/layout";
import { textIncludeDirs, textSources } from "../native/text/text";

const ROOT = resolve(import.meta.dir, "..");
const OUT = join(ROOT, "build/test");
const FONTS = join(ROOT, "native/assets/fonts");
const CLANG = join(process.env.RNX_LLVM_BIN ?? "/usr/lib/llvm-18/bin", "clang");

export type HostTest = {
  name: string;
  sources: string[];
  includeDirs: string[];
  args: string[];
};

export const hostTests: HostTest[] = [
  {
    name: "layout-test",
    sources: [join(ROOT, "native/layout/layout-test.c"), ...layoutSources, ...textSources],
    includeDirs: [...layoutIncludeDirs, ...textIncludeDirs],
    args: [FONTS],
  },
  {
    name: "text-test",
    sources: [join(ROOT, "native/text/text-test.c"), ...textSources],
    includeDirs: textIncludeDirs,
    args: [FONTS, OUT],
  },
];

export async function runHostTest({ name, sources, includeDirs, args }: HostTest) {
  mkdirSync(OUT, { recursive: true });
  const binary = join(OUT, name);
  const flags = ["-std=gnu11", "-O1", "-g", "-Wall", "-Wno-unused-function", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined"];
  await $`${CLANG} ${flags} ${includeDirs.map((dir) => `-I${dir}`)} ${sources} -lm -o ${binary}`;
  const { exitCode, stdout } = await $`${binary} ${args}`.nothrow().quiet();
  console.log(`${name}: ${stdout.toString().trim()}`);
  return exitCode === 0;
}

if (import.meta.main) {
  const wanted = process.argv.slice(2);
  const tests = hostTests.filter((test) => wanted.length === 0 || wanted.includes(test.name));
  const results = [];
  for (const test of tests) results.push(await runHostTest(test));
  await $`convert ${join(OUT, "text-sample.ppm")} ${join(OUT, "text-sample.png")}`.nothrow().quiet();
  process.exit(results.every(Boolean) ? 0 : 1);
}
