export type MicrophoneStatus = {
  userIndex: number;
  isHeadsetConnected: boolean;
  isControllerVoiceCapable: boolean;
  isMicArrayConnected: boolean;
  isVoiceChannelOpen: boolean;
  voiceError: number | null;
};

type MicrophoneNative = {
  microphoneStatus(userIndex: number): {
    voiceStatus: number;
    isVoiceOpen: boolean;
    isHeadsetPresent: boolean;
    isControllerVoiceCapable: boolean;
    micArrayStatus: number;
  };
  microphoneRelease(): void;
};

declare const __xpo: MicrophoneNative;

export async function getStatusAsync(userIndex = 0): Promise<MicrophoneStatus> {
  const { voiceStatus, isVoiceOpen, isHeadsetPresent, isControllerVoiceCapable, micArrayStatus } = __xpo.microphoneStatus(userIndex);
  return {
    userIndex,
    isHeadsetConnected: isHeadsetPresent,
    isControllerVoiceCapable,
    isMicArrayConnected: micArrayStatus !== 0,
    isVoiceChannelOpen: isVoiceOpen,
    voiceError: isVoiceOpen ? null : voiceStatus,
  };
}

export async function isAvailableAsync() {
  const statuses = await Promise.all([0, 1, 2, 3].map(getStatusAsync));
  return statuses.some((status) => status.isHeadsetConnected || status.isMicArrayConnected);
}

export async function releaseAsync() {
  __xpo.microphoneRelease();
}
