# Architecture

React Native for the Xbox 360. App code is plain React Native (`View`, `Text`, `Pressable`, `StyleSheet`), bundled to one JS file, run by QuickJS inside a native runtime written in C, and shipped as a `.xex` for RGH/JTAG consoles (Aurora, XeXMenu, Dashlaunch) and Xenia.

## Layers

| Path | What |
| --- | --- |
| `packages/cli` | `rnx build` / `rnx run`: bundles the app with Bun, decodes image assets, embeds the bundle and fonts, builds the runtime and packs the `.xex`. `run` boots it in Xenia with an optional scripted virtual controller. |
| `packages/react-native` | The `react-native` package apps import: a react-reconciler 0.34 host config (React 19.3), components, `StyleSheet`, TV focus events (react-native-tvos style). |
| `packages/xpo-*` | Hardware modules in the spirit of Expo: haptics, audio, device, storage, controller, microphone, camera, alert. |
| `toolchain/` | `build-native.ts` compiles C with stock clang 18 (`powerpc-unknown-eabi`, 32-bit big-endian), links with `ld.lld` and `native/crt/link.ld`, and `xex/pack-xex.ts` writes the XEX2. `run-xenia.ts` boots a `.xex` in Xenia under Xvfb. |
| `native/crt` | `_start`, init arrays, kernel→C callback trampolines. |
| `native/kernel/xbox.h` | Prototypes of xboxkrnl/xam exports. Calling one is enough: the build scans undefined symbols, matches them against `toolchain/xex/exports.json` and generates the import thunks. |
| `native/libc` | musl subset + dlmalloc over `NtAllocateVirtualMemory`, pthread mutexes over the kernel. |
| `native/js` | QuickJS and the runtime around it (timers, microtasks, `MessageChannel`, console). |
| `native/gpu` | Xenos driver: ring buffer, PM4 packets, hand-assembled shaders, EDRAM resolve, `VdSwap`. |
| `native/vendor/yoga` | Flexbox (the last C version of Yoga, patched for `gap`). |
| `native/text` | stb_truetype glyph atlas, measuring, line breaking. |
| `native/ui` | View tree, styles, layout glue, renderer, focus engine, scroll, events, JS binding. |
| `native/runtime` | `main`: the UI thread, the JS thread, the controller, the clock. |
| `native/net` | `fetch` and `WebSocket` on XAM's sockets: HTTP/1.1 and WebSocket state machines stepped once a frame on the JS thread (`docs/networking.md`). |

## Threads

Like React Native, JavaScript and the UI run on different hardware threads.

