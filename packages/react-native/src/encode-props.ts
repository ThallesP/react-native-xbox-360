import { parseColor } from "./colors";
import { EVENT_NAMES, PROP_NAMES, type EventName } from "./prop-names";
import { flattenStyle } from "./style-sheet";

export type EncodedValue = number | string | null;
export type EncodedProps = EncodedValue[];
export type AnyProps = Record<string, unknown>;

const PROP_IDS = new Map<string, number>(PROP_NAMES.map((name, index) => [name, index]));

const ALIGN = { auto: 0, "flex-start": 1, center: 2, "flex-end": 3, stretch: 4, baseline: 5, "space-between": 6, "space-around": 7 };

const ENUMS: Record<string, Record<string, number>> = {
  display: { flex: 0, none: 1 },
  flexDirection: { column: 0, "column-reverse": 1, row: 2, "row-reverse": 3 },
  flexWrap: { nowrap: 0, wrap: 1, "wrap-reverse": 2 },
  justifyContent: { "flex-start": 0, center: 1, "flex-end": 2, "space-between": 3, "space-around": 4, "space-evenly": 5 },
  alignItems: ALIGN,
  alignSelf: ALIGN,
  alignContent: ALIGN,
  position: { relative: 0, absolute: 1 },
  overflow: { visible: 0, hidden: 1, scroll: 2 },
  fontStyle: { normal: 0, italic: 1 },
  textAlign: { auto: 0, left: 1, center: 2, right: 3, justify: 4 },
  textDecorationLine: { none: 0, underline: 1, "line-through": 2, "underline line-through": 3 },
  resizeMode: { cover: 0, contain: 1, stretch: 2, center: 3, repeat: 2 },
  pointerEvents: { auto: 0, none: 1, "box-none": 2, "box-only": 3 },
};

const COLOR_PROPS = new Set<string>([
  "backgroundColor",
  "borderColor",
  "borderTopColor",
  "borderRightColor",
  "borderBottomColor",
  "borderLeftColor",
  "color",
  "tintColor",
  "placeholderTextColor",
  "selectionColor",
]);

const FONT_WEIGHTS: Record<string, number> = { normal: 400, bold: 700, medium: 500, semibold: 600 };

const TRANSFORM_KEYS = ["translateX", "translateY", "scale", "scaleX", "scaleY"] as const;

const EVENT_PROPS: Record<string, EventName> = {
  onPress: "press",
  onPressIn: "pressIn",
  onPressOut: "pressOut",
  onLongPress: "longPress",
  onFocus: "focus",
  onBlur: "blur",
  onLayout: "layout",
  onScroll: "scroll",
  onChangeText: "changeText",
  onSubmitEditing: "submitEditing",
};

export function encodeValue(name: string, value: unknown): EncodedValue {
  if (value === undefined || value === null) return null;
  if (COLOR_PROPS.has(name)) return parseColor(value);
  const table = ENUMS[name];
  if (table) return table[String(value)] ?? null;
  if (name === "fontWeight") return FONT_WEIGHTS[String(value)] ?? Number(value);
  if (typeof value === "boolean") return value ? 1 : 0;
  if (typeof value === "number" || typeof value === "string") return value;
  return null;
}

export function nativePropsOf(props: AnyProps) {
  const result: AnyProps = {};
  const { transform, ...style } = flattenStyle(props.style);
  Object.assign(result, style);
  const transforms: unknown[] = Array.isArray(transform) ? transform : [];
  for (const entry of transforms) Object.assign(result, pickTransform(entry));
  for (const [key, value] of Object.entries(props)) {
    if (key === "style" || key === "children") continue;
    if (PROP_IDS.has(key)) result[key] = value;
  }
  const eventMask = Object.entries(EVENT_PROPS).reduce(
    (mask, [prop, event]) => (typeof props[prop] === "function" ? mask | (1 << EVENT_NAMES.indexOf(event)) : mask),
    0,
  );
  if (eventMask) result.events = eventMask;
  return result;
}

export function encodeDiff(previous: AnyProps, next: AnyProps): EncodedProps {
  const encoded: EncodedProps = [];
  for (const [key, value] of Object.entries(next)) {
    if (previous[key] === value) continue;
    const id = PROP_IDS.get(key);
    if (id === undefined) continue;
    encoded.push(id, encodeValue(key, value));
  }
  for (const key of Object.keys(previous)) {
    if (Object.hasOwn(next, key)) continue;
    const id = PROP_IDS.get(key);
    if (id !== undefined) encoded.push(id, null);
  }
  return encoded;
}

function pickTransform(entry: unknown) {
  const picked: AnyProps = {};
  if (!entry || typeof entry !== "object") return picked;
  for (const [key, value] of Object.entries(entry)) {
    if (TRANSFORM_KEYS.some((transformKey) => transformKey === key)) picked[key] = value;
  }
  return picked;
}
