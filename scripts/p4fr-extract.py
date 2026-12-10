#!/usr/bin/env python3
"""Extract the latest complete P4IPC serial frame as Flight Recorder v1 bytes."""

import argparse
from pathlib import Path
import re
import struct

START = "[P4IPC] BEGIN 8192"
END = "[P4IPC] END"
LINE = re.compile(r"\[P4IPC\] ([0-9a-f]{4})((?: [0-9a-f]{8}){4})")


def extract(lines):
    last = None
    data = None
    for line in lines:
        line = line.rstrip("\r\n")
        if line == START:
            data = bytearray()
        elif data is not None and line == END:
            if len(data) == 8192:
                last = bytes(data)
            data = None
        elif data is not None:
            match = LINE.fullmatch(line)
            if not match or int(match[1], 16) != len(data) or len(data) >= 8192:
                data = None
                continue
            data.extend(struct.pack("<4I", *(int(word, 16) for word in match[2].split())))
    if last is None:
        raise ValueError("No complete P4IPC frame with consecutive offsets")
    return last


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("serial_log", type=Path)
    parser.add_argument("dump", type=Path)
    args = parser.parse_args()
    with args.serial_log.open(encoding="ascii", errors="replace") as serial:
        try:
            data = extract(serial)
        except ValueError as error:
            parser.error(str(error))
    with args.dump.open("xb") as dump:
        dump.write(data)


if __name__ == "__main__":
    main()
