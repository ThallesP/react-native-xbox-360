<img src="assets/icon.svg" width="64" height="64" alt="">

# react-native-xbox-360

React Native for the Xbox 360. Write a normal React Native app, run `rnx build`, get a `.xex` that runs at 60 fps on RGH/JTAG consoles and in Xenia.

```tsx
import { AppRegistry, Pressable, StyleSheet, Text, View } from "react-native";

function App() {
  return (
    <View style={styles.screen}>
      <Pressable style={({ focused }) => [styles.button, focused && styles.focused]} onPress={() => console.log("A pressed")}>
        <Text style={styles.label}>Press A</Text>
      </Pressable>
    </View>
  );
}

const styles = StyleSheet.create({
  screen: { flex: 1, backgroundColor: "#000", alignItems: "center", justifyContent: "center" },
  button: { paddingHorizontal: 24, paddingVertical: 12, borderRadius: 12, backgroundColor: "#18181b", borderWidth: 2, borderColor: "transparent" },
  focused: { borderColor: "#5b8cff" },
  label: { color: "#fafafa", fontSize: 18, fontWeight: "600" },
});

AppRegistry.registerComponent("hello", () => App);
```

## How it works

- **No Microsoft SDK.** Stock clang 18 compiles C for 32-bit big-endian PowerPC, `ld.lld` links it, and our own packer writes the XEX2 (headers, import tables, SHA-1 page hashes). Kernel and XAM functions are imported by calling them; the build generates the thunks and ABI shims.
- **React.** React 19.3 runs in QuickJS on its own hardware thread. A Fabric-style host config sends view mutations to the native side in batches.
- **Layout and text.** Yoga (C) lays out views with React Native's flexbox rules; stb_truetype rasterizes Inter, JetBrains Mono and the Lucide icon font into a glyph atlas.
- **GPU.** A small Xenos driver written from scratch: ring buffer and PM4 packets, hand-assembled vertex and pixel shaders, EDRAM resolve, `VdSwap` on vblank. A screen is one or two draw calls.
- **Controller first.** D-pad and left stick move focus natively (spatial navigation like tvOS), A presses, B is back, the right stick scrolls, focused `ScrollView` content scrolls into view. Pressable's `style` and `children` receive `{ pressed, focused }` as in react-native-tvos, and `useTVEventHandler` / `BackHandler` work.
- **Networking.** `fetch` and `WebSocket` over the console's own sockets, written in C on XAM's exports and verified on a console. `https://` and `wss://` work too, through Mbed TLS with certificates checked against Mozilla's roots; TLS is verified in Xenia and not yet on a console (see `docs/networking.md`).
- **Xpo.** Expo-style hardware modules: `xpo-haptics`, `xpo-audio`, `xpo-device`, `xpo-storage`, `xpo-controller`, `xpo-microphone`, `xpo-camera`, `xpo-alert`, `xpo-display` (see `docs/xpo.md`).

![t3code streaming a reply in Xenia](docs/images/t3code-streaming.png)

More in [docs/architecture.md](docs/architecture.md), [docs/networking.md](docs/networking.md), [docs/js-runtime.md](docs/js-runtime.md) and [docs/layout-and-text.md](docs/layout-and-text.md).

## Supported React Native API

