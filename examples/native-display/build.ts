import { join, resolve } from "node:path";
import { libcIncludeDirs, libcSources } from "../../native/libc/libc";
import { buildNative, NATIVE_ROOT } from "../../toolchain/build-native";

const result = await buildNative({
  sources: [
    ...["crt/start.S", "crt/start.c", "crt/callbacks.S", "gpu/gpu.c", "gpu/gpu-setup.c", "gpu/gpu-display.c", "gpu/xenos-shader.c"].map((source) => join(NATIVE_ROOT, source)),
    ...libcSources,
    resolve(import.meta.dir, "display.c"),
  ],
  includeDirs: [...libcIncludeDirs, join(NATIVE_ROOT, "kernel"), join(NATIVE_ROOT, "gpu")],
  outDir: resolve("build/display"),
  name: "display",
  titleId: 0x52580002,
});
console.log(result.xex);