The **UI thread** (the title's main thread) reads the controllers, applies the view mutations JavaScript published, runs focus navigation, scroll physics and layout, renders, and waits for vblank. It never waits for JavaScript, so focus moves and scrolling stay at 60 fps while React works.

The **JS thread** (hardware thread 2) runs QuickJS. Every vblank it dispatches the native events (press, focus, scroll, layout), runs timers and React, and publishes the mutations of that turn as one batch (`native/ui/ui-commands.c`). The binding never touches the view tree directly; `measure()` is the one read, under `ui_lock()`.

## Rendering

Every view becomes textured quads from one 2048×2048 alpha atlas: the top 512 rows hold a white texel and anti-aliased corner masks (fills and rings per radius and border width), the rest is the glyph cache. Rounded rects are nine quads, borders are rings, clipping is done on the CPU by trimming quads, so a whole screen is one or two draw calls. Images use a second RGBA shader. Frames are only drawn when something changed; an idle screen costs about 0.1 ms per frame.

The GPU path: the vertex shader maps pixels to clip space with one MAD, the pixel shader multiplies the vertex color by the texture (`.xxxx` for the alpha atlas). Shaders are assembled in C (`native/gpu/xenos-shader.c`); the encoder reproduces libxenon's hardware-verified resolve shader bit for bit. Each frame resolves the EDRAM tile into a tiled front buffer with a clear, writes a fence with `EVENT_WRITE_SHD` and calls `VdSwap`.

At start, `gpu_init_with_microcode` calls `VdInitializeEngines` (with no microcode unless the app's `app.json` names files in `gpuMicrocode`; the console's own microcode keeps running, per [xsdk's hardware results](https://github.com/xenosworks/xsdk/blob/main/docs/HARDWARE.md)), points the command processor at our ring with `VdInitializeRingBuffer` and sends `ME_INIT` first, the same 18 dwords as libxenon. Skipping `VdInitializeEngines` stalls the command processor on hardware.

## Calling convention

Our C is compiled with the 32-bit SysV ABI. The kernel uses Microsoft's 360 ABI, which homes arguments into the caller frame (`r1+0x10..0x50`) and reads arguments 9+ at `r1+0x54 + 8*n`. The generated wrapper for every import gives the callee a fresh 0xA0-byte frame, copies 4 stack arguments to where the kernel expects them and zero-extends `r3..r10`. Functions the kernel calls back (thread entry, GPU interrupt, audio) go through a `KERNEL_CALLBACK` trampoline. Never pass 64-bit integers or doubles by value to the kernel (including `DbgPrint` varargs); format with `snprintf` and pass pointers.

## Memory

The image loads at `0x82000000`. GPU-visible memory comes from `MmAllocatePhysicalMemoryEx` (64 KB pages at `0xA0000000+`); `MmGetPhysicalAddress` gives the address the GPU uses. GPU registers are memory-mapped at `0x7FC80000 + index * 4`.

## Things we learned the hard way

- The latest published Xenia Canary build mis-emulates `mcrf`. `build-native.ts` compiles C to assembly and rewrites every `mcrf` as four `cror` before assembling; the meaning is identical on hardware.
- Header changes must rebuild every object that includes them; the build tracks dependencies with clang's `-MMD`. A stale struct layout looks like layout values swapping places.
- Timers run on `js_runtime_now()`; never mix it with another clock.
- Locks shared between the UI and JS threads are kernel `RTL_CRITICAL_SECTION`s (`native/ui/ui-lock.h`), as in XDK titles. A spin lock built on `lwarx`/`stwcx.` under contention makes Xenia resume a faulting reserved store one byte past its fail label and crash with SIGTRAP.
- `PA_SC_SCREEN_SCISSOR` must be set or Xenia treats every resolve as empty.
- Xenia loads XEXes the console refuses. The console wants import thunks `01LLOOOO 02LLOOOO mtctr r11 bctr`, import slots in read-only data, import libraries sorted by name and placed at the end of the headers, and zero runs on 4 KB pages with no zeros in the last block (`toolchain/xex/pack-xex.ts`). It doesn't check the header or page digests, and it does check the import digest.
- On the console a pixel shader that exports a colour needs export mode 2 in `SQ_PROGRAM_CNTL` (bit 28); without it the first draw never finishes and the GPU wedges. Xenia ignores the field. Vertex fetch constants are written as their whole group of three, shader constants as aligned groups of four, and cache invalidates cover whole 4 KB pages (xsdk's hardware results).
- The display shows the title only through the display controller: `gpu-display.c` fills the LUT, points `D1GRPH` at a resolved front buffer and flips in the vblank interrupt. `VdSwap` still runs every frame so XAM can draw the Guide.
- A wedged GPU keeps the console from leaving the title; only a power cycle recovers it. Overwriting the XEX a title is running from freezes XBDM the same way, which is why `rnx deploy` uploads each build under a new name.
- Xenia passes the host's `errno` through `NetDll_WSAGetLastError` (115 for a connect in progress on Linux, where the console says 10035) and hands `NetDll_select`'s first argument to the host's `select`, which Winsock ignores; with 0 nothing is ever ready. `native/net` accepts both errors and passes 1024.
- A style key that disappears from a view is reset to React Native's default, not to 0: `alignItems` goes back to `stretch` and `alignContent` to `flex-start` (`view_reset`). Yoga's 0 is `auto`, which lays children out at the end of the cross axis.
- Under Xvfb, Xenia renders with lavapipe (software Vulkan), which is slow; measure performance with `VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/radeon_icd.json` on a real GPU.

## Testing

`bun toolchain/run-xenia.ts <xex> <seconds> <screenshot seconds...>` prints the guest's `DbgPrint` lines and writes screenshots. From an app folder, `rnx run --seconds 40 --shots 30 --input "27:right,29:a"` builds, boots and drives it with a virtual Xbox 360 controller (`toolchain/virtual-gamepad.py`, uinput). `tests/host/` builds the same native UI, text, layout and QuickJS for x86 with a software rasterizer for fast iteration (`build-app-host.sh`, then `app-host <bundle.js> "<frame>:<button>,..." <frames>` with `RNX_HOST_FRAME=out.ppm`). When several agents run Xenia at once, each sets its own `RNX_DISPLAY`.

## Code style

Plain, flat code; one way to do each thing. No comments: say it with names. kebab-case file names. C: `snake_case` functions prefixed by module (`text_measure`, `gpu_present`), `PascalCase` types, `camelCase` locals and fields. TypeScript: named exports, `function` declarations, `type` over `interface`.
