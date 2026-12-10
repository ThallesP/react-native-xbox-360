export type VideoStandard = "unknown" | "NTSC-M" | "NTSC-J" | "PAL-I";

export type VideoMode = {
  width: number;
  height: number;
  refreshRate: number;
  standard: VideoStandard;
  isInterlaced: boolean;
  isWidescreen: boolean;
  isHighDefinition: boolean;
};

export type SignInState = "signedOut" | "signedInLocally" | "signedInToLive";

export type User = { userIndex: number; signInState: SignInState; gamertag: string | null; xuid: string | null };

export type EthernetLinkStatus = { isConnected: boolean; speedInMbps: number | null; isFullDuplex: boolean };

type NativeVideoMode = Omit<VideoMode, "standard"> & { standard: number };

type DeviceNative = {
  deviceConstants(): {
    kernelVersion: string;
    dashboardVersion: string | null;
    isEmulator: boolean;
    titleId: number;
    hardwareFlags: number;
    processorCount: number;
    totalMemory: number;
    language: number;
    locale: number;
    videoMode: NativeVideoMode;
  };
  deviceUser(userIndex: number): { signInState: number; gamertag: string | null; xuid: string | null };
  deviceFreeMemory(): number;
  deviceEthernetLink(): number;
};

declare const __xpo: DeviceNative;

const LANGUAGES = ["unknown", "en", "ja", "de", "fr", "es", "it", "ko", "zh-TW", "pt", "zh-CN", "pl", "ru", "sv", "tr", "nb", "nl", "zh-CN"];
const REGIONS = [
  "ZZ", "AU", "AT", "BE", "BR", "CA", "CL", "CN", "CO", "CZ", "DK", "FI", "FR", "DE", "GR", "HK", "HU", "IN", "IE", "IT", "JP", "KR",
  "MX", "NL", "NZ", "NO", "PL", "PT", "SG", "SK", "ZA", "ES", "SE", "CH", "TW", "GB", "US", "RU", "ZZ", "TR", "AR", "SA", "IL", "AE",
];
const VIDEO_STANDARDS: VideoStandard[] = ["unknown", "NTSC-M", "NTSC-J", "PAL-I"];
const SIGN_IN_STATES: SignInState[] = ["signedOut", "signedInLocally", "signedInToLive"];
const LINK_ACTIVE = 0x01;
const LINK_100_MBPS = 0x02;
const LINK_10_MBPS = 0x04;
const LINK_FULL_DUPLEX = 0x08;

const constants = __xpo.deviceConstants();

export const isEmulator = constants.isEmulator;
export const kernelVersion = constants.kernelVersion;
export const dashboardVersion = constants.dashboardVersion;
export const titleId = constants.titleId;
export const hardwareFlags = constants.hardwareFlags;
export const processorCount = constants.processorCount;
export const totalMemory = constants.totalMemory;
export const language = LANGUAGES[constants.language] ?? "unknown";
export const region = REGIONS[constants.locale] ?? "ZZ";
export const videoMode: VideoMode = { ...constants.videoMode, standard: VIDEO_STANDARDS[constants.videoMode.standard] ?? "unknown" };

export async function getUserAsync(userIndex = 0): Promise<User> {
  const { signInState, gamertag, xuid } = __xpo.deviceUser(userIndex);
  return { userIndex, signInState: SIGN_IN_STATES[signInState] ?? "signedOut", gamertag, xuid };
}

export async function getSignedInUsersAsync() {
  const users = await Promise.all([0, 1, 2, 3].map(getUserAsync));
  return users.filter((user) => user.signInState !== "signedOut");
}

export async function getFreeMemoryAsync() {
  return __xpo.deviceFreeMemory();
}

function linkSpeedInMbps(link: number) {
  if (link & LINK_100_MBPS) return 100;
  if (link & LINK_10_MBPS) return 10;
  return null;
}

export async function getEthernetLinkStatusAsync(): Promise<EthernetLinkStatus> {
  const link = __xpo.deviceEthernetLink();
  return { isConnected: (link & LINK_ACTIVE) !== 0, speedInMbps: linkSpeedInMbps(link), isFullDuplex: (link & LINK_FULL_DUPLEX) !== 0 };
}
