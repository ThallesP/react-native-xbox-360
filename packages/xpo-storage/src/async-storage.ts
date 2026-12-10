import { getInfoAsync, readAsStringAsync, writeAsStringAsync } from "./file-system";

const STORAGE_FILE = "rnx-storage.json";

let loadedEntries: Promise<Map<string, string>> | undefined;
let pendingWrite: Promise<void> | undefined;

function parseEntries(json: string) {
  try {
    return new Map<string, string>(Object.entries(JSON.parse(json)));
  } catch {
    return new Map<string, string>();
  }
}

async function readEntries() {
  const { exists } = await getInfoAsync(STORAGE_FILE);
  if (!exists) return new Map<string, string>();
  return parseEntries(await readAsStringAsync(STORAGE_FILE));
}

function loadEntries() {
  loadedEntries ??= readEntries();
  return loadedEntries;
}

function persist(entries: Map<string, string>) {
  pendingWrite ??= Promise.resolve().then(() => {
    pendingWrite = undefined;
    return writeAsStringAsync(STORAGE_FILE, JSON.stringify(Object.fromEntries(entries)));
  });
  return pendingWrite;
}

export const AsyncStorage = {
  async getItem(key: string) {
    const entries = await loadEntries();
    return entries.get(key) ?? null;
  },

  async setItem(key: string, value: string) {
    const entries = await loadEntries();
    entries.set(key, value);
    await persist(entries);
  },

  async removeItem(key: string) {
    const entries = await loadEntries();
    entries.delete(key);
    await persist(entries);
  },

  async getAllKeys() {
    const entries = await loadEntries();
    return [...entries.keys()];
  },

  async clear() {
    const entries = await loadEntries();
    entries.clear();
    await persist(entries);
  },
};
