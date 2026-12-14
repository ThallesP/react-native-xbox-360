import { join, resolve } from "node:path";
import { layoutIncludeDirs, layoutSources } from "../../native/layout/layout";
import { libcIncludeDirs, libcSources } from "../../native/libc/libc";
import { fontFiles, textIncludeDirs, textSources } from "../../native/text/text";
import { buildNative, NATIVE_ROOT } from "../../toolchain/build-native";
import { embedFiles } from "../../toolchain/embed-files";

const outDir = resolve("build/text");
const fonts = embedFiles({ files: fontFiles, outDir: join(outDir, "generated"), name: "fonts" });

const result = await buildNative({
  sources: [
    ...["crt/start.S", "crt/start.c", "crt/callbacks.S", "gpu/gpu.c", "gpu/gpu-setup.c", "gpu/gpu-display.c", "gpu/xenos-shader.c"].map((source) => join(NATIVE_ROOT, source)),
    ...libcSources,
    ...layoutSources,
    ...textSources,
    fonts.source,
    resolve(import.meta.dir, "text-demo.c"),
  ],
  includeDirs: [join(NATIVE_ROOT, "kernel"), join(NATIVE_ROOT, "gpu"), ...libcIncludeDirs, ...layoutIncludeDirs, ...textIncludeDirs, fonts.includeDir],
  outDir,
  name: "text",
  titleId: 0x52580004,
});
console.log(result.xex);
