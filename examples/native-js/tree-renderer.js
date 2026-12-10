import { createContext } from "react";
import createReconciler from "react-reconciler";
import { ConcurrentRoot, DefaultEventPriority, NoEventPriority } from "react-reconciler/constants";

let currentUpdatePriority = NoEventPriority;

function insertBefore(parent, child, before) {
  const existing = parent.children.indexOf(child);
  if (existing >= 0) parent.children.splice(existing, 1);
  parent.children.splice(parent.children.indexOf(before), 0, child);
}

function appendChild(parent, child) {
  const existing = parent.children.indexOf(child);
  if (existing >= 0) parent.children.splice(existing, 1);
  parent.children.push(child);
}

function removeChild(parent, child) {
  parent.children.splice(parent.children.indexOf(child), 1);
}

function hostProps({ children, ...props }) {
  return props;
}

const reconciler = createReconciler({
  supportsMutation: true,
  supportsPersistence: false,
  supportsHydration: false,
  supportsMicrotasks: true,
  isPrimaryRenderer: true,
  warnsIfNotActing: false,
  noTimeout: -1,
  scheduleTimeout: setTimeout,
  cancelTimeout: clearTimeout,
  scheduleMicrotask: queueMicrotask,
  getRootHostContext: () => ({}),
  getChildHostContext: (parentContext) => parentContext,
  getPublicInstance: (instance) => instance,
  prepareForCommit: () => null,
  resetAfterCommit() {},
  preparePortalMount() {},
  createInstance: (type, props) => ({ type, props: hostProps(props), children: [] }),
  createTextInstance: (text) => ({ type: "#text", text, children: [] }),
  appendInitialChild: appendChild,
  finalizeInitialChildren: () => false,
  shouldSetTextContent: () => false,
  appendChild,
  appendChildToContainer: appendChild,
  insertBefore,
  insertInContainerBefore: insertBefore,
  removeChild,
  removeChildFromContainer: removeChild,
  commitUpdate(instance, type, previousProps, nextProps) {
    instance.props = hostProps(nextProps);
  },
  commitTextUpdate(textInstance, previousText, nextText) {
    textInstance.text = nextText;
  },
  commitMount() {},
  resetTextContent() {},
  hideInstance(instance) {
    instance.isHidden = true;
  },
  hideTextInstance(textInstance) {
    textInstance.isHidden = true;
  },
  unhideInstance(instance) {
    instance.isHidden = false;
  },
  unhideTextInstance(textInstance) {
    textInstance.isHidden = false;
  },
  clearContainer(container) {
    container.children.length = 0;
  },
  detachDeletedInstance() {},
  getInstanceFromNode: () => null,
  beforeActiveInstanceBlur() {},
  afterActiveInstanceBlur() {},
  prepareScopeUpdate() {},
  getInstanceFromScope: () => null,
  setCurrentUpdatePriority(priority) {
    currentUpdatePriority = priority;
  },
  getCurrentUpdatePriority: () => currentUpdatePriority,
  resolveUpdatePriority: () => currentUpdatePriority || DefaultEventPriority,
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
  suspendOnActiveViewTransition() {},
  waitForCommitToBeReady: () => null,
  getSuspendedCommitReason: () => null,
  NotPendingTransition: null,
  HostTransitionContext: createContext(null),
  resetFormInstance() {},
  bindToConsole: (methodName, args) => Function.prototype.bind.apply(console[methodName], [console, ...args]),
  rendererPackageName: "native-js-tree-renderer",
  rendererVersion: "0.0.0",
  extraDevToolsConfig: null,
});

const containers = new Map();

function reportError(error) {
  console.error(error);
}

export function hostTree() {
  return { type: "#root", children: [] };
}

export function render(element, tree) {
  if (!containers.has(tree)) {
    containers.set(tree, reconciler.createContainer(tree, ConcurrentRoot, null, false, null, "", reportError, reportError, reportError, null));
  }
  reconciler.updateContainer(element, containers.get(tree), null, null);
}
