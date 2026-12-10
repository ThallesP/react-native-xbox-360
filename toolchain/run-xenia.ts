import { existsSync, mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { $ } from "bun";

const XENIA = process.env.RNX_XENIA ?? "/work/rnx/dl/xenia/build/bin/Linux/Release/xenia_canary";
const DISPLAY = process.env.RNX_DISPLAY ?? ":77";

export type RunXeniaOptions = {
  xex: string;
  seconds: number;
  screenshotsAtSeconds?: number[];
  outDir: string;
  input?: string;
};

export async function runXenia({ xex, seconds, screenshotsAtSeconds = [], outDir, input = "" }: RunXeniaOptions) {
  mkdirSync(outDir, { recursive: true });
  await ensureVirtualDisplay();
  const gamepad = input
    ? Bun.spawn(["python3", join(import.meta.dir, "virtual-gamepad.py"), input, String(seconds)], { stdout: "ignore", stderr: "inherit" })
    : null;
  if (gamepad) await Bun.sleep(800);
  const logFile = join(outDir, "xenia.log");
  const xenia = Bun.spawn(
    [XENIA, `--log_file=${logFile}`, "--log_to_stdout=false", "--discord=false", "--gpu=vulkan", "--fullscreen=false", "--hid=sdl", resolve(xex)],
    { env: { VK_ICD_FILENAMES: "/usr/share/vulkan/icd.d/lvp_icd.json", ...process.env, DISPLAY }, stdout: "ignore", stderr: Bun.file(join(outDir, "xenia.stderr")) },
  );
  const started = Date.now();
  const screenshots: string[] = [];
  for (const at of screenshotsAtSeconds) {
    await Bun.sleep(Math.max(0, started + at * 1000 - Date.now()));
    const path = join(outDir, `screen-${at}s.png`);
    await $`import -display ${DISPLAY} -window root ${path}`.quiet().nothrow();
    screenshots.push(path);
  }
  await Bun.sleep(Math.max(0, started + seconds * 1000 - Date.now()));
  const hasCrashed = xenia.exitCode !== null;
  xenia.kill("SIGKILL");
  await xenia.exited;
  if (hasCrashed) console.error(`xenia exited early with code ${xenia.exitCode} signal ${xenia.signalCode}`);
  gamepad?.kill();
  const log = existsSync(logFile) ? readFileSync(logFile, "utf8") : "";
  const guestLines = log.split("\n").filter((line) => line.includes("(DbgPrint)"));
  writeFileSync(join(outDir, "guest.log"), guestLines.join("\n"));
  return { log, guestLines, screenshots };
}

async function ensureVirtualDisplay() {
  const isRunning = (await $`xdpyinfo -display ${DISPLAY}`.quiet().nothrow()).exitCode === 0;
  if (isRunning) return;
  Bun.spawn(["Xvfb", DISPLAY, "-screen", "0", "1600x900x24"], { stdout: "ignore", stderr: "ignore" }).unref();
  await Bun.sleep(1000);
}

if (import.meta.main) {
  const [xex, seconds = "15", ...shots] = process.argv.slice(2);
  const result = await runXenia({
    xex,
    seconds: Number(seconds),
    screenshotsAtSeconds: shots.map(Number),
    outDir: resolve(process.env.RNX_RUN_DIR ?? "build/run"),
  });
  console.log(result.guestLines.join("\n"));
  console.log(result.screenshots.join("\n"));
}
