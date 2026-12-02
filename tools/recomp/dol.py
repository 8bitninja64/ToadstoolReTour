"""DOL executable loader."""
import os
import struct


class Dol:
    def __init__(self, path, code_ranges=None):
        d = open(path, 'rb').read()
        offs = struct.unpack('>18I', d[0:0x48])
        addrs = struct.unpack('>18I', d[0x48:0x90])
        sizes = struct.unpack('>18I', d[0x90:0xD8])
        self.bss_addr, self.bss_size, self.entry = struct.unpack('>3I', d[0xD8:0xE4])
        self.sections = []  # (name, addr, bytes, is_text)
        for i in range(18):
            if sizes[i]:
                text = i < 7
                name = f'.text{i}' if text else f'.data{i - 7}'
                self.sections.append((name, addrs[i], d[offs[i]:offs[i] + sizes[i]], text))
        self._apply_code_ranges(code_ranges)

    def _apply_code_ranges(self, path):
        """Split text sections that also hold data. Mario Golf's linker put .ctors, .rodata, .data and
        .bss into the single text section after the code; config/code_ranges.txt lists the real code
        ranges (from __init_data's _rom_copy_info table) and the rest of each text section becomes data."""
        if path is None:
            path = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'config', 'code_ranges.txt')
        if not os.path.exists(path):
            return
        ranges = []
        for line in open(path):
            line = line.split('#')[0].split()
            if len(line) >= 2:
                ranges.append((int(line[0], 16), int(line[1], 16)))
        if not ranges:
            return
        out = []
        for name, addr, data, text in self.sections:
            if not text:
                out.append((name, addr, data, text))
                continue
            end = addr + len(data)
            cuts = sorted({addr, end} | {x for r in ranges for x in r if addr < x < end})
            for k, (a, b) in enumerate(zip(cuts, cuts[1:])):
                code = any(lo <= a and b <= hi for lo, hi in ranges)
                out.append((f'{name}.{k}' if len(cuts) > 2 else name, a, data[a - addr:b - addr], code))
        self.sections = out

    def text_sections(self):
        return [s for s in self.sections if s[3]]

    def data_sections(self):
        return [s for s in self.sections if not s[3]]

    def section_of(self, addr):
        for s in self.sections:
            if s[1] <= addr < s[1] + len(s[2]):
                return s
        return None

    def is_text(self, addr):
        s = self.section_of(addr)
        return s is not None and s[3]

    def read32(self, addr):
        s = self.section_of(addr)
        if s is None:
            return None
        o = addr - s[1]
        if o + 4 > len(s[2]):
            return None
        return struct.unpack_from('>I', s[2], o)[0]
