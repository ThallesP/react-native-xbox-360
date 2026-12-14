type AbortListener = (event: { type: "abort"; target: AbortSignal }) => void;

export class AbortSignal {
  aborted = false;
  reason: unknown = undefined;
  onabort: AbortListener | null = null;
  private listeners = new Set<AbortListener>();

  static timeout(timeoutMs: number) {
    const controller = new AbortController();
    setTimeout(() => controller.abort(abortError("The operation timed out.", "TimeoutError")), timeoutMs);
    return controller.signal;
  }

  addEventListener(type: string, listener: AbortListener) {
    if (type === "abort") this.listeners.add(listener);
  }

  removeEventListener(type: string, listener: AbortListener) {
    if (type === "abort") this.listeners.delete(listener);
  }

  throwIfAborted() {
    if (this.aborted) throw this.reason;
  }

  abort(reason: unknown) {
    if (this.aborted) return;
    this.aborted = true;
    this.reason = reason;
    const event = { type: "abort" as const, target: this };
    this.onabort?.(event);
    for (const listener of this.listeners) listener(event);
  }
}

export class AbortController {
  readonly signal = new AbortSignal();

  abort(reason: unknown = abortError("This operation was aborted", "AbortError")) {
    this.signal.abort(reason);
  }
}

export function abortError(message: string, name: string) {
  const error = new Error(message);
  error.name = name;
  return error;
}
