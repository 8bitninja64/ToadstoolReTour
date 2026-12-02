# Overlay modules (run-time loaded code)

Reverse-engineered 2026-12-02 from main.dol (static analysis) and a MEM1 dump; [V] = verified against
bytes/RAM, [I] = inferred. Prototype tools (scratch, not tracked): build/ovl_re/decomp.py, modinfo.py, census.py.

## File ids [V]
- Files are addressed by numeric id, not by FST lookup: `n = id >> 1`, path =
  `chr(65+n/676) / chr(65+n/26%26) / chr(65+n%26)` (8001BBF0 FileIdToPath → DVDOpen). Odd ids = compressed.
- Disc: 555 type-1 (LZ) files, 677 type-2 (LZ + relocations) modules, 10 THP movies, the rest raw.

## Compression (8000A16C LzDecode) [V]
- Header: byte 0 = type (1 = LZ, 2 = LZ + relocation table), bytes 1..3 = decompressed size (BE 24-bit).
- Flag bytes MSB first, 8 items: 0 = literal byte, 1 = match `b0 b1 [b2]`: dist = ((b0>>4)<<8)|b1,
  len = (b0&15)+1, or b2+17 when b0&15 == 0; byte-wise copy from dst-dist (overlap allowed); dist 0 = end.

## Relocations (80009FC8 ApplyRelocs) [V]
- Table at `(end of LZ stream + 7) & ~7`, 8-byte entries: w0 = type<<24 | offset (offset & 0xFFFFFC),
  w1 = value; type 0xFF ends. Value is absolute if (type & 4) or value bit 31, else S = value + base.
- Types: 0 ADDR32, 1 REL24, 2 HA16, 3 LO16, 8 EMB_SDA21 (r13 0x802DFA60 / r2 0x802DF480), 9 REL32.
- Verified: A/T/J (id 0x3EF) decompressed + relocated at 0x804725A0 equals RAM: 8296/8296 words.

## Module image [V]
+0 ctor list pointer, +4 dtor list pointer (null-terminated, run by 8002E140 RunFnList), +8.. `b` entry
stubs (+8 = main entry), code, data, zeroed bss (inside the decompressed size). DOL imports are plain
absolute relocations.

## Loading [V]
- Relocatable: request object (8000CE08 ModuleReq_Init: +4 state, +8 wanted state, +0xC heap, +0x10 base,
  +0x14 id) → loader queue → 8000CD58 ModuleReq_Process → 80028240 LoadModule(id) → 8000B214 LoadFile(id,
  &size, dest 0 = heap Alloc) → LzDecode in 8 KB DVD chunks → ApplyRelocs → ctors. 8000CF30 calls base+8.
  Unload: 8001BEC4 (dtors) + 8001A85C Free.
- Fixed (type 1, linked at 0x80400000): 8000BC14 RequestFixedLoad(id, 0x80400000, max 0x150000) →
  8001BE70 LoadModuleAt → 8001BCD0 → LoadFile(id, 0, dest). C/L/V (0xCF7, 0xE3604 bytes, gameplay; entry
  stubs 0x80400008/C/10 called directly by the DOL) and B/U/C (0x95D, 0x490D0). One resident at a time [I].
- Of 677 relocatable modules only ~20 hold real code (A/T/J, A/T/M, B/K/J, B/L/Z, C/Q/A, C/Q/B,
  D/L/U..D/M/T); the rest are asset containers whose entry returns a pointer to data (magics 0x0131A313,
  0x0131A2AB, 0x0131A2A5 checked by 80006084).
