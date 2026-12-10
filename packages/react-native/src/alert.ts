export type AlertButton = { text?: string; onPress?: () => void; style?: "default" | "cancel" | "destructive" };

export type AlertOptions = { cancelable?: boolean; onDismiss?: () => void };

type AlertNative = {
  alertShow(title: string, message: string, buttons: string[], focusedButton: number, icon: number): Promise<number>;
};

declare const __xpo: AlertNative;

export const Alert = {
  alert(title: string, message = "", buttons: AlertButton[] = [{ text: "OK" }], { onDismiss }: AlertOptions = {}) {
    const labels = buttons.map(({ text = "OK" }) => text);
    __xpo.alertShow(title, message, labels, 0, 0).then((pressedIndex) => {
      if (pressedIndex < 0) return onDismiss?.();
      buttons[pressedIndex].onPress?.();
    });
  },
};
