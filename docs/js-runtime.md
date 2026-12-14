# JavaScript runtime

QuickJS runs the app bundle on the console. It sits on a libc built for the target (`native/libc`) and is wrapped by a small C API (`native/js/js-runtime.h`) that the UI layer and the hardware modules use.

```
bun examples/native-js/build.ts
RNX_DISPLAY=:78 RNX_RUN_DIR=build/run-js bun toolchain/run-xenia.ts build/native-js/native-js.xex 22
```

The example runs 28 libc checks, 16 JavaScript test groups, 4 checks driven from C and a React 19 render with 804 host nodes. All 52 lines print `PASS` in Xenia; the log is at the end of this file.

## Using it in a build

```ts
import { jsIncludeDirs, jsSources } from "../../native/js/js";
import { libcIncludeDirs, libcSources } from "../../native/libc/libc";

await buildNative({
  sources: [...crtSources, ...libcSources, ...jsSources, "main.c"],
  includeDirs: [...libcIncludeDirs, ...jsIncludeDirs, join(NATIVE_ROOT, "kernel")],
  ...
});
```

`libcSources` and `jsSources` carry their own compiler flags per file, so the caller's flags stay untouched. A first build compiles about 400 files and takes about 30 seconds on 10 cores.

## Engine

QuickJS 2026-06-04 from bellard.org, unmodified, in `native/vendor/quickjs`. The brief named Bellard's latest 2025 release; 2026-06-04 is his current one and adds a small-block allocator, iterator helpers, set methods and `Math.sumPrecise`.

Why this one:

- It builds unmodified against this libc and passes every test below on the big-endian target. Typed arrays, `DataView` and the bytecode reader ask `is_be()` at run time, so no flag is needed.
- Its changelog for 2026-06-04 reports the new small-block allocator as 11% faster and the interpreter changes as 30% faster on bench-v8.
- It needs little from libc: a mutex and a condition variable for `Atomics`, nothing else threaded.

quickjs-ng (v0.18.0) was not built here. One thing it does better: its bytecode is endian-neutral (`JS_WRITE_OBJ_BSWAP` is obsolete there), where Bellard's needs `JS_WRITE_OBJ_BSWAP` when a little-endian host writes bytecode for the console.

What is left out: `quickjs-libc.c` (the `std` and `os` modules, workers, the REPL). `Atomics` is compiled in because the source turns it on for every non-Emscripten build; with no workers nothing can share a buffer.

## C API

All calls belong on the thread that created the runtime: QuickJS measures its stack limit from that thread's stack.

| Function | What it does |
| --- | --- |
| `js_runtime_create(options)` | New runtime and context with the globals below. `memoryLimitInBytes` 0 means no limit, `stackSizeInBytes` 0 means 768 KB (fits the 1 MB main thread stack). |
| `js_runtime_destroy(runtime)` | Frees timers, the context and the runtime. |
| `js_runtime_context(runtime)` | The `JSContext*`, for the QuickJS API (`JS_ToFloat64`, `JS_NewObject`, `JS_DupValue`...). |
| `js_runtime_from_context(context)` | The runtime, from inside a native function. |
| `js_runtime_eval(runtime, source, length, fileName)` | Runs a script, then pending promise jobs. The source does not need a terminating zero. Returns false after printing the exception. |
| `js_runtime_compile(runtime, source, length, fileName, &length)` | Compiles to bytecode without running. Free the result with `js_free`. |
| `js_runtime_eval_bytecode(runtime, bytecode, length)` | Runs bytecode made by `js_runtime_compile` on the same engine version. |
| `js_runtime_register_function(runtime, objectName, name, function, argumentCount)` | Adds a `JSCFunction` to `globalThis[objectName]`, creating the object, or to `globalThis` when `objectName` is `NULL`. |
| `js_runtime_call(runtime, function, argumentCount, arguments)` | Calls a JS function from C, prints an exception if it throws, runs promise jobs. |
| `js_runtime_report_exception(runtime)` | Prints the pending exception with its stack. |
| `js_runtime_run_jobs(runtime)` | Runs promise jobs until none are left and reports unhandled rejections. |
| `js_runtime_now()` | Milliseconds since boot from the timebase register, as a double. Same clock as `performance.now()`. |
| `js_runtime_tick(runtime, nowMs)` | One turn of the event loop. Returns the milliseconds until the next timer, 0 when work is still due, negative when no timer is scheduled. |
| `js_runtime_is_idle(runtime)` | True when no timer, immediate, animation frame or promise job is left. |

