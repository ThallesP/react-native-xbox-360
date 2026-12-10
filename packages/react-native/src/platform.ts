const WINDOW = { width: 1280, height: 720, scale: 1, fontScale: 1 };

type PlatformSpecifics<T> = { xbox360?: T; native?: T; tv?: T; default?: T; ios?: T; android?: T; web?: T };

export const Platform = {
  OS: "xbox360",
  Version: 17559,
  isTV: true,
  isTesting: false,
  constants: { reactNativeVersion: { major: 0, minor: 81, patch: 0 }, interfaceIdiom: "tv" },
  select<T>(specifics: PlatformSpecifics<T>): T | undefined {
    return specifics.xbox360 ?? specifics.tv ?? specifics.native ?? specifics.default;
  },
};

export const Dimensions = {
  get(_dimension: "window" | "screen") {
    return WINDOW;
  },
  addEventListener() {
    return { remove() {} };
  },
};

export function useWindowDimensions() {
  return WINDOW;
}

export const PixelRatio = {
  get: () => 1,
  getFontScale: () => 1,
  getPixelSizeForLayoutSize: (size: number) => Math.round(size),
  roundToNearestPixel: (size: number) => Math.round(size),
};

export const Appearance = {
  getColorScheme: () => "dark" as const,
  addChangeListener() {
    return { remove() {} };
  },
};

export function useColorScheme() {
  return Appearance.getColorScheme();
}

export const I18nManager = { isRTL: false, allowRTL() {}, forceRTL() {} };

export const Keyboard = {
  dismiss() {},
  addListener() {
    return { remove() {} };
  },
};

export const LayoutAnimation = {
  configureNext() {},
  Presets: { easeInEaseOut: {}, linear: {}, spring: {} },
};

export const Linking = {
  openURL: async () => false,
  canOpenURL: async () => false,
  getInitialURL: async () => null,
};
