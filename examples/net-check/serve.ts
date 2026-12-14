import { writeFileSync } from "node:fs";
import { join } from "node:path";
import type { NetCheckTarget } from "../../tests/net/net-checks";
import { createTestCertificates } from "../../tests/net/net-test-certificates";
import { startNetTestServers } from "../../tests/net/net-test-server";

const [host = "127.0.0.1", ...publicUrls] = process.argv.slice(2);
const certificates = await createTestCertificates(join(import.meta.dir, "build/certificates"), ["localhost", host]);
const { ports } = startNetTestServers(certificates, { port: 8737, hostname: "0.0.0.0" });
const target: NetCheckTarget = { host, ...ports, publicUrls };
writeFileSync(join(import.meta.dir, "server.json"), JSON.stringify(target));
console.log(`net-check servers on 0.0.0.0:${ports.port}-${ports.notYetValidPort}, app will call ${host}`);
