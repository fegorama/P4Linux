#!/usr/bin/env python3
"""Qualify LP observation over UART before exercising the 64 KiB IPC stall."""

import argparse
import csv
import json
from pathlib import Path
import re
import struct
import termios

from esptool.reset import HardReset
from ipc_retained_trace import CONTROL, check_pipe_bytes, prepare, recover, reset_pc
from oneshot_soak import Console, serial

READY = 0x50344C50
FIELDS = ("sequence", "cycle", "pc", "sp", "exception_pc", "pc_after", "commit")
HEADER = re.compile(
    rb"^\[P4LP\] BEGIN generation=(\d+) arm=([0-9a-f]{8}) ready=([0-9a-f]{8}) "
    rb"boundary=([0-9a-f]{8}) fault=([0-9a-f]{8}) value=([0-9a-f]{8})\r?$", re.M)
SAMPLE = re.compile(rb"^\[P4LP\]" + rb" ([0-9a-f]{8})" * len(FIELDS) + rb"\r?$", re.M)


def samples_from_recovery(case, generation):
    log = (case / "rwdt.log").read_bytes()
    headers = list(HEADER.finditer(log))
    if len(headers) != 1 or len(re.findall(rb"^\[P4LP\] END\r?$", log, re.M)) != 1:
        raise ValueError("Missing or repeated LP recovery frame")
    header = headers[0]
    arm, ready, boundary, fault, value = (int(word, 16) for word in header.groups()[1:])
    record = (case / "rwdt.bin").read_bytes()
    arm_seq, _, _, arm_event, _, _, _, expected_arm = struct.unpack_from("<8I", record, 128)
    if (int(header[1]) != generation or ready != READY or boundary != 9 or fault or value or not arm
            or arm != expected_arm or arm_seq != 1 or arm_event != 0x700):
        raise ValueError("LP status or arm identity does not match the retained recorder")

    samples = sorted(tuple(int(word, 16) for word in row.groups())
                     for row in SAMPLE.finditer(log, header.end()))
    if len(samples) not in (63, 64):
        raise ValueError(f"Expected a full LP ring with at most one interrupted write: {len(samples)}")
    if not 1 <= samples[0][0] <= samples[-1][0] < 4096:
        raise ValueError("LP did not sample within the active sequence range")
    previous_seq, previous_cycle = samples[0][:2]
    for row in samples:
        seq, cycle, pc, sp, exception, pc_after, commit = row
        expected = READY ^ generation ^ arm ^ seq ^ cycle ^ pc ^ sp ^ exception ^ pc_after
        if commit != (expected or 1) or not pc or not sp or not pc_after:
            raise ValueError(f"Invalid LP sample {seq}")
        elapsed = (cycle - previous_cycle) & 0xFFFFFFFF
        if seq != samples[0][0] and (seq != previous_seq + 1 or not 0 < elapsed < 0x80000000):
            raise ValueError(f"LP sequence or cycle discontinuity at {seq}")
        previous_seq, previous_cycle = seq, cycle
    with (case / "lp-samples.csv").open("x", newline="") as stream:
        writer = csv.writer(stream)
        writer.writerow(FIELDS)
        writer.writerows((row[0], row[1], *(f"0x{value:08x}" for value in row[2:]))
                         for row in samples)
    return samples


def capture(console, case, decoder, size, kernel_start, kernel_end):
    console.port.reset_input_buffer()
    HardReset(console.port).reset()
    console.wait(rb"^rst:0x1 .*\r?\n", 10)
    console.wait(rb"^\[P4LP\] READY .+\r?\n", 10)
    console.prompt(40)
    prepare(console)
    console.send(f"set -o pipefail; printf 'snap\\n' >{CONTROL} && "
                 f"printf 'P4%s\\n' LPARM && /usr/bin/head -c {size} /dev/zero | "
                 "/usr/bin/wc -c; rc=$?; printf 'P4%s %s\\n' LPDONE \"$rc\"")
    data, reset = console.wait(rb"^rst:(0x[0-9a-f]+)", 50)
    if reset[1] != b"0x9" or not re.search(rb"^P4LPARM\r?$", data, re.M):
        raise ValueError("Expected the pipeline arm marker and diagnostic RWDT")
    done = re.search(rb"^P4LPDONE (\d+)\r?$", data, re.M)
    completed = bool(done and done[1] == b"0" and re.search(
        rb"^" + str(size).encode() + rb"\r?$", data, re.M))
    console.pending = data + console.pending
    generation = recover(console, case, decoder, "rwdt")
    saved_pc = reset_pc(case / "rwdt.log")
    samples = samples_from_recovery(case, generation)
    console.prompt(40)
    if done and not completed:
        raise ValueError(f"IPC {size}-byte pipeline returned an unexpected result")
    positive = sum(kernel_start <= row[2] == row[5] < kernel_end for row in samples)
    if size == 1 and (not completed or not positive):
        raise ValueError("Expected a complete one-byte transfer and a stable kernel PC sample")
    if size == 1:
        with (case / "rwdt.csv").open() as stream:
            next(stream)
            rows = list(csv.DictReader(stream))
        for event in (0x703, 0x705):
            values = [int(row["arg1"], 16) for row in rows
                      if int(row["event_id"], 16) == event]
            if sum(value for value in values if value < 0x80000000) != 1:
                raise ValueError("Recorder did not confirm both sides of the one-byte transfer")
    elif completed:
        check_pipe_bytes(case / "rwdt.csv")
    outcome = {
        "size": size,
        "ipc": "completed" if completed else "stalled",
        "generation": generation,
        "rom_pc": hex(saved_pc),
        "sample_count": len(samples),
        "sequence_range": [samples[0][0], samples[-1][0]],
        "stable_kernel_samples": positive,
        "last_pc": hex(samples[-1][2]),
        "last_sp": hex(samples[-1][3]),
        "matching_rom_pc_samples": sum(row[2] == row[5] == saved_pc for row in samples),
    }
    (case / "analysis.json").write_text(json.dumps(outcome, indent=2) + "\n")
    print(case.name, outcome, flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path)
    parser.add_argument("--decoder", type=Path, required=True)
    parser.add_argument("--kernel-text", nargs=2, type=lambda s: int(s, 0), required=True)
    parser.add_argument("--port", default="/dev/ttyACM0")
    args = parser.parse_args()
    args.out.mkdir()
    port = serial.Serial(baudrate=115200, timeout=0.15, exclusive=True)
    port.port, port.dtr, port.rts = args.port, False, False
    with port:
        attrs = termios.tcgetattr(port.fileno())
        attrs[2] &= ~termios.HUPCL
        termios.tcsetattr(port.fileno(), termios.TCSANOW, attrs)
        for index, size in enumerate((1, 65536, 65536, 65536)):
            case = args.out / f"{index:02d}-lp-{size}"
            case.mkdir()
            with (case / "serial.log").open("xb") as log, (case / "events.jsonl").open("x") as events:
                capture(Console(port, log, events), case, args.decoder, size, *args.kernel_text)


if __name__ == "__main__":
    main()
