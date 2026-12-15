#!/usr/bin/env python3
"""Check a previously installed native IPC recorder profile over one UART session."""

import argparse
import csv
import io
from pathlib import Path
import re
import struct
import subprocess
import sys
import termios

from ipc_pipeline import checked_pipeline
from oneshot_soak import Console, serial

CONTROL = "/proc/p4_ipc_trace"
ARM = f"printf 'arm\\n' >{CONTROL}"
STOP = f"printf 'stop\\n' >{CONTROL}"
FLAT_TEXT = 0x70E
FLAT_USER_RETURN = 0x70F
SR_MPP = 0x1800
PRESTACK_OFFSET = 32  # Flight Recorder v1 header reserved[0]
READ_SYSCALL = 63
PRESTACK_SEEN = 0x713
READ_VECTOR = 0x712
ENTRY_CAUSE = 0x714
ENTRY_SYSCALL = 0x715
FLAT_PRODUCER = 0x716
FLAT_CONSUMER = 0x717
CLIC_CAUSE_MASK = 0x80000FFF
USER_ECALL_CAUSE = 8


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


def dump_stopped(console, out, decoder, label, pipe=True, require_arm=True):
    data = checked_pipeline(console, f"/bin/busybox xxd -p {CONTROL}", "DUMP")
    words = re.findall(rb"^[0-9a-f]{2,}\r?$", data, re.M)
    raw = bytes.fromhex(b"".join(word.rstrip() for word in words).decode("ascii"))
    dump = out / f"{label}.bin"
    with dump.open("xb") as stream:
        stream.write(raw)
    required = {0x701}
    if require_arm:
        required.add(0x700)
    if pipe:
        required.update((0x702, 0x704))
    return inspect(decoder, dump, out / f"{label}.csv", required)


def check_consumer(trace, control):
    with trace.open(newline="") as stream:
        next(stream)  # Recorder summary
        rows = [
            {name: int(value, 16) for name, value in row.items()
             if name in ("event_id", "pc", "arg0", "arg1")}
            for row in csv.DictReader(stream)
        ]
    writers = {row["arg0"] for row in rows if row["event_id"] == 0x704}
    readers = {row["arg0"] for row in rows if row["event_id"] == 0x702}
    executions = [row for row in rows if row["event_id"] == FLAT_TEXT]
    consumer = [row for row in executions if row["arg0"] not in writers]
    if len(writers) != 1 or len(executions) != 2 or len(consumer) != 1:
        raise RuntimeError("Cannot identify the consumer BFLT execution")
    bounds = consumer[0]
    pid = bounds["arg0"]
    if (control and readers != {pid}) or readers - {pid}:
        raise RuntimeError("Pipe read PID does not match the BFLT consumer")
    returns = [row for row in rows if row["event_id"] == FLAT_USER_RETURN
               and row["arg0"] == pid]
    first_read = next((row for row in rows if row["event_id"] == 0x702), None)
    if len(returns) != 1 or rows.index(returns[0]) <= rows.index(bounds):
        raise RuntimeError("Expected one first return after the consumer BFLT load")
    entry = returns[0]
    if first_read and rows.index(entry) >= rows.index(first_read):
        raise RuntimeError("Consumer return frame follows the first pipe read")
    start, end = bounds["pc"], bounds["arg1"]
    epc, status = entry["pc"], entry["arg1"]
    if not start <= epc < end or status & SR_MPP:
        raise RuntimeError("Consumer return frame does not target BFLT text in U-mode")
    return pid, start, end, epc, status


def success(console, out, decoder, bflt_context):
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

    generation = dump_stopped(console, out, decoder, "success")
    if bflt_context:
        check_consumer(out / "success.csv", control=True)
    return generation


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


def reset_pc(log):
    data = log.read_bytes()
    saved = re.search(rb"^\[P4IPC\] Reset reason=9 saved_pc=(0x[0-9a-fA-F]+)", data, re.M)
    rom = re.search(rb"^Core0 Saved PC:\s*(0x[0-9a-fA-F]+)", data, re.M)
    if not saved or not rom or int(saved[1], 16) != int(rom[1], 16):
        raise RuntimeError("Core 0 ROM and loader reset PCs do not match")
    return int(saved[1], 16)


def check_pipe_bytes(trace):
    with trace.open(newline="") as stream:
        next(stream)  # Recorder summary
        transfers = {0x703: [], 0x705: []}
        for row in csv.DictReader(stream):
            event = int(row["event_id"], 16)
            if event in transfers:
                transfers[event].append(int(row["arg1"], 16))
    for values in transfers.values():
        if sum(value for value in values if value < 0x80000000) != 65536:
            raise RuntimeError(f"{trace.name} did not record 64 KiB on both pipe sides")


