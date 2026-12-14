# Xpo

Hardware modules for React Native on the Xbox 360, in the spirit of Expo. Each module is a C file in `native/xpo` that registers functions on the `__xpo` global, and a TypeScript package `packages/xpo-<module>` with the API apps import.

```tsx
import { playToneAsync } from "xpo-audio";
import { AsyncStorage } from "xpo-storage";
import { useGamepad } from "xpo-controller";
```

The bundler resolves `xpo-*` to `packages/xpo-*/src/index.ts`, so an app needs nothing installed to build. For editor types, link the packages in the app's `package.json` (`"xpo-audio": "link:../react-native-xbox-360/packages/xpo-audio"`), as `examples/xpo-showcase` does.

## What is verified

Everything below was run in Xenia Canary (`canary_experimental@936946439`, Feb 13 2026, Linux, lavapipe). Nothing was run on a console.

| Module | In Xenia | On hardware |
| --- | --- | --- |
| `xpo-haptics` | Verified up to the kernel call: each pattern reaches `XamInputSetState` with the expected strengths and is stopped on time. The virtual pad has no motors, so Xenia answers 1167 (not connected) | Unverified |
| `xpo-audio` | Verified: 190 frames per second submitted (48000 / 256 is 187.5), peak level matches the requested volume, tones and `.wav` files report when they finish | Unverified |
| `xpo-device` | Verified against Xenia's values | Unverified |
| `xpo-storage` | Verified: values survive a restart, on `cache:` and, with `--allow_game_relative_writes=true`, on `game:` | Unverified |
| `xpo-controller` | Verified: live state, connection, capabilities. Battery is never read in Xenia | Unverified |
| `xpo-microphone` | Verified "not available" (Xenia stubs the voice exports) | Unverified |
| `xpo-camera` | Verified "not available" (Xenia has no Kinect or camera) | Unverified |
| `xpo-alert` | Verified: the message box opens with its title, text and buttons, and the pressed button comes back, for `alertAsync` and `Alert.alert`. Pressed with the mouse, see below | Unverified |

## Running the showcase

```
cd examples/xpo-showcase
RNX_DISPLAY=:80 bun ../../packages/cli/src/cli.ts run --seconds 24 --shots 7,11,18 \
  --input "6.5:a,8:right,8.5:a,9.5:right,10:a,12:down,12.5:a"
```

The screen has one card per module. D-pad moves, A presses. `Launches` on the Storage card goes up by one on every run, which is the persistence check.

## Conventions

- Functions that touch hardware end in `Async` and return a promise, including the ones that answer immediately.
- `isAvailableAsync()` exists where the hardware can be absent.
- Errors are `Error` objects with a `code` string (`ERR_AUDIO_BUSY`, `ERR_FILE_NOT_FOUND`).
- Nothing is invented: a value the console does not report is `null`.

## xpo-haptics

Rumble on every connected controller. The left motor is the heavy low-frequency one, the right motor the light high-frequency one.

```ts
import * as Haptics from "xpo-haptics";

await Haptics.impactAsync(Haptics.ImpactFeedbackStyle.Heavy);
await Haptics.notificationAsync(Haptics.NotificationFeedbackType.Error);
Haptics.vibrate(0.5, 1, 300);
```

| Function | What it does |
| --- | --- |
| `isAvailableAsync()` | True when a controller is connected. |
| `impactAsync(style = Medium)` | One pulse. `Light` 40 ms right motor, `Medium` 70 ms both, `Heavy` 120 ms both. |
| `selectionAsync()` | A 25 ms tick on the right motor. |
| `notificationAsync(type = Success)` | `Success` two rising pulses, `Warning` two equal pulses, `Error` three strong pulses. |
| `vibrate(left, right, durationMs)` | Motor strengths 0 to 1 for a duration. A new call replaces the running one. |
| `cancel()` | Stops the motors. |

The promises resolve when the pattern has finished. The native side stops the motors at the end of each pulse, so a pulse never outlives its duration.

