import { createHash } from "node:crypto";
import { readElf, SHF_ALLOC, SHF_EXECINSTR, SHF_WRITE, SHT_NOBITS, type Elf } from "./elf";

export const IMPORT_LIBRARIES = ["xam.xex", "xboxkrnl.exe"] as const;

const LIBRARY_IDS = [0xfca15c76, 0x45dc17e0];

const PAGE_SIZE = 0x10000;
const SECURITY_INFO_SIZE = 0x184;
const PAGE_DESCRIPTOR_SIZE = 0x18;
const HEADER_ALIGNMENT = 0x1000;
const IMPORT_LIBRARIES_KEY = 0x000103ff;
const IMPORT_VERSION = 0x20530800;
const IMPORT_VERSION_MINIMUM = 0x20074500;
const SYSTEM_NO_FORCED_REBOOT = 0x00000001;
const SYSTEM_HANDLE_GAMEPAD_DISCONNECT = 0x00000020;

type PageKind = "code" | "rwdata" | "rodata";

type ImageSection = {
  name: string;
  address: number;
  size: number;
  kind: PageKind;
};

export type PackXexOptions = {
  elf: Uint8Array;
  titleId: number;
  stackSizeInBytes: number;
};

export function packXex({ elf: elfBytes, titleId, stackSizeInBytes }: PackXexOptions) {
  const elf = readElf(elfBytes);
  const imageBase = symbolAddress(elf, "__image_base");
  const sections = imageSections(elf);
  const imageEnd = alignUp(Math.max(...sections.map((section) => section.address + section.size)), PAGE_SIZE);
  const image = new Uint8Array(imageEnd - imageBase);

  for (const section of elf.sections) {
    const isLoaded = section.flags & SHF_ALLOC && section.type !== SHT_NOBITS;
    if (!isLoaded) continue;
    image.set(elf.bytes.subarray(section.offset, section.offset + section.size), section.address - imageBase);
  }
  writePeHeaders(image, { imageBase, entry: elf.entry, sections });

  const imports = importRecords(elf);
  writeLibraryPositions(image, imageBase, imports);
  const pageKinds = Array.from({ length: image.length / PAGE_SIZE }, (_, page) => {
    const address = imageBase + page * PAGE_SIZE;
    const section = sections.findLast((candidate) => address >= candidate.address);
    return section?.kind ?? "rodata";
  });

  return writeXex({ image, imageBase, entry: elf.entry, imports, pageKinds, titleId, stackSizeInBytes });
}

function imageSections(elf: Elf): ImageSection[] {
  const kindOf = (flags: number): PageKind => {
    if (flags & SHF_EXECINSTR) return "code";
    if (flags & SHF_WRITE) return "rwdata";
    return "rodata";
  };
  return elf.sections
    .filter((section) => section.flags & SHF_ALLOC && section.size > 0)
    .map((section) => ({ name: section.name, address: section.address, size: section.size, kind: kindOf(section.flags) }))
    .sort((a, b) => a.address - b.address);
}

function symbolAddress(elf: Elf, name: string) {
  const symbol = elf.symbols.find((candidate) => candidate.name === name);
  if (!symbol) throw new Error(`missing symbol ${name}`);
  return symbol.value;
}

type ImportRecord = { library: number; ordinal: number; variable: number; thunk?: number };

function importRecords(elf: Elf) {
  const records = new Map<string, ImportRecord>();
  for (const symbol of elf.symbols) {
    const match = /^__xex(var|thunk)_(\d+)_(\d+)$/.exec(symbol.name);
    if (!match) continue;
    const [, kind, library, ordinal] = match;
    const key = `${library}_${ordinal}`;
    const record = records.get(key) ?? { library: Number(library), ordinal: Number(ordinal), variable: 0 };
    if (kind === "var") record.variable = symbol.value;
    if (kind === "thunk") record.thunk = symbol.value;
    records.set(key, record);
  }
  return [...records.values()].sort((a, b) => a.library - b.library || a.ordinal - b.ordinal);
}