def pending_read(out, label):
    word, = struct.unpack_from("<I", (out / f"{label}.bin").read_bytes(),
                               PRESTACK_OFFSET)
    if word not in (0, READ_SYSCALL):
        raise RuntimeError(f"{label} has an invalid pre-stack marker {word}")
    return word


def entry_progress(out, label):
    word, = struct.unpack_from("<I", (out / f"{label}.bin").read_bytes(),
                               PRESTACK_OFFSET + 4)
    if word & 3:
        raise RuntimeError(f"{label} has an unaligned entry checkpoint")
    return word


def entry_predicate_misses(out, label):
    with (out / f"{label}.csv").open(newline="") as stream:
        next(stream)  # Recorder summary
        rows = list(csv.DictReader(stream))

    misses = []
    for cause, syscall in zip(rows, rows[1:]):
        if int(cause["event_id"], 16) != ENTRY_CAUSE:
            continue
        if (int(syscall["event_id"], 16) != ENTRY_SYSCALL or
                int(syscall["sequence"]) != int(cause["sequence"]) + 1 or
                syscall["pc"] != cause["pc"]):
            continue
        misses.append({
            "epc": cause["pc"],
            "mcause": cause["arg0"],
            "mstatus": cause["arg1"],
            "pid": int(syscall["arg0"], 16),
            "a7": int(syscall["arg1"], 16),
        })
    return misses

def check_prestack(out, label, expected):
    if entry_progress(out, label):
        raise RuntimeError(f"{label} has an uncleared entry checkpoint")
    if pending_read(out, label) != expected:
        raise RuntimeError(f"{label} has an unexpected pre-stack marker")
    with (out / f"{label}.csv").open(newline="") as stream:
        next(stream)  # Recorder summary
        rows = [tuple(int(row[key], 16) for key in ("event_id", "pc", "arg0", "arg1"))
                for row in csv.DictReader(stream)]
    markers = [i for i, row in enumerate(rows) if row[0] == PRESTACK_SEEN]
    if len(markers) != 1 or not markers[0]:
        raise RuntimeError(f"{label} did not record one observed pre-stack store")
    index = markers[0]
    _, pc, pid, syscall = rows[index]
    event, vector_pc, vector_pid, status = rows[index - 1]
    if (syscall != READ_SYSCALL or event != READ_VECTOR or
            (pc, pid) != (vector_pc, vector_pid) or status & SR_MPP):
        raise RuntimeError(f"{label} has a pre-stack marker without its U-mode vector event")
    return pid


def hold_prestack(console, out, decoder, generation, entry_checkpoint=False):
    console.send(
        f"printf 'hold\\n' >{CONTROL} && "
        "/bin/busybox dd if=/dev/zero bs=4096 count=2 status=none | /bin/busybox wc -c; "
        "printf 'P4%s %s\\n' HOLD \"$?\""
    )
    data, terminal = console.wait(rb"^P4HOLD ([0-9]+)\r?\n|^rst:0x[0-9a-fA-F]+", 45)
    if terminal[1] is None:
        console.pending = data + console.pending
    observed = recover(console, out, decoder, "hold")
    reset_pc(out / "hold.log")
    if terminal[1] != b"0" or not re.search(rb"^8192\r?$", data, re.M):
        raise RuntimeError("Held-marker pipe control did not complete before reset")
    if observed != generation + 1:
        raise RuntimeError("Held-marker capture is from a different generation")
    producer_pid = check_prestack(out, "hold", READ_SYSCALL)
    if entry_checkpoint:
        misses = entry_predicate_misses(out, "hold")
        if (len(misses) != 1 or misses[0]["pid"] != producer_pid or
                int(misses[0]["mcause"], 16) & CLIC_CAUSE_MASK != USER_ECALL_CAUSE or
                int(misses[0]["mstatus"], 16) & SR_MPP or misses[0]["a7"] == READ_SYSCALL):
            raise RuntimeError("Held control did not record a non-read U-mode ECALL")
        console.record("entry predicate control", **misses[0])
    console.prompt(40)
    prepare(console)
    return observed


