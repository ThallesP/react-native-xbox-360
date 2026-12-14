import { Headers, type HeadersSource } from "./headers";
import { headerLines, nativeNet } from "./native-net";

export type WebSocketEvent = {
  type: "open" | "message" | "error" | "close";
  target: WebSocket;
  data?: string | ArrayBuffer;
  message?: string;
  code?: number;
  reason?: string;
  wasClean?: boolean;
};

export type WebSocketListener = (event: WebSocketEvent) => void;

export type WebSocketOptions = { headers?: HeadersSource };

export class WebSocket {
  static readonly CONNECTING = 0;
  static readonly OPEN = 1;
  static readonly CLOSING = 2;
  static readonly CLOSED = 3;
  readonly CONNECTING = 0;
  readonly OPEN = 1;
  readonly CLOSING = 2;
  readonly CLOSED = 3;
  readonly url: string;
  readyState = WebSocket.CONNECTING;
  protocol = "";
  extensions = "";
  bufferedAmount = 0;
  binaryType = "arraybuffer";
  onopen: WebSocketListener | null = null;
  onmessage: WebSocketListener | null = null;
  onerror: WebSocketListener | null = null;
  onclose: WebSocketListener | null = null;
  private readonly listeners = new Map<string, Set<WebSocketListener>>();
  private readonly id: number;

  constructor(url: string | { toString(): string }, protocols: string | string[] = [], { headers = [] }: WebSocketOptions = {}) {
    this.url = String(url);
    const protocolList = Array.isArray(protocols) ? protocols : [protocols];
    this.id = nativeNet().webSocketOpen(this.url, protocolList.join(", "), headerLines(new Headers(headers)), (type, data, code, isClean) => {
      if (type === "open") {
        this.readyState = WebSocket.OPEN;
        this.protocol = String(data);
        this.dispatch({ type, target: this });
        return;
      }
      if (type === "message") {
        this.dispatch({ type, target: this, data });
        return;
      }
      if (type === "error") {
        this.dispatch({ type, target: this, message: String(data) });
        return;
      }
      this.readyState = WebSocket.CLOSED;
      this.dispatch({ type, target: this, code, reason: String(data), wasClean: isClean });
    });
  }

  send(data: string | ArrayBuffer) {
    if (this.readyState === WebSocket.CONNECTING) throw new Error("InvalidStateError: the WebSocket is still connecting");
    if (this.readyState !== WebSocket.OPEN) return;
    nativeNet().webSocketSend(this.id, data);
  }

  close(code = 1000, reason = "") {
    if (this.readyState === WebSocket.CLOSING || this.readyState === WebSocket.CLOSED) return;
    if (this.readyState === WebSocket.OPEN) {
      this.readyState = WebSocket.CLOSING;
      nativeNet().webSocketClose(this.id, code, reason);
      return;
    }
    nativeNet().cancel(this.id);
    this.readyState = WebSocket.CLOSED;
    setTimeout(() => {
      this.dispatch({ type: "error", target: this, message: "The WebSocket was closed before it connected" });
      this.dispatch({ type: "close", target: this, code: 1006, reason: "", wasClean: false });
    }, 0);
  }

  addEventListener(type: string, listener: WebSocketListener) {
    const listeners = this.listeners.get(type) ?? new Set();
    listeners.add(listener);
    this.listeners.set(type, listeners);
  }

  removeEventListener(type: string, listener: WebSocketListener) {
    this.listeners.get(type)?.delete(listener);
  }

  private dispatch(event: WebSocketEvent) {
    const handler = { open: this.onopen, message: this.onmessage, error: this.onerror, close: this.onclose }[event.type];
    handler?.(event);
    for (const listener of this.listeners.get(event.type) ?? []) listener(event);
  }
}