function libraryPositions(imports: ImportRecord[]) {
  const usedLibraries = [...new Set(imports.map((record) => record.library))].sort();
  return new Map(usedLibraries.map((library, position) => [library, position]));
}

function writeLibraryPositions(image: Uint8Array, imageBase: number, imports: ImportRecord[]) {
  const view = new DataView(image.buffer);
  const positions = libraryPositions(imports);
  for (const record of imports) {
    const words = record.thunk ? [record.variable, record.thunk, record.thunk + 4] : [record.variable];
    for (const address of words) {
      const at = address - imageBase;
      view.setUint32(at, (view.getUint32(at) & 0xff00ffff) | ((positions.get(record.library) ?? 0) << 16));
    }
  }
}

type PeHeaderInput = { imageBase: number; entry: number; sections: ImageSection[] };

function writePeHeaders(image: Uint8Array, { imageBase, entry, sections }: PeHeaderInput) {
  const view = new DataView(image.buffer);
  const peOffset = 0x80;
  view.setUint16(0x00, 0x5a4d, true);
  view.setUint16(0x02, 0x90, true);
  view.setUint16(0x04, 3, true);
  view.setUint16(0x08, 4, true);
  view.setUint16(0x0c, 0xffff, true);
  view.setUint16(0x10, 0xb8, true);
  view.setUint16(0x18, 0x40, true);
  view.setUint32(0x3c, peOffset, true);

  view.setUint32(peOffset, 0x00004550, true);
  const file = peOffset + 4;
  view.setUint16(file + 0, 0x01f2, true);
  view.setUint16(file + 2, sections.length, true);
  view.setUint16(file + 16, 0xe0, true);
  view.setUint16(file + 18, 0x0102, true);

  const sizeOf = (kind: PageKind) =>
    sections.filter((section) => section.kind === kind).reduce((total, section) => total + section.size, 0);
  const optional = file + 20;
  view.setUint16(optional + 0, 0x10b, true);
  view.setUint32(optional + 4, sizeOf("code"), true);
  view.setUint32(optional + 8, sizeOf("rodata") + sizeOf("rwdata"), true);
  view.setUint32(optional + 16, entry - imageBase, true);
  view.setUint32(optional + 20, sections[0].address - imageBase, true);
  view.setUint32(optional + 28, imageBase, true);
  view.setUint32(optional + 32, PAGE_SIZE, true);
  view.setUint32(optional + 36, 0x200, true);
  view.setUint16(optional + 48, 4, true);
  view.setUint32(optional + 56, image.length, true);
  view.setUint32(optional + 60, 0x1000, true);
  view.setUint16(optional + 68, 0x000e, true);
  view.setUint32(optional + 72, 0x40000, true);
  view.setUint32(optional + 76, 0x40000, true);
  view.setUint32(optional + 80, 0x100000, true);
  view.setUint32(optional + 84, 0x1000, true);
  view.setUint32(optional + 92, 16, true);

  const characteristics: Record<PageKind, number> = { code: 0x60000020, rodata: 0x40000040, rwdata: 0xc0000040 };
  sections.forEach((section, index) => {
    const at = optional + 0xe0 + index * 40;
    image.set(new TextEncoder().encode(section.name.slice(0, 8)), at);
    view.setUint32(at + 8, section.size, true);
    view.setUint32(at + 12, section.address - imageBase, true);
    view.setUint32(at + 16, section.size, true);
    view.setUint32(at + 20, section.address - imageBase, true);
    view.setUint32(at + 36, characteristics[section.kind], true);
  });
}

type XexInput = {
  image: Uint8Array;
  imageBase: number;
  entry: number;
  imports: ImportRecord[];
  pageKinds: PageKind[];
  titleId: number;
  stackSizeInBytes: number;
};

