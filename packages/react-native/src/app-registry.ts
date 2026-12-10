/// <reference path="./react-reconciler.d.ts" />
import { createElement, type ComponentType } from "react";
import { ConcurrentRoot } from "react-reconciler/constants";
import { reconciler, type Container } from "./host-config";
import { nativeUI } from "./native";

const ROOT_TAG = 1;

export const rootContainer: Container = { tag: ROOT_TAG };
const components = new Map<string, () => ComponentType>();

function reportError(error: unknown) {
  console.error(error instanceof Error ? `${error.message}\n${error.stack}` : String(error));
}

export function render(element: React.ReactNode) {
  nativeUI().create(ROOT_TAG, 0);
  nativeUI().setRoot(ROOT_TAG);
  const root = reconciler.createContainer(rootContainer, ConcurrentRoot, null, false, null, "", reportError, reportError, reportError, () => {});
  reconciler.updateContainer(element, root, null, null);
  return root;
}

export const AppRegistry = {
  registerComponent(name: string, getComponent: () => ComponentType) {
    components.set(name, getComponent);
    if (components.size === 1) queueMicrotask(() => AppRegistry.runApplication(name));
  },
  runApplication(name: string) {
    const getComponent = components.get(name);
    if (!getComponent) throw new Error(`No component registered as "${name}"`);
    render(createElement(getComponent()));
  },
};
