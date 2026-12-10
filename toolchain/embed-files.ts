import { mkdirSync, statSync, writeFileSync } from "node:fs";
import { join } from "node:path";

export type EmbeddedFile = {
  symbol: string;
  path: string;
};

export type EmbedFilesOptions = {
  files: EmbeddedFile[];
  outDir: string;
  name: string;
};

export function embedFiles({ files, outDir, name }: EmbedFilesOptions) {
  mkdirSync(outDir, { recursive: true });
  const source = join(outDir, `${name}.S`);
  const header = join(outDir, `${name}.h`);
  writeFileSync(source, files.map(embeddedFileAssembly).join("\n"));
  writeFileSync(header, `#pragma once\n\n#include <stdint.h>\n\n${files.map(embeddedFileDeclaration).join("")}`);
  return { source, header, includeDir: outDir };
}

function embeddedFileAssembly({ symbol, path }: EmbeddedFile) {
  return `.section .rodata.${symbol},"a"
.p2align 4
.globl ${symbol}
.type ${symbol},@object
${symbol}:
  .incbin ${JSON.stringify(path)}
.size ${symbol}, . - ${symbol}
`;
}

function embeddedFileDeclaration({ symbol, path }: EmbeddedFile) {
  return `extern const uint8_t ${symbol}[${statSync(path).size}];\n`;
}
