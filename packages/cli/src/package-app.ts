import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { $ } from "bun";
import { packStfs } from "../../../toolchain/stfs/pack-stfs";
import type { AppConfig } from "./build-app";
import { connectXbdm } from "./xbdm";

const ARCADE_CONTENT_TYPE = 0x000d0000;
const DEFAULT_ICON = resolve(import.meta.dir, "../../../assets/icon.svg");

type PackageAppOptions = { projectDir: string; config: AppConfig; xex: string; outDir: string };

async function iconPng(path: string, outDir: string) {
  const pngPath = join(outDir, "package-icon.png");
  await $`convert -background none -density 384 ${path} -resize 64x64 -strip PNG32:${pngPath}`.quiet();
  return new Uint8Array(readFileSync(pngPath));
}

export async function packageApp({ projectDir, config, xex, outDir }: PackageAppOptions) {
  const titleId = Number(config.titleId);
  const titleFolder = titleId.toString(16).toUpperCase().padStart(8, "0");
  const icon = await iconPng(config.icon ? resolve(projectDir, config.icon) : DEFAULT_ICON, outDir);
  const bytes = packStfs({
    titleId,
    contentType: ARCADE_CONTENT_TYPE,
    displayName: config.displayName,
    description: config.description ?? config.displayName,
    publisher: config.publisher ?? config.displayName,
    titleName: config.displayName,
    iconPng: icon,
    files: [{ name: "default.xex", bytes: new Uint8Array(readFileSync(xex)) }],
  });
  const fileName = config.name.toUpperCase();
  const contentPath = `${titleFolder}\\000D0000\\${fileName}`;
  const packagePath = join(outDir, "package", titleFolder, "000D0000", fileName);
  mkdirSync(join(outDir, "package", titleFolder, "000D0000"), { recursive: true });
  writeFileSync(packagePath, bytes);
  return { packagePath, contentPath, bytes };
}

export async function installOverXbdm(host: string, contentPath: string, bytes: Uint8Array) {
  const connection = await connectXbdm(host);
  const parts = `Hdd1:\\Content\\0000000000000000\\${contentPath}`.split("\\");
  for (let depth = 3; depth < parts.length; depth++) await connection.command(`mkdir name="${parts.slice(0, depth).join("\\")}"`);
  const upload = await connection.sendFile(parts.join("\\"), bytes);
  connection.close();
  if (upload.status >= 400) throw new Error(`upload ${contentPath}: ${upload.text}`);
  return parts.join("\\");
}
