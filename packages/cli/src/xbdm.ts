import { Socket } from "node:net";

const XBDM_PORT = 730;
const NOTIFY_RECONNECT_PORT = 0x2db;

type Response = { status: number; text: string; lines: string[] };

export type XbdmConnection = {
  command(text: string): Promise<Response>;
  sendFile(remotePath: string, bytes: Uint8Array): Promise<Response>;
  readLine(): Promise<string | undefined>;
  close(): void;
};

export async function connectXbdm(host: string): Promise<XbdmConnection> {
  const socket = new Socket();
  const pending: string[] = [];
  const waiters: ((line: string | undefined) => void)[] = [];
  let buffer = "";
  let isClosed = false;

  socket.setEncoding("latin1");
  socket.on("data", (chunk: string) => {
    buffer += chunk;
    let newline = buffer.indexOf("\r\n");
    while (newline >= 0) {
      const line = buffer.slice(0, newline);
      buffer = buffer.slice(newline + 2);
      const waiter = waiters.shift();
      if (waiter) waiter(line);
      else pending.push(line);
      newline = buffer.indexOf("\r\n");
    }
  });
  socket.on("close", () => {
    isClosed = true;
    for (const waiter of waiters.splice(0)) waiter(undefined);
  });
  socket.on("error", () => socket.destroy());

  function readLine() {
    const line = pending.shift();
    if (line !== undefined || isClosed) return Promise.resolve(line);
    return new Promise<string | undefined>((resolve) => waiters.push(resolve));
  }

  async function readResponse(): Promise<Response> {
    const text = (await readLine()) ?? "";
    const status = Number(text.slice(0, 3));
    const lines: string[] = [];
    if (status === 202) {
      for (let line = await readLine(); line !== undefined && line !== "."; line = await readLine()) lines.push(line);
    }
    return { status, text, lines };
  }

  await new Promise<void>((resolve, reject) => {
    socket.once("error", reject);
    socket.connect(XBDM_PORT, host, () => resolve());
  });
  await readResponse();

  return {
    async command(text) {
      socket.write(`${text}\r\n`);
      return readResponse();
    },
    async sendFile(remotePath, bytes) {
      socket.write(`sendfile name="${remotePath}" length=0x${bytes.length.toString(16)}\r\n`);
      const ready = await readResponse();
      if (ready.status !== 204) return ready;
      socket.write(bytes);
      return readResponse();
    },
    readLine,
    close() {
      socket.destroy();
    },
  };
}

export async function openNotifications(host: string) {
  const connection = await connectXbdm(host);
  await connection.command(`notify reconnectport=0x${NOTIFY_RECONNECT_PORT.toString(16)} reverse`);
  return connection;
}

export function quoted(field: string, line: string) {
  return new RegExp(`${field}="([^"]*)"`).exec(line)?.[1];
}
