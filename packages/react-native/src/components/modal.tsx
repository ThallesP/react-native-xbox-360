import { useEffect, type ReactNode } from "react";
import { rootContainer } from "../app-registry";
import { reconciler } from "../host-config";
import { StyleSheet } from "../style-sheet";
import { BackHandler } from "../tv";
import { View } from "./view";

export type ModalProps = {
  visible?: boolean;
  transparent?: boolean;
  animationType?: "none" | "fade" | "slide";
  onRequestClose?: () => void;
  children?: ReactNode;
};

export function Modal({ visible = true, transparent = false, onRequestClose, children }: ModalProps) {
  useEffect(() => {
    if (!visible || !onRequestClose) return;
    const subscription = BackHandler.addEventListener("hardwareBackPress", () => {
      onRequestClose();
      return true;
    });
    return () => subscription.remove();
  }, [visible, onRequestClose]);

  if (!visible) return null;
  const content = (
    <View focusScope style={[StyleSheet.absoluteFill, { zIndex: 1000 }, !transparent && { backgroundColor: "#000000" }]}>
      {children}
    </View>
  );
  return reconciler.createPortal(content, rootContainer, null);
}
