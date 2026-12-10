export type Waveform = "sine" | "square" | "sawtooth" | "triangle";

export type ToneOptions = { frequency: number; durationMs?: number; volume?: number; waveform?: Waveform };

export type SoundOptions = { volume?: number; isLooping?: boolean };

export type SoundStatus = { isPlaying: boolean; positionMs: number; durationMs: number; volume: number; isLooping: boolean };

export type AudioStats = {
  isRunning: boolean;
  submittedFrameCount: number;
  callbackCount: number;
  primedFrameCount: number;
  activeVoiceCount: number;
  peakLevel: number;
  sampleRate: number;
};

type AudioNative = {
  audioStart(): boolean;
  audioPlayTone(frequency: number, durationMs: number, volume: number, waveform: number): number;
  audioSoundInfo(assetId: number): { durationMs: number } | null;
  audioPlaySound(assetId: number, volume: number, isLooping: boolean): number;
  audioFinished(voice: number): Promise<boolean>;
  audioStop(voice: number): void;
  audioSetVolume(voice: number, volume: number): void;
  audioPosition(voice: number): number;
  audioStats(): AudioStats;
};

declare const __xpo: AudioNative;

const WAVEFORMS: Waveform[] = ["sine", "square", "sawtooth", "triangle"];
const NO_VOICE = -1;

export async function isAvailableAsync() {
  return __xpo.audioStart();
}

export async function getStatsAsync() {
  return __xpo.audioStats();
}

export async function playToneAsync({ frequency, durationMs = 200, volume = 0.5, waveform = "sine" }: ToneOptions) {
  const voice = __xpo.audioPlayTone(frequency, durationMs, volume, WAVEFORMS.indexOf(waveform));
  await __xpo.audioFinished(voice);
}

export class Sound {
  readonly durationMs: number;
  private readonly assetId: number;
  private volume: number;
  private isLooping: boolean;
  private voice = NO_VOICE;

  private constructor(assetId: number, durationMs: number, { volume = 1, isLooping = false }: SoundOptions) {
    this.assetId = assetId;
    this.durationMs = durationMs;
    this.volume = volume;
    this.isLooping = isLooping;
  }

  static async createAsync(assetId: number, options: SoundOptions = {}) {
    const info = __xpo.audioSoundInfo(assetId);
    if (!info) throw new Error(`xpo-audio: ${assetId} is not a bundled .wav asset`);
    return new Sound(assetId, info.durationMs, options);
  }

  async playAsync() {
    __xpo.audioStop(this.voice);
    this.voice = __xpo.audioPlaySound(this.assetId, this.volume, this.isLooping);
  }

  async playToEndAsync() {
    await this.playAsync();
    return __xpo.audioFinished(this.voice);
  }

  async stopAsync() {
    __xpo.audioStop(this.voice);
    this.voice = NO_VOICE;
  }

  async setVolumeAsync(volume: number) {
    this.volume = volume;
    __xpo.audioSetVolume(this.voice, volume);
  }

  async getStatusAsync(): Promise<SoundStatus> {
    const positionMs = __xpo.audioPosition(this.voice);
    const { durationMs, volume, isLooping } = this;
    return { isPlaying: positionMs >= 0, positionMs: Math.max(positionMs, 0), durationMs, volume, isLooping };
  }
}
