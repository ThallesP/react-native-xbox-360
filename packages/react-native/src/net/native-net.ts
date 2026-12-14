export type FetchCallback = (error: string | null, head: string, body: string) => void;

export type WebSocketCallback = (type: "open" | "message" | "error" | "close", data: string | ArrayBuffer, code: number, isClean: boolean) => void;

export type NetNative = {
  fetch(method: string, url: string, headers: string, body: string | null, callback: FetchCallback): number;
  cancel(id: number): void;
  webSocketOpen(url: string, protocols: string, headers: string, callback: WebSocketCallback): number;
  webSocketSend(id: number, data: string | ArrayBuffer): boolean;
  webSocketClose(id: number, code: number, reason: string): void;
};

declare global {
  var __net: NetNative | undefined;
}

export function nativeNet() {
  const net = globalThis.__net;
  if (!net) throw new TypeError("Networking is not available in this runtime");
  return net;
}

export function headerLines(entries: Iterable<[string, string]>) {
  let lines = "";
  for (const [name, value] of entries) lines += `${name.replace(/[\r\n:]/g, "")}: ${value.replace(/[\r\n]/g, " ")}\r\n`;
  return lines;
}
