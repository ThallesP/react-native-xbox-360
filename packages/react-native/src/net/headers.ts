export type HeadersSource = Headers | Record<string, string> | [string, string][];

export class Headers {
  private entriesList: [string, string][] = [];

  constructor(source: HeadersSource = []) {
    if (source instanceof Headers) {
      source.forEach((value, name) => this.append(name, value));
      return;
    }
    const pairs = Array.isArray(source) ? source : Object.entries(source);
    for (const [name, value] of pairs) this.append(name, value);
  }

  append(name: string, value: string) {
    this.entriesList.push([name.toLowerCase(), String(value)]);
  }

  set(name: string, value: string) {
    this.delete(name);
    this.append(name, value);
  }

  delete(name: string) {
    const key = name.toLowerCase();
    this.entriesList = this.entriesList.filter(([existing]) => existing !== key);
  }

  get(name: string) {
    const key = name.toLowerCase();
    const values = this.entriesList.filter(([existing]) => existing === key).map(([, value]) => value);
    return values.length ? values.join(", ") : null;
  }

  has(name: string) {
    return this.get(name) !== null;
  }

  forEach(callback: (value: string, name: string, headers: Headers) => void) {
    for (const [name, value] of this.entriesList) callback(value, name, this);
  }

  entries() {
    return this.entriesList.map(([name, value]): [string, string] => [name, value])[Symbol.iterator]();
  }

  keys() {
    return this.entriesList.map(([name]) => name)[Symbol.iterator]();
  }

  values() {
    return this.entriesList.map(([, value]) => value)[Symbol.iterator]();
  }

  [Symbol.iterator]() {
    return this.entries();
  }
}

export function headersFromHead(head: string) {
  const headers = new Headers();
  for (const line of head.split("\r\n").slice(1)) {
    const colon = line.indexOf(":");
    if (colon > 0) headers.append(line.slice(0, colon).trim(), line.slice(colon + 1).trim());
  }
  return headers;
}
