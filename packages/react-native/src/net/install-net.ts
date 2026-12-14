import { AbortController, AbortSignal } from "./abort-controller";
import { fetch } from "./fetch";
import { Headers } from "./headers";
import { Response } from "./response";
import { WebSocket } from "./web-socket";

if (globalThis.__net) Object.assign(globalThis, { fetch, Headers, Response, WebSocket });
if (typeof globalThis.AbortController === "undefined") Object.assign(globalThis, { AbortController, AbortSignal });
