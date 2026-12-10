export type ElfSection = {
  name: string;
  type: number;
  flags: number;
  address: number;
  offset: number;
  size: number;
};

export type ElfSymbol = {
  name: string;
  value: number;
};

export type Elf = {
  entry: number;
  sections: ElfSection[];
  symbols: ElfSymbol[];
  bytes: Uint8Array;
};

export const SHF_WRITE = 0x1;
export const SHF_ALLOC = 0x2;
export const SHF_EXECINSTR = 0x4;
export const SHT_NOBITS = 8;
const SHT_SYMTAB = 2;

export function readElf(bytes: Uint8Array): Elf {
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const isElf32BigEndian = view.getUint32(0) === 0x7f454c46 && bytes[4] === 1 && bytes[5] === 2;
  if (!isElf32BigEndian) throw new Error("expected a 32-bit big-endian ELF");

  const entry = view.getUint32(24);
  const sectionTableOffset = view.getUint32(32);
  const sectionEntrySize = view.getUint16(46);
  const sectionCount = view.getUint16(48);
  const sectionNamesIndex = view.getUint16(50);

  const headers = Array.from({ length: sectionCount }, (_, index) => {
    const at = sectionTableOffset + index * sectionEntrySize;
    return {
      nameOffset: view.getUint32(at),
      type: view.getUint32(at + 4),
      flags: view.getUint32(at + 8),
      address: view.getUint32(at + 12),
      offset: view.getUint32(at + 16),
      size: view.getUint32(at + 20),
      link: view.getUint32(at + 24),
      entrySize: view.getUint32(at + 36),
    };
  });

  const readString = (tableOffset: number, at: number) => {
    let end = tableOffset + at;
    while (bytes[end] !== 0) end++;
    return new TextDecoder().decode(bytes.subarray(tableOffset + at, end));
  };

  const namesOffset = headers[sectionNamesIndex].offset;
  const sections = headers.map((header) => ({
    name: readString(namesOffset, header.nameOffset),
    type: header.type,
    flags: header.flags,
    address: header.address,
    offset: header.offset,
    size: header.size,
  }));

  const symbolTable = headers.find((header) => header.type === SHT_SYMTAB);
  const symbols: ElfSymbol[] = [];
  if (symbolTable) {
    const stringsOffset = headers[symbolTable.link].offset;
    for (let at = symbolTable.offset; at < symbolTable.offset + symbolTable.size; at += symbolTable.entrySize) {
      symbols.push({ name: readString(stringsOffset, view.getUint32(at)), value: view.getUint32(at + 4) });
    }
  }

  return { entry, sections, symbols, bytes };
}
