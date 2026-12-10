#include <math.h>
#include <string.h>
#include "xbox.h"
#include "xpo.h"

#define SAMPLE_RATE 48000
#define FRAME_SAMPLE_COUNT 256
#define CHANNEL_COUNT 6
#define VOICE_COUNT 16
#define RAMP_SAMPLE_COUNT 240
#define AUDIO_THREAD_STACK (64u * 1024)
#define AUDIO_THREAD_PROCESSOR_MASK (1u << 4)
#define STALL_TIMEOUT_MS 250
#define STALL_PRIMING_FRAME_COUNT 4

typedef enum { VOICE_FREE, VOICE_PLAYING, VOICE_STOPPING, VOICE_FINISHED } VoiceState;

typedef enum { WAVEFORM_SINE, WAVEFORM_SQUARE, WAVEFORM_SAWTOOTH, WAVEFORM_TRIANGLE } Waveform;

typedef enum { DRIVER_IDLE, DRIVER_RUNNING, DRIVER_UNAVAILABLE } DriverState;

typedef struct {
  VoiceState state;
  uint32_t generation;
  const XpoSoundAsset* sound;
  Waveform waveform;
  float phase;
  float phaseStep;
  float volume;
  float gain;
  uint32_t position;
  uint32_t length;
  bool isLooping;
  bool wasStopped;
  bool hasPromise;
  XpoPromise promise;
} Voice;

static Voice voices[VOICE_COUNT];
static X_RTL_CRITICAL_SECTION voiceLock;
static X_KEVENT renderEvent;
static float frame[CHANNEL_COUNT * FRAME_SAMPLE_COUNT];
static DriverState driverState;
static volatile uint32_t driver;
static volatile int32_t pendingFrameCount;
static volatile uint32_t submittedFrameCount;
static volatile uint32_t callbackCount;
static uint32_t primedFrameCount;
static volatile float lastPeak;

void xpo_audio_render_entry(void* context);
void xpo_audio_thread_entry(void* context);

static void frames_request(int32_t frameCount) {
  __sync_fetch_and_add(&pendingFrameCount, frameCount);
  KeSetEvent(&renderEvent, 1, 0);
}

void xpo_audio_render(void* context) {
  callbackCount++;
  frames_request(1);
}

static float waveform_sample(Waveform waveform, float phase) {
  if (waveform == WAVEFORM_SQUARE) return phase < 0.5f ? 0.6f : -0.6f;
  if (waveform == WAVEFORM_SAWTOOTH) return (2.0f * phase - 1.0f) * 0.7f;
  if (waveform == WAVEFORM_TRIANGLE) return phase < 0.5f ? 4.0f * phase - 1.0f : 3.0f - 4.0f * phase;
  return sinf(phase * 6.2831853f);
}

static void mix_voice(Voice* voice) {
  float* left = frame;
  float* right = frame + FRAME_SAMPLE_COUNT;
  const XpoSoundAsset* sound = voice->sound;
  for (uint32_t index = 0; index < FRAME_SAMPLE_COUNT; index++) {
    if (voice->position >= voice->length) {
      if (!voice->isLooping) {
        voice->state = VOICE_FINISHED;
        return;
      }
      voice->position = 0;
    }
    bool isFadingOut = voice->state == VOICE_STOPPING || (!sound && voice->length - voice->position <= RAMP_SAMPLE_COUNT);
    float target = isFadingOut ? 0 : voice->volume;
    float step = 1.0f / RAMP_SAMPLE_COUNT;
    if (voice->gain < target) voice->gain = voice->gain + step > target ? target : voice->gain + step;
    if (voice->gain > target) voice->gain = voice->gain - step < target ? target : voice->gain - step;
    if (voice->state == VOICE_STOPPING && voice->gain <= 0) {
      voice->state = VOICE_FINISHED;
      return;
    }
    if (sound) {
      const int16_t* samples = sound->samples + voice->position * 2;
      left[index] += samples[0] * voice->gain / 32768.0f;
      right[index] += samples[1] * voice->gain / 32768.0f;
    } else {
      float sample = waveform_sample(voice->waveform, voice->phase) * voice->gain;
      left[index] += sample;
      right[index] += sample;
      voice->phase += voice->phaseStep;
      if (voice->phase >= 1.0f) voice->phase -= 1.0f;
    }
    voice->position++;
  }
}

static void mix_frame(void) {
  memset(frame, 0, sizeof(frame));
  RtlEnterCriticalSection(&voiceLock);
  for (uint32_t index = 0; index < VOICE_COUNT; index++) {
    Voice* voice = &voices[index];
    if (voice->state == VOICE_PLAYING || voice->state == VOICE_STOPPING) mix_voice(voice);
  }
  RtlLeaveCriticalSection(&voiceLock);
  float peak = 0;
  for (uint32_t index = 0; index < 2 * FRAME_SAMPLE_COUNT; index++) {
    if (frame[index] > 1.0f) frame[index] = 1.0f;
    if (frame[index] < -1.0f) frame[index] = -1.0f;
    float magnitude = frame[index] < 0 ? -frame[index] : frame[index];
    if (magnitude > peak) peak = magnitude;
  }
  lastPeak = peak;
}