## xpo-audio

Sound through the kernel's XAudio render driver: 48 kHz, 5.1, frames of 256 samples. A mixer in C plays up to 16 voices (tones and bundled `.wav` files) on the front left and right channels.

```ts
import { playToneAsync, Sound } from "xpo-audio";
import chime from "./assets/chime.wav";

await playToneAsync({ frequency: 440, durationMs: 300, volume: 0.5, waveform: "sine" });

const sound = await Sound.createAsync(chime, { volume: 0.8 });
await sound.playAsync();
```

| Function | What it does |
| --- | --- |
| `isAvailableAsync()` | Starts the render driver if needed and says whether it started. |
| `playToneAsync({ frequency, durationMs = 200, volume = 0.5, waveform = "sine" })` | Plays a tone and resolves when it has finished. Waveforms: `sine`, `square`, `sawtooth`, `triangle`. Tones fade in and out over 5 ms so they do not click. |
| `Sound.createAsync(asset, { volume = 1, isLooping = false })` | A sound from a bundled `.wav`. `sound.durationMs` is its length. |
| `sound.playAsync()` | Starts from the beginning. Resolves once it is playing. |
| `sound.playToEndAsync()` | Plays and resolves when it ends: `true` if it reached the end, `false` if it was stopped. |
| `sound.stopAsync()` | Fades out over 5 ms and stops. |
| `sound.setVolumeAsync(volume)` | 0 to 1, applied to the playing voice too. |
| `sound.getStatusAsync()` | `{ isPlaying, positionMs, durationMs, volume, isLooping }`. |
| `getStatsAsync()` | `{ isRunning, submittedFrameCount, callbackCount, primedFrameCount, activeVoiceCount, peakLevel, sampleRate }`. |

Errors: `ERR_AUDIO_UNAVAILABLE` (the driver did not register), `ERR_AUDIO_BUSY` (16 voices playing), `ERR_AUDIO_UNKNOWN_SOUND`.

### Bundled sounds

`import sound from "./click.wav"` (or `require`) gives an asset id, like `.png` does. At build time `packages/cli` decodes the file with `ffmpeg` to 48 kHz stereo 16-bit big-endian PCM and embeds it in the `.xex`, so the console never decodes or resamples. A second of sound costs 192 KB.

### How it works

`XAudioRegisterRenderDriverClient` takes a callback the kernel calls each time it wants a frame. The callback (`xpo_audio_render`, through a `KERNEL_CALLBACK` trampoline) only counts the request and sets an event. A mixer thread wakes on the event, mixes one frame per request and hands it to `XAudioSubmitRenderDriverFrame`. Nothing in that path allocates.

The mixer thread is created when the runtime starts and sleeps until the driver is registered, which happens on the first sound.

If the driver stops asking for frames for 250 ms, four frames are submitted unasked to restart it (`primedFrameCount` counts them). This is for Xenia: this build hands a new client its frame credits before it stores the client's callback, so now and then every credit is spent on an empty callback and the driver never asks again.

`getStatsAsync()` returns the frames submitted, driver callbacks and peak level, which is how the Xenia runs were checked.

On hardware, unverified: that the callback may be called at raised IRQL is the reason it does nothing but set an event; whether the driver accepts frames submitted from another thread the way Xenia does is the main thing to test.

## xpo-device

```ts
import * as Device from "xpo-device";

Device.isEmulator;
const { gamertag } = await Device.getUserAsync(0);
```