function writeXex({ image, imageBase, entry, imports, pageKinds, titleId, stackSizeInBytes }: XexInput) {
  const blocks = zeroRunBlocks(image);
  const fileFormat = new Writer();
  fileFormat.u32(8 + blocks.length * 8).u16(0).u16(1);
  for (const block of blocks) fileFormat.u32(block.dataSize).u32(block.zeroSize);

  const { importLibraries, importDigest } = importLibrariesHeader(imports);
  const tlsInfo = new Writer().u32(0x40).u32(0).u32(0).u32(0);
  const executionInfo = new Writer().u32(0).u32(0).u32(0).u32(titleId).u8(0).u8(0).u8(1).u8(1).u32(0);

  const optionalHeaders: { key: number; inline?: number; data?: Uint8Array }[] = [
    { key: 0x000003ff, data: fileFormat.bytes() },
    { key: 0x00010100, inline: entry },
    { key: 0x00010201, inline: imageBase },
    ...(imports.length > 0 ? [{ key: IMPORT_LIBRARIES_KEY, data: importLibraries }] : []),
    { key: 0x00020104, data: tlsInfo.bytes() },
    { key: 0x00020200, inline: stackSizeInBytes },
    { key: 0x00030000, inline: SYSTEM_NO_FORCED_REBOOT | SYSTEM_HANDLE_GAMEPAD_DISCONNECT },
    { key: 0x00040006, data: executionInfo.bytes() },
  ];

  const securityOffset = alignUp(0x18 + optionalHeaders.length * 8, 8);
  const pageCount = pageKinds.length;
  let cursor = securityOffset + SECURITY_INFO_SIZE + pageCount * PAGE_DESCRIPTOR_SIZE;
  const dataOffsets = optionalHeaders.map((header) => {
    if (!header.data || header.key === IMPORT_LIBRARIES_KEY) return 0;
    cursor = alignUp(cursor, 8);
    const at = cursor;
    cursor += header.data.length;
    return at;
  });
  const basefileOffset = alignUp(cursor + importLibraries.length, HEADER_ALIGNMENT);
  const importOffset = basefileOffset - importLibraries.length;
  optionalHeaders.forEach((header, index) => {
    if (header.key === IMPORT_LIBRARIES_KEY) dataOffsets[index] = importOffset;
  });
  const compressedSize = blocks.reduce((total, block) => total + block.dataSize, 0);
  const xex = new Uint8Array(basefileOffset + compressedSize);
  const view = new DataView(xex.buffer);

  xex.set(new TextEncoder().encode("XEX2"), 0);
  view.setUint32(0x04, 0x00000001);
  view.setUint32(0x08, basefileOffset);
  view.setUint32(0x10, securityOffset);
  view.setUint32(0x14, optionalHeaders.length);
  optionalHeaders.forEach((header, index) => {
    view.setUint32(0x18 + index * 8, header.key);
    view.setUint32(0x1c + index * 8, header.data ? dataOffsets[index] : (header.inline ?? 0));
    if (header.data) xex.set(header.data, dataOffsets[index]);
  });

  const security = securityOffset;
  view.setUint32(security + 0x000, SECURITY_INFO_SIZE + pageCount * PAGE_DESCRIPTOR_SIZE);
  view.setUint32(security + 0x004, image.length);
  xex.set(new TextEncoder().encode("react-native-xbox-360"), security + 0x008);
  view.setUint32(security + 0x108, 0x174);
  view.setUint32(security + 0x110, imageBase);
  view.setUint32(security + 0x128, imports.length > 0 ? new Set(imports.map((record) => record.library)).size : 0);
  xex.set(importDigest, security + 0x12c);
  view.setUint32(security + 0x178, 0xffffffff);
  view.setUint32(security + 0x17c, 0xffffffff);
  view.setUint32(security + 0x180, pageCount);

  const pageInfo: Record<PageKind, number> = { code: 1, rwdata: 2, rodata: 3 };
  let nextDigest = new Uint8Array(20);
  for (let page = pageCount - 1; page >= 0; page--) {
    const descriptor = new Writer().u32((1 << 4) | pageInfo[pageKinds[page]]).raw(nextDigest).bytes();
    xex.set(descriptor, security + SECURITY_INFO_SIZE + page * PAGE_DESCRIPTOR_SIZE);
    nextDigest = sha1(image.subarray(page * PAGE_SIZE, (page + 1) * PAGE_SIZE), descriptor);
  }
  xex.set(nextDigest, security + 0x114);

  let writeAt = basefileOffset;
  let readAt = 0;
  for (const block of blocks) {
    xex.set(image.subarray(readAt, readAt + block.dataSize), writeAt);
    writeAt += block.dataSize;
    readAt += block.dataSize + block.zeroSize;
  }

  const endOfImageInfo = security + 0x17c;
  const headerDigest = sha1(xex.subarray(endOfImageInfo, basefileOffset), xex.subarray(0, security + 8));
  xex.set(headerDigest, security + 0x164);
  return xex;
}