void xpo_audio_thread(void* context) {
  for (;;) {
    KeWaitForSingleObject(&renderEvent, 0, 1, 0, 0);
    while (driver && pendingFrameCount > 0) {
      __sync_fetch_and_sub(&pendingFrameCount, 1);
      mix_frame();
      XAudioSubmitRenderDriverFrame(driver, frame);
      submittedFrameCount++;
    }
  }
}

static bool driver_start(void) {
  if (driverState != DRIVER_IDLE) return driverState == DRIVER_RUNNING;
  static uint32_t registration[2];
  registration[0] = (uint32_t)xpo_audio_render_entry;
  uint32_t registeredDriver = 0;
  uint32_t status = XAudioRegisterRenderDriverClient(registration, &registeredDriver);
  driverState = status == 0 && registeredDriver ? DRIVER_RUNNING : DRIVER_UNAVAILABLE;
  driver = registeredDriver;
  frames_request(0);
  DbgPrint("XPO: audio driver %08X status %08X\n", registeredDriver, status);
  return driverState == DRIVER_RUNNING;
}

static Voice* voice_from_handle(JSContext* context, JSValueConst value) {
  uint32_t handle = 0;
  if (JS_ToUint32(context, &handle, value)) return NULL;
  Voice* voice = &voices[handle % VOICE_COUNT];
  return voice->generation == handle / VOICE_COUNT && voice->state != VOICE_FREE ? voice : NULL;
}

static Voice* voice_take(void) {
  for (uint32_t index = 0; index < VOICE_COUNT; index++) {
    if (voices[index].state == VOICE_FREE) return &voices[index];
  }
  return NULL;
}

static float clamp_volume(double volume) {
  if (!(volume > 0)) return 0;
  return volume > 1 ? 1 : (float)volume;
}

static JSValue voice_start(JSContext* context, Voice settings) {
  if (!driver_start()) return JS_Throw(context, xpo_error(context, "ERR_AUDIO_UNAVAILABLE", "The audio render driver could not be started"));
  RtlEnterCriticalSection(&voiceLock);
  Voice* voice = voice_take();
  if (voice) {
    settings.generation = voice->generation;
    settings.state = VOICE_PLAYING;
    *voice = settings;
  }
  RtlLeaveCriticalSection(&voiceLock);
  if (!voice) return JS_Throw(context, xpo_error(context, "ERR_AUDIO_BUSY", "All 16 voices are playing"));
  return JS_NewUint32(context, voice->generation * VOICE_COUNT + (uint32_t)(voice - voices));
}

static JSValue js_play_tone(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  double frequency = 440;
  double durationMs = 200;
  double volume = 0.5;
  int32_t waveform = WAVEFORM_SINE;
  JS_ToFloat64(context, &frequency, argv[0]);
  JS_ToFloat64(context, &durationMs, argv[1]);
  JS_ToFloat64(context, &volume, argv[2]);
  JS_ToInt32(context, &waveform, argv[3]);
  return voice_start(context, (Voice){
    .waveform = waveform,
    .phaseStep = (float)(frequency / SAMPLE_RATE),
    .volume = clamp_volume(volume),
    .length = (uint32_t)(durationMs * SAMPLE_RATE / 1000.0),
  });
}

static const XpoSoundAsset* sound_find(JSContext* context, JSValueConst value) {
  uint32_t id = 0;
  JS_ToUint32(context, &id, value);
  for (uint32_t index = 0; index < rnx_sound_count; index++) {
    if (rnx_sounds[index].id == id) return &rnx_sounds[index];
  }
  return NULL;
}

static JSValue js_sound_info(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  const XpoSoundAsset* sound = sound_find(context, argv[0]);
  if (!sound) return JS_NULL;
  JSValue info = JS_NewObject(context);
  JS_SetPropertyStr(context, info, "durationMs", JS_NewFloat64(context, sound->frameCount * 1000.0 / SAMPLE_RATE));
  return info;
}

static JSValue js_play_sound(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  const XpoSoundAsset* sound = sound_find(context, argv[0]);
  double volume = 1;
  JS_ToFloat64(context, &volume, argv[1]);
  if (!sound) return JS_Throw(context, xpo_error(context, "ERR_AUDIO_UNKNOWN_SOUND", "The value is not a bundled .wav asset"));
  return voice_start(context, (Voice){
    .sound = sound,
    .volume = clamp_volume(volume),
    .gain = clamp_volume(volume),
    .length = sound->frameCount,
    .isLooping = JS_ToBool(context, argv[2]),
  });
}

static JSValue js_finished(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  Voice* voice = voice_from_handle(context, argv[0]);
  XpoPromise promise;
  JSValue result = xpo_promise_create(context, &promise);
  if (!voice || voice->hasPromise) {
    xpo_promise_resolve(context, &promise, JS_FALSE);
    return result;
  }
  voice->promise = promise;
  voice->hasPromise = true;
  return result;
}

