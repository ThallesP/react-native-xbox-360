import { createHash } from "node:crypto";

const BLOCK_SIZE = 0x1000;
const HEADER_SIZE = 0xad0e;
const FIRST_TABLE_ADDRESS = 0xb000;
const BLOCKS_PER_TABLE = 0xaa;
const BLOCKS_PER_LEVEL_ONE_TABLE = 0x70e4;
const LEVEL_ZERO_STEP = 0xab;
const ENTRY_SIZE = 0x18;
const LAST_BLOCK = 0xffffff;
const MAX_IMAGE_BYTES = 0x3d00;
const LOCALE_COUNT = 18;

export type StfsFile = { name: string; bytes: Uint8Array };

export type PackStfsOptions = {
  titleId: number;
  contentType: number;
  displayName: string;
  description: string;
  publisher: string;
  titleName: string;
  iconPng: Uint8Array;
  files: StfsFile[];
};

function sha1(bytes: Uint8Array) {
  return new Uint8Array(createHash("sha1").update(bytes).digest());
}

function backingDataBlock(block: number) {
  const withLevelZero = Math.floor((block + BLOCKS_PER_TABLE) / BLOCKS_PER_TABLE) + block;
  if (block < BLOCKS_PER_TABLE) return withLevelZero;
  return withLevelZero + Math.floor((block + BLOCKS_PER_LEVEL_ONE_TABLE) / BLOCKS_PER_LEVEL_ONE_TABLE);
}

function levelZeroTableBlock(tableIndex: number) {
  if (tableIndex === 0) return 0;
  return tableIndex * LEVEL_ZERO_STEP + 1;
}

function writeUtf16(view: DataView, at: number, text: string, maxBytes: number) {
  const units = [...text].slice(0, maxBytes / 2 - 1);
  units.forEach((character, index) => view.setUint16(at + index * 2, character.charCodeAt(0)));
}

function writeUint24(bytes: Uint8Array, at: number, value: number, isLittleEndian: boolean) {
  const ordered = [(value >> 16) & 0xff, (value >> 8) & 0xff, value & 0xff];
  bytes.set(isLittleEndian ? ordered.reverse() : ordered, at);
}

function fatTimestamp(date: Date) {
  const day = ((date.getFullYear() - 1980) << 9) | ((date.getMonth() + 1) << 5) | date.getDate();
  const time = (date.getHours() << 11) | (date.getMinutes() << 5) | (date.getSeconds() >> 1);
  return ((day << 16) | time) >>> 0;
}

function layoutFiles(files: StfsFile[]) {
  if (files.length > BLOCK_SIZE / 0x40) throw new Error("STFS: one file table block holds 64 files");
  let nextBlock = 1;
  return files.map((file) => {
    if (file.name.length > 0x28) throw new Error(`STFS: file name ${file.name} is longer than 40 characters`);
    const blockCount = Math.ceil(file.bytes.length / BLOCK_SIZE);
    const startBlock = nextBlock;
    nextBlock += blockCount;
    return { ...file, startBlock, blockCount };
  });
}

function fileTableBlock(placed: ReturnType<typeof layoutFiles>) {
  const table = new Uint8Array(BLOCK_SIZE);
  const view = new DataView(table.buffer);
  const now = fatTimestamp(new Date());
  placed.forEach((file, index) => {
    const at = index * 0x40;
    table.set(new TextEncoder().encode(file.name), at);
    table[at + 0x28] = 0x40 | file.name.length;
    writeUint24(table, at + 0x29, file.blockCount, true);
    writeUint24(table, at + 0x2c, file.blockCount, true);
    writeUint24(table, at + 0x2f, file.startBlock, true);
    view.setUint16(at + 0x32, 0xffff);
    view.setUint32(at + 0x34, file.bytes.length);
    view.setUint32(at + 0x38, now);
    view.setUint32(at + 0x3c, now);
  });
  return table;
}

function dataBlocks(placed: ReturnType<typeof layoutFiles>) {
  const blocks = [{ bytes: fileTableBlock(placed), next: LAST_BLOCK }];
  for (const file of placed) {
    for (let index = 0; index < file.blockCount; index++) {
      const bytes = new Uint8Array(BLOCK_SIZE);
      bytes.set(file.bytes.subarray(index * BLOCK_SIZE, (index + 1) * BLOCK_SIZE));
      const isLast = index === file.blockCount - 1;
      blocks.push({ bytes, next: isLast ? LAST_BLOCK : file.startBlock + index + 1 });
    }
  }
  return blocks;
}

