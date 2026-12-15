"""Verify LP observer placement and HP load segments before flashing."""

import argparse
from pathlib import Path
import struct
import subprocess

RECORDER_START = 0x50108080
RECORDER_END = RECORDER_START + 8192
LP_ROM_STACK = 0x5010FA80
LP_RESERVE = 4096
HP_SRAM_START = 0x4FF00000
HP_SRAM_END = 0x4FFC0000


def elf_loads(path, float_flags):
    elf = path.read_bytes()
    ident, _, machine, _, entry, phoff, shoff, flags, _, phentsz, phnum, shentsz, shnum, _ = struct.unpack_from(
        "<16sHHIIIIIHHHHHH", elf)
    if ident[:7] != b"\x7fELF\x01\x01\x01" or machine != 243 or (flags & 6) not in float_flags:
        raise ValueError(f"{path}: unexpected RV32 ELF or floating-point ABI")
    loads = []
    for index in range(phnum):
        kind, _, start, phys, filesz, memsz, perms, _ = struct.unpack_from(
            "<8I", elf, phoff + index * phentsz)
        if kind == 1 and memsz:
            loads.append((start, phys, filesz, memsz, perms))
    if not any(start <= entry < start + filesz and perms & 1
               for start, _, filesz, _, perms in loads):
        raise ValueError(f"{path}: entry is outside executable load segments")
    sections = []
    for index in range(shnum):
        _, kind, flags, addr, offset, size, *_ = struct.unpack_from(
            "<10I", elf, shoff + index * shentsz)
        if flags & 2 and size:
            sections.append((addr, size, None if kind == 8 else elf[offset:offset + size]))
    return entry, loads, sections


def check_lp_binary(path, sections, base, limit):
    # ESP-IDF copies objcopy's binary, which starts at the first allocated
    # section. The ELF program headers can include page-aligned file headers.
    end = max(address + size for address, size, data in sections if data is not None)
    image = bytearray(end - base)
    for address, size, data in sections:
        if not base <= address < address + size <= limit:
            raise ValueError(f"LP section outside reservation at 0x{address:08x}")
        if data is not None:
            image[address - base:address + size - base] = data
    if path.read_bytes() != image:
        raise ValueError("LP binary differs from the verified allocated ELF sections")


def symbols(nm, path):
    result = {}
    for line in subprocess.check_output([nm, "--defined-only", path], text=True).splitlines():
        fields = line.split()
        if len(fields) == 3:
            result[fields[2]] = int(fields[0], 16)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("hp_elf", type=Path)
    parser.add_argument("lp_elf", type=Path)
    parser.add_argument("--nm", default="riscv32-esp-elf-nm")
    args = parser.parse_args()

    _, hp_loads, _ = elf_loads(args.hp_elf, (0, 2))
    lp_entry, _, lp_sections = elf_loads(args.lp_elf, (0,))
    hp = symbols(args.nm, args.hp_elf)
    lp = symbols(args.nm, args.lp_elf)
    base = hp["_rtc_ulp_memory_start"]
    limit = base + LP_RESERVE
    if not RECORDER_END <= base < limit <= LP_ROM_STACK or lp_entry != base + 0x80:
        raise ValueError("LP image reservation or entry conflicts with the recorder or LP ROM stack")
    check_lp_binary(args.lp_elf.with_suffix(".bin"), lp_sections, base, limit)
    stack_top = lp["__stack_top"]
    stack_bottom = max(address + size for address, size, _ in lp_sections if address < stack_top)
    if stack_top & 15 or not stack_bottom < stack_top <= limit:
        raise ValueError("Invalid aligned LP stack bounds")
    for start, _, size, _, _ in hp_loads:
        if size and start < limit and start + size > RECORDER_START:
            raise ValueError(f"HP image data overlaps retained recorder or LP program at 0x{start:08x}")
    for field in ("phase", "request", "park_start", "park_end", "recorder_hash",
                  "sample_pc", "sample_sp", "sample_exception_pc", "sample_check",
                  "fault_cause", "fault_value"):
        address = lp[field]
        if address != hp[f"ulp_{field}"] or address & 3 or not base <= address <= limit - 4:
            raise ValueError(f"Invalid RV32 shared word {field}")
    park_start, park_end = hp["p4_lp_park_start"], hp["p4_lp_park_end"]
    if not HP_SRAM_START <= park_start < park_end <= HP_SRAM_END or not any(
        start <= park_start < park_end <= start + size and perms & 1
        for start, _, size, _, perms in hp_loads
    ):
        raise ValueError("CPU0 busy loop must reside in an executable internal SRAM segment")
    print(f"Verified both RV32 images. LP entry 0x{lp_entry:08x}")
    print(f"LP reserve [0x{base:08x}, 0x{limit:08x})")
    print(f"Flight Recorder [0x{RECORDER_START:08x}, 0x{RECORDER_END:08x})")
    print(f"CPU0 park [0x{park_start:08x}, 0x{park_end:08x})")


if __name__ == "__main__":
    main()