### The event loop

`js_runtime_tick` does, in order: promise jobs, due timers and immediates, the `requestAnimationFrame` callbacks registered before this tick (they receive `nowMs`), then due timers again. Promise jobs run after every callback. Timers run against `js_runtime_now()`; `nowMs` is only the timestamp animation frames see, so pass `js_runtime_now()` to keep it comparable with `performance.now()`.

Timer work stops after 8 ms per tick (`TICK_BUDGET_MS`) and continues on the next one. This is what lets the React scheduler, which yields every 5 ms through `setImmediate`, keep rendering inside one frame and still hand the frame back. A single callback that runs longer than the budget is not interrupted.

An app calls it once per vblank:

```c
for (;;) {
  double frameStartMs = js_runtime_now();
  js_runtime_tick(runtime, frameStartMs);
  render();
  gpu_wait_vblank();
}
```

### Globals

| Global | Notes |
| --- | --- |
| `console.log/info/debug/warn/error` | One `DbgPrint` line per line of output. Strings print raw, other values through QuickJS's object printer (`{ a: 1 }`, `Map(1) { 1 => 2 }`), errors with their stack. `warn` and `error` are prefixed. |
| `setTimeout`, `setInterval`, `clearTimeout`, `clearInterval` | Extra arguments are passed to the callback. Timers due in the same tick run in due-time order, then creation order. An interval never fires twice within 1 ms. |
| `setImmediate`, `clearImmediate` | Runs on the same tick when the budget allows. |
| `queueMicrotask` | A QuickJS job, same queue as promise reactions. |
| `requestAnimationFrame`, `cancelAnimationFrame` | One call per tick. |
| `performance.now()` | Milliseconds since boot. |
| `MessageChannel` | `port.postMessage(data)` delivers `{ data }` to the other port's `onmessage` through `setImmediate`. From `native/js/js-prelude.js`. |

React's scheduler picks `setImmediate` when it exists, then `MessageChannel`; both are there.

### Errors

An uncaught exception or an unhandled promise rejection prints its message and stack and the runtime keeps going:

```
Uncaught SyntaxError: expecting property name
    at <input>:1:2
    at parse (native)
    at loadSettings (throwing.js:1:27)
    at boot (throwing.js:2:19)
    at <eval> (throwing.js:3:5)
Unhandled promise rejection: Error: profile not found
    at fetchProfile (rejecting.js:1:49)
    at <eval> (rejecting.js:1:74)
```

A rejection is reported once the promise jobs that follow it have run and it still has no handler.

## libc

`native/libc/libc.ts` lists every source. `libcIncludeDirs` is one directory, musl's installed header tree.

