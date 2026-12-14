import { abortError } from "./abort-controller";
import { Headers, headersFromHead, type HeadersSource } from "./headers";
import { headerLines, nativeNet } from "./native-net";
import { Response } from "./response";

type FetchSignal = {
  aborted: boolean;
  reason?: unknown;
  addEventListener(type: "abort", listener: () => void): void;
  removeEventListener(type: "abort", listener: () => void): void;
};

export type FetchOptions = {
  method?: string;
  headers?: HeadersSource;
  body?: unknown;
  signal?: FetchSignal | null;
  redirect?: "follow" | "manual" | "error";
};

type Answer = { status: number; statusText: string; headers: Headers; body: string };

const REDIRECT_STATUSES = [301, 302, 303, 307, 308];

function resolveLocation(url: string, location: string) {
  if (/^[a-z]+:\/\//i.test(location)) return location;
  const origin = url.match(/^[a-z]+:\/\/[^/?#]+/i)?.[0] ?? "";
  if (location.startsWith("/")) return origin + location;
  const directory = url.slice(0, url.lastIndexOf("/") + 1);
  return directory.length > origin.length ? directory + location : `${origin}/${location}`;
}

function request(method: string, url: string, headers: Headers, body: string | null, signal: FetchSignal | null | undefined) {
  return new Promise<Answer>((resolve, reject) => {
    if (signal?.aborted) {
      reject(signal.reason ?? abortError("This operation was aborted", "AbortError"));
      return;
    }
    const net = nativeNet();
    function handleAbort() {
      net.cancel(id);
      reject(signal?.reason ?? abortError("This operation was aborted", "AbortError"));
    }
    const id = net.fetch(method, url, headerLines(headers), body, (error, head, responseBody) => {
      signal?.removeEventListener("abort", handleAbort);
      if (error) {
        reject(new TypeError(`Network request failed: ${error}`));
        return;
      }
      const statusLine = head.slice(0, head.indexOf("\r\n"));
      const [, status = "0", ...statusText] = statusLine.split(" ");
      resolve({ status: Number(status), statusText: statusText.join(" "), headers: headersFromHead(head), body: responseBody });
    });
    signal?.addEventListener("abort", handleAbort);
  });
}

export async function fetch(input: string | { url: string }, { method = "GET", headers = [], body = null, signal, redirect = "follow" }: FetchOptions = {}) {
  let url = typeof input === "string" ? input : input.url;
  let currentMethod = method.toUpperCase();
  let currentBody = body == null ? null : String(body);
  const requestHeaders = new Headers(headers);
  for (let redirects = 0; ; redirects++) {
    const { status, statusText, headers: responseHeaders, body: responseBody } = await request(currentMethod, url, requestHeaders, currentBody, signal);
    const location = responseHeaders.get("location");
    const isRedirect = REDIRECT_STATUSES.includes(status) && location !== null;
    if (!isRedirect || redirect === "manual") return new Response(responseBody, { status, statusText, headers: responseHeaders, url });
    if (redirect === "error" || redirects >= 5) throw new TypeError(`Network request failed: too many redirects from ${url}`);
    url = resolveLocation(url, location);
    if (status === 303 || (currentMethod === "POST" && status !== 307 && status !== 308)) {
      currentMethod = "GET";
      currentBody = null;
    }
  }
}
