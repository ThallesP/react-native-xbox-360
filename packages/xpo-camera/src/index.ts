export type LiveVisionState = "notConnected" | "initialized" | "connected";

export type CameraStatus = {
  isKinectReady: boolean;
  kinectResult: number;
  kinectCameraStatus: number;
  kinectTiltStatus: number;
  kinectMicStatus: number;
  kinectStatusBits: number;
  liveVisionState: LiveVisionState;
};

export type Tilt = { angle: number; isMoving: boolean };

type CameraNative = {
  cameraStatus(): Omit<CameraStatus, "liveVisionState"> & { liveVisionState: number };
  cameraTilt(): Tilt;
  cameraSetTilt(angle: number): number;
};

declare const __xpo: CameraNative;

const LIVE_VISION_STATES: LiveVisionState[] = ["notConnected", "initialized", "connected"];

export const minTiltAngle = -27;
export const maxTiltAngle = 27;

export async function getStatusAsync(): Promise<CameraStatus> {
  const status = __xpo.cameraStatus();
  return { ...status, liveVisionState: LIVE_VISION_STATES[status.liveVisionState] ?? "notConnected" };
}

export async function isAvailableAsync() {
  const { isKinectReady, liveVisionState } = await getStatusAsync();
  return isKinectReady || liveVisionState === "connected";
}

export async function getTiltAsync() {
  return __xpo.cameraTilt();
}

export async function getTiltAngleAsync() {
  return __xpo.cameraTilt().angle;
}

export async function setTiltAngleAsync(angle: number) {
  return __xpo.cameraSetTilt(angle);
}
