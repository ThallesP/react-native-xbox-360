import { readFileSync } from "node:fs";
import { connectXbdm, openNotifications, quoted, type XbdmConnection } from "./xbdm";

const APPS_FOLDER = "Hdd1:\\Apps";
const APPS_DEVICE_FOLDER = "\\Device\\Harddisk0\\Partition1\\Apps";
const BUILD_FILE = /^build-[0-9a-z]+\.xex$/i;
const ACCESS_DENIED = 414;
const DASHBOARD_WAIT_ATTEMPTS = 30;

type DeployOptions = { host: string; name: string; xex: string; seconds: number };

function expectOk(response: { status: number; text: string }, action: string) {
  if (response.status >= 400) throw new Error(`${action}: ${response.text}`);
}

async function runningFileIn(connection: XbdmConnection, name: string) {
  const running = quoted("name", (await connection.command("xbeinfo running")).lines.join(" ")) ?? "";
  const ourFolder = `${APPS_DEVICE_FOLDER}\\${name}\\`.toLowerCase();
  if (!running.toLowerCase().startsWith(ourFolder)) return "";
  return (running.split("\\").pop() ?? "").toLowerCase();
}

async function deleteOldBuilds(connection: XbdmConnection, folder: string, runningFile: string) {
  const listing = await connection.command(`dirlist name="${folder}"`);
  for (const line of listing.lines) {
    const file = quoted("name", line);
    if (!file || !BUILD_FILE.test(file) || file.toLowerCase() === runningFile) continue;
    await connection.command(`delete name="${folder}\\${file}"`);
  }
}

async function streamLog(notifications: XbdmConnection, seconds: number) {
  const deadline = Date.now() + seconds * 1000;
  while (Date.now() < deadline) {
    const timeout = new Promise<undefined>((resolve) => setTimeout(() => resolve(undefined), deadline - Date.now()));
    const line = await Promise.race([notifications.readLine(), timeout]);
    if (line === undefined) break;
    const message = line.startsWith("debugstr") ? line.slice(line.indexOf("string=") + "string=".length) : line;
    if (line.startsWith("debugstr") ? message.trim() : /^(exception|modload|execution)/.test(line)) console.log(message);
  }
}

async function returnToDashboard(host: string, connection: XbdmConnection, folder: string) {
  const access = await connection.command(`dirlist name="${folder}"`);
  if (access.status !== ACCESS_DENIED) return connection;
  console.log("the console refuses the app folder while the app runs; returning to the dashboard first");
  await connection.command("magicboot");
  connection.close();
  for (let attempt = 0; attempt < DASHBOARD_WAIT_ATTEMPTS; attempt++) {
    await Bun.sleep(1000);
    const retry = await connectXbdm(host).catch(() => undefined);
    if (!retry) continue;
    if ((await retry.command(`dirlist name="${folder}"`)).status !== ACCESS_DENIED) return retry;
    retry.close();
  }
  throw new Error("the console still refuses the app folder");
}

export async function deployOverXbdm({ host, name, xex, seconds }: DeployOptions) {
  const folder = `${APPS_FOLDER}\\${name}`;
  const firstConnection = await connectXbdm(host);
  await firstConnection.command(`mkdir name="${folder}"`);
  const connection = await returnToDashboard(host, firstConnection, folder);
  const runningFile = await runningFileIn(connection, name);
  await connection.command(`mkdir name="${folder}"`);
  await deleteOldBuilds(connection, folder, runningFile);

  const bytes = new Uint8Array(readFileSync(xex));
  const file = `build-${Date.now().toString(36)}.xex`;
  expectOk(await connection.sendFile(`${folder}\\${file}`, bytes), `upload ${file}`);
  if (runningFile !== "default.xex") expectOk(await connection.sendFile(`${folder}\\default.xex`, bytes), "upload default.xex");

  const notifications = await openNotifications(host);
  expectOk(await connection.command(`magicboot title="${folder}\\${file}" directory="${folder}\\"`), "launch");
  connection.close();
  console.log(`launched ${folder}\\${file}`);
  await streamLog(notifications, seconds);
  notifications.close();
}