def check_applet_roles(trace):
    with trace.open(newline="") as stream:
        next(stream)  # Recorder summary
        rows = list(csv.DictReader(stream))
    pids = []
    for role in (FLAT_PRODUCER, FLAT_CONSUMER):
        matches = [i for i, row in enumerate(rows) if int(row["event_id"], 16) == role]
        if len(matches) != 1 or matches[0] == 0:
            raise RuntimeError(f"{trace.name} is missing a unique BFLT role")
        index = matches[0]
        record, text = rows[index], rows[index - 1]
        pid = record["arg0"]
        if (int(text["event_id"], 16) != FLAT_TEXT or
                any(record[key] != text[key] for key in ("pc", "arg0", "arg1"))):
            raise RuntimeError(f"{trace.name} has a role without matching BFLT bounds")
        returns = [row for row in rows
                   if int(row["event_id"], 16) == FLAT_USER_RETURN and row["arg0"] == pid]
        start, end = int(record["pc"], 16), int(record["arg1"], 16)
        if (len(returns) != 1 or int(returns[0]["sequence"]) <= int(record["sequence"]) or
                not start <= int(returns[0]["pc"], 16) < end or
                int(returns[0]["arg1"], 16) & SR_MPP):
            raise RuntimeError(f"{trace.name} has no subsequent U-mode return for a BFLT role")
        pids.append(pid)
    if pids[0] == pids[1]:
        raise RuntimeError(f"{trace.name} assigned both BFLT roles to one task")


def run_differential(console, out, decoder, generation, consumer_comparison=False,
                     prestack=False, applet_paths=False):
    head = "/bin/busybox head -c 65536 /dev/zero"
    consumer = "/bin/busybox wc -c"
    if applet_paths:
        head = "/usr/bin/head -c 65536 /dev/zero"
        consumer = "/usr/bin/wc -c"
    constant = "/bin/busybox printf '%4096s'" + " ''" * 16
    targets = (
        ("original", f"{head} | {consumer}", True, True),
        ("constant", f"{constant} | {consumer}", True, True),
        ("read-only", f"{head} >/dev/null", False, False),
    )
    if consumer_comparison:
        targets = (
            ("wc", f"{head} | {consumer}", True, True),
            ("dd", f"{head} | /bin/busybox dd bs=4096 of=/dev/null status=none", True, False),
        )
    if prestack:
        targets = targets[:1]
    completed = False
    for attempt, (name, workload, pipe, print_count) in enumerate(targets * 3, 1):
        label = f"{attempt:02d}-{name}"
        console.send(
            f"{ARM} && printf 'P4%s\\n' STALLSTART && {workload}; "
            f"rc=$?; {STOP} && printf 'P4%s %s\\n' STALLEND \"$rc\""
        )
        data, terminal = console.wait(
            rb"^P4STALLEND ([0-9]+)\r?\n|^rst:0x[0-9a-fA-F]+", 45
        )
        if not re.search(rb"^P4STALLSTART\r?$", data, re.M):
            raise RuntimeError(f"{label} did not reach the workload marker")
        if terminal[1] is None:
            console.pending = data + console.pending
            observed = recover(console, out, decoder, label)
            outcome = "RWDT"
            pc = hex(reset_pc(out / f"{label}.log"))
        else:
            if terminal[1] != b"0" or (print_count and not re.search(rb"^65536\r?$", data, re.M)):
                raise RuntimeError(f"{label} workload failed")
            console.prompt()
            observed = dump_stopped(console, out, decoder, label, pipe=pipe)
            if consumer_comparison or prestack:
                check_pipe_bytes(out / f"{label}.csv")
            if prestack:
                check_prestack(out, label, 0)
                if applet_paths:
                    check_applet_roles(out / f"{label}.csv")
                completed = True
            outcome = "completed"
            pc = None
        if observed != generation + attempt:
            raise RuntimeError(f"{label} capture is from a different generation")
        console.record("differential result", case=name, attempt=attempt,
                       generation=observed, outcome=outcome, rom_pc=pc)
        if prestack:
            console.record("pre-stack result", case=label, pending=pending_read(out, label),
                           entry_progress=entry_progress(out, label),
                           predicate_misses=entry_predicate_misses(out, label),
                           outcome=outcome, rom_pc=pc)
        if outcome == "RWDT" and attempt < len(targets) * 3:
            console.prompt(40)
            prepare(console)
    if prestack and not completed:
        console.record("INCONCLUSIVE", reason="No completed 64 KiB pre-stack control")