function hashTable(entries: { hash: Uint8Array; status: number; next: number }[]) {
  const table = new Uint8Array(BLOCK_SIZE);
  entries.forEach((entry, index) => {
    table.set(entry.hash, index * ENTRY_SIZE);
    table[index * ENTRY_SIZE + 0x14] = entry.status;
    writeUint24(table, index * ENTRY_SIZE + 0x15, entry.next, false);
  });
  return table;
}

function writeHeader(package_: Uint8Array, options: PackStfsOptions, topHash: Uint8Array, blockCount: number) {
  const view = new DataView(package_.buffer);
  package_.set(new TextEncoder().encode("LIVE"), 0);
  view.setBigUint64(0x22c, 0xffffffffffffffffn);
  view.setUint32(0x340, HEADER_SIZE);
  view.setUint32(0x344, options.contentType);
  view.setUint32(0x348, 2);
  view.setBigUint64(0x34c, BigInt(package_.length - FIRST_TABLE_ADDRESS));
  view.setUint32(0x360, options.titleId);
  package_[0x366] = 1;
  package_[0x367] = 1;

  package_.set([0x24, 0x00, 0x01], 0x379);
  view.setUint16(0x37c, 1, true);
  writeUint24(package_, 0x37e, 0, true);
  package_.set(topHash, 0x381);
  view.setUint32(0x395, blockCount);
  view.setUint32(0x399, 0);

  for (let locale = 0; locale < LOCALE_COUNT; locale++) {
    writeUtf16(view, 0x411 + locale * 0x80, options.displayName, 0x80);
    writeUtf16(view, 0xd11 + locale * 0x80, options.description, 0x80);
  }
  writeUtf16(view, 0x1611, options.publisher, 0x80);
  writeUtf16(view, 0x1691, options.titleName, 0x80);

  if (options.iconPng.length > MAX_IMAGE_BYTES) throw new Error(`STFS: icon is ${options.iconPng.length} bytes, the limit is ${MAX_IMAGE_BYTES}`);
  view.setUint32(0x1712, options.iconPng.length);
  view.setUint32(0x1716, options.iconPng.length);
  package_.set(options.iconPng, 0x171a);
  package_.set(options.iconPng, 0x571a);

  package_.set(sha1(package_.subarray(0x344, FIRST_TABLE_ADDRESS)), 0x32c);
}

export function packStfs(options: PackStfsOptions) {
  const blocks = dataBlocks(layoutFiles(options.files));
  if (blocks.length > BLOCKS_PER_LEVEL_ONE_TABLE) throw new Error("STFS: packages over 118 MB need a level 2 hash table");
  const hasLevelOne = blocks.length > BLOCKS_PER_TABLE;
  const lastBackingBlock = backingDataBlock(blocks.length - 1);
  const package_ = new Uint8Array(FIRST_TABLE_ADDRESS + (lastBackingBlock + 1) * BLOCK_SIZE);

  blocks.forEach((block, index) => package_.set(block.bytes, FIRST_TABLE_ADDRESS + backingDataBlock(index) * BLOCK_SIZE));

  const tableCount = Math.ceil(blocks.length / BLOCKS_PER_TABLE);
  const levelZeroHashes = Array.from({ length: tableCount }, (_, tableIndex) => {
    const tableBlocks = blocks.slice(tableIndex * BLOCKS_PER_TABLE, (tableIndex + 1) * BLOCKS_PER_TABLE);
    const table = hashTable(tableBlocks.map((block) => ({ hash: sha1(block.bytes), status: 0x80, next: block.next })));
    package_.set(table, FIRST_TABLE_ADDRESS + levelZeroTableBlock(tableIndex) * BLOCK_SIZE);
    return sha1(table);
  });

  if (!hasLevelOne) {
    writeHeader(package_, options, levelZeroHashes[0], blocks.length);
    return package_;
  }

  const levelOne = hashTable(levelZeroHashes.map((hash) => ({ hash, status: 0, next: 0 })));
  new DataView(levelOne.buffer).setUint32(0xff0, blocks.length);
  package_.set(levelOne, FIRST_TABLE_ADDRESS + LEVEL_ZERO_STEP * BLOCK_SIZE);
  writeHeader(package_, options, sha1(levelOne), blocks.length);
  return package_;
}
