/// <reference path="./react-reconciler.d.ts" />
import { createContext } from "react";
import Reconciler from "react-reconciler";
import { encodeDiff, nativePropsOf, type AnyProps } from "./encode-props";
import { registerEventTarget, unregisterEventTarget } from "./events";
import { createNativeMethods, type NativeMethods } from "./native-methods";
import { nativeUI } from "./native";
import { getCurrentUpdatePriority, resolveUpdatePriority, setCurrentUpdatePriority } from "./priority";
import { VIEW_TYPES, type ViewType } from "./prop-names";

export type Instance = {
  tag: number;
  type: ViewType;
  props: AnyProps;
  nativeProps: AnyProps;
  publicInstance: NativeMethods;
};

export type TextInstance = {
  tag: number;
  text: string;
};

export type Container = {
  tag: number;
};

type HostContext = {
  isInsideText: boolean;
};

type Child = Instance | TextInstance;

const HOST_TYPES: Record<string, ViewType> = {
  RCTView: "View",
  RCTText: "Text",
  RCTImage: "Image",
  RCTScrollView: "ScrollView",
  RCTTextInput: "TextInput",
  RCTActivityIndicator: "ActivityIndicator",
};

const ROOT_CONTEXT: HostContext = { isInsideText: false };
const TEXT_CONTEXT: HostContext = { isInsideText: true };

let nextTag = 2;

function createNativeView(type: ViewType) {
  const tag = nextTag++;
  nativeUI().create(tag, VIEW_TYPES.indexOf(type));
  return tag;
}

function hostTypeOf(type: string, context: HostContext): ViewType {
  const hostType = HOST_TYPES[type] ?? "View";
  if (hostType === "Text" && context.isInsideText) return "VirtualText";
  return hostType;
}

function hasSameNativeInputs(previous: AnyProps, next: AnyProps) {
  const previousKeys = Object.keys(previous);
  if (previousKeys.length !== Object.keys(next).length) return false;
  for (const key of previousKeys) {
    if (key === "children") continue;
    const before = previous[key];
    const after = next[key];
    if (before === after) continue;
    if (typeof before === "function" && typeof after === "function") continue;
    return false;
  }
  return true;
}

function applyProps(instance: Instance, props: AnyProps) {
  const previous = instance.props;
  instance.props = props;
  if (hasSameNativeInputs(previous, props)) return;
  const nativeProps = nativePropsOf(props);
  const diff = encodeDiff(instance.nativeProps, nativeProps);
  if (diff.length > 0) nativeUI().setProps(instance.tag, diff);
  instance.nativeProps = nativeProps;
}

function insert(parentTag: number, child: Child, before: Child | null) {
  nativeUI().insert(parentTag, child.tag, before ? before.tag : 0);
}

export const hostConfig = {
  rendererPackageName: "react-native-xbox-360",
  rendererVersion: "0.0.1",
  supportsMutation: true,
  supportsPersistence: false,
  supportsHydration: false,
  supportsMicrotasks: true,
  supportsTestSelectors: false,
  supportsResources: false,
  supportsSingletons: false,
  isPrimaryRenderer: true,
  warnsIfNotActing: false,
  noTimeout: -1,
  NotPendingTransition: null,
  HostTransitionContext: createContext(null),

  scheduleTimeout: setTimeout,
  cancelTimeout: clearTimeout,
  scheduleMicrotask: queueMicrotask,

  getRootHostContext: () => ROOT_CONTEXT,
  getChildHostContext(parentContext: HostContext, type: string) {
    const isText = type === "RCTText";
    if (isText === parentContext.isInsideText) return parentContext;
    return isText ? TEXT_CONTEXT : ROOT_CONTEXT;
  },
  shouldSetTextContent: () => false,

  createInstance(type: string, props: AnyProps, _container: Container, context: HostContext): Instance {
    const hostType = hostTypeOf(type, context);
    const tag = createNativeView(hostType);
    const instance: Instance = { tag, type: hostType, props: {}, nativeProps: {}, publicInstance: createNativeMethods(tag) };
    registerEventTarget(tag, instance);
    applyProps(instance, props);
    return instance;
  },
  createTextInstance(text: string): TextInstance {
    const tag = createNativeView("RawText");
    nativeUI().setText(tag, text);
    return { tag, text };
  },
  appendInitialChild(parent: Instance, child: Child) {
    insert(parent.tag, child, null);
  },
  finalizeInitialChildren: () => false,

  prepareForCommit: () => null,
  resetAfterCommit() {
    nativeUI().commit();
  },
  preparePortalMount() {},
  getPublicInstance: (instance: Instance) => instance.publicInstance,

  commitUpdate(instance: Instance, _type: string, _oldProps: AnyProps, newProps: AnyProps) {
    applyProps(instance, newProps);
  },
  commitTextUpdate(textInstance: TextInstance, _oldText: string, newText: string) {
    textInstance.text = newText;
    nativeUI().setText(textInstance.tag, newText);
  },
  commitMount() {},
  resetTextContent() {},

  appendChild(parent: Instance, child: Child) {
    insert(parent.tag, child, null);
  },
  appendChildToContainer(container: Container, child: Child) {
    insert(container.tag, child, null);
  },
  insertBefore(parent: Instance, child: Child, before: Child) {
    insert(parent.tag, child, before);
  },
  insertInContainerBefore(container: Container, child: Child, before: Child) {
    insert(container.tag, child, before);
  },
  removeChild(parent: Instance, child: Child) {
    nativeUI().remove(parent.tag, child.tag);
  },
  removeChildFromContainer(container: Container, child: Child) {
    nativeUI().remove(container.tag, child.tag);
  },
  clearContainer() {},
  detachDeletedInstance(instance: Child) {
    unregisterEventTarget(instance.tag);
  },

  hideInstance(instance: Instance) {
    nativeUI().setProps(instance.tag, [0, 1]);
  },
  unhideInstance(instance: Instance) {
    nativeUI().setProps(instance.tag, [0, 0]);
  },
  hideTextInstance(textInstance: TextInstance) {
    nativeUI().setText(textInstance.tag, "");
  },
  unhideTextInstance(textInstance: TextInstance, text: string) {
    nativeUI().setText(textInstance.tag, text);
  },

  setCurrentUpdatePriority,
  getCurrentUpdatePriority,
  resolveUpdatePriority,
  getInstanceFromNode: () => null,
  beforeActiveInstanceBlur() {},
  afterActiveInstanceBlur() {},
  prepareScopeUpdate() {},
  getInstanceFromScope: () => null,
  shouldAttemptEagerTransition: () => false,
  trackSchedulerEvent() {},
  resolveEventType: () => null,
  resolveEventTimeStamp: () => -1.1,
  requestPostPaintCallback() {},
  maySuspendCommit: () => false,
  maySuspendCommitOnUpdate: () => false,
  maySuspendCommitInSyncRender: () => false,
  preloadInstance: () => true,
  startSuspendingCommit() {},
  suspendInstance() {},
  waitForCommitToBeReady: () => null,
  getSuspendedCommitReason: () => null,
  resetFormInstance() {},
  bindToConsole: (methodName: "log" | "warn" | "error", args: unknown[]) => console[methodName].bind(console, ...args),
};

export const reconciler = Reconciler(hostConfig);
