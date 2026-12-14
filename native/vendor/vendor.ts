import { createHash } from "node:crypto";
import { cpSync, existsSync, mkdirSync, readFileSync, readdirSync, rmSync, statSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { $ } from "bun";
import { DLMALLOC_ROOT, MUSL_ROOT, muslArchitectureOverrides, muslFiles, muslWholeDirectories } from "../libc/libc";

const DOWNLOADS = process.env.RNX_DOWNLOADS ?? "/work/rnx/dl/vendor";
const QUICKJS_ROOT = join(import.meta.dir, "quickjs");
const MBEDTLS_ROOT = join(import.meta.dir, "mbedtls");
const ROOTS_ROOT = join(import.meta.dir, "roots");

const archives = {
  musl: {
    url: "https://git.musl-libc.org/cgit/musl/snapshot/musl-1.2.5.tar.gz",
    sha256: "83ff394502d1c334b040ea9bc66ec48bba453585e25b05f4bde3741d8245d883",
    directory: "musl-1.2.5",
  },
  quickjs: {
    url: "https://bellard.org/quickjs/quickjs-2026-06-04.tar.xz",
    sha256: "b376e839b322978313d929fd20663b11ba58b75df5a46c126dd19ea2fa70ad2a",
    directory: "quickjs-2026-06-04",
  },
  dlmalloc: {
    url: "https://gee.cs.oswego.edu/pub/misc/malloc-2.8.6.c",
    sha256: "103602c3fcbe200d5e257cdd7353d84bcc033d887bea3b245321319bf5401f47",
    directory: "",
  },
  mbedtls: {
    url: "https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-4.1.2/mbedtls-4.1.2.tar.bz2",
    sha256: "392215e5e4846df04e2f4c4516079303bd73edde837d8f3e68fb4d4d7ddf0126",
    directory: "mbedtls-4.1.2",
  },
  roots: {
    url: "https://curl.se/ca/cacert-2026-12-03.pem",
    sha256: "e356a5219f234da64b8589947e3a6f1ed9fc0906358c8d354d804bf3c0ff2f12",
    directory: "",
  },
};

const quickjsFiles = [
  "LICENSE", "VERSION", "Changelog", "cutils.c", "cutils.h", "dtoa.c", "dtoa.h", "libregexp-opcode.h", "libregexp.c", "libregexp.h",
  "libunicode-table.h", "libunicode.c", "libunicode.h", "list.h", "quickjs-atom.h", "quickjs-opcode.h", "quickjs.c", "quickjs.h",
];

const mbedtlsDirectories = [
  "include", "library", "tf-psa-crypto/include", "tf-psa-crypto/core", "tf-psa-crypto/dispatch", "tf-psa-crypto/drivers/builtin/include",
  "tf-psa-crypto/drivers/builtin/src", "tf-psa-crypto/extras", "tf-psa-crypto/platform", "tf-psa-crypto/utilities",
];

async function download({ url, sha256 }: { url: string; sha256: string }) {
  mkdirSync(DOWNLOADS, { recursive: true });
  const file = join(DOWNLOADS, url.slice(url.lastIndexOf("/") + 1));
  if (!existsSync(file)) await $`curl -sSL --fail -o ${file} ${url}`;
  const actual = createHash("sha256").update(readFileSync(file)).digest("hex");
  if (actual !== sha256) throw new Error(`${file}: sha256 ${actual}, expected ${sha256}`);
  return file;
}

async function extract(archive: { url: string; sha256: string; directory: string }) {
  const file = await download(archive);
  const target = join(DOWNLOADS, archive.directory);
  rmSync(target, { recursive: true, force: true });
  await $`tar -xf ${file} -C ${DOWNLOADS}`;
  return target;
}

function copy(from: string, to: string) {
  mkdirSync(dirname(to), { recursive: true });
  cpSync(from, to, { recursive: true });
}

function copySourceDirectory(upstream: string, directory: string, names?: string[]) {
  const files = readdirSync(join(upstream, "src", directory), { withFileTypes: true }).filter((entry) => entry.isFile());
  for (const { name } of files) {
    const isWanted = name.endsWith(".h") || !names || names.includes(name.replace(/\.[cS]$/, ""));
    if (isWanted) copy(join(upstream, "src", directory, name), join(MUSL_ROOT, "src", directory, name));
  }
}

async function vendorMusl() {
  const upstream = await extract(archives.musl);
  rmSync(MUSL_ROOT, { recursive: true, force: true });
  for (const file of ["COPYRIGHT", "VERSION"]) copy(join(upstream, file), join(MUSL_ROOT, file));
  copy(join(upstream, "include"), join(MUSL_ROOT, "include"));
  copy(join(upstream, "arch/generic/bits"), join(MUSL_ROOT, "include/bits"));
  copy(join(upstream, "arch/powerpc/bits"), join(MUSL_ROOT, "include/bits"));
  for (const template of ["alltypes.h.in", "bits/alltypes.h.in", "bits/syscall.h.in"]) rmSync(join(MUSL_ROOT, "include", template));
  const alltypes =
    await $`sed -f ${join(upstream, "tools/mkalltypes.sed")} ${join(upstream, "arch/powerpc/bits/alltypes.h.in")} ${join(upstream, "include/alltypes.h.in")}`.text();
  writeFileSync(
    join(MUSL_ROOT, "include/bits/alltypes.h"),
    alltypes.replace("#define _REDIR_TIME64 1\n", "").replace("#define _Addr int", "#define _Addr long"),
  );
  const syscalls = readFileSync(join(upstream, "arch/powerpc/bits/syscall.h.in"), "utf8");
  writeFileSync(join(MUSL_ROOT, "include/bits/syscall.h"), syscalls + syscalls.replaceAll("__NR_", "SYS_"));
  copy(join(upstream, "arch/powerpc/atomic_arch.h"), join(MUSL_ROOT, "arch/powerpc/atomic_arch.h"));
  copy(join(upstream, "arch/generic/fp_arch.h"), join(MUSL_ROOT, "arch/generic/fp_arch.h"));
  copy(join(upstream, "src/include"), join(MUSL_ROOT, "src/include"));
  for (const directory of [...muslWholeDirectories, ...muslArchitectureOverrides]) copySourceDirectory(upstream, directory);
  for (const [directory, names] of Object.entries(muslFiles)) copySourceDirectory(upstream, directory, names);
}

async function vendorQuickjs() {
  const upstream = await extract(archives.quickjs);
  rmSync(QUICKJS_ROOT, { recursive: true, force: true });
  for (const file of quickjsFiles) copy(join(upstream, file), join(QUICKJS_ROOT, file));
}

async function vendorDlmalloc() {
  const file = await download(archives.dlmalloc);
  rmSync(DLMALLOC_ROOT, { recursive: true, force: true });
  copy(file, join(DLMALLOC_ROOT, "malloc.c"));
}

async function vendorMbedtls() {
  const upstream = await extract(archives.mbedtls);
  rmSync(MBEDTLS_ROOT, { recursive: true, force: true });
  copy(join(upstream, "LICENSE"), join(MBEDTLS_ROOT, "LICENSE"));
  for (const directory of mbedtlsDirectories) {
    mkdirSync(join(MBEDTLS_ROOT, directory), { recursive: true });
    cpSync(join(upstream, directory), join(MBEDTLS_ROOT, directory), {
      recursive: true,
      filter: (path) => statSync(path).isDirectory() || /\.[ch]$/.test(path),
    });
  }
}

async function vendorRoots() {
  const file = await download(archives.roots);
  const pem = readFileSync(file, "utf8");
  const certificates = [...pem.matchAll(/-----BEGIN CERTIFICATE-----([^-]+)-----END CERTIFICATE-----/g)].map(([, base64]) => Buffer.from(base64, "base64"));
  rmSync(ROOTS_ROOT, { recursive: true, force: true });
  mkdirSync(ROOTS_ROOT, { recursive: true });
  writeFileSync(join(ROOTS_ROOT, "roots.der"), Buffer.concat(certificates));
  writeFileSync(join(ROOTS_ROOT, "SOURCE"), `${archives.roots.url}\n${certificates.length} certificates, Mozilla's roots for TLS servers as packaged by curl\n`);
}

const vendors: Record<string, () => Promise<void>> = { musl: vendorMusl, quickjs: vendorQuickjs, dlmalloc: vendorDlmalloc, mbedtls: vendorMbedtls, roots: vendorRoots };
const wanted = process.argv.slice(2);

for (const name of wanted.length ? wanted : Object.keys(vendors)) await vendors[name]();