| Export | Value |
| --- | --- |
| `isEmulator` | True in Xenia. See below. |
| `kernelVersion` | `XboxKrnlVersion`, as `"2.0.17559.0"`. |
| `dashboardVersion` | `XamGetSystemVersion`, as `"2.0.17559.0"`. `null` when XAM reports 0. |
| `titleId` | `XamGetCurrentTitleId`. |
| `language`, `region` | `XGetLanguage` as a code (`"en"`, `"pt"`), `XamGetLocale` as a country code (`"US"`, `"BR"`). |
| `videoMode` | `XGetVideoMode`: `{ width, height, refreshRate, standard, isInterlaced, isWidescreen, isHighDefinition }`. |
| `totalMemory` | Bytes, from `MmQueryStatistics`. |
| `processorCount`, `hardwareFlags` | From `XboxHardwareInfo`. |
| `getUserAsync(userIndex = 0)` | `{ userIndex, signInState, gamertag, xuid }`. `signInState` is `signedOut`, `signedInLocally` or `signedInToLive`. `gamertag` and `xuid` (16 hex digits) are `null` when signed out. |
| `getSignedInUsersAsync()` | The users that are signed in. |
| `getFreeMemoryAsync()` | Bytes available to the title. |
| `getEthernetLinkStatusAsync()` | `{ isConnected, speedInMbps, isFullDuplex }` from `XNetGetEthernetLinkStatus`. |

### isEmulator

`isEmulator` is `XamGetSystemVersion() == 0`. A console's XAM reports the dashboard version it shipped with; Xenia stubs the export and returns 0. Xenia also leaves `XboxHardwareInfo`'s boot loader fields at zero and reports kernel 2.0.1888.0, but the kernel build can be changed in Xenia's config, so neither is used. If a later Xenia returns a real version here, the check stops working.

`xpo-controller` uses the same check to skip `XamInputGetDeviceStats`, which Xenia does not implement (calling an export it lacks stops a stock Xenia).

In Xenia: gamertag is `null` unless a profile is signed in, language `en`, region `US`, 1280x720 60 Hz, kernel 2.0.1888.0, dashboard `null`, 512 MB, ethernet reports no link (stubbed).

On hardware, unverified: `XNetGetEthernetLinkStatus` is called without `XNetStartup`.

## xpo-storage

```ts
import { AsyncStorage, FileSystem } from "xpo-storage";

await AsyncStorage.setItem("theme", "dark");
const theme = await AsyncStorage.getItem("theme");

await FileSystem.writeAsStringAsync("notes/today.txt", "hello");
```

### AsyncStorage

`getItem(key)`, `setItem(key, value)`, `removeItem(key)`, `getAllKeys()`, `clear()`, with the semantics of `@react-native-async-storage/async-storage`. All values live in one file, `rnx-storage.json`, in the document directory. It is read once on first use. Each change rewrites the whole file; changes made while a write is running share the next write. A promise resolves when the write that contains its change has finished.

The file is rewritten in place, so power loss in the middle of a write can leave it cut short. A file that does not parse is treated as empty.

### FileSystem

| Function | What it does |
| --- | --- |
| `documentDirectory` | `"game:\\"`, or the fallback below, or `""` when nothing is writable. |
| `readAsStringAsync(uri)` | The file as a UTF-8 string. `ERR_FILE_NOT_FOUND` when missing. |
| `writeAsStringAsync(uri, contents)` | Creates or replaces the file. |
| `deleteAsync(uri)` | Deletes the file. A missing file is not an error. |
| `getInfoAsync(uri)` | `{ uri, exists, isDirectory, size, modificationTime }`, time in ms since 1970. |

