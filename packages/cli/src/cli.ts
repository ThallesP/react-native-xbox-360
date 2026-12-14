#!/usr/bin/env bun
import { join } from "node:path";
import { $ } from "bun";
import { runXenia } from "../../../toolchain/run-xenia";
import { buildApp } from "./build-app";
import { deployOverXbdm } from "./deploy-xbdm";
import { installOverXbdm, packageApp } from "./package-app";

const [command = "build", ...args] = process.argv.slice(2);
const projectDir = process.cwd();

function option(name: string, fallback: string) {
  const index = args.indexOf(`--${name}`);
  return index >= 0 ? args[index + 1] : fallback;
}

async function build() {
  const result = await buildApp(projectDir);
  console.log(`bundle ${(result.bundleBytes / 1024).toFixed(0)} KB in ${result.bundleMs.toFixed(0)} ms`);
  console.log(`${result.xex} (${result.imports.functions.length} kernel imports, ${(result.buildMs / 1000).toFixed(1)} s)`);
  return result;
}

async function run() {
  const result = await build();
  const seconds = Number(option("seconds", "20"));
  const shots = option("shots", "12").split(",").map(Number);
  const run = await runXenia({ xex: result.xex, seconds, screenshotsAtSeconds: shots, outDir: join(result.outDir, "run"), input: option("input", "") });
  console.log(run.guestLines.join("\n"));
  console.log(run.screenshots.join("\n"));
}

async function deploy() {
  const host = option("host", "");
  if (!host) throw new Error("rnx deploy needs --host <console ip>");
  const result = await build();
  if (!args.includes("--ftp")) {
    await deployOverXbdm({ host, name: result.config.name, xex: result.xex, seconds: Number(option("seconds", "30")) });
    return;
  }
  const user = option("user", "xboxftp");
  const password = option("password", "xboxftp");
  const folder = option("path", `/Hdd1/Apps/${result.config.name}`);
  await $`curl --fail --ftp-create-dirs --user ${`${user}:${password}`} -T ${result.xex} ${`ftp://${host}${folder}/default.xex`}`;
  console.log(`uploaded to ftp://${host}${folder}/default.xex; launch it from Aurora or XeXMenu`);
}

async function package_() {
  const result = await build();
  const { packagePath, contentPath, bytes } = await packageApp({ projectDir, config: result.config, xex: result.xex, outDir: result.outDir });
  console.log(`${packagePath} (${(bytes.length / 1024).toFixed(0)} KB, Content\\0000000000000000\\${contentPath})`);
  const host = option("host", "");
  if (!host) return;
  console.log(`installed ${await installOverXbdm(host, contentPath, bytes)}; it shows in My games & apps`);
}

const commands: Record<string, () => Promise<unknown>> = { build, run, deploy, package: package_ };

const handler = commands[command];
if (!handler) {
  console.error(`usage: rnx <build|run|deploy|package> [--seconds 20] [--shots 8,12] [--input "3:down,4:a"] [--host 192.168.0.50] [--ftp]`);
  process.exit(1);
}
await handler();
