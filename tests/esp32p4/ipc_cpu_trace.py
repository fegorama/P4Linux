#!/usr/bin/env python3
"""Capture one physical TRACE window for each selected one-byte IPC role."""

import argparse
import csv
from pathlib import Path
import re
import struct
import termios

from ipc_pipeline import checked_pipeline
from ipc_retained_trace import (
    CONTROL, STOP, FLAT_CONSUMER, FLAT_PRODUCER, check_applet_roles,
    dump_stopped, prepare,
)
from oneshot_soak import Console, serial


TARGETS = {"read": (FLAT_PRODUCER, 63, 0x41FC, 4),
           "ioctl": (FLAT_CONSUMER, 29, 0x3B92, 2)}
HEADER = struct.Struct("<16I")


def validate_capture(raw, role_csv, target, expected_phys=None):
    role, syscall, offset, width = TARGETS[target]
    if len(raw) != HEADER.size + 4096:
        raise ValueError(f"{target}: invalid TRACE dump length {len(raw)}")
    (magic, pid, primary, ecall, secondary, phys, cursor, fifo,
     interrupts, capacity, captured_syscall, *reserved) = HEADER.unpack_from(raw)
    if expected_phys is None:
        placement_ok = 0x48000000 <= phys < phys + capacity <= 0x4A000000
    else:
        placement_ok = phys == expected_phys
    if (magic != 0x43523450 or capacity != 4096 or any(reserved)
            or captured_syscall != syscall or fifo & 7 != 1 or interrupts & 3
            or not placement_ok
            or not 0 < cursor - phys < capacity or cursor % 4):
        raise ValueError(f"{target}: invalid stopped TRACE metadata")
    check_applet_roles(role_csv)
    with role_csv.open() as stream:
        next(stream)
        row = next(row for row in csv.DictReader(stream)
                   if int(row["event_id"], 16) == role)
    start, end = int(row["pc"], 16), int(row["arg1"], 16)
    if (int(row["arg0"], 16) != pid or primary != start + offset
            or ecall != primary + width or ecall + 4 > end):
        raise ValueError(f"{target}: TRACE address or PID disagrees with the BFLT record")
    return dict(cpu=0, pid=pid, primary=primary, ecall=ecall, secondary=secondary,
                text=start, text_end=end, start=phys, cursor=cursor, fifo=fifo,
                interrupts=interrupts, capacity=capacity, head_offset=cursor - phys)


def capture(console, output, decoder, targets=TARGETS, expected_phys=None):
    console.send("")
    console.prompt(40)
    prepare(console)
    failures = []
    for target in targets:
        case = output / target
        case.mkdir()
        data = checked_pipeline(
            console,
            f"printf '{target}\\n' >{CONTROL} && "
            "printf 'P4%s\\n' TRACEARM && "
            "/usr/bin/head -c 1 /dev/zero | /usr/bin/wc -c; "
            f"pipe_rc=$?; {STOP} && test \"$pipe_rc\" = 0",
            target.upper(),
            timeout=40,
        )
        if not re.search(rb"^P4TRACEARM\r?$", data, re.M) or not re.search(rb"^1\r?$", data, re.M):
            raise RuntimeError(f"{target}: arm marker or one-byte pipeline output missing")
        try:
            dump_stopped(console, case, decoder, "roles", require_arm=False)
        except RuntimeError as error:
            failures.append(str(error))
            console.record("Flight Recorder validation failed", target=target, reason=str(error))
        data = console.command("/bin/busybox xxd -p /proc/p4_cpu_trace", "CPU")
        words = re.findall(rb"^[0-9a-f]{2,}\r?$", data, re.M)
        raw = bytes.fromhex(b"".join(word.rstrip() for word in words).decode("ascii"))
        (case / "cpu-trace.bin").write_bytes(raw)
        try:
            validate_capture(raw, case / "roles.csv", target, expected_phys)
        except (RuntimeError, ValueError) as error:
            failures.append(str(error))
            console.record("TRACE capture failed", target=target, reason=str(error))
    if failures:
        raise RuntimeError("\n".join(failures))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path)
    parser.add_argument("--port", default="/dev/ttyACM0")
    parser.add_argument("--decoder", type=Path, default=Path("build/p4fr-decode"))
    args = parser.parse_args()
    args.out.mkdir(parents=True)
    port = serial.Serial(baudrate=115200, timeout=0.15, exclusive=True)
    port.port, port.dtr, port.rts = args.port, False, False
    with (port, (args.out / "serial.log").open("xb") as log,
          (args.out / "events.jsonl").open("x") as events):
        attrs = termios.tcgetattr(port.fileno())
        attrs[2] &= ~termios.HUPCL
        termios.tcsetattr(port.fileno(), termios.TCSANOW, attrs)
        capture(Console(port, log, events), args.out, args.decoder)


if __name__ == "__main__":
    main()
