import { mkdirSync, rmSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { $ } from "bun";

export type TestIdentity = { cert: string; key: string };

export type TestCertificates = {
  rootPath: string;
  valid: TestIdentity;
  expired: TestIdentity;
  notYetValid: TestIdentity;
  wrongHost: TestIdentity;
  untrusted: TestIdentity;
};

type Validity = { startDate: string; endDate: string };

const CURRENT: Validity = { startDate: "20260101000000Z", endDate: "20360101000000Z" };
const EXPIRED: Validity = { startDate: "20200101000000Z", endDate: "20210101000000Z" };
const NOT_YET_VALID: Validity = { startDate: "20400101000000Z", endDate: "20450101000000Z" };

function subjectAlternativeName(host: string) {
  return /^[0-9.]+$/.test(host) ? `IP:${host}` : `DNS:${host}`;
}

async function createAuthority(directory: string, name: string) {
  mkdirSync(join(directory, "issued"), { recursive: true });
  writeFileSync(join(directory, "index.txt"), "");
  writeFileSync(join(directory, "serial"), "1000\n");
  writeFileSync(
    join(directory, "authority.cnf"),
    [
      "[ca]\ndefault_ca = authority",
      `[authority]\ndir = ${directory}\ndatabase = $dir/index.txt\nnew_certs_dir = $dir/issued\nserial = $dir/serial\nprivate_key = $dir/root.key\ncertificate = $dir/root.pem`,
      "default_md = sha256\npolicy = anything\ncopy_extensions = copy\nunique_subject = no",
      "[anything]\ncommonName = supplied\n",
    ].join("\n"),
  );
  await $`openssl ecparam -name prime256v1 -genkey -noout -out ${join(directory, "root.key")}`.quiet();
  await $`openssl req -x509 -new -key ${join(directory, "root.key")} -sha256 -days 3650 -subj ${`/CN=${name}`} -addext basicConstraints=critical,CA:TRUE -addext keyUsage=critical,keyCertSign -out ${join(directory, "root.pem")}`.quiet();
}

async function issue(directory: string, name: string, hosts: string[], { startDate, endDate }: Validity): Promise<TestIdentity> {
  const key = join(directory, `${name}.key`);
  const request = join(directory, `${name}.csr`);
  const cert = join(directory, `${name}.pem`);
  await $`openssl ecparam -name prime256v1 -genkey -noout -out ${key}`.quiet();
  await $`openssl req -new -key ${key} -subj ${`/CN=${hosts[0]}`} -addext ${`subjectAltName=${hosts.map(subjectAlternativeName).join(",")}`} -out ${request}`.quiet();
  await $`openssl ca -batch -notext -config ${join(directory, "authority.cnf")} -startdate ${startDate} -enddate ${endDate} -in ${request} -out ${cert}`.quiet();
  return { cert, key };
}

export async function createTestCertificates(directory: string, hosts: string[]): Promise<TestCertificates> {
  rmSync(directory, { recursive: true, force: true });
  const trusted = join(directory, "trusted");
  const other = join(directory, "other");
  await createAuthority(trusted, "RNX net test root");
  await createAuthority(other, "RNX untrusted test root");
  return {
    rootPath: join(trusted, "root.pem"),
    valid: await issue(trusted, "valid", hosts, CURRENT),
    expired: await issue(trusted, "expired", hosts, EXPIRED),
    notYetValid: await issue(trusted, "not-yet-valid", hosts, NOT_YET_VALID),
    wrongHost: await issue(trusted, "wrong-host", ["elsewhere.test"], CURRENT),
    untrusted: await issue(other, "untrusted", hosts, CURRENT),
  };
}
