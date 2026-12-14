import { mkdirSync, readFileSync, statSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { $ } from "bun";
import { rootCertificates } from "../../../native/net/net";
import { runtimeIncludeDirs, runtimeSources } from "../../../native/runtime/runtime";
import { fontFiles } from "../../../native/text/text";
import { buildNative } from "../../../toolchain/build-native";
import { embedFiles, type EmbeddedFile } from "../../../toolchain/embed-files";
import { bundleApp, type ImageAsset, type SoundAsset } from "./bundle";

export type AppConfig = {
  name: string;
  displayName: string;
  description?: string;
  publisher?: string;
  icon?: string;
  titleId: string;
  entry: string;
  fonts?: { family: string; weight: number; path: string }[];
  showPerfOverlay?: boolean;
  gpuMicrocode?: { pfp: string; me: string };
  extraRootCertificates?: string[];
};

const DEFAULT_FONTS = [
  { family: "Inter", weight: 400 },
  { family: "Inter", weight: 500 },
  { family: "Inter", weight: 600 },
  { family: "Inter", weight: 700 },
  { family: "JetBrains Mono", weight: 400 },
];

type DecodedImage = ImageAsset & { width: number; height: number; rawPath: string; symbol: string };
type DecodedSound = SoundAsset & { frameCount: number; rawPath: string; symbol: string };

export function readAppConfig(projectDir: string): AppConfig {
  return JSON.parse(readFileSync(join(projectDir, "app.json"), "utf8"));
}

async function decodeImage(image: ImageAsset, outDir: string): Promise<DecodedImage> {
  const rawPath = join(outDir, `image-${image.id}.rgba`);
  const size = await $`identify -format "%w %h" ${image.path}`.text();
  const [width, height] = size.trim().split(" ").map(Number);
  await $`convert ${image.path} -depth 8 rgba:${rawPath}`;
  return { ...image, width, height, rawPath, symbol: `rnx_image_${image.id}` };
}

async function decodeSound(sound: SoundAsset, outDir: string): Promise<DecodedSound> {
  const rawPath = join(outDir, `sound-${sound.id}.pcm`);
  await $`ffmpeg -v error -y -i ${sound.path} -f s16be -ar 48000 -ac 2 ${rawPath}`;
  return { ...sound, frameCount: statSync(rawPath).size / 4, rawPath, symbol: `rnx_sound_${sound.id}` };
}

function assetsSource(fonts: { family: string; weight: number; symbol: string }[], images: DecodedImage[], sounds: DecodedSound[], showPerfOverlay: boolean, hasMicrocode: boolean) {
  const fontEntries = fonts.map(({ family, weight, symbol }) => `  {${JSON.stringify(family)}, ${weight}, false, ${symbol}},`);
  const imageEntries = images.map(({ id, width, height, symbol }) => `  {${id}, ${width}, ${height}, (const uint32_t*)${symbol}},`);
  const soundEntries = sounds.map(({ id, frameCount, symbol }) => `  {${id}, ${frameCount}, (const int16_t*)${symbol}},`);
  return [
    `#include "app-assets.h"`,
    `#include "embedded-assets.h"`,
    `#include "xpo.h"`,
    ``,
    `const UiFont rnx_fonts[] = {`,
    ...fontEntries,
    `};`,
    `const uint32_t rnx_font_count = ${fonts.length};`,
    `const UiImageAsset rnx_images[] = {`,
    ...(imageEntries.length ? imageEntries : [`  {0, 0, 0, 0},`]),
    `};`,
    `const uint32_t rnx_image_count = ${images.length};`,
    `const XpoSoundAsset rnx_sounds[] = {`,
    ...(soundEntries.length ? soundEntries : [`  {0, 0, 0},`]),
    `};`,
    `const uint32_t rnx_sound_count = ${sounds.length};`,
    `const uint8_t* const rnx_bundle = rnx_bundle_data;`,
    `const uint32_t rnx_bundle_length = sizeof(rnx_bundle_data);`,
    `const bool rnx_show_perf_overlay = ${showPerfOverlay};`,
    `const uint32_t* const rnx_gpu_pfp_microcode = ${hasMicrocode ? "(const uint32_t*)rnx_gpu_pfp_data" : "0"};`,
    `const uint32_t* const rnx_gpu_me_microcode = ${hasMicrocode ? "(const uint32_t*)rnx_gpu_me_data" : "0"};`,
    `const uint8_t* const rnx_root_certificates = rnx_root_certificates_data;`,
    `const uint32_t rnx_root_certificates_length = sizeof(rnx_root_certificates_data);`,
    `const int64_t rnx_build_unix_time = ${Math.floor(Date.now() / 1000)};`,
    ``,
  ].join("\n");
}

export async function buildApp(projectDir: string) {
  const config = readAppConfig(projectDir);
  const outDir = resolve(projectDir, "build", config.name);
  const generatedDir = join(outDir, "generated");
  mkdirSync(generatedDir, { recursive: true });

  const started = performance.now();
  const { code, images, sounds } = await bundleApp(join(projectDir, config.entry));
  const bundlePath = join(generatedDir, "index.bundle.js");
  writeFileSync(bundlePath, code);
  const bundledAt = performance.now();

  const decodedImages = await Promise.all(images.map((image) => decodeImage(image, generatedDir)));
  const decodedSounds = await Promise.all(sounds.map((sound) => decodeSound(sound, generatedDir)));
  const defaultFonts = DEFAULT_FONTS.map((font, index) => ({ ...font, symbol: fontFiles[index].symbol, path: fontFiles[index].path }));
  const appFonts = (config.fonts ?? []).map((font, index) => ({ ...font, symbol: `rnx_app_font_${index}`, path: resolve(projectDir, font.path) }));
  const fonts = [...defaultFonts, ...appFonts];

  const rootCertificatesPath = join(generatedDir, "root-certificates.der");
  writeFileSync(rootCertificatesPath, rootCertificates((config.extraRootCertificates ?? []).map((path) => resolve(projectDir, path))));

  const microcode = config.gpuMicrocode;
  const embedded: EmbeddedFile[] = [
    { symbol: "rnx_bundle_data", path: bundlePath },
    { symbol: "rnx_root_certificates_data", path: rootCertificatesPath },
    ...(microcode
      ? [
          { symbol: "rnx_gpu_pfp_data", path: resolve(projectDir, microcode.pfp) },
          { symbol: "rnx_gpu_me_data", path: resolve(projectDir, microcode.me) },
        ]
      : []),
    ...fonts.map(({ symbol, path }) => ({ symbol, path })),
    ...decodedImages.map(({ symbol, rawPath }) => ({ symbol, path: rawPath })),
    ...decodedSounds.map(({ symbol, rawPath }) => ({ symbol, path: rawPath })),
  ];
  const { source: embeddedSource } = embedFiles({ files: embedded, outDir: generatedDir, name: "embedded-assets" });
  const assetsPath = join(generatedDir, "app-assets.c");
  writeFileSync(assetsPath, assetsSource(fonts, decodedImages, decodedSounds, config.showPerfOverlay ?? true, Boolean(microcode)));

  const result = await buildNative({
    sources: [...runtimeSources, assetsPath, embeddedSource],
    includeDirs: [...runtimeIncludeDirs, generatedDir],
    outDir,
    name: config.name,
    titleId: Number(config.titleId),
  });
  return {
    ...result,
    bundleBytes: code.length,
    bundleMs: bundledAt - started,
    buildMs: performance.now() - started,
    outDir,
    config,
  };
}