A `uri` is a path relative to the document directory (`"notes/today.txt"`) or a full name inside it (`"game:\\notes\\today.txt"`). `/` and `\` both work. Paths outside the document directory are rejected with `ERR_FILE_OUTSIDE_ROOT`. There is no directory creation yet, so the folder in the example must exist.

### Where files go

`game:` is the folder the `.xex` runs from. On an RGH or JTAG console that is a folder on the hard drive or a USB drive, and it is writable. On first use the module creates and deletes `game:\rnx-write-probe.tmp` to find out.

When `game:` is read-only (a disc, an installed package from `rnx package`, or Xenia, which mounts the game folder read-only unless started with `--allow_game_relative_writes=true`), it falls back to `Hdd1:\rnx\<title id>\` on the console's hard drive, and then to `cache:\rnx-<title id>\`. In Xenia the second is `cache/rnx-<title id>/` next to the emulator. On a console `cache:` only exists after the title mounts the utility drive, which this module does not do, so without a hard drive every call rejects with `ERR_STORAGE_UNAVAILABLE`.

### How it works

File calls run on a worker thread (`ExCreateThread`, entered through a `KERNEL_CALLBACK` trampoline), in order. The JS thread queues a job and gets a promise; the worker runs `NtCreateFile`, `NtReadFile`, `NtWriteFile`, `NtClose` with names relative to the DOS devices directory; the next frame settles the promise. A write never blocks a frame.

At start the log prints the storage root it picked, for example `XPO: storage root cache:\rnx-58500001\`.

## xpo-controller

```tsx
import { useGamepad, isButtonPressed } from "xpo-controller";

function Player() {
  const gamepad = useGamepad(0);
  return <Text>{gamepad.leftStick.x.toFixed(2)} {isButtonPressed(gamepad, "a") ? "A" : ""}</Text>;
}
```

| Export | What it does |
| --- | --- |
| `useGamepad(userIndex = 0)` | The live state of one controller. The component renders again when it changes. |
| `useGamepads()` | All four. |
| `addGamepadListener(listener)` | The same updates outside React. Returns `{ remove() }`. |
| `isButtonPressed(gamepad, button)`, `pressedButtons(gamepad)` | Read `gamepad.buttons`. Buttons: `a b x y dpadUp dpadDown dpadLeft dpadRight start back leftShoulder rightShoulder leftStick rightStick`. |
| `getControllerInfoAsync(userIndex)` | `{ userIndex, kind, isWireless, isVoiceCapable, battery, signalStrength }` or `null` when not connected. |
| `getConnectedControllersAsync()`, `isAvailableAsync()` | The connected controllers. |
| `vibrateAsync(userIndex, { left = 0.5, right = 0.5, durationMs = 200 })` | Rumble on one controller. |

A `Gamepad` is `{ userIndex, isConnected, buttons, leftStick: { x, y }, rightStick: { x, y }, leftTrigger, rightTrigger }`. Sticks are -1 to 1 with up positive, with the standard dead zones (7849 left, 8689 right) removed; triggers are 0 to 1. Values are rounded to two decimals so a resting stick does not cause renders.

The native side reads `XamInputGetState` for the four users once per frame, only while something is subscribed, and calls into JS only for a controller whose state changed. That caps updates at the frame rate.

`battery` is `{ level: "empty" | "low" | "medium" | "full", kind: "wired" | "alkaline" | "nimh" | "unknown" }`, from `XamInputGetDeviceStats`. It is `null` in Xenia.

On hardware, unverified: the `XINPUT_DEVICE_STATS` layout comes from the xkelib and FreeStyle Dash headers; that its battery fields use the same values as `XINPUT_BATTERY_INFORMATION` is an assumption.

## xpo-microphone

Detection only.

```ts
import { getStatusAsync, isAvailableAsync } from "xpo-microphone";

const { isHeadsetConnected, isMicArrayConnected } = await getStatusAsync(0);
```

| Function | What it does |
| --- | --- |
| `isAvailableAsync()` | True when any user has a headset or a Kinect mic array is connected. |
| `getStatusAsync(userIndex = 0)` | `{ userIndex, isHeadsetConnected, isControllerVoiceCapable, isMicArrayConnected, isVoiceChannelOpen, voiceError }`. |
| `releaseAsync()` | Closes the voice channels `getStatusAsync` opened. |

`getStatusAsync` opens the user's voice channel with `XamVoiceCreate` (once, then keeps it) and asks `XamVoiceHeadsetPresent`. `isControllerVoiceCapable` is the controller's `XINPUT_CAPS_VOICE_SUPPORTED` flag. `isMicArrayConnected` is `XamVoiceGetMicArrayStatus() != 0`. `voiceError` is what `XamVoiceCreate` returned when the channel did not open.

In Xenia: `XamVoiceCreate` returns access denied (5), no headset, no mic array.

Not implemented: recording. Headset audio goes through `XamVoiceSubmitPacket` and the mic array through `XamVoiceGetMicArrayAudio`; no public header gives the packet layout of the first or the arguments of the second, Xenia does not implement either, and a wrong guess writes through bad pointers on a console. Those are the two things to reverse on hardware before adding a `Recording`.

## xpo-camera

Detection and the Kinect tilt motor.

```ts
import { getStatusAsync, getTiltAngleAsync, setTiltAngleAsync } from "xpo-camera";

