# TRACE cause filtering and LP drain control

| Field | Value |
| --- | --- |
| Requirement | [ADR-0021](../../decisions/ADR-0021-ipc-vector-instruction-trace.md) and [ADR-0022](../../decisions/ADR-0022-lp-cpu-observer.md) |
| Baseline | [U-mode ECALL control](ipc-lp-observer.md#physical-ecall-control-2026-12-15) and [two-role software witness](ipc-vector-witness.md) |
| Scope | ESP32-P4 v1.3, standalone RV32 CPU0 and LP CPU fixtures and native Linux one-byte controls |
| Status | Standalone linear and circular captures PASS. Native circular retention and the one-byte transfer PASS, including with an EOF-triggered stop. Native TRACE coverage of both roles FAIL. Native circular 64 KiB trials NOT TESTED. |

## Objective and acceptance

Test whether TRACE recognizes two cause-8 exceptions at different
instruction addresses with no address filter. Start the encoder in
linear mode and configure only the exception-cause filter. The
standalone U-mode fixture executes two read ECALLs at distinct PCs.
Both use the same vector, whose first instruction is the Linux
`csrrw tp, mscratch, tp`. The first handler returns to U-mode. The
second records its CSR witness and parks CPU0.
[ESP32-P4 revision v1.3 TRACE filter](https://documentation.espressif.com/esp32-p4-chip-revision-v1.3_technical_reference_manual_en.pdf#page=172)

After observing the park, the LP CPU requests an explicit TRACE stop.
It waits for an idle encoder and empty FIFO with a bounded poll, checks
the cursor and loss flags, and copies up to 1024 committed bytes into
its reserved LP SRAM window. The host checks the copied words and
their checksum after one RWDT. This tests that a separate core can
drain and preserve the final trace while CPU0 performs no recovery
code. The fixture keeps the qualified Flight Recorder fingerprint
check and restores factory on exit.

Require both independently recorded ECALL EPCs, exact cause 8,
and two decoded prefixes with a continuous first vector step after
the corresponding trap packet. FIFO overflow, full memory, a
missing trap address, or a gap before the second vector instruction
fails the gate. Linux workload capture remains a separate test.

## Procedure

The fixture, SDK configuration, UART runner and decoder adapter are
in `backups/phase5-ipc-trace-cause.A4wIDF/`. Build and inspect both
RV32 images from the repository root before using the factory-only
runner:

```bash
source third-party/esp-idf/export.sh
idf.py -C "$run/fixture" -B "$run/build" -D "SDKCONFIG=$run/sdkconfig" \
    -D IDF_TARGET=esp32p4 build
python3 "$run/fixture/check_layout.py" "$run/build/p4linux_lp_observer.elf" \
    "$run/build/esp-idf/main/lp_observer/lp_observer.elf"
bash "$run/fixture/run-board.sh" "$run"
```

The runner verifies the original factory, Linux and partition table
digests and the board identity, writes only the factory candidate,
captures UART at 115200 baud, and verifies all three regions after
restoring factory. Use the archived Espressif decoder 0.3.0 with the
exact fixture ELF and the measured TRACE cursor.

## Standalone physical results, 2026-12-15

The LP stopped TRACE and retained 112 bytes after CPU0 parked at
`0x4ff01488`. The FIFO was empty, the encoder was idle and both
loss flags were clear. One `0x09` RWDT recovered the capture with
checksum `0x51b2abc5` and an unchanged Flight Recorder fingerprint.
The decoder matched the independent cause-8 EPCs `0x4ff013d4`
and `0x4ff013dc`. Both windows cover the first vector instruction
at `0x4ff01400` and its successor `0x4ff01404` without a gap.
This proves origin attribution and LP-assisted tail recovery for
the standalone linear capture. The factory, Linux and partition
table digests verified after restoration.

The raw capture, framed TRACE, decoded instructions and arm and
restoration transcripts are covered by `physical-evidence.sha256`
in the standalone archive.

## Native Linux qualification

The candidate in `backups/phase5-ipc-trace-cause-linux.VumWAP/`
reuses the exact kernel P4IMG, initramfs and DTB from the per-role
vector witness. The diagnostic loader reserves the existing
16 KiB linear TRACE buffer in HP SRAM and configures the cause-8
filter. The LP starts TRACE on the recorder ARM event. The harness
delays the pipeline by one second to allow independent capture to
start. After at least 200 periodic samples and 32 repeat PC
observations, the LP stops TRACE and records a cursor, FIFO and
loss state and a checksum of the committed prefix. After RWDT the
loader exports the prefix only if its checksum matches the LP
witness. Require one pre-reset LP and ROM PC agreement in the
one-byte control and independently decoded first-vector prefixes
for both relocated roles. Run the three 64 KiB trials only if
these checks pass. Buffer exhaustion or a missing final prefix
leaves the stalled invocation inconclusive.

### First native attempt, 2026-12-15

The one-byte pipeline completed and the pre-reset LP TRACE
checksum matched the bytes recovered after RWDT. The cursor reached
`0x4ff1acbc`, the last writable word of the 16 KiB linear
allocation. The final physical region ended inside an incomplete
frame. The captured prefix did not contain both BFLT read sites,
so the hardware TRACE gate failed and the 64 KiB trials were
withheld. The raw interrupt status was zero at export. The
cursor and trailing frame therefore matter independently of that
status. All five original flash digests verified after restoration.

The next attempt reuses the same factory and Linux images with
the pipeline launched immediately after ARM. This removes the
extra blocking sleep syscall and records the last writable
cursor as saturation even if the raw interrupt flags are clear.

### Same-image native retry, 2026-12-15

The immediate one-byte pipeline also completed. It recovered
16380 bytes with the same terminal cursor `0x4ff1acbc` and a
valid pre-reset LP checksum. Offline analysis of the saturated
prefix found no attributed vector prefix for either BFLT role.
Removing the sleep therefore did not make the linear profile
fit this control. The 64 KiB trials remained gated and all
five original flash digests verified. The retry evidence is in
`backups/phase5-ipc-trace-cause-immediate.xem6pH/` and includes
the preserved UART frames and a separate saturated-prefix review.

## Standalone circular TRACE control

The fixture in `backups/phase5-ipc-trace-wrap.6GGkDt/` uses the
qualified cause-8 mode and LP drain. The U-mode routine executes
16 returning read ECALLs at one site and a final read ECALL at a
distinct site. The 256-byte TRACE buffer runs in loop mode. The LP
polls the cursor while CPU0 runs, records observed backward cursor
transitions, stops TRACE after the final trap parks CPU0, and
retains the complete physical ring and write cursor.

Require at least one observed wrap, independently verified
trap identities and count, no FIFO overflow, a drained encoder
and a ring checksum that survives one RWDT. Linearize the ring
using the observed cursor and explicit wrap state. Require a
surviving earlier ECALL and the unique final ECALL followed by
the vector's first instruction and successor without a gap.
This gate qualifies the ring seam and tail in the isolated
profile. The native Linux workload needs its own circular control.

Use the same factory-only build and flash procedure with the circular
fixture path. After UART recovery, decode the physical ring using
the linked vector address from `vector-check.log`:

```bash
vector=$(awk '/^Fixture read ECALLs/ {print $NF}' "$run/vector-check.log")
PYTHONPATH="$PWD/backups/trace-preflight.lBS5Zf/python" \
    python3 "$run/fixture/decode_wrap.py" "$run" "$vector"
```

### Circular physical results, 2026-12-15

| Check | Observation | Result |
| --- | --- | --- |
| Independent trap witnesses | 16 returning cause-8 ECALLs at `0x4ff013d8` and the final cause-8 ECALL at `0x4ff013e8`. LP observed CPU0 parked at the linked `0x4ff0149c`. | PASS |
| Pre-RWDT drain and ring retention | The LP observed two backward cursor transitions and stopped at `0x4ff0dff0`, 240 bytes from the start. FIFO empty flag was set and interrupt status was zero. One RWDT reported HP reset cause `0x09`. The recovered 256-byte ring matched checksum `0x4030c4dc` and the Flight Recorder fingerprint stayed at `0xcf284a95`. | PASS |
| Decoded final prefix | The rotated stream included earlier cause-8 traps at `0x4ff013d8` and the final cause-8 trap at `0x4ff013e8`. Frame 82 contained the final trap and both consecutive vector instructions at `0x4ff01400` and `0x4ff01404`, with no intervening gap. The exact ELF places `csrrw tp, mscratch, tp` at the first address. | PASS |
| Recovery | Factory, Linux and partition table digests matched their original values. The restored Linux root shell returned `6.18.0-p4linux-debug+` to `uname -r` over UART. | PASS |

The archive contains `trace.bin`, `trace-metadata.json`, the exact
linked vector evidence, `decoded.log`, `decode-check.log`, the UART logs
and `physical-evidence.sha256`. The observed wrap count is a count of
sampled backward transitions. The test verifies an intact final prefix
in the retained window. Earlier execution can be overwritten, and
the LP stop timing and retained coverage under Linux remain open.

## Native circular regression, 2026-12-15

The candidate in `backups/phase5-ipc-trace-wrap-linux.rTVxT6/`
reused the byte-identical Linux P4IMG
(`f7e0567ceda98d9b4785b339bd41af379ed4cba83133cb4fe8b7d3e13e73bc40`),
DTB, initramfs and BusyBox from the native linear control. The Linux
kernel and BSP runtime code were unchanged. The temporary diagnostic
loader enabled TRACE loop mode, kept the same 16 KiB allocation and
used the LP to observe cursor wraps, stop TRACE and checksum the
physical ring before RWDT. CPU0 executed the same immediate pipeline.
The performance impact of the TRACE and LP bus traffic was not measured.

From the repository root, reproduce the build and static checks with
the recorded SDK configuration and command:

```bash
run="$PWD/backups/phase5-ipc-trace-wrap-linux.rTVxT6"
source third-party/esp-idf/export.sh
idf.py -C "$run/loader" -B "$run/build" -D "SDKCONFIG=$run/sdkconfig" \
    -D P4_LINUX_BOOT=ON -D P4_LINUX_ENTER=ON \
    -D P4_IPC_RETAINED_TRACE=ON -D P4_IPC_LP_OBSERVER=ON build
bash "$run/preflight.sh"
```

The board runner verifies board identity and original partition digests,
temporarily writes factory and Linux, runs the UART-controlled pipeline
and restores the original images on exit. Use a fresh run directory
with the verified recovery images for a replay of `run-board.sh`.
The 64 KiB trials are gated on a complete one-byte transfer, continuous
first-vector prefixes from both relocated BFLT read sites, a valid
pre-RWDT ring and agreement between the LP drain PC and ROM saved PC.

| Check | Observation | Result |
| --- | --- | --- |
| Build and static verification | Both images built with ESP-IDF 5.5.1. RV32 P4IMG and vector `0x481825c0` verified. Factory ELF allocations excluded TRACE SRAM. LP state ended at `0x5010b0a0` below the stack top at `0x5010b1f0`. | PASS |
| Host acceptance gate | Synthetic cases checked both mapped roles, missing role, mismatched PC, a vector gap, FIFO overflow and missing wrap evidence. | PASS |
| One-byte workload and software witness | UART reported one byte and exit status zero. Recorder totals were one byte per side. Producer entry/return counts were 1/1 at expected PC `0x49204240`. Consumer counts were 2/2 at expected PC `0x49504240`. | PASS |
| Circular retention before RWDT | Six observed wraps, cursor `0x4ff17290` (offset 1488), FIFO empty and raw interrupts zero. All 16384 recovered bytes matched pre-RWDT checksum `0xe5aa7409`. LP and ROM reported `0x4817d528`, consistent with all 64 retained LP context samples. | PASS |
| TRACE producer and consumer vector entry | The pinned decoder lost a frame split at the physical seam. An offline review recovered frame `0x3251` and 47 following frames by verifying packet index continuity through the next anchor. The recoverable stream contained zero trap packets. Neither expected role prefix was recovered. | FAIL |
| Three 64 KiB trials and QEMU | The hardware stress trials remained gated. No QEMU run was performed for this diagnostic. | NOT TESTED |
| Original flash and boot | All five original digests matched after restoration. The restored UART shell returned `6.18.0-p4linux-debug+`. | PASS |

The one-byte control failed its hardware TRACE coverage gate. Software
return witnesses confirm that both roles executed reads. The stream
cannot establish whether their exception packets were overwritten or
were absent when recorded. The result does not localize the final
64 KiB IPC stall. Compare `analysis.json`, `trace.bin` and
`seam-review-decoded.log` in `board/capture/00-lp-1/`, the root
`seam-review.log` and the manifest `physical-evidence.sha256`.

## Native completion-triggered control

The candidate in `backups/phase5-ipc-trace-eof.a3SD5r/` keeps the
Linux image, cause-8 filter, 16 KiB circular allocation and ARM trigger.
The LP polls committed Flight Recorder events and stops TRACE at the
first read return of zero for the recorded consumer PID. The host
requires the retained event sequence and commit to match the LP stop
witness. It also checks that the producer write and consumer read each
returned one byte before that EOF. The usual LP context sampling
continues after TRACE stops. The ROM saved PC is compared to the last
LP context samples, since the early drain and RWDT observe different
execution boundaries.

The LP context history uses 56 samples to preserve stack space for the
additional recorder reads while keeping the sampling interval and RAM
reservation. The same build and flash procedure applies with the new
archive path. The board runner executes the one-byte control and
restores the original flash. The host requires a valid pre-RWDT
checksum, physically verified ring position, the complete one-byte
transfer and the first two vector instructions for both mapped roles.
For a capture with no observed cursor wrap, the host requires that
the suffix after the write cursor still contains the original fill
pattern. This completion-triggered fixture exercises the one-byte
control. A stress profile needs its own stop condition for a stall
that produces no EOF.

### EOF-triggered physical results, 2026-12-15

| Check | Observation | Result |
| --- | --- | --- |
| Build and static checks | ESP-IDF 5.5.1 build succeeded. The Linux P4IMG, vmlinux, DTB, initramfs and BusyBox matched the previous candidate byte for byte. The linked LP had 412 bytes of stack space above its allocations. The synthetic host gate also passed. | PASS |
| One-byte workload | UART confirmed one byte and exit status zero. Software entry/return counts were 1/1 for producer EPC `0x49204240` and 2/2 for consumer EPC `0x49504240`. | PASS |
| Completion-triggered stop | The LP committed the drain in context sample 7, compared with sample 200 in the preceding profile. Retained P4FR event 38 and commit `0xa0d8ed70` identify consumer PID 37 returning zero after the recorded producer write and consumer read of one byte. | PASS |
| Pre-RWDT ring and reset boundary | The LP observed eight wraps before drain. All 16384 bytes matched checksum `0xcbffa6cf`. Cursor `0x4ff18660` was 6560 bytes into the ring, the FIFO was empty and raw interrupts were zero. One RWDT reported `0x09` and all 56 later LP samples matched ROM PC `0x4817d528`. | PASS |
| Both hardware vector prefixes | The default decode recovered zero trap events. Offline verification rejoined split frame `0x40ac` and 84 subsequent index-contiguous frames. The recoverable stream contained zero trap packets. Neither mapped read ECALL prefix was recovered. | FAIL |
| Three 64 KiB trials and QEMU | The one-byte coverage gate failed. This fixture exercised only the one-byte workload. No new QEMU execution. | NOT TESTED |
| Original flash and boot | All five original flash digests matched, and the restored Linux UART shell returned `6.18.0-p4linux-debug+`. | PASS |

The earlier stop rules out waiting for the old idle threshold as the
sole reason for the missing prefixes. The ring had already wrapped
before the consumer EOF. The data cannot establish whether the two
prefixes were overwritten or whether the encoder omitted their trap
packets. The LP polling traffic and TRACE can affect timing. No timing
equivalence claim is made. The raw ring, matched EOF event and both
decodes are in `board/capture/00-lp-1/` in the EOF archive. The
archive's `physical-evidence.sha256` covers the board and decode evidence.

## Role-triggered native control, 2026-12-15

The candidate in `backups/phase5-ipc-trace-role-start.6dW49f/` reused
the exact Linux P4IMG, vmlinux, DTB, initramfs and BusyBox from the
EOF control. The LP started circular TRACE on the first committed
producer role mapping and retained the consumer EOF stop. Its context
ring contained 54 slots to preserve 392 bytes between linked LP
allocations and the stack top. The initial 56-slot image failed the
static stack margin and was never flashed. The host checks both
trigger identities against the retained Flight Recorder and rejects
any recorded pipe read or write preceding the start event.

| Check | Observation | Result |
| --- | --- | --- |
| Build and static verification | ESP-IDF 5.5.1 build succeeded. The RV32 image, kernel vector and disjoint TRACE SRAM passed layout checks. All reused Linux artifacts matched the prior control byte for byte. | PASS |
| One-byte workload | UART reported one byte with exit status zero. The producer's software entry/return counters were 1/1 and the consumer's were 2/2. | PASS |
| TRACE start and stop identities | The LP started TRACE at producer mapping event 13, commit `0x2d02bba1`. Its immediate cursor read was `0x4ff16cd0`, 16 bytes past the buffer start. It stopped at consumer EOF event 31, commit `0x1476fa4f`. Both events matched retained records, and no pipe read or write record preceded the start. Recorder ordering alone cannot establish the exact instruction-cycle ordering of the first role mapping and the TRACE enable write. | PASS for recorded identities |
| Pre-RWDT ring | Three cursor wraps were observed. The complete 16384-byte ring matched pre-RWDT hash `0x625034e8`. The final cursor was `0x4ff1abf0`, the FIFO was empty and raw interrupts were zero. All 54 later LP samples matched the ROM saved PC. | PASS |
| Producer and consumer vector prefixes | The pinned decoder reported no verified packet anchor in either physical region of the wrapped ring. No trap or first-vector prefix could be attributed to either mapped read EPC. | FAIL |
| Three 64 KiB trials and QEMU | The one-byte TRACE coverage gate failed. This candidate exercised only the byte control. | NOT TESTED |
| Recovery | All five original flash digests matched. The restored UART shell returned `6.18.0-p4linux-debug+`. | PASS |

The board runner initially rejected the post-enable cursor because
its host condition expected the buffer start exactly. The corrected
offline verifier accepts an aligned cursor within the physical ring,
then verifies the start and stop events against the same-run recorder.
The firmware and raw UART capture were unchanged by that host
correction. The retained ring lacks a decoder anchor, so this run
cannot establish whether role exception packets were emitted and
overwritten. The physical and offline evidence is covered by
`physical-evidence.sha256`.

## Periodic synchronization control, 2026-12-15

The candidate in `backups/phase5-ipc-trace-resync.P9CF1g/` kept the
same Linux P4IMG, BFLT, DTB and initramfs. The diagnostic loader
configured the documented TRACE packet-count resynchronization
mode with a count of 16 and verified the register readback. The
LP still started on the producer role mapping and stopped at
consumer EOF. The linked LP retained 392 bytes between its
allocations and stack top.

| Check | Observation | Result |
| --- | --- | --- |
| Build and static verification | ESP-IDF 5.5.1 build passed. The RV32 P4IMG, TRACE SRAM exclusion, LP stack margin and byte-identical Linux artifacts passed the archived preflight. | PASS |
| One-byte workload and trigger records | UART reported one byte and exit status zero. LP start event 15 and consumer EOF stop event 35 matched the retained recorder. | PASS |
| Pre-RWDT ring | The LP observed five cursor wraps. The complete recovered 16384-byte ring matched checksum `0x56af81bf`, with FIFO empty and raw interrupts zero. | PASS |
| Synchronization and vector coverage | The decoder recovered a synchronization packet at `0x4807c556` in the later physical region. The retained stream contained zero attributable trap packets and no producer or consumer first-vector prefix. | FAIL |
| Three 64 KiB trials and QEMU | The one-byte coverage gate failed. No stress or QEMU run was executed. | NOT TESTED |
| Original flash and boot | The first restoration attempt encountered a full host filesystem. After moving this run's generated build directory to `/tmp`, manual restoration verified all five original flash digests. The restored UART shell returned `6.18.0-p4linux-debug+`. | PASS after recovery |

The host filesystem ran out of space while writing `trace.bin`.
The original UART log and all 4096 TRACE words were complete.
An offline replay reconstructed the raw buffer, verified its
pre-RWDT checksum and performed the decode without another flash.
The first restoration attempt failed because the same filesystem
could not write its log. `board/manual-restore.log`,
`board/manual-verify-restored.log` and
`board/restored-boot-serial.log` record the completed recovery.
The diagnostic build directory is retained at
`/tmp/p4linux-resync-build-P9CF1g` to leave space for the
evidence. The collected evidence is listed in
`physical-evidence.sha256`.

The periodic sync improved packet reconstruction in the tail.
Five observed wraps still removed the relevant read ECALLs from
the retained window. A subsequent control must reduce the active
TRACE interval or the volume emitted before the consumer read.

## Producer window control, 2026-12-15

The candidate in `backups/phase5-ipc-trace-producer-window.JWLGSa/`
kept the same Linux P4IMG, BFLT, DTB and initramfs. The LP enabled
TRACE at the producer's committed BFLT user-return event and
stopped at that PID's first one-byte pipe write return. Packet-count
resynchronization remained configured at 16. The purpose was to
qualify the producer vector prefix before adding a consumer window.

| Check | Observation | Result |
| --- | --- | --- |
| Build and static verification | ESP-IDF 5.5.1 build passed. The RV32 P4IMG and memory layout passed. Linked LP allocations left 384 bytes below the stack top. The host gate accepted the synthetic producer prefix and rejected a missing prefix, a gap and invalid trigger records. | PASS |
| One-byte workload | UART reported one byte and exit status zero. Software entry/return counts were 1/1 for the producer and 2/2 for the consumer. | PASS |
| Window identities | LP start event 16 and stop event 19 matched the producer's BFLT user return and one-byte pipe write return in the retained recorder. | PASS for recorded identities |
| Retained ring | The LP observed one wrap and retained all 16384 bytes with checksum `0x3fe69da9`. The final cursor was `0x4ff19d30`; FIFO was empty and raw interrupts were zero. All 54 later LP samples matched the ROM saved PC. | PASS |
| Producer vector prefix | The decoder recovered synchronization packets and instruction flow but no producer read ECALL trap or first-vector prefix in the retained window. | FAIL |
| Consumer vector prefix, 64 KiB trials and QEMU | The producer gate failed. The consumer hardware prefix was outside this control's selected interval. No stress or QEMU run was executed. | NOT TESTED |
| Recovery | Five original flash digests matched, and the restored Linux UART shell returned `6.18.0-p4linux-debug+`. | PASS |

The producer's first software event after the TRACE start was the
pipe write entry. The read ECALL identified by the software
witness may have occurred before the LP enabled TRACE in this
run. The ring also wrapped once before the write return. This
control therefore cannot distinguish late arming from
overwriting of an earlier trap packet. The raw ring, decoded
events and recorder records are listed in
`physical-evidence.sha256`. Keep the 64 KiB workload gated.

## Producer TRACE ordering control, 2026-12-15

The isolated diagnostic in `backups/phase5-ipc-trace-order.9DAbng/`
reused the producer-window Linux P4IMG, DTB, initramfs and BusyBox
byte for byte. It added only an LP witness around the TRACE enable
write. The LP read the producer's retained vector entry and return
counters immediately before and after the write, with memory fences,
and reported both snapshots after RWDT. TRACE still started at the
producer BFLT user return and stopped at its one-byte pipe write
return. The ordering check required the expected read EPC, matching
PID and final producer counters.

| Check | Observation | Result |
| --- | --- | --- |
| Build and static verification | ESP-IDF 5.5.1 build and RV32 image/layout checks passed. The first 54-sample LP candidate failed the stack margin and was never flashed. The flashed 52-sample image left 376 bytes between linked LP allocations and stack top. The archived preflight and evidence manifests verify. | PASS for flashed candidate |
| One-byte workload | The native `head -c 1 /dev/zero \| wc -c` completed with output `1` and exit status zero. Producer software vector counters ended at 1/1; consumer counters ended at 2/2. | PASS |
| Producer order witness | Recovery UART reported `ORDER expected=49204240 pid=36 before=0/0 after=0/0`. The retained recorder identified producer PID 36 and read EPC `0x49204240`; its final counters were 1/1. The physical `check-order.py` evaluation classified `entry-after-enable`. | PASS for the observed ordering |
| TRACE trigger and ring | LP start event 20 and stop event 23 matched the producer BFLT return and one-byte pipe write return. The recovered 16384-byte ring matched pre-RWDT checksum `0xe36b1724`, with one observed wrap and 52 LP context samples matching the ROM saved PC. | PASS |
| Producer first-vector prefix | The pinned decoder found no verified trap or attributable first-vector packet in the retained ring. The one-byte TRACE coverage gate remained `control-failed`. | FAIL |
| Consumer prefix, three 64 KiB trials and QEMU | The producer TRACE gate failed. The consumer prefix was outside this window; no 64 KiB or QEMU trial was executed. | NOT TESTED |
| Recovery | The five original flash regions passed digest verification. The restored UART boot reached the `6.18.0-p4linux-debug+` shell. | PASS |

The witness narrows the previous ambiguity: in this run the
producer read vector entry was recorded after TRACE enable. The
single ring wrap could have overwritten an emitted packet, but the
retained stream cannot establish that it was emitted. The next
bounded control should stop TRACE at the producer pipe write entry
instead of its return, retain a verified synchronization packet, and
require the attributed read ECALL and first vector instruction.
Keep the 64 KiB workload gated until that one-byte control passes.
The raw UART, Flight Recorder, LP snapshots, trace bytes, decode,
host analysis, flash verification and boot log are listed in
`physical-evidence.sha256` in the archived run.

## Producer pipe write entry control, 2026-12-15

The isolated diagnostic in
`backups/phase5-ipc-trace-write-entry.jmvjbel_/` reused the exact
Linux P4IMG, DTB, initramfs and BusyBox from the ordering control.
The LP diagnostic stop changed from producer pipe write return
(`0x0705`) to entry (`0x0704`); its event polling interval changed
from 100 to 20 microseconds. The retained recorder from the prior
run placed those events about 58 microseconds apart, so the shorter
poll interval was needed for an effective earlier stop. The host
verifier required the first producer write entry with the matching
PID and one-byte argument. The one-byte workload and kernel image
were unchanged.

| Check | Observation | Result |
| --- | --- | --- |
| Build and static verification | The flashed ESP-IDF 5.5.1 profile built successfully. RV32 P4IMG, disjoint TRACE SRAM, 376-byte LP stack margin, unchanged Linux artifacts and the synthetic host gate passed. An initial build accidentally omitted four existing `P4_*` options; the layout check rejected its overlapping allocation before any flash. The corrected profile matched the prior options. | PASS for flashed candidate |
| One-byte workload | Native `head -c 1 /dev/zero \| wc -c` printed `1` and exited with status zero. Producer software vector counters ended at 1/1; consumer counters ended at 2/2. | PASS |
| LP ordering and stop identities | Producer PID 36 and read EPC `0x49204240` matched the retained recorder. The LP ordering snapshots were 0/0 before and after TRACE enable, ending at 1/1. Start event 22 was producer BFLT user return; stop event 23 was its first one-byte pipe write entry. The write return followed at event 25. | PASS |
| Retained TRACE | The complete 16384-byte ring matched pre-RWDT checksum `0xbb9be804` after one observed wrap. FIFO was empty and no overflow interrupt was set. All 52 later LP samples matched the ROM saved PC. | PASS |
| Producer vector prefix | The pinned decoder recovered a synchronization packet at `0x49204240`, a cause-8 trap with that EPC and handler `0x481825c0`, then instructions at `0x481825c0` and `0x481825c4` without an intervening gap. The host gate reported `positive` and one verified producer origin. | PASS for this one-byte control |
| Consumer prefix, three 64 KiB trials and QEMU | This capture deliberately covered the producer only. No consumer-focused capture, stress run or QEMU run was executed. | NOT TESTED |
| Recovery | The five original flash regions passed digest verification. The restored UART boot reached the `6.18.0-p4linux-debug+` shell. | PASS |

This establishes a bounded positive producer read vector window on
the unchanged Linux image. The ring still wrapped once, so the
result must not be extended to other trap occurrences or a stalled
64 KiB transfer. The next control should start on the consumer BFLT
user return and stop at its first pipe read entry, then require the
consumer read ECALL and first vector instruction in the one-byte
capture. The retained recorder contains the matching first read
entry and subsequent one-byte read return. Keep the 64 KiB trials
gated until the consumer control passes. The source, build, raw
UART, recorder, TRACE bytes, decode, host analysis, flash verification
and restored boot are listed in the archived
`physical-evidence.sha256`.

## Consumer user-return control, 2026-12-15

The isolated candidate in `backups/phase5-ipc-trace-consumer.68vvs2hq/`
reused the exact Linux P4IMG, DTB, initramfs and BusyBox from the
positive producer control. The LP started TRACE on the consumer
BFLT user-return record and stopped at its first pipe read entry.
It sampled the consumer's vector counters around TRACE enable.

| Check | Observation | Result |
| --- | --- | --- |
| Build and static verification | ESP-IDF 5.5.1 build, RV32 P4IMG, disjoint TRACE SRAM, 380-byte LP stack margin, unchanged Linux artifacts and the synthetic host gate passed. | PASS |
| One-byte workload | The native pipeline printed `1` and returned status zero. Producer vector counters ended at 1/1; consumer counters ended at 2/2. | PASS |
| LP order and stop | Start event 31 matched consumer BFLT user return; stop event 32 matched the first consumer pipe read entry. The consumer counters were already 2/2 both before and after TRACE enable. | FAIL for timely arm |
| Retained TRACE | The 16384-byte ring matched pre-RWDT checksum `0xdc10cc04` without a wrap. It contained one decoded trap at an unrelated EPC and no attributed consumer read prefix. | FAIL for consumer coverage |
| Three 64 KiB trials and QEMU | The consumer gate failed in this candidate. | NOT TESTED |
| Recovery | Five original flash digests and the restored Linux UART shell passed. | PASS |

The recorded BFLT user-return event preceded the first pipe read
entry, but the LP observed the already completed consumer vector
counters when it enabled TRACE. Recorder event order therefore did
not guarantee timely LP arming in this run. The physical evidence
and host result are listed in the archived `physical-evidence.sha256`.

## Early producer start to consumer read, 2026-12-15

The revised candidate in
`backups/phase5-ipc-trace-cross-role.hzha5mva/` kept the same Linux
images and 20-microsecond LP event polling. It reused the qualified
producer BFLT user-return start and stopped on the first consumer
pipe read entry. The first 52-sample LP build left insufficient
stack margin and was never flashed. Reducing the context ring to
51 samples gave the flashed image a 388-byte margin.

| Check | Observation | Result |
| --- | --- | --- |
| Build and static verification | ESP-IDF 5.5.1 build, RV32 P4IMG, disjoint TRACE SRAM, 388-byte LP stack margin, identical Linux artifacts and the synthetic consumer host gate passed. | PASS for flashed candidate |
| One-byte workload | The native pipeline printed `1` and returned status zero; the software vector counters ended at producer 1/1 and consumer 2/2. | PASS |
| LP start and stop | Producer user-return start event 22 preceded consumer first pipe read entry stop event 32. The producer order witness was 0/0 on both sides of TRACE enable and ended at 1/1. | PASS for recorded identities |
| Retained TRACE and consumer prefix | The full 16384-byte ring matched pre-RWDT checksum `0xf13bfee5` after eight observed wraps. The decoder verified two cause-8 traps at consumer read EPC `0x49504240`; each was followed by `0x481825c0` and `0x481825c4`. The host gate reported `positive` with two consumer origins. All 51 later LP samples matched the ROM saved PC. | PASS for this one-byte consumer control |
| 64 KiB trials and QEMU | Not part of this one-byte run. | NOT TESTED |
| Recovery | Five original flash digests and the restored Linux UART shell passed. | PASS |

The first-read stop event identifies the recorder record selected
by the LP. The retained TRACE includes both consumer reads, so
the physical stop took effect after the second read began. The
positive one-byte result qualifies the consumer vector prefix,
not an instruction-cycle bound at the first read entry or a later
stalled 64 KiB boundary. The source, capture and restoration are
listed in the archived `physical-evidence.sha256`.

## Three 64 KiB functional and early-TRACE trials, 2026-12-15

The three trials in
`backups/phase5-ipc-cross-role-stress.au8id15l/` reused the exact
flashed loader and Linux artifacts from the positive cross-role
one-byte control. Each trial rebooted the board and ran
`head -c 65536 /dev/zero | wc -c`, then collected UART, retained
Flight Recorder, LP state and the diagnostic RWDT. The unchanged
LP profile stopped TRACE at its observed consumer read entry;
it was designed to qualify an early read prefix, not to cover the
final IPC boundary. `analyze-stress.py` reproduces the classifications
below from the archived UART and recorder.

| Trial | Functional 64 KiB | First-read TRACE gate | Key observation |
| --- | --- | --- | --- |
| 1 | FAIL | BLOCKED | No completion marker before RWDT. The recorder had 16 producer write returns and no consumer pipe read entry. The LP never saw a stop event, so it did not drain TRACE. ROM saved PC `0x49503bd4`. |
| 2 | FAIL | PASS for early consumer prefix | No completion marker before RWDT. The first consumer read entry was stop event 54; a checksum-valid 16 KiB ring retained one verified consumer read trap and vector prefix. Seven consumer read entries and six returns were recorded. ROM saved PC `0x49204240`, outside this early TRACE window. |
| 3 | PASS | FAIL for first-read identity | UART printed `65536` and `P4LPDONE 0`; recorder pipe-byte accounting passed. The first consumer read entry was event 24, before TRACE start event 27. The LP stopped at the second entry, event 34, so the first-read gate correctly rejected the capture. ROM saved PC `0x4817d528`. |

All three trials were executed. The aggregate functional result is
FAIL because two transfers did not complete before RWDT. No final
stalled ECALL was captured or attributed in these trials: trial 1
had no drained TRACE, trial 2 stopped at an early read, and trial 3
completed. The final-stall TRACE check is NOT TESTED for this profile;
the IPC cause remains INCONCLUSIVE. QEMU was NOT TESTED. The runner
restored five original flash regions with matching digests and
verified the original `6.18.0-p4linux-debug+` UART shell. The
81-file `physical-evidence.sha256` covers all three raw captures,
analysis, images, scripts and restoration logs.

The next diagnostic must retain TRACE through RWDT when the
consumer-read stop is absent or precedes a later stall. Qualify an
LP reset-triggered stop and FIFO drain first on a bounded positive
control, then require a checksum-valid final window and an
attributed ECALL in a stalled 64 KiB trial. Keep the existing
producer and consumer one-byte controls as separate regression
baselines.

## Reset-triggered LP TRACE drain control, 2026-12-15

Objective: qualify an LP-owned stop and FIFO drain when HP reset cause
changes during a bounded U-mode read ECALL loop. Acceptance required one
RWDT, LP observation of cause 9, an empty FIFO, a valid in-ring write
cursor, a checksum-valid 256-byte copy, and a decoded final ECALL with
the first two vector instructions. The standalone fixture ran from a
temporary `factory` image. The Linux image was copied byte-for-byte
from the cross-role one-byte control and was not executed as part of
the fixture. The runner verified all five original flash regions before
flashing and after restoration and checked the restored Linux UART
shell.

The first physical run in
`backups/phase5-ipc-trace-reset-drain.yupihwzc/` used 40,000 LP polls.
It reached `P4LP RESULT FAIL_RECOVERY`: LP phase was `TIMEOUT`, its
reset cause was zero, and no TRACE copy was made. CPU0 recorded
5,693,120 final-site ECALLs before RWDT, which occurred after the LP
deadline. This run is **FAIL** for the positive control and **NOT
TESTED** for post-reset drain. Its `physical-evidence.sha256` preserves
the source, build, UART and restoration logs.

The retry in
`backups/phase5-ipc-trace-reset-drain-retry.99pmkO4Y/` changed only
the finite LP poll limit to 2,000,000. Build and static checks were
**PASS**: RV32 ELF placement, LP/recorder disjointness, stack margin,
fixture and Linux vector words, and unchanged `vmlinux`. The physical
run observed exactly one RWDT (`rst:0x9`), LP phase `COMMITTED`, reset
cause 9, 5,688,442 final-site ECALLs, FIFO status `0x1`, zero raw TRACE
interrupt status, and a 256-byte copy. The UART words recompute to
FNV-1a checksum `0xf251cf4d`, matching LP's value. All 64 copied
words were nonzero. The recorder fingerprint stayed `0x613d02b4`.

The post-reset TRACE cursor read as `0x00000000`, outside the configured
`[0x4ff0df00, 0x4ff0e000)` ring. The fixture therefore reported
`FAIL_RECOVERY`; the complete positive control is **FAIL**. This
observation is consistent with the cursor register being reset before
LP can read it, but the precise reset-domain mechanism is **UNVERIFIED**.
The raw bytes alone cannot identify the ring head or attribute a final
ECALL. The final ECALL/vector decode is **BLOCKED** by the missing
cursor, and Linux 64 KiB testing was **NOT TESTED** in this iteration.
The cause of the native IPC stall remains **INCONCLUSIVE**. QEMU was
**NOT TESTED**. The runner restored all five original flash digests and
verified the original `6.18.0-p4linux-debug+` shell. The retry's
`physical-evidence.sha256` covers 43 source, image, raw capture, build
and restoration files; `trace-raw.bin` contains the unrotated 256 bytes.

Next: on the same standalone fixture, retain the last *pre-reset* TRACE
cursor alongside a monotonically counted LP sample and measure the
cursor's behavior at the reset boundary. Require an independently
validated ring head and decodable final ECALL prefix before transferring
this stop method to the native Linux 64 KiB workload.

## Pre-reset cursor measurement, 2026-12-15

The next standalone fixture in
`backups/phase5-ipc-trace-pre-reset-cursor.oqh5RVbM/` kept the same
U-mode loop, RWDT configuration and exact Linux image. The LP retained
the last in-ring cursor, the ECALL counter read after that cursor and
a monotonically increasing sample count. This adds three retained
32-bit stores per valid LP sample; its timing effect was not measured
against the prior fixture. No native Linux runtime code changed.

Acceptance for the *measurement* required one RWDT, LP committed cause
9, an in-ring pre-reset cursor, nonzero sample count, a final ECALL
count no smaller than the sampled count, an empty FIFO, a checksum-valid
256-byte copy and verified restoration. Build and static checks were
PASS: linked RV32 images, shared fields, LP/recorder separation, stack
margin, vector instructions and byte-identical `vmlinux`. The physical
measurement is **PASS** for those scoped criteria: the pre-reset cursor
was `0x4ff0df00`, sample count 380,247, sampled ECALL count 5,684,945,
and final count 5,684,947. The counter difference is two; the cursor
was read before that sampled counter and is not proven to be the exact
write head at reset. The LP observed cause 9, FIFO status `0x1`, zero
raw TRACE interrupt status and post-reset cursor `0x00000000`.
The 64 UART words recompute to the retained FNV-1a checksum
`0x515dc66f`; the Flight Recorder fingerprint stayed `0x26b1c109`.

The fixture's full recovery result was `FAIL_RECOVERY` because the
post-reset cursor remained outside the ring. An exploratory decode
using the pre-reset cursor as a candidate head returned `no_anchor`
and `framing_error`, with no attributed trap. It is **FAIL** as a
final-ECALL capture; exact ring-head recovery and final vector prefix
remain **BLOCKED**. The pre-reset cursor is a measured candidate, not
a validated substitute for the reset-lost hardware cursor. Native
Linux 64 KiB and QEMU runs were **NOT TESTED**. The runner verified all
five original flash digests and the restored
`6.18.0-p4linux-debug+` UART shell. `physical-evidence.sha256` covers
49 source, image, serial, raw-byte, analysis and restoration files.

Next: qualify a TRACE synchronization anchor and a recoverable ring
head in the standalone reset fixture. Require the candidate to decode
the final read ECALL and its first two vector instructions without a
framing gap before adopting reset-triggered capture in native Linux.

## Reset synchronization and pre-reset stop, 2026-12-15

The first follow-up in
`backups/phase5-ipc-trace-reset-sync.b44zdT6H/` enabled the previously
qualified packet-count synchronization mode at interval 16 while
leaving the 256-byte ring active until RWDT. Build, layout and image
identity checks passed. The board observed one RWDT, LP cause 9,
checksum-valid 256-byte retention, a pre-reset cursor `0x4ff0dff0`
and a final-to-sampled ECALL counter difference of four. The
post-reset cursor was again zero and the fixture returned
`FAIL_RECOVERY`. An offline scan of all 64 aligned candidate heads
found zero decodable synchronization anchors and zero vector prefixes.
Thus the active-until-reset recovery gate is **FAIL** for this profile;
exact head and final ECALL attribution remain **BLOCKED**. The runner
restored five flash digests and the original Linux UART shell.
The run's `physical-evidence.sha256` covers 49 files.

The second follow-up in
`backups/phase5-ipc-trace-pre-reset-stop.1ZpgP6g1/` retained the same
U-mode loop and Linux image, used a 1 KiB circular ring, and instructed
LP to stop and drain TRACE once the observed final-site ECALL counter
reached 5,600,000. This stop criterion belongs only to the standalone
positive fixture. LP stopped at 5,600,013 ECALLs with HP reset cause
still 1, retained cursor `0x4ff0e3d0` inside
`[0x4ff0e000, 0x4ff0e400)`, and drained FIFO status `0x1`.
The 1 KiB UART copy passed checksum `0x4a00d1a6` after 210,228
observed wraps. One later RWDT occurred; the original Flight Recorder
fingerprint stayed `0xe0744bd9`. The exact linked fixture ELF and the
stored cursor decode a synchronization packet, the latest traced
cause-8 read ECALL at `0x4ff013e8`, and consecutive vector instructions
at `0x4ff01400` and `0x4ff01404` without a gap between the trap and
those instructions. Build, RV32 layout and the scoped physical
stop/recovery/prefix gates are **PASS**. Five original flash digests
and the restored `6.18.0-p4linux-debug+` shell passed. Its
`physical-evidence.sha256` covers 47 source, image, serial, decoded
and restoration files.

CPU0 continued to 5,683,936 final-site ECALLs before RWDT, 83,923
after LP stopped TRACE. The decoded prefix is the **latest traced**
ECALL at the stop boundary; it is not evidence for the final ECALL
executed at reset. This pre-reset stop method has not been exercised
in a stalled native Linux IPC run. Native 64 KiB and QEMU are **NOT
TESTED** in these follow-ups, and the IPC root cause remains
**INCONCLUSIVE**. The increased ring size and LP stop criterion have
not been measured for timing interference against the earlier native
profile.

Next: adapt the qualified pre-reset stop to a native Linux diagnostic
deadline before RWDT, without an ECALL-count trigger. Repeat the
one-byte producer and consumer prefix controls on the unchanged Linux
image, then run bounded 64 KiB trials. A stalled trial must show a
valid head, synchronization and a role-attributed final ECALL/vector
prefix; an early prefix alone does not close the IPC cause.

## Native LP deadline stop, 2026-12-15

The normal diagnostic candidate in
`backups/phase5-ipc-trace-native-deadline.w3RQ1BKm/` adds a fallback
LP stop at sample sequence 1200, nominally 12 seconds after the
recorder ARM observation. Its existing consumer read-entry stop has
priority. The sequence was selected below the earliest observed
post-RWDT LP sequence (1530) in the preceding three trials; it is an
experimental margin, not a calibrated RWDT timebase. The retained LP
state records stop reason 1 for the read event or 2 for the deadline.
The exporter requires a matching event identity or deadline sequence,
respectively, in addition to the prior cursor, FIFO and checksum
checks. The Linux P4IMG, `vmlinux`, initramfs and DTB remained
byte-identical to the prior cross-role control. The LP context ring
was reduced from 51 to 48 entries to restore the audited stack margin:
the initial linked candidate had only 304 bytes and was not flashed;
the corrected candidate had 384 bytes, above the 352-byte minimum.
The first IDF build also had `P4_IPC_LP_OBSERVER` disabled because the
four required CMake options were omitted; it was discarded before
flashing. The corrected build and static preflight were **PASS**.

The corrected candidate passed one physical one-byte regression:
the pipe completed, producer and consumer vector counters returned,
TRACE stopped at consumer event 30 with reason 1, and its checksum-
valid 16 KiB ring decoded two consumer read ECALL/vector prefixes.
All 48 retained LP context samples passed their checks. This is
**PASS** for the scoped one-byte consumer control; a producer TRACE
prefix was not sought in this profile. The run is archived under the
normal candidate's `physical-evidence.sha256` (79 files).

Three 64 KiB trials reused exactly that loader and Linux image in
`backups/phase5-ipc-trace-native-deadline-stress.XmUxEaih/`.
All three were functional **FAIL** (no transfer completion before
RWDT). Each stopped at an early consumer read event, reason 1 and LP
sequence 6, and retained a verified early consumer prefix. The
deadline path was **NOT TESTED** by these normal-profile trials, and
none attributed the final producer read ECALL. The 106-file evidence
manifest preserves the raw UART, Flight Recorder, TRACE, analyses and
restoration logs.

To exercise the fallback directly, a separate temporary candidate in
`backups/phase5-ipc-trace-native-deadline-only.17fagiqT/` suppressed
only the consumer event stop in LP source. Its Linux image was still
byte-identical; the LP stack margin was 496 bytes. In one physical
64 KiB stall, LP stopped TRACE at sequence 1200 with reason 2, no
event stop, PC `0x49204240`, in-ring cursor `0x4ff18160`, FIFO `0x1`,
zero raw interrupt status and a checksum-valid 16 KiB copy
(`0xfc0bfb50`). The later RWDT saved the same PC. The bounded
pre-RWDT stop and recovery mechanism is **PASS** for this temporary
profile. The 80-file evidence manifest covers the build, static
checks, UART, decoded stream and restoration.
The generated build directories were removed after manifest checks;
the archived sources, `sdkconfig`, ELF/bin candidates and build logs
remain. Rebuild the loader with `P4_IPC_LP_OBSERVER`,
`P4_IPC_RETAINED_TRACE`, `P4_LINUX_BOOT` and `P4_LINUX_ENTER` all set
to `ON`.

The decoded stream contained one attributed consumer read trap at
`0x49504240` with the first vector instructions and no attributed
producer trap at the saved `0x49204240` EPC. The final producer
ECALL/vector attribution is **FAIL** for this capture. Absence of a
decoded packet does not establish whether the producer's final trap
was delivered: packet generation, retention and decoder coverage
remain alternative explanations. The native IPC cause is
**INCONCLUSIVE**. The normal profile's deadline fallback remains
**NOT TESTED** in an unforced trial. QEMU was **NOT TESTED**. Every
physical run restored the five original flash digests and verified
the original `6.18.0-p4linux-debug+` UART shell.

Next: use the LP Debug Assistant PC to stop TRACE after a bounded
stable observation at the mapped producer read EPC, before a long
kernel tail can displace the boundary. Qualify that stop condition
on a positive control before using absence or presence of a producer
trap to diagnose the stalled 64 KiB path. Preserve the 48-slot LP
context limit and the separate one-byte role controls.

## Native stable producer-PC LP stop, 2026-12-15

The normal candidate in
`backups/phase5-ipc-trace-native-stable.ctj0ox7Q/` samples the
Debug Assistant PC at the existing LP cadence. It requires ten
consecutive samples at the producer read EPC obtained from this run's
retained BFLT mapping, then rereads the PC and reset cause before
stopping TRACE. The consumer event stop keeps priority; sequence 1200
remains a fallback. The context ring was reduced from 48 to 44 slots
to preserve at least 352 bytes of LP stack. The four required IDF
options were enabled explicitly. Build and static preflight were
**PASS**: 444-byte stack margin, nonoverlapping retained TRACE SRAM,
and a verified native P4IMG. The Linux P4IMG, `vmlinux`, initramfs,
DTB and BusyBox are byte-identical to the preceding profile.

The first normal-profile one-byte run completed with both producer
and consumer vector counters and an event stop at sequence 6. Its
checksum-valid TRACE ring contained no decoded trap, so the one-byte
TRACE coverage gate was **FAIL**. A separate run with the identical
binary and Linux image in
`backups/phase5-ipc-trace-native-stable-retry.2/` completed and
retained one verified consumer read ECALL/vector prefix; the scoped
consumer control was **PASS** on that run. Both restored the five
original flash digests and the Linux UART shell. This variation is
an observed coverage limitation, not evidence that the first run
passed. The stable stop was **NOT TESTED** by either one-byte run.
Each one-byte archive has a verified 77-file
`physical-evidence.sha256` manifest.

The temporary stable-only profile in
`backups/phase5-ipc-trace-native-stable-only.3/` suppresses only the
consumer event stop to expose the stable condition. Its build used
the previously validated IDF build tree for an incremental LP change;
the base source was restored and its digest checked afterward. The
archived candidate and source differ from the normal profile only
by that temporary control. Static preflight was **PASS**, including
a 536-byte LP stack margin and unchanged Linux image.

In one physical 64 KiB stall, LP recorded reason 3 after ten matched
samples at `0x49204240`, stopped at sequence 16 before the 1200
fallback and RWDT, and retained cursor `0x4ff18ad0`, FIFO empty,
no raw interrupt and a checksum-valid 16 KiB copy (`0xd0066c73`).
The original host parser, preserved as `capture_cause_initial.py`,
rejected this copy because it counted zero
cursor wraps yet found written data after the stopped head. Cursor
polling can miss a complete lap. The corrected parser infers at
least one wrap from changed bytes beyond the head: the buffer was
filled with `0xa5` before TRACE was armed. An offline reanalysis of
the unchanged UART and TRACE records decoded one verified consumer
read prefix. Its result and parser digest are in
`board/capture/01-lp-65536/offline-analysis.json`. The scoped LP
stable-stop and ring-recovery mechanism is **PASS** for this one
stalled run. The original automated capture remains **FAIL** for its
host parser gate; the offline result does not erase that failure.

The producer vector counters were 13 entered / 13 returned, while
the consumer counters were 13 / 12 with the consumer EPC pending.
All 44 retained LP samples and the ROM saved PC showed the producer
read EPC. The stopped TRACE held no attributable producer trap.
Final producer ECALL/vector attribution is **FAIL** for this capture;
the IPC cause remains **INCONCLUSIVE**. The counters and sampled PC
are observations, not proof that the final producer trap was or was
not delivered.

A second physical 64 KiB run with the same firmware and corrected
parser in `backups/phase5-ipc-trace-native-stable-only-retry.4/`
completed the transfer. No ten-sample producer-PC interval occurred;
the fallback stopped at sequence 1200 with reason 2. That run is
**NOT TESTED** for the stable-stop condition and **FAIL** against the
stable-only trial gate. It demonstrates that the 64 KiB workload can
complete in this profile. Both 64 KiB runs restored the five flash
digests and the original Linux UART shell. QEMU was **NOT TESTED**.
The stalled and completed 64 KiB archives have verified 82-file and
81-file `physical-evidence.sha256` manifests, respectively. Generated
build directories are excluded. Source, candidate ELFs and images,
raw serial records, TRACE bytes, analyses and restoration logs are included.

Next: obtain a same-profile producer TRACE positive control and an
unambiguous wrap witness before interpreting a missing producer
packet as a trap-delivery failure. Repeat bounded stalled captures
only after these coverage controls pass; preserve the unchanged
Linux image and the separate event and deadline stop evidence.

## Stable-profile producer TRACE control, 2026-12-15

The isolated control in
`backups/phase5-ipc-trace-stable-producer-control.5/` reused the
44-slot stable-PC observer, recorder trigger, TRACE configuration,
decoder and exact Linux P4IMG from the preceding profile. Only the
LP event stop changed from consumer read entry (`0x0702`) to the
producer's first one-byte pipe write entry (`0x0704`). The host gate
checked the producer PID, event commit, one-byte argument and the
first two vector instructions. A corrected host parser treated
written bytes after the stopped head as evidence of a wrap when
cursor polling missed one. The candidate built with all four native
options enabled. Static preflight passed the 460-byte LP stack
margin, disjoint TRACE SRAM, RV32 P4IMG and synthetic producer gate.

On the physical ESP32-P4, the one-byte pipeline completed. Producer
and consumer vector counters returned 1/1 and 2/2. LP armed TRACE on
the producer user-return event 20 and stopped on its write-entry
event 21 at LP sequence 6. The retained 16 KiB copy matched the LP
checksum `0xe1754a72`, with FIFO empty, no raw overflow interrupt,
one observed cursor wrap and written bytes after the stopped head.
The decoder recovered the cause-8 trap at producer read EPC
`0x49204240`, handler `0x481825c0` and the first two vector
instructions without an intervening gap. Producer TRACE coverage is
**PASS** for this one-byte control. The observed cursor wrap and
the independent initialized-buffer suffix agree in this run;
whether a zero observed count in another run conceals additional
laps remains a limitation. The five original flash digests and
Linux UART shell were restored and verified. QEMU was **NOT TESTED**.
The archive's 78-file `physical-evidence.sha256` manifest passed.

This control establishes that the same diagnostic TRACE configuration
can capture a producer prefix when the LP closes the window at the
first write. It does not retroactively attribute the final producer
ECALL in the earlier stalled 64 KiB capture. The next bounded trial
should snapshot producer and consumer vector counters at the stable
LP stop, then compare that snapshot with the retained TRACE and the
post-RWDT counters. This distinguishes a missing trap-entry marker
at the stop from later execution after TRACE was closed.

## Vector counters at stable LP stop, 2026-12-15

The isolated diagnostic in
`backups/phase5-ipc-trace-native-stop-counters.OrkEam/` extends only
the temporary stable-only LP profile. Immediately after `TRACE_OFF`,
the LP reads each role's retained entered, returned and pending words
twice, with fences between passes. It also retains the recorder
generation before and after the reads, then checks the producer PC
and reset cause again. UART export happens after RWDT. This gives a
bounded snapshot before the FIFO drain; the two passes reveal a
changing role state rather than treating a mixed read as atomic.
The original 44-slot candidate failed the static stack gate at
340 bytes and was **not flashed**. Reducing the context ring to
43 slots gave 364 bytes, above the 352-byte minimum. The corrected
candidate built with the four required IDF options, passed P4IMG and
layout checks, and passed synthetic host checks including generation
mismatch rejection. The 12-byte margin above the static threshold
must be rechecked for any new compiler or LP layout. The Linux P4IMG
retained SHA-256
`f7e0567ceda98d9b4785b339bd41af379ed4cba83133cb4fe8b7d3e13e73bc40`.

The bounded physical run used three 64 KiB attempts under one
temporary flash. Attempts 1 and 2 completed the transfer and stopped
at the sequence-1200 fallback. They are **PASS** for functional
completion and **NOT TESTED** for the stable counter snapshot.
Attempt 3 stalled, stopped TRACE with reason 3 at LP sequence 16,
and recorded ten producer-PC matches. The 16 KiB copy had cursor
`0x4ff17b90`, one observed wrap, empty FIFO, no raw overflow and
checksum `0x4e1b53f8`. The two role snapshots were identical:

| Role | At LP stop: entered / returned / pending | After RWDT: entered / returned / pending |
| --- | --- | --- |
| Producer | `9 / 9 / 0` in both passes | `9 / 9 / 0` |
| Consumer | `9 / 8 / 0x49504240` in both passes | `9 / 8 / 0x49504240` |

The recorder generation was `1/1` across the snapshot, the second
PC read was `0x49204240`, and the reset cause was POWERON (`1`). All
43 later LP context samples and the ROM saved PC were at that
producer read EPC. The stopped TRACE decoded one consumer read
ECALL/vector prefix and no attributable producer prefix. The scoped
counter snapshot and stable LP stop are **PASS** for this stalled
run. Producer prefix attribution is **FAIL** for this capture and
the IPC cause remains **INCONCLUSIVE**. The counters establish that
no new producer vector entry marker was recorded between LP stop
and RWDT. They do not distinguish a trap that was never taken from
execution stalled before the entry marker.

The as-run host parser rejected attempt 3 because it read the
recorder capacity at byte offset 20 as though it were the generation;
the ABI places generation at offset 24. The original parser is
preserved as `capture_cause_initial.py`. A corrected offline
reanalysis of the unchanged UART and recorder records produced
`offline-analysis.json` for all three attempts. The original
automated capture gate remains **FAIL**; its corrected offline
counter and TRACE analysis is **PASS** for the scoped snapshot.
The five original flash digests and the Linux UART shell were
restored and verified. QEMU was **NOT TESTED**. The archive's
119-file `physical-evidence.sha256` manifest passed.
The counter-snapshot source remains in this isolated archive. The
normal event-stop profile with these additional fields and a
one-byte regression is **NOT TESTED**; integrate the source only
after that regression and a fresh stack audit.

The existing attempt-3 reset output records the CPU0 saved PC but no
CPU0 `mstatus` or `mcause`. All 43 later LP samples contain PC and
PC-after `0x49204240`, SP `0x4928ddc0` and last-PC-before-exception
`0x4920423c`; these registers do not identify the current privilege
mode or exception cause. The local ESP-IDF `assist_debug_reg.h`
defines CPU0 recorded PC, SP and last-PC-before-exception registers,
but no recorded `mstatus` or `mcause` field. The next probe therefore
needs a documented way to observe trap entry before the existing
vector counter update, with a separate positive control for timing
and noninterference. The additional LP reads were not separately
measured for timing interference; the stopped 16 KiB copy and the
post-RWDT recorder passed their integrity checks in the stalled run.

Next: compile the archived snapshot source with the normal event
stop enabled, repeat its one-byte control with both role counters
and a consumer TRACE prefix on the unchanged Linux image, and
recheck the 352-byte LP stack gate. Preserve the separate producer
write-entry prefix control as its scoped baseline. Only then
integrate that source into the versioned loader. A later
trap-entry probe must distinguish failure to take the producer ECALL
from a stall before the current vector marker without relying on the
post-RWDT TRACE head.
