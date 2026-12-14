import { LARGE_BODY_LENGTH, UNICODE_TEXT, type NetTestPorts } from "./net-test-server";

export type NetCheckReport = (line: string) => void;

export type NetCheckTarget = NetTestPorts & { host: string; publicUrls: string[] };

type CloseResult = { code: number; reason: string; wasClean: boolean };

type Check = (name: string, condition: boolean, detail?: unknown) => void;

const LOCAL_ADDRESS = "127.0.0.1";

function waitFor(condition: () => boolean, timeoutMs = 5000) {
  return new Promise<void>((resolve, reject) => {
    const startMs = performance.now();
    const timer = setInterval(() => {
      if (condition()) {
        clearInterval(timer);
        resolve();
        return;
      }
      if (performance.now() - startMs > timeoutMs) {
        clearInterval(timer);
        reject(new Error("timed out waiting"));
      }
    }, 10);
  });
}

function openSocket(url: string) {
  const socket = new WebSocket(url);
  const events: string[] = [];
  const messages: string[] = [];
  const closed = new Promise<CloseResult>((resolve) => {
    socket.addEventListener("close", (event: CloseEvent) => resolve({ code: event.code, reason: event.reason, wasClean: event.wasClean }));
  });
  socket.addEventListener("open", () => events.push("open"));
  socket.addEventListener("error", () => events.push("error"));
  socket.addEventListener("message", (event: MessageEvent) => messages.push(String(event.data)));
  return { socket, events, messages, closed };
}

function rejection(url: string) {
  return fetch(url).then(() => "resolved", (error: Error) => error.message);
}

async function longestFrameGapMs(work: () => Promise<unknown>) {
  let longestGapMs = 0;
  let previousMs = performance.now();
  let isWatching = true;
  function watch(nowMs: number) {
    longestGapMs = Math.max(longestGapMs, nowMs - previousMs);
    previousMs = nowMs;
    if (isWatching) requestAnimationFrame(watch);
  }
  requestAnimationFrame(watch);
  await work();
  isWatching = false;
  return Math.round(longestGapMs);
}

async function checkRequests(label: string, base: string, check: Check) {
  const json = await fetch(`${base}/json?q=1`);
  check(`${label} GET json`, json.ok && json.status === 200, json.status);
  check(`${label} json body`, (await json.json()).query === "1");
  check(`${label} response headers`, (json.headers.get("Content-Type") ?? "").includes("application/json"));

  const posted = await fetch(`${base}/echo`, { method: "POST", headers: { "content-type": "application/x-www-form-urlencoded", authorization: "Bearer abc" }, body: "a=1&b=2" });
  const echo = await posted.json();
  check(`${label} POST body and headers`, echo.method === "POST" && echo.body === "a=1&b=2" && echo.auth === "Bearer abc", echo);

  check(`${label} chunked body`, (await (await fetch(`${base}/chunked`)).text()) === "first second third");
  check(`${label} follows redirects`, (await (await fetch(`${base}/redirect`)).json()).query === "redirected");
  const missing = await fetch(`${base}/missing`);
  check(`${label} 404`, !missing.ok && missing.status === 404 && missing.statusText === "Not Found", missing.status);
  const largeStartMs = performance.now();
  const large = await (await fetch(`${base}/large`)).text();
  check(`${label} large body (${Math.round(performance.now() - largeStartMs)} ms for 2 MB)`, large.length === LARGE_BODY_LENGTH, large.length);
  check(`${label} utf-8 body`, (await (await fetch(`${base}/unicode`)).text()) === UNICODE_TEXT);

  const controller = new AbortController();
  setTimeout(() => controller.abort(), 50);
  const aborted = await fetch(`${base}/slow`, { signal: controller.signal }).then(() => "resolved", (error: Error) => error.name);
  check(`${label} abort`, aborted === "AbortError", aborted);
}

