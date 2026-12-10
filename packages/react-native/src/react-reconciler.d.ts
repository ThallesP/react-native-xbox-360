declare module "react-reconciler" {
  import type { ReactNode } from "react";

  type OpaqueRoot = { readonly __root: unique symbol };

  export type ReconcilerInstance = {
    createContainer(
      containerInfo: unknown,
      tag: number,
      hydrationCallbacks: null,
      isStrictMode: boolean,
      concurrentUpdatesByDefaultOverride: null,
      identifierPrefix: string,
      onUncaughtError: (error: unknown) => void,
      onCaughtError: (error: unknown) => void,
      onRecoverableError: (error: unknown) => void,
      onDefaultTransitionIndicator: () => void,
    ): OpaqueRoot;
    updateContainer(element: ReactNode, container: OpaqueRoot, parentComponent: null, callback: null | (() => void)): number;
    flushSyncWork(): void;
    createPortal(children: ReactNode, containerInfo: unknown, implementation: null, key?: string | null): ReactNode;
  };

  export default function Reconciler(config: object): ReconcilerInstance;
}

declare module "react-reconciler/constants" {
  export const ConcurrentRoot: number;
  export const LegacyRoot: number;
  export const DefaultEventPriority: number;
  export const DiscreteEventPriority: number;
  export const ContinuousEventPriority: number;
  export const IdleEventPriority: number;
  export const NoEventPriority: number;
}
