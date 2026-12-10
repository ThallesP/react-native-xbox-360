import { existsSync, statSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { $ } from "bun";
import { jsIncludeDirs, jsSources } from "../../native/js/js";
import { libcIncludeDirs, libcSources } from "../../native/libc/libc";
import { buildNative, NATIVE_ROOT } from "../../toolchain/build-native";
import { embedFiles } from "../../toolchain/embed-files";

const outDir = resolve("build/native-js");
const reactBundle = join(outDir, "react-smoke.js");

if (!existsSync(join(import.meta.dir, "node_modules"))) await $`bun install`.cwd(import.meta.dir).quiet();
await $`bun build ${join(import.meta.dir, "react-smoke.jsx")} --target=browser --format=iife --minify --define process.env.NODE_ENV='"production"' --outfile=${reactBundle}`.quiet();

const testsScript = join(import.meta.dir, "tests.js");
const scripts = embedFiles({
  files: [
    { symbol: "tests_script", path: testsScript },
    { symbol: "react_script", path: reactBundle },
  ],
  outDir: join(outDir, "generated"),
  name: "scripts",
});
const scriptLengths = join(outDir, "generated/script-lengths.c");
writeFileSync(
  scriptLengths,
  `const unsigned tests_script_length = ${statSync(testsScript).size};\nconst unsigned react_script_length = ${statSync(reactBundle).size};\n`,
);

const result = await buildNative({
  sources: [
    ...["crt/start.S", "crt/start.c"].map((source) => join(NATIVE_ROOT, source)),
    ...libcSources,
    ...jsSources,
    scripts.source,
    scriptLengths,
    ...["thread-entry.S", "libc-tests.c", "main.c"].map((source) => join(import.meta.dir, source)),
  ],
  includeDirs: [...libcIncludeDirs, ...jsIncludeDirs, join(NATIVE_ROOT, "kernel")],
  outDir,
  name: "native-js",
  titleId: 0x52580003,
});
console.log(result.xex);
