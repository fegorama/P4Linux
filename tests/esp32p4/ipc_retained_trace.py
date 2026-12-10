#!/usr/bin/env python3
"""Check a previously installed native IPC recorder profile over one UART session."""

import argparse
import csv
import io
from pathlib import Path
import re
import subprocess
import sys
import termios

from ipc_pipeline import checked_pipeline
from oneshot_soak import Console, serial

CONTROL = "/proc/p4_ipc_trace"
ARM = f"printf 'arm\\n' >{CONTROL}"
STOP = f"printf 'stop\\n' >{CONTROL}"


def prepare(console):
    checked_pipeline(
        console,
        f"test -r {CONTROL} && "
        "printf 'N\\n' >/sys/module/printk/parameters/ignore_loglevel && "
        "printf '4\\n' >/proc/sys/kernel/printk",
        "QUIET",
    )
    checked_pipeline(
        console, f"/bin/busybox head -c 4 {CONTROL} >/dev/null", "LPREAD"
    )


def inspect(decoder, dump, output, required):
    result = subprocess.run([decoder, dump], check=True, capture_output=True, text=True)
    with output.open("x") as stream:
        stream.write(result.stdout)
    summary, _, rows = result.stdout.partition("\n")
    generation = re.search(r"generation=(\d+)", summary)
    events = {int(row["event_id"], 16) for row in csv.DictReader(io.StringIO(rows))}
    if not generation or not events or not required <= events:
        raise RuntimeError(f"Missing retained events {required - events}")
    return int(generation[1])


def success(console, out, decoder):
    console.send(
        f"set -o pipefail; {ARM} && printf 'P4%s\\n' CONTROLARM && "
        "/bin/busybox head -c 1 /dev/zero | /bin/busybox wc -c; "
        f"pipe_rc=$?; {STOP} && printf 'P4%s %s\\n' CONTROL \"$pipe_rc\""
    )
    data, terminal = console.wait(
        rb"^P4CONTROL ([0-9]+)\r?\n|^rst:0x[0-9a-fA-F]+", 45
    )
    if terminal[1] is None:
        console.pending = data + console.pending
        recover(console, out, decoder, "control-timeout")
        raise RuntimeError("The one-byte control reached the RWDT deadline")
    if terminal[1] != b"0" or not re.search(rb"^1\r?$", data, re.M):
        raise RuntimeError("One-byte pipe control failed")
    console.prompt()

    data = checked_pipeline(console, f"/bin/busybox xxd -p {CONTROL}", "DUMP")
    words = re.findall(rb"^[0-9a-f]{2,}\r?$", data, re.M)
    raw = bytes.fromhex(b"".join(word.rstrip() for word in words).decode("ascii"))
    dump = out / "success.bin"
    with dump.open("xb") as stream:
        stream.write(raw)
    return inspect(decoder, dump, out / "success.csv", {0x700, 0x701, 0x702, 0x704})


def recover(console, out, decoder, label):
    data, _ = console.wait(rb"^\[P4IPC\] END\r?\n", 50)
    capture = out / f"{label}.log"
    with capture.open("xb") as stream:
        stream.write(data)
    resets = re.findall(rb"^rst:0x([0-9a-fA-F]+)", data, re.M)
    if resets != [b"9"] or not re.search(rb"^\[P4IPC\] Reset reason=9 ", data, re.M):
        raise RuntimeError(f"Expected one RWDT reset, observed {resets!r}")
    dump = out / f"{label}.bin"
    extractor = Path(__file__).resolve().parents[2] / "scripts/p4fr-extract.py"
    subprocess.run([sys.executable, extractor, capture, dump], check=True)
    # A busy ring can overwrite ARM. Recovery must still identify its generation.
    return inspect(decoder, dump, out / f"{label}.csv", {0x700} if label == "expiry" else set())


def run(console, out, decoder):
    console.send("")
    console.prompt(40)
    prepare(console)
    generation = success(console, out, decoder)

    console.send(f"{ARM} && printf 'P4%s\\n' ARMED")
    data, terminal = console.wait(rb"^P4ARMED\r?\n|^rst:0x[0-9a-fA-F]+", 45)
    if terminal[0].startswith(b"rst:"):
        console.pending = data + console.pending
    recovered = recover(console, out, decoder, "expiry")
    if recovered != generation + 1:
        raise RuntimeError("Expiry capture is from a different generation")

    console.prompt(40)
    prepare(console)
    targets = (
        "/bin/busybox head -c 65536 /dev/zero | /bin/busybox wc -c",
        "/bin/busybox dmesg | /bin/busybox tail -n 40 >/dev/null",
    )
    for attempt, workload in enumerate(targets * 3, 1):
        console.send(
            f"{ARM} && printf 'P4%s\\n' STALLSTART && {workload}; "
            f"pipe_rc=$?; {STOP} && printf 'P4%s %s\\n' STALLEND \"$pipe_rc\""
        )
        data, terminal = console.wait(
            rb"^P4STALLEND ([0-9]+)\r?\n|^rst:0x[0-9a-fA-F]+", 45
        )
        if terminal[1] is not None:
            if terminal[1] != b"0":
                raise RuntimeError(f"Pipeline returned error {terminal[1]!r}")
            console.record("pipeline returned", attempt=attempt, command=workload)
            console.prompt()
            continue
        console.pending = data + console.pending
        observed = recover(console, out, decoder, "stall")
        if not re.search(rb"^P4STALLSTART\r?$", data, re.M):
            raise RuntimeError("The watchdog reset preceded the workload marker")
        if observed != recovered + attempt:
            raise RuntimeError("Stall capture is from a different generation")
        console.record("PASS", generation=observed, command=workload)
        return
    raise RuntimeError("Both IPC workloads completed on the diagnostic image")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path)
    parser.add_argument("--port", default="/dev/ttyACM0")
    parser.add_argument("--decoder", type=Path, default=Path("build/p4fr-decode"))
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    port = serial.Serial(baudrate=115200, timeout=0.15, exclusive=True)
    port.port, port.dtr, port.rts = args.port, False, False
    with (args.out / "serial.log").open("xb") as log, (args.out / "events.jsonl").open("x") as events:
        with port:
            attrs = termios.tcgetattr(port.fileno())
            attrs[2] &= ~termios.HUPCL
            termios.tcsetattr(port.fileno(), termios.TCSANOW, attrs)
            run(Console(port, log, events), args.out, args.decoder)


if __name__ == "__main__":
    main()
