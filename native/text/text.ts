import { join, resolve } from "node:path";
import type { EmbeddedFile } from "../../toolchain/embed-files";

const TEXT_ROOT = import.meta.dir;
const FONTS_ROOT = resolve(TEXT_ROOT, "../assets/fonts");

export const textIncludeDirs = [TEXT_ROOT, resolve(TEXT_ROOT, "../vendor/stb")];

export const textSources = ["text.c", "text-font.c", "text-atlas.c", "stb-truetype.c"].map((file) => join(TEXT_ROOT, file));

export const fontFiles: EmbeddedFile[] = [
  { symbol: "font_inter_regular", path: join(FONTS_ROOT, "Inter-Regular.ttf") },
  { symbol: "font_inter_medium", path: join(FONTS_ROOT, "Inter-Medium.ttf") },
  { symbol: "font_inter_semibold", path: join(FONTS_ROOT, "Inter-SemiBold.ttf") },
  { symbol: "font_inter_bold", path: join(FONTS_ROOT, "Inter-Bold.ttf") },
  { symbol: "font_jetbrains_mono_regular", path: join(FONTS_ROOT, "JetBrainsMono-Regular.ttf") },
];
