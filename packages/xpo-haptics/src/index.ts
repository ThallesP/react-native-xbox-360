type HapticsNative = {
  vibrate(left: number, right: number, durationMs: number): void;
  controllerInfo(userIndex: number): object | null;
};

declare const __xpo: HapticsNative;

export const ImpactFeedbackStyle = { Light: "light", Medium: "medium", Heavy: "heavy" } as const;
export type ImpactFeedbackStyle = (typeof ImpactFeedbackStyle)[keyof typeof ImpactFeedbackStyle];

export const NotificationFeedbackType = { Success: "success", Warning: "warning", Error: "error" } as const;
export type NotificationFeedbackType = (typeof NotificationFeedbackType)[keyof typeof NotificationFeedbackType];

type Pulse = { left: number; right: number; durationMs: number; pauseMs: number };

const impactPulses: Record<ImpactFeedbackStyle, Pulse[]> = {
  light: [{ left: 0, right: 0.45, durationMs: 40, pauseMs: 0 }],
  medium: [{ left: 0.5, right: 0.5, durationMs: 70, pauseMs: 0 }],
  heavy: [{ left: 1, right: 0.8, durationMs: 120, pauseMs: 0 }],
};

const notificationPulses: Record<NotificationFeedbackType, Pulse[]> = {
  success: [
    { left: 0, right: 0.5, durationMs: 60, pauseMs: 70 },
    { left: 0.4, right: 0.8, durationMs: 110, pauseMs: 0 },
  ],
  warning: [
    { left: 0.7, right: 0.3, durationMs: 120, pauseMs: 120 },
    { left: 0.7, right: 0.3, durationMs: 120, pauseMs: 0 },
  ],
  error: [
    { left: 1, right: 1, durationMs: 90, pauseMs: 60 },
    { left: 1, right: 1, durationMs: 90, pauseMs: 60 },
    { left: 1, right: 1, durationMs: 180, pauseMs: 0 },
  ],
};

function sleep(durationMs: number) {
  return new Promise<void>((resolve) => setTimeout(resolve, durationMs));
}

async function play(pulses: Pulse[]) {
  for (const { left, right, durationMs, pauseMs } of pulses) {
    __xpo.vibrate(left, right, durationMs);
    await sleep(durationMs + pauseMs);
  }
}

export async function isAvailableAsync() {
  return [0, 1, 2, 3].some((userIndex) => __xpo.controllerInfo(userIndex) !== null);
}

export function impactAsync(style: ImpactFeedbackStyle = ImpactFeedbackStyle.Medium) {
  return play(impactPulses[style]);
}

export function selectionAsync() {
  return play([{ left: 0, right: 0.25, durationMs: 25, pauseMs: 0 }]);
}

export function notificationAsync(type: NotificationFeedbackType = NotificationFeedbackType.Success) {
  return play(notificationPulses[type]);
}

export function vibrate(left: number, right: number, durationMs: number) {
  __xpo.vibrate(left, right, durationMs);
}

export function cancel() {
  __xpo.vibrate(0, 0, 0);
}
