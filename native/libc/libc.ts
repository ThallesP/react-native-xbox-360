import { existsSync, readdirSync } from "node:fs";
import { join, resolve } from "node:path";
import type { NativeSource } from "../../toolchain/build-native";

const LIBC_ROOT = import.meta.dir;
const KERNEL_ROOT = resolve(LIBC_ROOT, "../kernel");

export const MUSL_ROOT = resolve(LIBC_ROOT, "../vendor/musl");
export const DLMALLOC_ROOT = resolve(LIBC_ROOT, "../vendor/dlmalloc");

export const muslArchitectureOverrides = ["math/powerpc", "fenv/powerpc", "setjmp/powerpc"];

export const muslWholeDirectories = ["math"];

export const muslFiles: Record<string, string[]> = {
  string: [
    "bcmp", "bcopy", "bzero", "memccpy", "memchr", "memcmp", "memcpy", "memmem", "memmove", "mempcpy", "memrchr", "memset",
    "stpcpy", "stpncpy", "strcasecmp", "strcasestr", "strcat", "strchr", "strchrnul", "strcmp", "strcpy", "strcspn", "strdup",
    "strlcat", "strlcpy", "strlen", "strncasecmp", "strncat", "strncmp", "strncpy", "strndup", "strnlen", "strpbrk", "strrchr",
    "strsep", "strspn", "strstr", "strtok", "strtok_r", "wcschr", "wcscmp", "wcscpy", "wcslen", "wcsncmp", "wcsncpy", "wcsnlen",
    "wmemchr", "wmemcmp", "wmemcpy", "wmemmove", "wmemset",
  ],
  ctype: [
    "__ctype_get_mb_cur_max", "isalnum", "isalpha", "isascii", "isblank", "iscntrl", "isdigit", "isgraph", "islower", "isprint", "ispunct", "isspace",
    "isupper", "isxdigit", "toascii", "tolower", "toupper",
  ],
  stdlib: [
    "abs", "atof", "atoi", "atol", "atoll", "bsearch", "div", "imaxabs", "imaxdiv", "labs", "ldiv", "llabs", "lldiv", "qsort",
    "qsort_nr", "strtod", "strtol",
  ],
  internal: ["floatscan", "intscan", "libc", "shgetc"],
  stdio: [
    "__lockfile", "__overflow", "__toread", "__towrite", "__uflow", "fflush", "fprintf", "fputc", "fputs", "fwrite", "ofl", "printf",
    "putc", "putchar", "puts", "snprintf", "sprintf", "sscanf", "vfprintf", "vfscanf", "vprintf", "vsnprintf", "vsprintf", "vsscanf",
  ],
  errno: ["__errno_location", "strerror"],
  locale: ["__lctrans", "c_locale"],
  thread: ["__lock"],
  multibyte: ["internal", "mbrtowc", "mbsinit", "mbtowc", "wcrtomb", "wctomb"],
  time: ["__month_to_secs", "__secs_to_tm", "__tm_to_secs", "__year_to_secs", "difftime", "gmtime", "gmtime_r", "timegm"],
  prng: ["rand", "rand_r"],
  fenv: ["__flt_rounds", "fegetexceptflag", "feholdexcept", "fesetexceptflag", "fesetround", "feupdateenv"],
  network: ["inet_pton"],
};

export const libcIncludeDirs = [join(MUSL_ROOT, "include")];

const muslInternalFlags = [
  "-std=c99",
  "-D_XOPEN_SOURCE=700",
  "-fno-strict-aliasing",
  "-ffp-contract=off",
  "-w",
  `-I${join(LIBC_ROOT, "musl-arch")}`,
  `-I${join(MUSL_ROOT, "arch/powerpc")}`,
  `-I${join(MUSL_ROOT, "arch/generic")}`,
  `-I${join(MUSL_ROOT, "src/include")}`,
  `-I${join(MUSL_ROOT, "src/internal")}`,
  `-I${KERNEL_ROOT}`,
];

function sourcesIn(directory: string) {
  return readdirSync(directory)
    .filter((file) => file.endsWith(".c") || file.endsWith(".S"))
    .sort()
    .map((file) => join(directory, file));
}

function muslSources() {
  if (!existsSync(join(MUSL_ROOT, "src"))) return [];
  const overrides = muslArchitectureOverrides.flatMap((directory) => sourcesIn(join(MUSL_ROOT, "src", directory)));
  const overridden = new Set(overrides.map((path) => path.replace("/powerpc/", "/").replace(/\.[cS]$/, "")));
  const generic = [
    ...muslWholeDirectories.flatMap((directory) => sourcesIn(join(MUSL_ROOT, "src", directory))),
    ...Object.entries(muslFiles).flatMap(([directory, names]) => names.map((name) => join(MUSL_ROOT, "src", directory, `${name}.c`))),
  ];
  return [...generic.filter((path) => !overridden.has(path.replace(/\.c$/, ""))), ...overrides];
}

const ownInternalSources = ["stdio.c", "thread.c", "time.c"];

const ownSources = ["atomic.c", "float-conversion.c", "heap.c", "int64.S", "process.c", "timebase.S"];

export const libcSources: NativeSource[] = [
  ...muslSources().map((path) => ({ path, flags: muslInternalFlags })),
  ...ownInternalSources.map((file) => ({ path: join(LIBC_ROOT, file), flags: muslInternalFlags })),
  ...ownSources.map((file) => ({ path: join(LIBC_ROOT, file), flags: [`-I${KERNEL_ROOT}`] })),
  {
    path: join(DLMALLOC_ROOT, "malloc.c"),
    flags: ["-w", `-I${KERNEL_ROOT}`, "-include", join(LIBC_ROOT, "malloc-config.h")],
  },
];
