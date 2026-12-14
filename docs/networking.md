# Networking

Apps get the standard `fetch` and `WebSocket` globals, so network code looks like any React Native app:

```ts
const response = await fetch("https://example.com/api/status", { headers: { authorization: `Bearer ${token}` } });
const status = await response.json();

const socket = new WebSocket("wss://example.com/ws");
socket.onmessage = ({ data }) => console.log(data);
socket.onopen = () => socket.send(JSON.stringify({ hello: "xbox" }));
```

`http://`, `https://`, `ws://` and `wss://` all work; only the scheme in the URL changes. There is nothing to configure for TLS and nothing the person holding the controller has to answer.

## What is supported

- `fetch(url, { method, headers, body, signal, redirect })` with a string body (anything else is passed through `String()`). It follows up to 5 redirects. The `Response` has `ok`, `status`, `statusText`, `headers`, `url`, `text()`, `json()` and `clone()`. Bodies are decoded as UTF-8 text; there is no `arrayBuffer()` or streaming body.
- `Headers` (case-insensitive, `get`, `set`, `append`, `has`, `delete`, `forEach`, iteration), `AbortController` and `AbortSignal` (with `AbortSignal.timeout(ms)`).
- `WebSocket(url, protocols?, { headers }?)` with `onopen`, `onmessage`, `onerror`, `onclose`, `addEventListener`, `send(string | ArrayBuffer)`, `close(code, reason)`, `readyState` and the `CONNECTING`/`OPEN`/`CLOSING`/`CLOSED` constants. Text messages arrive as strings and binary ones as `ArrayBuffer`s; fragmented messages are joined, pings are answered, and the close handshake is done both ways. The third argument is React Native's: extra upgrade headers.
- `https://` and `wss://`: TLS 1.3 and 1.2 with certificates checked against Mozilla's public roots and the host name in the URL. See "TLS" below.
- Host names go through XAM's DNS (`NetDll_XNetDnsLookup`); IPv4 literals and `localhost` skip it. No IPv6.

The globals are installed by the `react-native` package only when the native module is present, so bun tests keep their own `fetch`.

## How it works

