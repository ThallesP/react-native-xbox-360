export type AlertIcon = "none" | "error" | "warning" | "alert";

export type AlertOptions = { buttons?: string[]; focusedButton?: number; icon?: AlertIcon };

type AlertNative = {
  alertShow(title: string, message: string, buttons: string[], focusedButton: number, icon: number): Promise<number>;
};

declare const __xpo: AlertNative;

const ICONS: AlertIcon[] = ["none", "error", "warning", "alert"];

export const maxButtonCount = 3;
export const dismissedButtonIndex = -1;

export function alertAsync(title: string, message = "", { buttons = ["OK"], focusedButton = 0, icon = "none" }: AlertOptions = {}) {
  return __xpo.alertShow(title, message, buttons, focusedButton, ICONS.indexOf(icon));
}
