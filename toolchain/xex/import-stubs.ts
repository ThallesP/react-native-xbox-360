import exportsByLibrary from "./exports.json";
import { IMPORT_LIBRARIES } from "./pack-xex";

type KernelExport = { library: number; ordinal: number; type: string };

const kernelExports = new Map<string, KernelExport>();
IMPORT_LIBRARIES.forEach((library, index) => {
  for (const [name, entry] of Object.entries(exportsByLibrary[library])) {
    kernelExports.set(name, { library: index, ordinal: entry.ordinal, type: entry.type });
  }
});

export function findKernelImports(undefinedSymbols: Iterable<string>) {
  const functions: (KernelExport & { name: string })[] = [];
  const variables: (KernelExport & { name: string })[] = [];
  for (const symbol of undefinedSymbols) {
    const variableName = symbol.startsWith("__imp_") ? symbol.slice("__imp_".length) : undefined;
    const variable = variableName ? kernelExports.get(variableName) : undefined;
    if (variableName && variable?.type === "variable") {
      variables.push({ name: variableName, ...variable });
      continue;
    }
    const entry = kernelExports.get(symbol);
    if (entry?.type === "function") functions.push({ name: symbol, ...entry });
  }
  return { functions, variables };
}

export function importStubsAssembly({ functions, variables }: ReturnType<typeof findKernelImports>) {
  const lines = [".machine ppc64", ""];
  for (const { name, library, ordinal } of variables) {
    lines.push(
      `.section .rodata.xex_imports,"a"`,
      `.p2align 2`,
      `.globl __imp_${name}`,
      `__imp_${name}:`,
      `__xexvar_${library}_${ordinal}:`,
      `.long ${(library << 16) | ordinal}`,
      "",
    );
  }
  for (const { name, library, ordinal } of functions) {
    const id = `${library}_${ordinal}`;
    lines.push(
      `.section .rodata.xex_imports,"a"`,
      `.p2align 2`,
      `__xexvar_${id}:`,
      `.long ${(library << 16) | ordinal}`,
      `.section .text.xex_thunks,"ax"`,
      `.p2align 4`,
      `__xexthunk_${id}:`,
      `.long ${0x01000000 | (library << 16) | ordinal}, ${0x02000000 | (library << 16) | ordinal}`,
      `mtctr %r11`,
      `bctr`,
      `.text`,
      `.p2align 2`,
      `.globl ${name}`,
      `.type ${name},@function`,
      `${name}:`,
      `mflr %r0`,
      `stw %r0, 4(%r1)`,
      `stwu %r1, -0xa0(%r1)`,
      `li %r12, 0`,
      ...[0, 1, 2, 3].flatMap((slot) => [
        `lwz %r11, ${0xa8 + slot * 4}(%r1)`,
        `stw %r12, ${0x50 + slot * 8}(%r1)`,
        `stw %r11, ${0x54 + slot * 8}(%r1)`,
      ]),
      ...[3, 4, 5, 6, 7, 8, 9, 10].map((register) => `clrldi %r${register}, %r${register}, 32`),
      `bl __xexthunk_${id}`,
      `addi %r1, %r1, 0xa0`,
      `lwz %r0, 4(%r1)`,
      `mtlr %r0`,
      `blr`,
      "",
    );
  }
  return lines.join("\n");
}