| Part | Source |
| --- | --- |
| `string.h`, `ctype.h`, `stdlib.h` (`strtol`, `strtod`, `qsort`, `bsearch`), `stdio.h` formatting (`printf`, `snprintf`, `sscanf` families), `math.h` (all of musl's libm, 232 files), `fenv.h`, `setjmp`/`longjmp`, `gmtime`, `timegm`, `rand`, `inet_pton` | musl 1.2.5, unmodified, in `native/vendor/musl` |
| `malloc`, `free`, `realloc`, `calloc`, `posix_memalign`, `malloc_usable_size` | dlmalloc 2.8.6, unmodified, configured by `malloc-config.h` |
| Heap | `heap.c`: reserves 128 MB of 64 KB pages with `NtAllocateVirtualMemory` and commits 1 MB at a time. `LIBC_HEAP_SIZE_IN_BYTES` changes the size. |
| `stdout`, `stderr` | `stdio.c`: line buffered into `DbgPrint("%s\n")`, at most 399 characters per call. |
| `time`, `gettimeofday`, `clock_gettime`, `clock`, `nanosleep`, `usleep`, `sleep` | `time.c`: wall clock from `KeQuerySystemTime`, monotonic clock from `mftb` scaled by `KeQueryPerformanceFrequency`. |
| `errno`, stdio locks, `pthread_mutex_*`, `pthread_cond_*`, `sched_yield` | `thread.c`: one `struct pthread` per thread, found through `KeTlsGetValue`. |
| `abort`, `exit`, `assert`, `atexit`, `getenv` | `process.c`: `abort` and `exit` return to the dashboard with `XamLoaderTerminateTitle`. |
| 64-bit divide and modulo | `int64.S`: `divdu`/`divd` on the full registers. |
| `uint64` to and from `float`/`double`, 64-bit atomics | `float-conversion.c`, `atomic.c`: the helpers clang calls on 32-bit PowerPC. |

How musl runs without Linux: `native/libc/musl-arch` replaces two of its arch headers. `pthread_arch.h` returns the thread pointer from kernel TLS instead of `r2`, and `syscall_arch.h` routes every syscall to `libc_syscall`, which answers the futex calls musl's locks make by sleeping 1 ms and lets everything else fail with `ENOSYS`. That keeps musl's own `errno`, locale and stdio locking code in use.

Thread safety: `malloc` takes a kernel critical section (`RtlEnterCriticalSection`), so a waiting thread sleeps in the kernel. `printf` to `stdout` and `stderr` locks per call. The example allocates and frees from 3 threads at once.

`long double` is 64 bits (`-mlong-double-64` in `build-native.ts`), which matches the console's native ABI and is what musl expects on PowerPC.

### Updating the vendored code

`bun native/vendor/vendor.ts` downloads the archives (musl, QuickJS, dlmalloc, and for networking Mbed TLS and the root certificates), checks their SHA-256 and copies the files that `libc.ts` lists. Name some of them to fetch only those: `bun native/vendor/vendor.ts musl`. It makes two edits while generating `include/bits/alltypes.h`: `_Addr` becomes `long`, so `size_t` is the type clang gives `sizeof` on this target, and `_REDIR_TIME64` is dropped, so `time` functions keep their plain symbol names. `time_t` stays 64 bits.

## Changes outside native/libc and native/js

- `toolchain/build-native.ts`: a source can be `{ path, flags }`; compiles run `navigator.hardwareConcurrency` at a time instead of all at once; `-mlong-double-64`; C files are compiled to assembly first and every `mcrf` is rewritten as four `cror`.
- `native/kernel/xbox.h`: `KeTlsAlloc`, `KeTlsGetValue`, `KeTlsSetValue`, `NtYieldExecution`, `RtlTryEnterCriticalSection`.

### Why mcrf is rewritten

The Xenia build in `/work/rnx/dl/xenia` (`canary_experimental@936946439`, February 2026) emulates `mcrf` wrong: copying an "equal" or "less than" result to another condition field reads back as false. Clang emits `mcrf` when optimizing (62 times in this example). QuickJS then failed to find existing atoms, which showed up as `SyntaxError: expecting ','` in valid code and as `[].map` being undefined.

Upstream fixed it in commit `577fb8e` (September 2026, "Fix mcrf: copy the CR field instead of comparing it against zero"); the latest published release (`02d2cb5`, 24 March 2026) is older than the fix. Four `cror` instructions copy the same four bits, are emulated correctly by the old build and mean the same on hardware. The rewrite can go once Xenia is updated. `-mno-crbits` alone does not avoid it: the example still has 62 `mcrf` and fails the same way.

## Measured in Xenia

Xenia's JIT on this machine, not console speed. Each first run includes JIT compilation of the guest code it touches. The table is the run in the log below; over 7 runs the runtime took 112 to 164 ms to create, the bundle 65 to 119 ms to evaluate and the first render 20 to 33 ms.

| What | Time |
| --- | --- |
| Create runtime and context | 164 ms |
| Evaluate the React bundle (148 KB minified: react 19.3.1, react-reconciler 0.34.0, scheduler) | 65 ms |
| First render, 804 host nodes (160 rows) | 20 ms |
| State update that changes 2 rows of 160 | 4.4 ms average, 5.4 ms max |
| State update that changes all 160 rows | 25 ms |
| Reverse 160 keyed rows | 16 ms |
| Remove 80 rows | 4 ms |
| The 16 JavaScript test groups, about 300 ms of it waiting on timers | 640 ms |

Memory after the React test: 1.05 MB in the JS heap, 2 MB committed from the libc heap. The `.xex` is 1.3 MB.

Bundle evaluation is 65 ms, so the bundle ships as source. Bytecode works on the target (the round-trip check), and a host tool that writes it with `JS_WRITE_OBJ_BSWAP` is the next step if a larger bundle makes parsing slow.

## What does not work

- Local time is UTC. `Date.prototype.getTimezoneOffset()` is 0; the console's time zone setting is not read.
- ES modules: `js_runtime_eval` runs scripts. Bundle to one IIFE.
- `BigInt.asUintN(bits, negative)` is wrong in QuickJS 2026-06-04 when the value fits in `bits`: it returns the negative number. `js-prelude.js` wraps the builtin and adds `2n ** bits` to a negative result.
- `Atomics.wait` throws `cannot block in this thread`: the runtime never calls `JS_SetCanBlock`.
- No `fopen` or other file I/O, no `strftime`, no locale other than C with UTF-8, `atexit` handlers never run, `getenv` returns `NULL`.
- `native/libc/string.c` is the old two-function stub. `examples/native-display` and `examples/native-gpu` still list it; it goes away when they spread `libcSources` instead. Linking it together with `libcSources` gives duplicate symbols.
- Changing a header or `js-prelude.js` does not rebuild the objects that use it, because `build-native.ts` compares each object with its own source only. Use `RNX_REBUILD=1`.
- Not run on a console yet. Everything above is Xenia.

## Guest log

```
PASS int64 division and modulo
PASS int64 carry, shifts, multiply
PASS int64 and double conversions
PASS printf integers
PASS printf 64-bit
PASS printf floats
PASS printf without decimals
PASS printf special floats and long double
PASS printf wide strings as UTF-8
PASS snprintf truncation
PASS strtol, strtoul, strtoll
PASS strtol overflow sets errno
PASS strtod
PASS double print and parse round-trip
PASS qsort and bsearch
PASS sscanf
PASS string functions
PASS strdup, realloc, posix_memalign
PASS setjmp and longjmp
PASS longjmp with 0 returns 1
PASS libm double
PASS libm float and rounding
PASS frexp, modf, scalbn
PASS monotonic clock and usleep
PASS wall clock is plausible
PASS gmtime, timegm, mktime
PASS malloc and free from 3 threads
PASS errno is per thread
LIBC 0 failed
RUNTIME created in 164.2 ms
PASS closures
PASS classes
PASS map and set
PASS json round-trip
PASS typed arrays and DataView endianness
PASS date
PASS math
PASS strings
PASS regex
PASS generators, destructuring, proxies
PASS errors and stack traces
PASS bigint
PASS native functions
PASS animation frames and message channel
PASS promise and async ordering
PASS timers
TESTS 16 passed, 0 failed
TESTS ran in 640.4 ms
PASS C calls a JS callback
PASS bytecode round-trip
Uncaught SyntaxError: expecting property name
    at <input>:1:2
    at parse (native)
    at loadSettings (throwing.js:1:27)
    at boot (throwing.js:2:19)
    at <eval> (throwing.js:3:5)
PASS uncaught exception is reported
Unhandled promise rejection: Error: profile not found
    at fetchProfile (rejecting.js:1:49)
    at <eval> (rejecting.js:1:74)
PASS unhandled rejection does not stop the runtime
MEMORY js heap 188 KB in 56 blocks, libc heap committed 1024 KB
REACT bundle eval 64.8 ms (148308 bytes) ok
REACT first render 19.8 ms, 804 host nodes, 160 rows
PASS react first render tree
REACT update 4.4 ms avg, 5.4 ms max over 16 state updates that change 2 rows
REACT update all 160 rows 25.0 ms, reverse 160 keyed rows 16.3 ms, remove 80 rows 4.3 ms
REACT final tree 404 host nodes, 80 rows, clock 9
PASS react updates tree
PASS react effects and intervals
PASS react unmount
MEMORY js heap 1052 KB in 373 blocks, libc heap committed 2048 KB
DONE
```