const { isKinectReady } = await getStatusAsync();
if (isKinectReady) await setTiltAngleAsync((await getTiltAngleAsync()) + 5);
```

| Function | What it does |
| --- | --- |
| `isAvailableAsync()` | True when a Kinect is ready or a Live Vision camera is connected. |
| `getStatusAsync()` | `{ isKinectReady, kinectResult, kinectCameraStatus, kinectTiltStatus, kinectMicStatus, kinectStatusBits, liveVisionState }`. |
| `getTiltAngleAsync()` | Degrees, positive is up. |
| `getTiltAsync()` | `{ angle, isMoving }`. |
| `setTiltAngleAsync(angle)` | Moves the motor. The angle is clamped to `minTiltAngle` to `maxTiltAngle` (-27 to 27) and returned. |

`isKinectReady` is `XamNuiIsDeviceReady`. The `kinect*` fields are `XamNuiGetDeviceStatus`'s result and its four status words, passed through as numbers. `liveVisionState` is `XUsbcamGetState`: `notConnected`, `initialized` or `connected`.

The tilt functions reject with `ERR_CAMERA_UNAVAILABLE` when no Kinect is ready, and with `ERR_CAMERA_TILT` and the HRESULT when XAM refuses.

In Xenia: not ready, `kinectResult` 0xC0050006, Live Vision `notConnected`, tilt rejects with `ERR_CAMERA_UNAVAILABLE`.

On hardware, unverified:

- `XamNuiCameraElevationGetAngle(angle*, isMoving*)` follows Xenia's reversed signature.
- `XamNuiCameraElevationSetAngle(angle)` is assumed to take the angle as its only argument, like the SDK's `NuiCameraElevationSetAngle`. No public prototype exists. It is only ever called when a Kinect reports ready.
- The motor should not be moved more than about once a second.

Not implemented: frames. The Kinect colour and depth streams are produced by the SDK's NUI library, not by one XAM export, and `XamNuiGetCameraIntrinsics` and `XUsbcamReadFrame` have no public prototype.

## xpo-alert

The console's own message box.

```ts
import { alertAsync, dismissedButtonIndex } from "xpo-alert";