static JSValue js_stop(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  RtlEnterCriticalSection(&voiceLock);
  Voice* voice = voice_from_handle(context, argv[0]);
  if (voice && voice->state == VOICE_PLAYING) {
    voice->state = VOICE_STOPPING;
    voice->wasStopped = true;
  }
  RtlLeaveCriticalSection(&voiceLock);
  return JS_UNDEFINED;
}

static JSValue js_set_volume(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  double volume = 1;
  JS_ToFloat64(context, &volume, argv[1]);
  RtlEnterCriticalSection(&voiceLock);
  Voice* voice = voice_from_handle(context, argv[0]);
  if (voice) voice->volume = clamp_volume(volume);
  RtlLeaveCriticalSection(&voiceLock);
  return JS_UNDEFINED;
}

static JSValue js_position(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  Voice* voice = voice_from_handle(context, argv[0]);
  if (!voice || voice->state != VOICE_PLAYING) return JS_NewInt32(context, -1);
  return JS_NewFloat64(context, voice->position * 1000.0 / SAMPLE_RATE);
}

static JSValue js_start(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  return JS_NewBool(context, driver_start());
}

static JSValue js_stats(JSContext* context, JSValueConst self, int argc, JSValueConst* argv) {
  uint32_t activeVoiceCount = 0;
  for (uint32_t index = 0; index < VOICE_COUNT; index++) activeVoiceCount += voices[index].state == VOICE_PLAYING || voices[index].state == VOICE_STOPPING;
  JSValue stats = JS_NewObject(context);
  JS_SetPropertyStr(context, stats, "isRunning", JS_NewBool(context, driverState == DRIVER_RUNNING));
  JS_SetPropertyStr(context, stats, "submittedFrameCount", JS_NewUint32(context, submittedFrameCount));
  JS_SetPropertyStr(context, stats, "callbackCount", JS_NewUint32(context, callbackCount));
  JS_SetPropertyStr(context, stats, "primedFrameCount", JS_NewUint32(context, primedFrameCount));
  JS_SetPropertyStr(context, stats, "activeVoiceCount", JS_NewUint32(context, activeVoiceCount));
  JS_SetPropertyStr(context, stats, "peakLevel", JS_NewFloat64(context, lastPeak));
  JS_SetPropertyStr(context, stats, "sampleRate", JS_NewUint32(context, SAMPLE_RATE));
  return stats;
}

void xpo_audio_install(JsRuntime* runtime) {
  RtlInitializeCriticalSection(&voiceLock);
  KeInitializeEvent(&renderEvent, 1, 0);
  xpo_thread_start(xpo_audio_thread_entry, AUDIO_THREAD_STACK, AUDIO_THREAD_PROCESSOR_MASK);
  js_runtime_register_function(runtime, "__xpo", "audioPlayTone", js_play_tone, 4);
  js_runtime_register_function(runtime, "__xpo", "audioSoundInfo", js_sound_info, 1);
  js_runtime_register_function(runtime, "__xpo", "audioPlaySound", js_play_sound, 3);
  js_runtime_register_function(runtime, "__xpo", "audioFinished", js_finished, 1);
  js_runtime_register_function(runtime, "__xpo", "audioStop", js_stop, 1);
  js_runtime_register_function(runtime, "__xpo", "audioSetVolume", js_set_volume, 2);
  js_runtime_register_function(runtime, "__xpo", "audioPosition", js_position, 1);
  js_runtime_register_function(runtime, "__xpo", "audioStart", js_start, 0);
  js_runtime_register_function(runtime, "__xpo", "audioStats", js_stats, 0);
}

static void driver_prime_when_stalled(double nowMs) {
  static uint32_t seenCallbackCount;
  static double lastCallbackMs;
  if (callbackCount != seenCallbackCount || lastCallbackMs == 0) {
    seenCallbackCount = callbackCount;
    lastCallbackMs = nowMs;
    return;
  }
  if (nowMs - lastCallbackMs < STALL_TIMEOUT_MS) return;
  lastCallbackMs = nowMs;
  primedFrameCount += STALL_PRIMING_FRAME_COUNT;
  frames_request(STALL_PRIMING_FRAME_COUNT);
}

void xpo_audio_frame(JsRuntime* runtime, double nowMs) {
  JSContext* context = js_runtime_context(runtime);
  for (uint32_t index = 0; index < VOICE_COUNT; index++) {
    Voice* voice = &voices[index];
    if (voice->state != VOICE_FINISHED) continue;
    if (voice->hasPromise) xpo_promise_resolve(context, &voice->promise, JS_NewBool(context, !voice->wasStopped));
    RtlEnterCriticalSection(&voiceLock);
    voice->generation++;
    voice->state = VOICE_FREE;
    RtlLeaveCriticalSection(&voiceLock);
  }
  if (driverState != DRIVER_RUNNING) return;
  driver_prime_when_stalled(nowMs);
}
