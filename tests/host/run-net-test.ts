import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { $ } from "bun";
import { mbedtlsFlags, mbedtlsSources, netHostSources, rootCertificates } from "../../native/net/net";
import type { NetCheckTarget } from "../net/net-checks";
import { createTestCertificates } from "../net/net-test-certificates";
import { startNetTestServers } from "../net/net-test-server";

const ROOT = resolve(import.meta.dir, "../..");
const OUT = join(ROOT, "build/host");
const QUICKJS = join(ROOT, "native/vendor/quickjs");
const CLANG = join(process.env.RNX_LLVM_BIN ?? "/usr/lib/llvm-18/bin", "clang");
const DEAD_CLOCK_UNIX_TIME = Date.UTC(2005, 10, 22) / 1000;

mkdirSync(OUT, { recursive: true });
const certificates = await createTestCertificates(join(OUT, "net-test-certificates"), ["localhost", "127.0.0.1"]);
const rootCertificatesPath = join(OUT, "net-test-roots.der");
writeFileSync(rootCertificatesPath, rootCertificates([certificates.rootPath]));
const servers = startNetTestServers(certificates);
const target: NetCheckTarget = { host: "127.0.0.1", ...servers.ports, publicUrls: process.argv.slice(2) };
const bundle = await Bun.build({ entrypoints: [join(import.meta.dir, "net-test.ts")], target: "browser", format: "iife" });
if (!bundle.success) throw new AggregateError(bundle.logs, "bundle failed");
const bundlePath = join(OUT, "net-test.js");
await Bun.write(bundlePath, `globalThis.__netTestTarget = ${JSON.stringify(target)};\n${await bundle.outputs[0].text()}`);

const version = readFileSync(join(QUICKJS, "VERSION"), "utf8").trim();
const sources = [
  ...["quickjs.c", "libregexp.c", "libunicode.c", "cutils.c", "dtoa.c"].map((file) => join(QUICKJS, file)),
  join(ROOT, "native/js/js-runtime.c"),
  join(ROOT, "native/js/js-prelude.S"),
  ...netHostSources,
  ...mbedtlsSources,
  join(import.meta.dir, "net-host.c"),
];
const binary = join(OUT, "net-host");
const sanitize = process.env.RNX_NET_TEST_ASAN ? ["-fsanitize=address,undefined"] : [];
await $`${CLANG} -O1 -g -w -D_GNU_SOURCE -DCONFIG_VERSION=${`"${version}"`} ${sanitize} ${mbedtlsFlags} -I${join(ROOT, "native/js")} -I${QUICKJS} ${sources} -lm -lpthread -o ${binary}`.cwd(ROOT);

const buildUnixTime = Math.floor(Date.now() / 1000);
console.log("clock right");
const rightClock = await $`${binary} ${bundlePath} ${rootCertificatesPath} ${buildUnixTime}`.cwd(ROOT).nothrow();
console.log("clock in 2005");
const deadClock = await $`${binary} ${bundlePath} ${rootCertificatesPath} ${buildUnixTime}`.cwd(ROOT).env({ ...process.env, RNX_NET_TEST_UNIX_TIME: String(DEAD_CLOCK_UNIX_TIME) }).nothrow();
servers.stop();
process.exit(rightClock.exitCode || deadClock.exitCode);