async function checkSockets(label: string, base: string, check: Check) {
  const echoSocket = openSocket(`${base}/ws`);
  await waitFor(() => echoSocket.events.includes("open"));
  echoSocket.socket.send("ping ✓");
  await waitFor(() => echoSocket.messages.length === 1);
  check(`${label} echo`, echoSocket.messages[0] === "ping ✓", echoSocket.messages);
  const largeMessage = "y".repeat(1024 * 1024);
  echoSocket.socket.send(largeMessage);
  await waitFor(() => echoSocket.messages.length === 2);
  check(`${label} large message`, echoSocket.messages[1] === largeMessage, echoSocket.messages[1]?.length);
  echoSocket.socket.close(1000, "done");
  const closed = await echoSocket.closed;
  check(`${label} client close`, closed.code === 1000 && closed.wasClean, closed);

  const pushed = openSocket(`${base}/ws?mode=push`);
  await waitFor(() => pushed.messages.length === 1);
  check(`${label} server push`, pushed.messages[0] === "pushed");
  pushed.socket.close();

  const closing = openSocket(`${base}/ws?mode=close`);
  const serverClosed = await closing.closed;
  check(`${label} server close`, serverClosed.code === 4001 && serverClosed.reason === "bye", serverClosed);

  const notSocket = openSocket(`${base}/json`);
  const failed = await notSocket.closed;
  check(`${label} upgrade refused`, failed.code === 1006 && notSocket.events.includes("error"), { failed, events: notSocket.events });
}

export async function runNetChecks({ host, port, securePort, wrongHostPort, expiredPort, untrustedPort, notYetValidPort, publicUrls }: NetCheckTarget, report: NetCheckReport) {
  const namedHost = host === LOCAL_ADDRESS ? "localhost" : host;
  let failures = 0;

  function check(name: string, condition: boolean, detail: unknown = "") {
    if (!condition) failures++;
    report(`${condition ? "PASS" : "FAIL"} ${name}${condition ? "" : ` ${JSON.stringify(detail)}`}`);
  }

  await checkRequests("http", `http://${host}:${port}`, check);
  const refused = await rejection(`http://${host}:1/`);
  check("http connection refused rejects", refused.startsWith("Network request failed"), refused);
  await checkSockets("ws", `ws://${host}:${port}`, check);

  const frameGapMs = await longestFrameGapMs(() => fetch(`https://${namedHost}:${securePort}/json?q=1`));
  check(`https handshake leaves frames alone (longest gap ${frameGapMs} ms)`, frameGapMs < 50, frameGapMs);
  await checkRequests("https", `https://${namedHost}:${securePort}`, check);
  const byAddress = await fetch(`https://${host}:${securePort}/json?q=address`);
  check("https by address", (await byAddress.json()).query === "address");
  await checkSockets("wss", `wss://${namedHost}:${securePort}`, check);

  const wrongHost = await rejection(`https://${namedHost}:${wrongHostPort}/json`);
  check("https rejects a wrong host name", wrongHost.includes("different host name"), wrongHost);
  const expired = await rejection(`https://${namedHost}:${expiredPort}/json`);
  check("https rejects an expired certificate", expired.includes("expired"), expired);
  const untrusted = await rejection(`https://${namedHost}:${untrustedPort}/json`);
  check("https rejects an untrusted issuer", untrusted.includes("trusted authority"), untrusted);
  const untrustedSocket = openSocket(`wss://${namedHost}:${untrustedPort}/ws`);
  const refusedSocket = await untrustedSocket.closed;
  check("wss rejects an untrusted issuer", refusedSocket.code === 1006 && untrustedSocket.events.includes("error") && !untrustedSocket.events.includes("open"), refusedSocket);
  const notYetValid = await fetch(`https://${namedHost}:${notYetValidPort}/json?q=early`).then((response) => response.json());
  check("https accepts a certificate that is not valid yet", notYetValid.query === "early", notYetValid);
  const plainOnSecure = await rejection(`https://${host}:${port}/json`);
  check("https rejects a plain http server", plainOnSecure.startsWith("Network request failed"), plainOnSecure);

  for (const url of publicUrls) {
    const startMs = performance.now();
    const outcome = await fetch(url).then(async (response) => ({ status: response.status, length: (await response.text()).length }), (error: Error) => ({ status: 0, length: 0, error: error.message }));
    check(`GET ${url} (${Math.round(performance.now() - startMs)} ms)`, outcome.status >= 200 && outcome.status < 500 && outcome.length > 0, outcome);
  }

  report(failures ? `${failures} FAILED` : "ALL PASSED");
  return failures;
}