`native/net` is C. Sockets come from XAM (`NetDll_socket` and friends, imported by ordinal like every other export). Following [xsdk](https://github.com/xenosworks/xsdk)'s hardware results, each socket is marked with `SOL_SOCKET` option `0x5801` before connecting (on the console only those reach the LAN or the internet), made non-blocking with Winsock's `FIONBIO`, and `NetDll_XNetStartup` asks for 32 stream sockets with 63 KB receive buffers.

Everything runs on the JS thread without blocking. Once a frame, before timers run, `net_frame` steps every open connection: wait for DNS, wait for the connect (`NetDll_select` with a zero timeout), send what is queued, read what arrived (up to 8 MB a frame), then parse. HTTP/1.1 requests are sent with `Connection: close` and `Accept-Encoding: identity`; responses are read by `Content-Length`, chunked encoding or until close. A WebSocket upgrade sends a random key and no extensions, so the server never compresses. Client frames are masked; messages up to 64 MB are accepted. Results reach JavaScript through one callback per connection, never from inside the call that started it.

| File | What |
| --- | --- |
| `net.c` | Connections, the per-frame state machine, the `__net` JS binding |
| `net-http.c` | URL parsing, request line, response head, chunked bodies |
| `net-websocket.c` | Handshake key, frame encoding and decoding |
| `net-tls.c` | TLS sessions and the thread that runs them |
| `net-socket-xbox.c` | XAM sockets and DNS |
| `net-dns-emulator.c` | DNS over UDP, used only in Xenia |
| `net-platform-xbox.c` | Lock, TLS thread, random bytes and clock on the console |
| `net-socket-host.c`, `net-platform-host.c` | POSIX versions of the two above, for host tests |
| `mbedtls-config.h`, `mbedtls-crypto-config.h` | What is compiled from Mbed TLS |
| `net.ts` | Source lists and compiler flags for builds |
| `packages/react-native/src/net/` | `fetch`, `Headers`, `Response`, `WebSocket`, `AbortController` |

## TLS

TLS is [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) 4.1.2, the current long-term support release, unmodified in `native/vendor/mbedtls`. It is built as a client only: TLS 1.3 and 1.2, ECDHE key exchange (X25519, P-256, P-384, P-521), ECDSA and RSA certificates, AES-GCM and ChaCha20-Poly1305. The console's own TLS is not used.

**Certificates.** Every connection checks the server's chain against Mozilla's root certificates (113 of them, the set curl publishes, in `native/vendor/roots/roots.der`) and checks that the certificate names the host in the URL. Nothing turns this off. A failed check rejects the `fetch` (or fires `error` and `close` with code 1006 on a `WebSocket`) with one of:

- `the server's certificate is not signed by a trusted authority`
- `the server's certificate is for a different host name`
- `the server's certificate has expired, or this console's clock is ahead`

To trust a private authority as well, for a server on your own network, list its certificate in `app.json`; it is added to the public roots when the app is built:

```json
{ "extraRootCertificates": ["certs/my-root.pem"] }
```

**Nothing blocks the JS thread.** A handshake is tens of milliseconds of arithmetic, so TLS runs on its own thread (hardware thread 5, next to storage). When the TCP connection is up, the JS thread hands the socket to that thread, and from then on only swaps buffers with it once a frame: plain bytes to send go in, decrypted bytes come out, under one short lock. The handshake, certificate checks, encryption and the socket calls all happen on the TLS thread. The first `https` request starts the thread, which loads the roots (about 20 ms in Xenia).

**The clock.** Consoles often boot with a wrong clock: unplugged for a while, a 360 comes back on 22 November 2005, and a modified console usually cannot reach the service that would correct it. A wrong clock must not break every `https` request, and asking the user to fix it is not acceptable, so:

- A certificate that is "not valid yet" is accepted. That only happens when the console's clock is behind.
- Expiry is checked against the console's clock or the date the app was built, whichever is later.

What this costs: on a console whose clock is behind, a certificate that expired after the app was built is still accepted. To use that, someone needs the private key of a certificate a public authority really issued for that exact host, and a position between the console and the server. The chain and the host name are always checked in full, and a console with the right clock behaves like any other TLS client. The other direction is not handled: if the clock is set ahead of the real date, valid certificates look expired and `https` fails with the third message above.

**Random numbers.** Keys come from Mbed TLS's generator, seeded from two kernel sources combined, `XeCryptRandom` and `NetDll_XNetRandom`, with the timebase mixed in. If both return only zeros, TLS refuses to start instead of running with a known seed. In Xenia both calls are implemented with a generator seeded from the PC's random device.

**Cost.** In a `.xex`, Mbed TLS adds about 225 KB, the roots 120 KB and the code around them 25 KB: about 370 KB in all. At run time the parsed roots take about 200 KB of heap from the first `https` request on, and each open TLS connection about 40 KB.

A full handshake, measured as time spent computing on the TLS thread in Xenia (PowerPC code translated to x86 on the PC, so not console speed):

| Server | Handshake |
| --- | --- |
| Local test server, P-256 chain | about 25 ms |
| Cloudflare site | about 35 ms |
| Let's Encrypt certificate (three P-384 signatures to check) | 57 to 73 ms, and up to 125 ms while an app is still starting |

No console was available to measure. JavaScript runs 2 to 2.5 times slower on the console than in Xenia on the same PC, so expect roughly 100 to 300 ms per handshake there, on the TLS thread. Frames are not affected: the longest gap between frames during a handshake is 16 to 18 ms in Xenia.

To update: change the version and checksum in `native/vendor/vendor.ts` and run `bun native/vendor/vendor.ts mbedtls` or `bun native/vendor/vendor.ts roots`.

## Xenia differences

- Xenia passes the Linux host's `errno` through `NetDll_WSAGetLastError`: a connect in progress is 115 (`EINPROGRESS`) and an empty read 11 (`EAGAIN`), where the console says `WSAEWOULDBLOCK` (10035). Both are treated as "try again".
- Xenia hands `NetDll_select`'s first argument straight to the host's `select`, where Winsock ignores it. Passing 0 there means nothing is ever ready, so the runtime passes 1024.
- In Xenia the guest's sockets are the host's, so `127.0.0.1` is the PC.
- `NetDll_XNetDnsLookup` is a stub in Xenia that always reports failure. When the runtime sees it is in Xenia (`XamGetSystemVersion()` is 0) it resolves names itself with a DNS query over UDP: first to `127.0.0.53` (the PC's own resolver on Linux, which also knows tailnet names), then to `1.1.1.1` if that gives no answer in 2 seconds. The console never uses this path.
- Xenia's `NetDll_recv` and `NetDll_send` do not record an error code, so "nothing to read yet" cannot be told from a failure through them. In Xenia the runtime reads with `NetDll_recvfrom`, which does record it, and treats a failed send as "try again"; a dead connection then shows up on the next read.
- Xenia (the Linux build used here) sometimes creates a guest thread and never runs it. It happened to the TLS thread in 2 of about 20 runs of `net-check`, and to the JS thread in 1 of those and in 4 of 22 earlier runs of another app, so it is not specific to TLS. When it hits the TLS thread, the first `https` request never completes. Run again.

## Tests

- `bun tests/host/run-net-test.ts` builds QuickJS, `native/net`, Mbed TLS and the JS layer for the host (`RNX_NET_TEST_ASAN=1` adds ASan and UBSan) and runs 41 checks against Bun servers it starts:
  - 17 over plain `http` and `ws`: JSON, POST bodies and headers, chunked bodies, redirects, 404, a 2 MB body, UTF-8, abort, a refused connection, WebSocket echo, a 1 MB message, client and server close, a refused upgrade.
  - The same requests and sockets over `https` and `wss`, plus `https` by IP address, and that a handshake leaves no gap longer than 50 ms between frames.
  - What must fail: a certificate for another host name, an expired certificate, a certificate from an issuer that is not trusted (over `https` and over `wss`), and `https` to a plain `http` port.
  - What must work although the dates say otherwise: a certificate that is not valid until 2040 (see "The clock" above).
  - It generates its certificates with `openssl` on each run: a root that only this test binary trusts, and one server per case.
  - All 41 run twice, once with the right clock and once with the clock set to 22 November 2005, which is what a console shows after losing power.
  - Extra arguments are URLs to fetch as well: `bun tests/host/run-net-test.ts https://www.cloudflare.com/cdn-cgi/trace`.
- `examples/net-check` runs the same 41 checks as an app. `bun serve.ts <address the app should call> [urls to fetch as well]` starts the servers on ports 8737 to 8742 and writes `server.json` and the test root (which `app.json` adds through `extraRootCertificates`); then `rnx run` (Xenia, address `127.0.0.1`) or `rnx deploy` (console, the PC's LAN address).
- In Xenia all 41 pass, and so do requests by name to a Cloudflare site, to letsencrypt.org and to a `tailscale serve` address with a Let's Encrypt certificate. The 2 MB body takes about 40 ms over `http` and about 120 ms over `https` there.
- On an RGH Corona (kernel 2.0.17559) over 100 Mbit/s Ethernet the 17 plain checks pass and the 2 MB body takes 621 ms. **The TLS checks have not been run on a console yet.**

## Not yet

HTTP keep-alive and connection reuse (so every `https` request does a full handshake), TLS session resumption, HTTP/2, client certificates, streaming response bodies, `FormData`, `Blob`, `URL` and `URLSearchParams`, compression, proxies, IPv6.