def run(console, out, decoder, bflt_context, differential=False, consumer_comparison=False,
        prestack=False, entry_checkpoint=False, applet_paths=False):
    console.send("")
    console.prompt(40)
    prepare(console)
    generation = success(console, out, decoder, bflt_context)

    console.send(f"{ARM} && printf 'P4%s\\n' ARMED")
    data, terminal = console.wait(rb"^P4ARMED\r?\n|^rst:0x[0-9a-fA-F]+", 45)
    if terminal[0].startswith(b"rst:"):
        console.pending = data + console.pending
    recovered = recover(console, out, decoder, "expiry")
    if recovered != generation + 1:
        raise RuntimeError("Expiry capture is from a different generation")

    console.prompt(40)
    prepare(console)
    if prestack:
        for label in ("success", "expiry"):
            if pending_read(out, label) or entry_progress(out, label):
                raise RuntimeError(f"{label} has an unexpected pending checkpoint")
        recovered = hold_prestack(console, out, decoder, recovered, entry_checkpoint)
        run_differential(console, out, decoder, recovered, prestack=True,
                         applet_paths=applet_paths)
        return
    if differential or consumer_comparison:
        run_differential(console, out, decoder, recovered, consumer_comparison)
        return
    targets = (
        "/bin/busybox head -c 65536 /dev/zero | /bin/busybox wc -c",
        "/bin/busybox dmesg | /bin/busybox tail -n 40 >/dev/null",
    )
    if bflt_context:
        targets = targets[:1]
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
            if bflt_context and not re.search(rb"^65536\r?$", data, re.M):
                raise RuntimeError("64 KiB pipe returned an incorrect byte count")
            console.record("pipeline returned", attempt=attempt, command=workload)
            console.prompt()
            if bflt_context:
                label = f"completed-{attempt}"
                observed = dump_stopped(console, out, decoder, label)
                if observed != recovered + attempt:
                    raise RuntimeError("Completed capture is from a different generation")
                console.record("completed trace", attempt=attempt, generation=observed)
            continue
        console.pending = data + console.pending
        observed = recover(console, out, decoder, "stall")
        if not re.search(rb"^P4STALLSTART\r?$", data, re.M):
            raise RuntimeError("The watchdog reset preceded the workload marker")
        if observed != recovered + attempt:
            raise RuntimeError("Stall capture is from a different generation")
        if bflt_context:
            try:
                context = check_consumer(out / "stall.csv", control=False)
            except RuntimeError as error:
                console.record("INCONCLUSIVE", reason=str(error))
                return
            pid, start, end, epc, status = context
            pc = reset_pc(out / "stall.log")
            offset = pc - start if start <= pc < end else None
            console.record("consumer context", pid=pid, text_start=hex(start),
                           text_end=hex(end), epc=hex(epc), status=hex(status),
                           rom_pc=hex(pc), text_offset=offset)
            if offset is None:
                console.record("INCONCLUSIVE", reason="ROM PC outside consumer text")
                return
        console.record("PASS", generation=observed, command=workload)
        return
    if bflt_context:
        console.record("INCONCLUSIVE", reason="64 KiB IPC stall did not reproduce")
        return
    raise RuntimeError("IPC stall did not reproduce on the diagnostic image")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("out", type=Path)
    parser.add_argument("--port", default="/dev/ttyACM0")
    parser.add_argument("--decoder", type=Path, default=Path("build/p4fr-decode"))
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--bflt-context", action="store_true",
                      help="check the BFLT consumer context on the 64 KiB reproducer")
    mode.add_argument("--differential", action="store_true",
                      help="interleave the original, constant pipe and read-only 64 KiB cases")
    mode.add_argument("--consumer-comparison", action="store_true",
                      help="interleave wc and dd consumers with the same 64 KiB producer")
    mode.add_argument("--prestack", action="store_true",
                      help="check the pre-stack marker across completion and RWDT reset")
    mode.add_argument("--entry-checkpoint", action="store_true",
                      help="also require the known non-read ECALL in the held control")
    parser.add_argument("--applet-paths", action="store_true",
                        help="identify head and wc by their BFLT invocation paths")
    args = parser.parse_args()
    if args.applet_paths and not args.entry_checkpoint:
        parser.error("--applet-paths requires --entry-checkpoint")
    args.out.mkdir(parents=True, exist_ok=True)
    port = serial.Serial(baudrate=115200, timeout=0.15, exclusive=True)
    port.port, port.dtr, port.rts = args.port, False, False
    with (args.out / "serial.log").open("xb") as log, (args.out / "events.jsonl").open("x") as events:
        with port:
            attrs = termios.tcgetattr(port.fileno())
            attrs[2] &= ~termios.HUPCL
            termios.tcsetattr(port.fileno(), termios.TCSANOW, attrs)
            check_context = (args.bflt_context or args.differential or
                             args.consumer_comparison or args.prestack or args.entry_checkpoint)
            run(Console(port, log, events), args.out, args.decoder, check_context,
                args.differential, args.consumer_comparison,
                args.prestack or args.entry_checkpoint, args.entry_checkpoint, args.applet_paths)


if __name__ == "__main__":
    main()
