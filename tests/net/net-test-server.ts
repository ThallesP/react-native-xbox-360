import type { TestCertificates, TestIdentity } from "./net-test-certificates";

export const UNICODE_TEXT = "héllo ✓ 漢字 🎮";
export const LARGE_BODY_LENGTH = 2 * 1024 * 1024;

export type NetTestServerOptions = { port?: number; hostname?: string; identity?: TestIdentity };

export type NetTestPorts = { port: number; securePort: number; wrongHostPort: number; expiredPort: number; untrustedPort: number; notYetValidPort: number };

export function startNetTestServer({ port = 0, hostname = "127.0.0.1", identity }: NetTestServerOptions = {}) {
  return Bun.serve<{ path: string }>({
    port,
    hostname,
    tls: identity && { cert: Bun.file(identity.cert), key: Bun.file(identity.key) },
    fetch(request, server) {
      const url = new URL(request.url);
      if (url.pathname === "/ws" && server.upgrade(request, { data: { path: url.searchParams.get("mode") ?? "echo" } })) return;
      if (url.pathname === "/json") return Response.json({ hello: "xbox", query: url.searchParams.get("q") });
      if (url.pathname === "/echo") return request.text().then((body) => Response.json({ method: request.method, body, contentType: request.headers.get("content-type"), auth: request.headers.get("authorization") }));
      if (url.pathname === "/chunked") {
        const stream = new ReadableStream({
          async start(controller) {
            for (const part of ["first ", "second ", "third"]) {
              controller.enqueue(new TextEncoder().encode(part));
              await Bun.sleep(20);
            }
            controller.close();
          },
        });
        return new Response(stream);
      }
      if (url.pathname === "/redirect") return Response.redirect("/json?q=redirected", 302);
      if (url.pathname === "/large") return new Response("x".repeat(LARGE_BODY_LENGTH));
      if (url.pathname === "/unicode") return new Response(UNICODE_TEXT, { headers: { "content-type": "text/plain; charset=utf-8" } });
      if (url.pathname === "/slow") return Bun.sleep(5000).then(() => new Response("late"));
      return new Response("missing", { status: 404, statusText: "Not Found" });
    },
    websocket: {
      open(socket) {
        if (socket.data.path === "close") socket.close(4001, "bye");
        if (socket.data.path === "push") socket.send("pushed");
      },
      message(socket, message) {
        socket.send(message);
      },
    },
  });
}

export function startNetTestServers(certificates: TestCertificates, { port: firstPort = 0, hostname = "127.0.0.1" }: NetTestServerOptions = {}) {
  const identities = [undefined, certificates.valid, certificates.wrongHost, certificates.expired, certificates.untrusted, certificates.notYetValid];
  const servers = identities.map((identity, index) => startNetTestServer({ port: firstPort && firstPort + index, hostname, identity }));
  const [port, securePort, wrongHostPort, expiredPort, untrustedPort, notYetValidPort] = servers.map((server) => Number(server.url.port));
  const ports: NetTestPorts = { port, securePort, wrongHostPort, expiredPort, untrustedPort, notYetValidPort };
  return { ports, stop: () => servers.forEach((server) => server.stop(true)) };
}
