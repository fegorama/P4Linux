#!/usr/bin/env python3
"""Verify linked LP capture state and the reserved recorder in a Linux loader."""

import argparse
from pathlib import Path

from check_layout import (
    LP_RESERVE, LP_ROM_STACK, RECORDER_END, RECORDER_START,
    check_lp_binary, elf_loads, symbols,
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("hp_elf", type=Path)
    parser.add_argument("lp_elf", type=Path)
    parser.add_argument("--nm", default="riscv32-esp-elf-nm")
    args = parser.parse_args()

    _, hp_loads, hp_sections = elf_loads(args.hp_elf, (0, 2))
    lp_entry, _, lp_sections = elf_loads(args.lp_elf, (0,))
    hp = symbols(args.nm, args.hp_elf)
    lp = symbols(args.nm, args.lp_elf)
    base = hp["_rtc_ulp_memory_start"]
    limit = base + LP_RESERVE
    if not hp["_rtc_reserved_start"] <= RECORDER_START < RECORDER_END <= base:
        raise ValueError("Flight Recorder is outside the reserved low LP RAM")
    if limit > LP_ROM_STACK or lp_entry != base + 0x80:
        raise ValueError("LP reservation or entry conflicts with the LP ROM stack")
    check_lp_binary(args.lp_elf.with_suffix(".bin"), lp_sections, base, limit)

    stack_top = lp["__stack_top"]
    stack_bottom = max(address + size for address, size, _ in lp_sections if address < stack_top)
    if stack_top & 15 or not stack_bottom < stack_top <= limit:
        raise ValueError("Invalid aligned LP stack bounds")
    state = lp["ipc_lp_state"]
    end = state + 28 + 64 * 28
    if (state & 3 or state != hp["ulp_ipc_lp_state"] or end > stack_bottom or
            not any(start <= state < end <= start + size and data is None
                    for start, size, data in lp_sections)):
        raise ValueError("Invalid RV32 observer state allocation")
    for start, _, size, _, _ in hp_loads:
        if size and start < limit and start + size > RECORDER_START:
            raise ValueError(f"HP image data overlaps retained recorder or LP program at 0x{start:08x}")
    for start, size, data in hp_sections:
        # The SDK puts custom retained storage inside this NOLOAD envelope.
        if (data is None and start == hp["_rtc_reserved_start"] and
                start + size == hp["_rtc_reserved_end"] <= base):
            continue
        if start < limit and start + size > RECORDER_START:
            raise ValueError(f"HP allocation overlaps the recorder or LP program at 0x{start:08x}")

    print(f"Verified both RV32 images. LP entry 0x{lp_entry:08x}")
    print(f"LP reserve [0x{base:08x}, 0x{limit:08x})")
    print(f"Flight Recorder [0x{RECORDER_START:08x}, 0x{RECORDER_END:08x})")
    print(f"LP state [0x{state:08x}, 0x{end:08x}), stack top 0x{stack_top:08x}")


if __name__ == "__main__":
    main()