const pressed = await alertAsync("Delete save?", "This cannot be undone.", { buttons: ["Delete", "Cancel"], focusedButton: 1, icon: "warning" });
if (pressed === 0) deleteSave();
```

`alertAsync(title, message = "", { buttons = ["OK"], focusedButton = 0, icon = "none" })` resolves with the index of the pressed button, or `dismissedButtonIndex` (-1) when the box was closed without one (B, or the guide). At most `maxButtonCount` (3) buttons; more are dropped. Icons: `none`, `error`, `warning`, `alert`. Alerts shown while one is open queue up.

React Native's `Alert.alert(title, message, buttons, options)` is implemented on the same native call (`packages/react-native/src/alert.ts`): each button's `onPress` runs when it is pressed, `options.onDismiss` when the box is dismissed.

It is `XamShowMessageBoxUI` with an `XOVERLAPPED`, polled once per frame with `XamGetOverlappedResult`.

In Xenia the box is an ImGui window. This build does not let the virtual controller press its buttons (d-pad moves the highlight, A does nothing), so the tests click it with the host mouse. On a console the dashboard draws it and the controller drives it.

## Adding a module

1. `native/xpo/<module>.c` with `xpo_<module>_install(JsRuntime*)`, and a `xpo_<module>_frame` if it has work per frame. Call them from `xpo_install` and `xpo_frame` in `native/xpo/xpo.c`. Both run on the JS thread.
2. Declare the kernel exports it needs in `native/kernel/xbox.h`. Read Xenia's implementation first: an export Xenia lacks must not be reachable in Xenia.
3. For an answer that arrives later, return `xpo_promise_create` and settle it from the frame function with `xpo_promise_resolve` or `xpo_promise_reject`. Throw `xpo_error(context, code, message)` for an immediate failure.
4. Work that blocks goes on a thread started with `xpo_thread_start`, entered through a `KERNEL_CALLBACK` in `native/crt/callbacks.S`. Only the JS thread may touch JS values.
5. `packages/xpo-<module>/src/index.ts` declares the slice of `__xpo` it uses and exports the typed API.

## xpo-display

TV screen calibration, like the "adjust your screen" pages in games. The result is saved once for the whole console (`\Device\Harddisk0\Partition1\rnx\screen.json`, or the app's own folder where there's no hard drive) and loaded when an app imports `xpo-display`. From then on `useSafeAreaInsets()` and `SafeAreaView` from `react-native` (and `react-native-safe-area-context`) return the calibrated insets in every app; before anyone calibrates they're 2.5% per side.

The screen is built from parts, shadcn style: compose them, restyle any of them with `style`, or replace one with your own built on `useScreenCalibration()`.

```tsx
import { Modal } from "react-native";
import {
  ScreenCalibration, ScreenCalibrationContent, ScreenCalibrationControls, ScreenCalibrationCorners,
  ScreenCalibrationDescription, ScreenCalibrationFrame, ScreenCalibrationTitle, ScreenCalibrationValue,
} from "xpo-display";

export function ScreenSize({ visible, onClose }: { visible: boolean; onClose: () => void }) {
  return (
    <Modal visible={visible} onRequestClose={onClose}>
      <ScreenCalibration onSave={onClose} onCancel={onClose}>
        <ScreenCalibrationFrame />
        <ScreenCalibrationCorners color="#5b8cff" />
        <ScreenCalibrationContent>
          <ScreenCalibrationTitle>Screen size</ScreenCalibrationTitle>
          <ScreenCalibrationDescription>Move the corners until they just touch the edges of your TV.</ScreenCalibrationDescription>
          <ScreenCalibrationValue />
          <ScreenCalibrationControls />
        </ScreenCalibrationContent>
      </ScreenCalibration>
    </Modal>
  );
}
```

| Part | What |
| --- | --- |
| `ScreenCalibration` | The screen: holds the draft margins and takes the controller. D-pad left/right narrows or widens, up/down heightens or shortens, A saves (`onSave`), B cancels (`onCancel`), X resets. `step` sets how far one press moves (default 0.5%). |
| `ScreenCalibrationFrame` | A border at the draft insets. |
| `ScreenCalibrationCorners` | Corner marks at the draft insets: `size`, `thickness`, `color`. |
| `ScreenCalibrationContent` | A centred column for the text. |
| `ScreenCalibrationTitle`, `ScreenCalibrationDescription` | Styled `Text`. |
| `ScreenCalibrationValue` | The visible picture, "97% wide · 97% tall"; pass a function child to render the margins yourself. |
| `ScreenCalibrationControls` | The button hints; pass children to change them. |
| `useScreenCalibration()` | `{ margins, adjust, reset, save, cancel }` for parts of your own. |
| `useCalibratedInsets()` | The draft margins as pixel insets. |
| `loadScreenMarginsAsync()`, `saveScreenMarginsAsync(margins)` | Read and write the console's calibration directly. |

`FileSystem.sharedDirectory` (xpo-storage) is the folder every app on the console can read and write; the calibration lives there.
