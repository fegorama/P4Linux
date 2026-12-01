#!/usr/bin/env python3

import argparse
import struct
import zlib
from pathlib import Path

MAGIC = b"P4IM"
VERSION = 1
HEADER_SIZE = 64

IMAGE_TYPES = {
    "kernel": (1, 0x48000000, 0x00400000),
    "initramfs": (2, 0x48400000, 0x00400000),
    "dtb": (3, 0x48800000, 0x00010000),
}

HEADER_FORMAT = "<4s15I"


def create_image(image_type, source, destination):

    type_id, load_address, capacity = IMAGE_TYPES[image_type]

    payload = Path(source).read_bytes()

    if not payload:
        raise ValueError("Empty payload")

    if len(payload) + HEADER_SIZE > capacity:
        raise ValueError("Image exceeds partition capacity")

    payload_crc = zlib.crc32(payload) & 0xFFFFFFFF

    fields = [
        MAGIC,
        VERSION,
        type_id,
        HEADER_SIZE,
        len(payload),
        load_address,
        payload_crc,
        0,  # Header CRC32
        0,  # Flags
        *([0] * 7),
    ]

    header = struct.pack(HEADER_FORMAT, *fields)

    assert len(header) == HEADER_SIZE

    header_crc = zlib.crc32(header) & 0xFFFFFFFF

    fields[7] = header_crc

    header = struct.pack(HEADER_FORMAT, *fields)

    output = Path(destination)
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_bytes(header + payload)

    print(f"Image type    : {image_type}")
    print(f"Payload size  : {len(payload)} bytes")
    print(f"Load address  : 0x{load_address:08X}")
    print(f"Payload CRC32 : 0x{payload_crc:08X}")
    print(f"Header CRC32  : 0x{header_crc:08X}")
    print(f"Total size    : {len(payload) + HEADER_SIZE} bytes")
    print(f"Output        : {output}")


def main():

    parser = argparse.ArgumentParser(
        description="P4Linux image packaging tool"
    )

    parser.add_argument(
        "--type",
        required=True,
        choices=IMAGE_TYPES.keys()
    )

    parser.add_argument("--input", required=True)
    parser.add_argument("--output", required=True)

    args = parser.parse_args()

    create_image(
        args.type,
        args.input,
        args.output
    )


if __name__ == "__main__":
    main()

