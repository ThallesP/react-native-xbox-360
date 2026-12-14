export type FileInfo = { uri: string; exists: boolean; isDirectory: boolean; size: number; modificationTime: number };

type StorageNative = {
  storageRoot(): string;
  storageSharedRoot(): string;
  storageRead(path: string): Promise<string>;
  storageWrite(path: string, contents: string): Promise<number>;
  storageDelete(path: string): Promise<boolean>;
  storageInfo(path: string): Promise<Omit<FileInfo, "uri">>;
};

declare const __xpo: StorageNative;

export const documentDirectory = __xpo.storageRoot();

export const sharedDirectory = __xpo.storageSharedRoot();

function nativePath(uri: string) {
  const path = uri.replaceAll("/", "\\");
  if (path.includes(":") || path.startsWith("\\")) return path;
  return documentDirectory + path.replace(/^\\+/, "");
}

export function readAsStringAsync(uri: string) {
  return __xpo.storageRead(nativePath(uri));
}

export async function writeAsStringAsync(uri: string, contents: string) {
  await __xpo.storageWrite(nativePath(uri), contents);
}

export async function deleteAsync(uri: string) {
  await __xpo.storageDelete(nativePath(uri));
}

export async function getInfoAsync(uri: string): Promise<FileInfo> {
  const path = nativePath(uri);
  return { uri: path, ...(await __xpo.storageInfo(path)) };
}
