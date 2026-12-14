import { readFileSync } from "node:fs";
import { join, resolve } from "node:path";
import type { NativeSource } from "../../toolchain/build-native";

const NET_ROOT = import.meta.dir;
const ROOTS_DER = resolve(NET_ROOT, "../vendor/roots/roots.der");

export const MBEDTLS_ROOT = resolve(NET_ROOT, "../vendor/mbedtls");

const mbedtlsFiles: Record<string, string[]> = {
  library: [
    "mps_reader", "ssl_ciphersuites", "ssl_client", "ssl_msg", "ssl_tls", "ssl_tls12_client", "ssl_tls13_client", "ssl_tls13_generic",
    "ssl_tls13_keys", "x509", "x509_crt", "x509_oid",
  ],
  "tf-psa-crypto/core": ["psa_crypto", "psa_crypto_client", "psa_crypto_driver_wrappers_no_static", "psa_crypto_random", "psa_crypto_slot_management", "psa_util"],
  "tf-psa-crypto/drivers/builtin/src": [
    "aes", "bignum", "bignum_core", "chacha20", "chachapoly", "cipher", "cipher_wrap", "ecdsa", "ecp", "ecp_curves", "entropy", "entropy_poll",
    "gcm", "hmac_drbg", "poly1305", "psa_crypto_aead", "psa_crypto_cipher", "psa_crypto_ecp", "psa_crypto_hash", "psa_crypto_mac", "psa_crypto_rsa",
    "psa_util_internal", "rsa", "rsa_alt_helpers", "sha1", "sha256", "sha512",
  ],
  "tf-psa-crypto/extras": ["md", "pk", "pk_ecc", "pk_rsa", "pk_wrap", "pkparse"],
  "tf-psa-crypto/platform": ["platform", "platform_util"],
  "tf-psa-crypto/utilities": ["asn1parse", "asn1write", "constant_time", "oid"],
};

const mbedtlsIncludeDirs = ["include", "tf-psa-crypto/include", "tf-psa-crypto/dispatch", "tf-psa-crypto/drivers/builtin/include", ...Object.keys(mbedtlsFiles)];

export const mbedtlsFlags = [
  ...mbedtlsIncludeDirs.map((directory) => `-I${join(MBEDTLS_ROOT, directory)}`),
  `-I${NET_ROOT}`,
  `-DMBEDTLS_CONFIG_FILE="mbedtls-config.h"`,
  `-DTF_PSA_CRYPTO_CONFIG_FILE="mbedtls-crypto-config.h"`,
];

export const mbedtlsSources = Object.entries(mbedtlsFiles).flatMap(([directory, names]) => names.map((name) => join(MBEDTLS_ROOT, directory, `${name}.c`)));

export const netIncludeDirs = [NET_ROOT];

const sharedFiles = ["net.c", "net-buffer.c", "net-http.c", "net-websocket.c", "net-tls.c"];

export const netHostSources = [...sharedFiles, "net-socket-host.c", "net-platform-host.c"].map((file) => join(NET_ROOT, file));

export const netSources: NativeSource[] = [
  ...[...sharedFiles, "net-socket-xbox.c", "net-dns-emulator.c", "net-platform-xbox.c"].map((file) => ({ path: join(NET_ROOT, file), flags: mbedtlsFlags })),
  ...mbedtlsSources.map((path) => ({ path, flags: [...mbedtlsFlags, "-w"] })),
];

export function rootCertificates(extraPemFiles: string[] = []) {
  const extra = extraPemFiles.flatMap((file) => {
    const blocks = [...readFileSync(file, "utf8").matchAll(/-----BEGIN CERTIFICATE-----([^-]+)-----END CERTIFICATE-----/g)];
    const certificates = blocks.map(([, base64]) => Buffer.from(base64, "base64"));
    if (!certificates.length) throw new Error(`${file}: no PEM certificate found`);
    if (certificates.some((der) => der[0] !== 0x30 || der[1] !== 0x82)) throw new Error(`${file}: only certificates of 256 bytes to 64 KB are supported`);
    return certificates;
  });
  return Buffer.concat([readFileSync(ROOTS_DER), ...extra]);
}
