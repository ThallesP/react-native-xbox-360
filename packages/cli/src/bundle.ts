import { dirname, join, resolve } from "node:path";
import type { BunPlugin, OnLoadResult } from "bun";

const PACKAGES_ROOT = resolve(import.meta.dir, "../..");
const REACT_NATIVE_ROOT = join(PACKAGES_ROOT, "react-native");

export type ImageAsset = { id: number; path: string };
export type SoundAsset = { id: number; path: string };

export type BundleResult = { code: string; images: ImageAsset[]; sounds: SoundAsset[] };

function resolveFrom(base: string, specifier: string) {
  return Bun.resolveSync(specifier, base);
}

function assetModule(assets: { id: number; path: string }[], path: string): OnLoadResult {
  const existing = assets.find((asset) => asset.path === path);
  const id = existing?.id ?? assets.length + 1;
  if (!existing) assets.push({ id, path });
  return { contents: `export default ${id};`, loader: "js" };
}

function singleReactPlugin(images: ImageAsset[], sounds: SoundAsset[]): BunPlugin {
  return {
    name: "rnx-resolve",
    setup(build) {
      build.onResolve({ filter: /^react-native$/ }, () => ({ path: join(REACT_NATIVE_ROOT, "src/index.ts") }));
      build.onResolve({ filter: /^xpo-[a-z-]+$/ }, ({ path }) => ({ path: join(PACKAGES_ROOT, path, "src/index.ts") }));
      build.onResolve({ filter: /^react-native-safe-area-context$/ }, () => ({ path: join(PACKAGES_ROOT, "react-native-safe-area-context/src/index.tsx") }));
      build.onResolve({ filter: /^(react|react\/jsx-runtime|react\/jsx-dev-runtime)$/ }, ({ path }) => ({
        path: resolveFrom(REACT_NATIVE_ROOT, path),
      }));
      build.onLoad({ filter: /\.png$/ }, ({ path }) => assetModule(images, path));
      build.onLoad({ filter: /\.wav$/ }, ({ path }) => assetModule(sounds, path));
    },
  };
}

export async function bundleApp(entry: string): Promise<BundleResult> {
  const images: ImageAsset[] = [];
  const sounds: SoundAsset[] = [];
  const result = await Bun.build({
    entrypoints: [resolve(entry)],
    target: "browser",
    format: "iife",
    minify: true,
    root: dirname(resolve(entry)),
    define: { "process.env.NODE_ENV": '"production"', __DEV__: "false" },
    plugins: [singleReactPlugin(images, sounds)],
  });
  if (!result.success) throw new AggregateError(result.logs, "bundle failed");
  const code = await result.outputs[0].text();
  return { code, images, sounds };
}