`View`, `Text` (nested), `Pressable`, `TouchableOpacity`, `ScrollView` (vertical and horizontal, `scrollTo`, `scrollToEnd`), `FlatList`, `Image` (bundled `require('./x.png')`), `TextInput` (opens the console's on-screen keyboard), `ActivityIndicator`, `Modal`, `Switch`, `SafeAreaView` (with `useSafeAreaInsets` and `react-native-safe-area-context`: insets of 2.5% per side so a TV's overscan doesn't crop the UI), `StyleSheet`, `Platform` (`OS: "xbox360"`, `isTV: true`), `Dimensions`, `useWindowDimensions`, `PixelRatio`, `useColorScheme`, `BackHandler`, `TVEventHandler`, `useTVEventHandler`, refs with `focus`, `measure`, `measureInWindow`, `setNativeProps`, and the `fetch`, `Headers`, `Response`, `WebSocket` and `AbortController` globals.

Styles: flexbox (including `gap`), absolute positioning, percentages, margins, padding, borders per side, border radius per corner, background and border colors (hex, `rgb()`, `rgba()`, `hsl()`, named), `opacity`, `transform` (translate and scale), `overflow: "hidden"`, `zIndex`, and text styles (`fontFamily`, `fontSize`, `fontWeight`, `fontStyle`, `lineHeight`, `letterSpacing`, `textAlign`, `numberOfLines`).

Not yet: rotation transforms, shadows, `Animated` with the native driver, gradients, emoji, `borderRadius` clipping on `Image` and on `overflow: "hidden"` children (clips are rectangular).

## Quick start

Requirements: Linux, Bun, clang/lld 18 at `/usr/lib/llvm-18`, ImageMagick, and Xenia Canary for running on the PC.

```sh
bun install
cd ../my-app            # an app with app.json + index.tsx, like t3code-360
bun ../react-native-xbox-360/packages/cli/src/cli.ts build     # -> build/<name>/<name>.xex
bun ../react-native-xbox-360/packages/cli/src/cli.ts run --seconds 30 --shots 20 --input "22:down,24:a"
```

`app.json`:

```json
{ "name": "hello", "displayName": "Hello", "titleId": "0x52580010", "entry": "index.tsx" }
```

## Running on a console

On an RGH/JTAG console with Dashlaunch's debug monitor (XBDM, port 730) enabled:

```sh
bun ../react-native-xbox-360/packages/cli/src/cli.ts deploy --host 192.168.0.51 --seconds 30
```

To install it as a game that shows in the dashboard's **My games & apps** with its name and icon:

```sh
bun ../react-native-xbox-360/packages/cli/src/cli.ts package --host 192.168.0.51
```

It wraps the XEX in an Arcade-style STFS package (`LIVE`, content type `000D0000`) with `displayName`, `description`, `publisher` and a 64×64 `icon` from `app.json`, and uploads it to `Hdd1:\Content\0000000000000000\<title id>\000D0000\` over XBDM. Without `--host` it only writes the package under `build/<name>/package/`. The package is unsigned, which RGH/JTAG kernels accept. Apps launched from a package can't write to `game:`, so `xpo-storage` keeps their data in `Hdd1:\rnx\<title id>\`.

`deploy` uploads the build to `Hdd1:\Apps\<name>\` under a new file name (never over the running XEX, which freezes the debug monitor), refreshes `default.xex` there for Aurora's library, launches it and prints its `DbgPrint` log. `--ftp` uploads `default.xex` over Aurora's FTP server instead. The XEX is unsigned and unencrypted, so it needs a patched kernel, as any RGH/JTAG dashboard has.

**Status on hardware: runs on a real console.** Verified on an RGH Corona (kernel 2.0.17559) on a 1080p TV: t3code holds 60 fps and responds to the controller, and the GPU test hands the GPU back and returns to Aurora on its own. Getting there took the console's own rules, mostly from [xsdk](https://github.com/xenosworks/xsdk)'s hardware results:

- The loader refuses XEXes Xenia accepts. It wants import thunks `01LLOOOO 02LLOOOO mtctr r11 bctr`, import slots in read-only data, import libraries sorted by name at the end of the headers, and zero runs on 4 KB pages with no zeros in the last block.
- The GPU needs `VdInitializeEngines`, libxenon's set-up, and the display controller pointed at the title's surface with its LUT filled (`VdSwap` alone shows nothing). Flips happen in the vblank interrupt.
- A pixel shader that exports a colour must say so in `SQ_PROGRAM_CNTL` (export mode 2), or the GPU hangs on the first draw. Xenia ignores the field.
- Vertex fetch constants go in whole groups of three, shader constants in groups of four, and every GPU cache invalidate covers whole 4 KB pages.

## Performance

On the console: 60 fps with the UI thread at 0.1 ms per idle frame and about 1 ms while redrawing; the JavaScript bundle (188 KB) is evaluated in 0.4 s. The GPU test draws about 1,000 textured quads a frame at 60 fps.

Measured in Xenia on a Ryzen 4000-series laptop GPU (RADV): the t3code port runs at 60 fps while a reply streams in and the chat auto-scrolls; the UI thread takes 1.3–1.9 ms per frame and JavaScript keeps its own core about 30–40 % busy. An idle screen costs about 0.1 ms per frame. Under Xvfb with lavapipe (software Vulkan) Xenia's GPU emulation itself drops to 35–45 fps during that test, which is an emulator limit, not the app's.

## Repository

| Path | What |
| --- | --- |
| `packages/react-native` | The `react-native` package |
| `packages/cli` | `rnx build`, `run`, `deploy` |
| `packages/xpo-*` | Hardware modules |
| `native/` | C runtime: crt, kernel imports, libc, QuickJS, GPU, layout, text, UI, networking and TLS, runtime, Xpo |
| `toolchain/` | Native build, XEX packer, Xenia runner, virtual controller |
| `examples/` | Small native and RN examples |
| `tests/host/` | Host builds of the native UI for fast iteration |

The t3code port lives in its own repository, [t3code-360](https://github.com/ThallesP/t3code-360).

## Licenses of bundled code

QuickJS (MIT), xsdk's GPU set-up and display code (MIT; `native/gpu/gpu-setup.c` also carries libxenon's BSD notice), musl (MIT), dlmalloc (public domain), stb_truetype (public domain), Yoga 1.7 (BSD + Facebook PATENTS; the last C version predates the MIT relicense), Inter (OFL), JetBrains Mono (OFL), Lucide (ISC).