function importLibrariesHeader(imports: ImportRecord[]) {
  const usedLibraries = [...libraryPositions(imports).keys()];
  const names = new Writer();
  for (const library of usedLibraries) {
    names.raw(new TextEncoder().encode(IMPORT_LIBRARIES[library])).u8(0).align(4);
  }

  const tables = usedLibraries.map((library) => {
    const addresses = imports
      .filter((record) => record.library === library)
      .flatMap((record) => (record.thunk ? [record.variable, record.thunk] : [record.variable]));
    return { library, addresses };
  });

  const encoded: Uint8Array[] = [];
  let nextDigest = new Uint8Array(20);
  for (let index = tables.length - 1; index >= 0; index--) {
    const { library, addresses } = tables[index];
    const body = new Writer()
      .raw(nextDigest)
      .u32(LIBRARY_IDS[library])
      .u32(IMPORT_VERSION)
      .u32(IMPORT_VERSION_MINIMUM)
      .u8(0)
      .u8(index)
      .u16(addresses.length);
    for (const address of addresses) body.u32(address);
    const bodyBytes = body.bytes();
    encoded[index] = new Writer().u32(bodyBytes.length + 4).raw(bodyBytes).bytes();
    nextDigest = sha1(bodyBytes);
  }

  const namesBytes = names.bytes();
  const header = new Writer();
  const totalSize = 12 + namesBytes.length + encoded.reduce((total, table) => total + table.length, 0);
  header.u32(totalSize).u32(namesBytes.length).u32(tables.length).raw(namesBytes);
  for (const table of encoded) header.raw(table);
  return { importLibraries: header.bytes(), importDigest: nextDigest };
}

function zeroRunBlocks(image: Uint8Array) {
  const runBytes = 0x1000;
  const blocks: { dataSize: number; zeroSize: number }[] = [];
  for (let offset = 0; offset < image.length; offset += runBytes) {
    const isZeroPage = image.subarray(offset, offset + runBytes).every((byte) => byte === 0);
    const last = blocks.at(-1);
    if (last && isZeroPage) last.zeroSize += runBytes;
    else if (last && last.zeroSize === 0) last.dataSize += runBytes;
    else blocks.push({ dataSize: runBytes, zeroSize: 0 });
  }
  blocks[blocks.length - 1].zeroSize = 0;
  return blocks;
}

function sha1(...parts: Uint8Array[]) {
  const hash = createHash("sha1");
  for (const part of parts) hash.update(part);
  return new Uint8Array(hash.digest());
}

function alignUp(value: number, alignment: number) {
  return Math.ceil(value / alignment) * alignment;
}

class Writer {
  private chunks: number[] = [];

  u8(value: number) {
    this.chunks.push(value & 0xff);
    return this;
  }

  u16(value: number) {
    return this.u8(value >>> 8).u8(value);
  }

  u32(value: number) {
    return this.u16(value >>> 16).u16(value);
  }

  raw(bytes: Uint8Array) {
    for (const byte of bytes) this.chunks.push(byte);
    return this;
  }

  align(alignment: number) {
    while (this.chunks.length % alignment !== 0) this.chunks.push(0);
    return this;
  }

  bytes() {
    return new Uint8Array(this.chunks);
  }
}
