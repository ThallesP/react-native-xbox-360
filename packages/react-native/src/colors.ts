const NAMED_COLORS: Record<string, number> = {
  transparent: 0x00000000,
  black: 0x000000ff,
  white: 0xffffffff,
  red: 0xff0000ff,
  green: 0x008000ff,
  blue: 0x0000ffff,
  yellow: 0xffff00ff,
  orange: 0xffa500ff,
  purple: 0x800080ff,
  pink: 0xffc0cbff,
  gray: 0x808080ff,
  grey: 0x808080ff,
  lightgray: 0xd3d3d3ff,
  darkgray: 0xa9a9a9ff,
  silver: 0xc0c0c0ff,
  cyan: 0x00ffffff,
  magenta: 0xff00ffff,
  lime: 0x00ff00ff,
  navy: 0x000080ff,
  teal: 0x008080ff,
  maroon: 0x800000ff,
  olive: 0x808000ff,
  aqua: 0x00ffffff,
  fuchsia: 0xff00ffff,
  gold: 0xffd700ff,
  indigo: 0x4b0082ff,
  violet: 0xee82eeff,
  tomato: 0xff6347ff,
  coral: 0xff7f50ff,
  salmon: 0xfa8072ff,
  crimson: 0xdc143cff,
  skyblue: 0x87ceebff,
  royalblue: 0x4169e1ff,
  dodgerblue: 0x1e90ffff,
  steelblue: 0x4682b4ff,
  slategray: 0x708090ff,
  whitesmoke: 0xf5f5f5ff,
  gainsboro: 0xdcdcdcff,
};

const FUNCTION_COLOR = /^(rgba?|hsla?)\(\s*([^)]*)\)$/;

export function parseColor(value: unknown): number | null {
  if (typeof value === "number") return value >>> 0;
  if (typeof value !== "string") return null;
  const color = value.trim().toLowerCase();
  if (color in NAMED_COLORS) return NAMED_COLORS[color];
  if (color.startsWith("#")) return parseHex(color.slice(1));
  const match = FUNCTION_COLOR.exec(color);
  if (!match) return null;
  const [, kind, body] = match;
  const parts = body.split(/[\s,/]+/).filter(Boolean);
  const alpha = parts.length > 3 ? parseAlpha(parts[3]) : 255;
  if (kind.startsWith("rgb")) return pack(parseChannel(parts[0]), parseChannel(parts[1]), parseChannel(parts[2]), alpha);
  const [red, green, blue] = hslToRgb(parseFloat(parts[0]), parseFloat(parts[1]) / 100, parseFloat(parts[2]) / 100);
  return pack(red, green, blue, alpha);
}

function parseHex(hex: string) {
  const expanded = hex.length <= 4 ? [...hex].map((digit) => digit + digit).join("") : hex;
  const withAlpha = expanded.length === 6 ? `${expanded}ff` : expanded;
  const parsed = Number.parseInt(withAlpha, 16);
  return Number.isNaN(parsed) ? null : parsed >>> 0;
}

function parseChannel(part: string) {
  if (part.endsWith("%")) return Math.round((parseFloat(part) / 100) * 255);
  return Math.round(parseFloat(part));
}

function parseAlpha(part: string) {
  if (part.endsWith("%")) return Math.round((parseFloat(part) / 100) * 255);
  return Math.round(parseFloat(part) * 255);
}

function hslToRgb(hue: number, saturation: number, lightness: number) {
  const chroma = (1 - Math.abs(2 * lightness - 1)) * saturation;
  const sector = (((hue % 360) + 360) % 360) / 60;
  const second = chroma * (1 - Math.abs((sector % 2) - 1));
  const base = lightness - chroma / 2;
  const table: [number, number, number][] = [
    [chroma, second, 0],
    [second, chroma, 0],
    [0, chroma, second],
    [0, second, chroma],
    [second, 0, chroma],
    [chroma, 0, second],
  ];
  const [red, green, blue] = table[Math.floor(sector) % 6];
  return [red, green, blue].map((channel) => Math.round((channel + base) * 255));
}

function pack(red: number, green: number, blue: number, alpha: number) {
  const clamp = (channel: number) => Math.max(0, Math.min(255, channel));
  return ((clamp(red) << 24) | (clamp(green) << 16) | (clamp(blue) << 8) | clamp(alpha)) >>> 0;
}
