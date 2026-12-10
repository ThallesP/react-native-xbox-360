import { join, resolve } from "node:path";

const YOGA_ROOT = resolve(import.meta.dir, "../vendor/yoga");

export const layoutIncludeDirs = [YOGA_ROOT];

export const layoutSources = ["Yoga.c", "YGNodeList.c", "YGEnums.c"].map((file) => join(YOGA_ROOT, file));
