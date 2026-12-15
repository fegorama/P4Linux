#!/usr/bin/env python3
"""Extract a stopped CPU0 TRACE buffer and its metadata from loader UART."""

import argparse
import json
from pathlib import Path
import re


HEADER = re.compile(
    r"\[P4TRACE\] cpu=0 start=([0-9a-f]{8}) capacity=(4096) "
    r"cursor=([0-9a-f]{8}) fifo=([0-9a-f]{8}) intr=([0-9a-f]{8})"
)
DATA = re.compile(r"\[P4TRACE\] ([0-9a-f]{4}) ([0-9a-f]{64})")


def extract(lines):
    metadata = None
    data = None
    for raw in lines:
        line = raw.rstrip("\r\n")
        if line.startswith("[P4TRACE] cpu="):
            match = HEADER.fullmatch(line)
            if metadata is not None or not match:
                raise ValueError("Expected one CPU0 TRACE header")
            start, capacity, cursor, fifo, interrupts = match.groups()
            start, cursor = int(start, 16), int(cursor, 16)
            capacity = int(capacity)
            head = cursor - start
            fifo, interrupts = int(fifo, 16), int(interrupts, 16)
            if not (0 < head < capacity) or head % 4 or fifo & 7 != 1 or interrupts & 3:
                raise ValueError("TRACE cursor, FIFO or interrupt status is invalid")
            metadata = dict(cpu=0, start=start, capacity=capacity, cursor=cursor,
                            head_offset=head, fifo=fifo, interrupts=interrupts)
        elif line == "[P4TRACE] BEGIN":
            if metadata is None or data is not None:
                raise ValueError("TRACE begin without a unique accepted header")
            data = bytearray()
        elif line == "[P4TRACE] END":
            if data is None or len(data) != metadata["capacity"]:
                raise ValueError("Incomplete TRACE frame")
            if not any(data[:metadata["head_offset"]]) or any(data[metadata["head_offset"]:]):
                raise ValueError("TRACE payload is empty or extends past the write cursor")
            return metadata, bytes(data)
        elif data is not None:
            match = DATA.fullmatch(line)
            if not match or int(match[1], 16) != len(data) or len(data) >= metadata["capacity"]:
                raise ValueError("Invalid TRACE record or discontinuous byte offset")
            data.extend(bytes.fromhex(match[2]))
    raise ValueError("No complete TRACE frame")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("serial_log", type=Path)
    parser.add_argument("dump", type=Path)
    args = parser.parse_args()
    with args.serial_log.open(encoding="ascii", errors="replace") as serial:
        try:
            metadata, data = extract(serial)
        except ValueError as error:
            parser.error(str(error))
    with args.dump.open("xb") as dump:
        dump.write(data)
    print(json.dumps(metadata, sort_keys=True))


if __name__ == "__main__":
    main()
