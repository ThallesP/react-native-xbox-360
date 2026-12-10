import { existsSync, mkdirSync, readFileSync, statSync, writeFileSync } from "node:fs";
import { basename, dirname, join, resolve } from "node:path";
import { $ } from "bun";
import { findKernelImports, importStubsAssembly } from "./xex/import-stubs";
import { packXex } from "./xex/pack-xex";

const LLVM_BIN = process.env.RNX_LLVM_BIN ?? "/usr/lib/llvm-18/bin";
const ROOT = resolve(import.meta.dir, "..");

export const TARGET_FLAGS = ["--target=powerpc-unknown-eabi", "-mcpu=970", "-mno-altivec", "-fno-pic", "-mbig-endian"];

export type NativeSource = string | { path: string; flags: string[] };

export type BuildNativeOptions = {
  sources: NativeSource[];
  includeDirs: string[];
  defines?: string[];
  libraries?: string[];
  outDir: string;
  name: string;
  titleId: number;
  optimization?: string;
};

export async function buildNative({
  sources,
  includeDirs,
  defines = [],
  libraries = [],
  outDir,
  name,
  titleId,
  optimization = "-O2",
}: BuildNativeOptions) {
  const objectDir = join(outDir, "obj");
  mkdirSync(objectDir, { recursive: true });

  const baseFlags = [
    ...TARGET_FLAGS,
    "-mlong-double-64",
    optimization,
    "-g0",
    "-ffreestanding",
    "-ffunction-sections",
    "-fdata-sections",
    "-fno-stack-protector",
    "-Wall",
    "-Wno-unused-function",
  ];
  const sharedFlags = [...includeDirs.map((dir) => `-I${dir}`), ...defines.map((define) => `-D${define}`)];

  const objects: string[] = new Array(sources.length);
  let nextSource = 0;
  async function compileNextSources() {
    while (nextSource < sources.length) {
      const index = nextSource++;
      const source = sources[index];
      const { path, flags: sourceFlags } = typeof source === "string" ? { path: source, flags: [] } : source;
      const object = join(objectDir, `${path.replaceAll("/", "_").replace(/^_+/, "")}.o`);
      objects[index] = object;
      const dependencies = object.replace(/\.o$/, ".d");
      if (isFresh(object, dependencies) && !process.env.RNX_REBUILD) continue;
      if (path.endsWith(".S")) {
        await $`${LLVM_BIN}/clang ${baseFlags} ${sourceFlags} ${sharedFlags} -MMD -MF ${dependencies} -c ${path} -o ${object}`;
        continue;
      }
      const assembly = object.replace(/\.o$/, ".s");
      await $`${LLVM_BIN}/clang ${baseFlags} ${sourceFlags} ${sharedFlags} -MMD -MF ${dependencies} -MT ${object} -S ${path} -o ${assembly}`;
      writeFileSync(assembly, withoutMcrf(readFileSync(assembly, "utf8")));
      await $`${LLVM_BIN}/clang ${TARGET_FLAGS} -c ${assembly} -o ${object}`;
    }
  }
  await Promise.all(Array.from({ length: navigator.hardwareConcurrency }, compileNextSources));

  const undefinedSymbols = new Set<string>();
  const definedSymbols = new Set<string>();
  for (const object of [...objects, ...libraries]) {
    const output = await $`${LLVM_BIN}/llvm-nm ${object}`.text();
    for (const line of output.split("\n")) {
      const match = /^(?:[0-9a-f]+)?\s+([A-Za-z])\s+(\S+)$/.exec(line.trim()) ?? /^([A-Za-z])\s+(\S+)$/.exec(line.trim());
      if (!match) continue;
      const [, kind, symbol] = match;
      if (kind === "U") undefinedSymbols.add(symbol);
      else definedSymbols.add(symbol);
    }
  }
  const kernelImports = findKernelImports([...undefinedSymbols].filter((symbol) => !definedSymbols.has(symbol)));
  const stubsSource = join(objectDir, "xex-imports.S");
  writeFileSync(stubsSource, importStubsAssembly(kernelImports));
  const stubsObject = join(objectDir, "xex-imports.o");
  await $`${LLVM_BIN}/clang ${TARGET_FLAGS} -c ${stubsSource} -o ${stubsObject}`;

  const elf = join(outDir, `${name}.elf`);
  await $`${LLVM_BIN}/ld.lld -T ${join(ROOT, "native/crt/link.ld")} --gc-sections -o ${elf} ${objects} ${stubsObject} --start-group ${libraries} --end-group`;

  const xex = join(outDir, `${name}.xex`);
  writeFileSync(xex, packXex({ elf: readFileSync(elf), titleId, stackSizeInBytes: 1024 * 1024 }));
  return { elf, xex, imports: kernelImports };
}

function isFresh(object: string, dependencies: string) {
  if (!existsSync(object) || !existsSync(dependencies)) return false;
  const builtAt = statSync(object).mtimeMs;
  const inputs = readFileSync(dependencies, "utf8")
    .replace(/\\\n/g, " ")
    .split(":")
    .slice(1)
    .join(":")
    .split(/\s+/)
    .filter(Boolean);
  return inputs.every((input) => existsSync(input) && statSync(input).mtimeMs < builtAt);
}

function withoutMcrf(assembly: string) {
  return assembly.replace(/^\tmcrf (\d), (\d)$/gm, (instruction, to: string, from: string) =>
    [0, 1, 2, 3].map((bit) => `\tcror ${Number(to) * 4 + bit}, ${Number(from) * 4 + bit}, ${Number(from) * 4 + bit}`).join("\n"),
  );
}

export const NATIVE_ROOT = join(ROOT, "native");

if (import.meta.main) {
  const [entry, out = join(ROOT, "build", basename(entry, ".c"))] = process.argv.slice(2);
  const result = await buildNative({
    sources: [join(NATIVE_ROOT, "crt/start.S"), join(NATIVE_ROOT, "crt/start.c"), resolve(entry)],
    includeDirs: [join(NATIVE_ROOT, "kernel")],
    outDir: resolve(out),
    name: basename(entry, ".c"),
    titleId: 0x52580001,
  });
  console.log(result.xex, `${result.imports.functions.length} kernel imports`);
  mkdirSync(dirname(result.xex), { recursive: true });
}
