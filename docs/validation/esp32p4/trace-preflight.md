# CPU0 TRACE preflight — 2026-12-14

| Field | Value |
| --- | --- |
| Requirement | [ADR-0021](../../decisions/ADR-0021-ipc-vector-instruction-trace.md) isolated observation of the vector prefix |
| Verification class | Host decoder and archived BSP binary inspection |
| Baselines | ESP32-P4 revision v1.3 CPU0 autonomous BSP and the [physical BFLT role capture](phase5-ipc-retained-trace.md#physical-qualification-of-the-bflt-role-records) |
| Evidence | Local archive `backups/trace-preflight.lBS5Zf/` |
| Result | Host fixture decode and runtime code mapping PASS. ESP32-P4 TRACE acquisition and RWDT recovery NOT TESTED. |

## Decoder and capture format

Espressif documents Efficient Trace 2.0 for ESP32-P4 and the
ESPT and trace-note containers accepted by its decoder. The
upstream test inventory lists an ESP32-P4 ELF for instruction
comparison. Its captured traces are from other targets. The
host test therefore used two upstream ESP32-C5 Efficient Trace
2.0 fixtures. The 0.3.0 PyPI wheel matched its published SHA-256
and ran from a local Python package directory with the wheel
hashes recorded. No ESP-IDF or compiler version changed.
[Decoder and chip support](https://github.com/espressif/esp-riscv-trace)
[Fixture provenance](https://github.com/espressif/esp-riscv-trace/blob/061d68a44cad994e8839dd646ce26cc256f4932e/tests/README.md)

The explicit-stop fixture reported 48,431 instructions and
three syncs. The panic fixture reported 16,482 instructions,
25 syncs and two traps. Both verified the app ELF digest and
reported trace gaps. An exit-zero decoder result alone is
insufficient. The future CPU0 check needs a continuous window
across the target ECALL and vector, with no gaps inside that
window. The ESPT parser in the pinned decoder requires a
snapshot descriptor, encoder parameters, core descriptor and
buffer. Preserve the observed cursor and FIFO/overflow state
with the raw capture. A UART transfer of the bytes alone leaves
the decoder's input incomplete.

## Reference ECALL and runtime map

The archived autonomous BSP capture verifies the positive U-mode
ECALL and cause 8. The payload is copied from the application ELF
to PSRAM. The linked ECALL is at `0x4ff054c8`, offset `0x28`
within the payload, and the board reported runtime PC
`0x48010028`. The archived M-mode vector enters at
`0x4ff021c0`. The U-mode branch reaches its first frame store
at `0x4ff021e4` and stores the incoming SP at `0x4ff021ec`.
Regenerate these addresses from the actual prototype ELF and
its captured payload base before validating a new capture.

The local `prepare-overlay.sh` extracts all 332 payload bytes
from the verified ELF and builds a host-only executable ELF
segment at the runtime PSRAM address. The layered decoder image
read all 332 bytes and verified the expected instruction words
at the runtime ECALL, vector entry and both stores. The
original ELF remains the application identity. The overlay
only supplies the copied code for this bounded decode window.
Any window entering ROM also needs verified ROM code coverage.

## First physical test design

The revision v1.3 TRM describes the encoder AHB writer targeting
internal SRAM. Select a dedicated, linker-reserved internal
SRAM buffer and verify bounds, CPU0 routing, alignment, end
address semantics, and behavior on full or overflow before
programming the prototype. The LP RAM Flight Recorder is an
independent retention baseline. TRACE DMA access to LP RAM and
survival of the selected internal SRAM through the loader path
remain unverified.
[ESP32-P4 revision v1.3 TRACE](https://documentation.espressif.com/esp32-p4-chip-revision-v1.3_technical_reference_manual_en.pdf#page=159)

In the first run, start CPU0 capture immediately before the
deterministic U-mode control. Keep the CPU halt and FIFO stall
features disabled. Stop the encoder in the bounded diagnostic
path, wait for the FIFO to drain with a finite timeout, and
export the raw buffer and its metadata. Require the synchronous
U-mode ECALL, the correct entry PC, and reconstruction through
the first frame store and saved SP store. Reject an unknown
cursor, overflow, or a gap within the required window.

In a separate run, compare the stopped, drained buffer and cursor
against their pre-reset fingerprints after one diagnostic RWDT
reset, before reinitializing TRACE. This proves only the stopped
capture path. A later live-capture control must show recovery of
a trace that was still active at the reset boundary before TRACE
can qualify a spontaneous IPC stall. Record a separate result
for buffer bytes, cursor metadata, ROM or loader overwrite, and
packet reconstruction. No MMIO or flash changes were made in
this preflight.

## Related integration evidence

The two auxiliary BFLT role builds from the previous session
finished. Both have an effective config identical to the tested
incremental build and matching allocated executable section
bytes. Their whole Images have distinct SHA-256 digests. The
archived incremental P4IMG remains the physical reference.

## Isolated CPU0 prototype

The opt-in `P4_CPU_TRACE_TEST` loader option requires the
autonomous single-core U-mode profile. It uses ESP-IDF 5.5.1
register definitions and the existing cache HAL. SDK reference
code at `c66245e0ae0` independently confirms the last-word
bound, the clock gates and the stop-before-drain order.
[ESP32-P4 TRACE low-level reference](https://github.com/espressif/esp-idf/blob/c66245e0ae0/components/esp_hal_debug_assist/esp32p4/include/hal/riscv_trace_ll.h)
[ESP-IDF TRACE buffer configuration](https://github.com/espressif/esp-idf/blob/c66245e0ae0/components/esp_riscv_trace/src/esp_riscv_trace.c)

The linker places the 4096-byte DMA-aligned test buffer at
`[0x4ff153c0, 0x4ff163c0)` in internal DRAM. The diagnostic
writes back and invalidates the buffer before capture and
invalidates it after FIFO drain. It configures linear mode and
full addresses, keeps interrupt delivery and encoder stall
disabled, and arms immediately before the existing U-mode
entry. The validated test ECALL case commands stop after the
frame has been saved and before logging. The poll has a finite
1 ms delay budget. UART export happens after the controlled
return, with cursor, FIFO and raw interrupt status. The host
extractor rejects an incomplete frame, offset discontinuity,
invalid cursor, overflow or bytes past the reported cursor.

The prototype built with ESP-IDF 5.5.1 and GNU GCC 14.2.0. The
ELF and ESP image checksum passed. The linked handler calls
the IRAM stop routine. The host resolved the exact candidate's
runtime `0x48010028` ECALL and linked vector `0x4ff021c0`
through first store `0x4ff021e4` and incoming SP store
`0x4ff021ec`. Synthetic UART extraction and rejection checks
passed. The archived loader image digest is
`563d801cd2b30dc376884bde48e21018d2e837b30ad98f236549997210f69340`.

| Check | Result | Evidence |
| --- | --- | --- |
| Prototype build and binary inspection | PASS | Local archive `backups/trace-prototype.T46sqp/`, final build log, linked disassemblies and candidate hashes |
| UART frame extraction | PASS | Synthetic complete frame, truncated frame, missing record, overflow and cursor mismatch checks |
| Physical native acquisition and decode | NOT TESTED | Requires authorized factory flash and a decoder-compatible envelope for the raw UART capture |
| RWDT persistence | NOT TESTED | Separate qualification after normal capture |

### First board run

The local wrapper at `backups/trace-prototype.T46sqp/run-board.sh`
verifies candidate and recovery hashes and the board identity.
With owner authorization, run it from the project root using
`bash backups/trace-prototype.T46sqp/run-board.sh`. It writes
the candidate app only to the existing factory slot at
`0x10000`, verifies it, and resets via the same 115200 baud UART
harness used for the autonomous reference. The monitor archives
`trace-uart.log`, then extracts `trace.bin` and
`trace-metadata.json`. Its lab acceptance requires one POWERON,
cause 8, `[USER] SUCCESS`, `[TEST] SUCCESS`, and one complete trace
frame. Preserve any failure log. The wrapper restores and checks
the entire original factory partition and verifies the Linux
and partition-table digests on either outcome.

Acquisition is only the first hardware boundary. Before claiming
vector execution, wrap the raw trace and measured metadata in a
decoder-compatible container with the verified ESP32-P4 encoder
parameters, then apply the continuous-window criteria above. The
current firmware does not arm RWDT or export any capture after
reset.

### Physical CPU0 capture — 2026-12-14

The owner authorized the first standalone capture. The candidate
factory span verified on the ESP32-P4 revision v1.3 board, and the
autonomous BSP printed `[USER] SUCCESS` and `[TEST] SUCCESS`.
TRACE returned an internal DRAM buffer starting at `0x4ff153c0`
with its cursor at `0x4ff154c0`. The 256-byte recorded prefix
had FIFO status 1 and raw interrupt status 0. The Python extractor
preserved all 4096 bytes and the cursor metadata.

The local ESPT v1 adapter used the Espressif ESP32-P4 encoder
parameters, the measured buffer position, and the exact candidate
ELF digest. Espressif decoder 0.3.0 reported an ELF digest match,
172 instructions, two syncs, one trap and two gaps. Both gaps
were outside the acceptance window. The decoded synchronous
U-mode ECALL at `0x48010028` reported cause 8 and handler
`0x4ff021c0`. The consecutive vector instructions covered the
first frame store at `0x4ff021e4` and incoming SP store at
`0x4ff021ec`, with no intervening gaps. `window-check.log`
records the verified sequence. **PASS for standalone acquisition
and decoding of the known exception window.** RWDT recovery
remains NOT TESTED for both stopped and active captures.

The wrapper restored the original factory partition and verified
its digest, the Linux partition digest and the partition table
against preflight. Evidence is recorded in
`backups/trace-prototype.T46sqp/physical-evidence.sha256`.

## Stopped TRACE recovery candidate

The first physical capture used a buffer in the app image's
file-backed `.dram0.data` section. Loading the same factory image
again necessarily rewrites that interval. Comparing this buffer
across a reset would conflate the bootloader write with SRAM
retention.

`P4_CPU_TRACE_RWDT_TEST` requires `P4_CPU_TRACE_TEST` and places
only the TRACE buffer in internal `.noinit`. The built ELF has a
64-byte aligned, 4096-byte NOBITS interval at
`[0x4ff16c80, 0x4ff17c80)`. The serialized app segments, archived
resident bootloader segments and audited bootloader BSS do not
overlap this range. This static check cannot establish what the
ROM or hardware does to SRAM during the reset.

On a POWERON boot, repeat the known ECALL, stop and drain TRACE,
and export the full buffer and cursor. After the autonomous
U-mode control succeeds, the candidate arms the same 1500000-tick
RWDT stage-zero system reset used by the standalone Flight Recorder
tests. The other stages are disabled. The loader expects one
`HP_SYS_LP_WDT_RESET` (`0x09`). On that boot, it reads the encoder
registers after enabling their clocks, before reprogramming the
encoder or initializing the buffer. It invalidates the CPU data
cache and exports the same bounded interval. It then halts without
rearming. The UART host retains the first buffer and position, so
the test requires no additional LP RAM metadata and does not
overwrite the Flight Recorder slot.

The host reports separately whether all 4096 bytes match, whether
the raw cursor matches and whether the recovered encoder is idle.
A lost cursor with matching bytes supports stopped-buffer recovery
using the pre-reset host metadata only. An active trace has no
such stop-time measurement and needs its own control. A reset
outside the expected sequence, incomplete frame or recovery
cache failure invalidates the corresponding comparison.

| Check | Result | Evidence |
| --- | --- | --- |
| Incremental ESP-IDF 5.5.1 build, image checksum, and linked NOLOAD layout | PASS | Local archive `backups/trace-rwdt-stopped.E4dN8A/` |
| Pre-reset and post-reset comparison logic | PASS | Actual prior TRACE frame plus synthetic matching recovery, data loss, cursor loss and repeated reset inputs |
| Stopped-buffer SRAM and cursor retention on ESP32-P4 | NOT TESTED | Requires authorized factory flash and reset |

With explicit owner authorization, run
`bash backups/trace-rwdt-stopped.E4dN8A/run-board.sh` from the
repository root. The wrapper verifies the candidate and recovery
images and the board identity, temporarily writes only the factory
slot at `0x10000`, and monitors UART at 115200 baud. It restores
factory and verifies the full factory and Linux digests and the
partition table after either result. If the test times out or
reports a failure, keep the full UART and restore logs before
retrying. The candidate BIN digest is
`438280c537798c87df682d2dd9a60ec513e23a1c3396e0b28fe869386b8848dd`.

### First stopped TRACE RWDT run

The authorized prototype at
`backups/trace-rwdt-stopped.E4dN8A/` passed the U-mode control and
recorded a valid 256-byte TRACE prefix. Offline decoding of that
pre-reset buffer confirmed the expected synchronous ECALL, vector
and SP store with no gap in the required window.

The UART recorded POWERON, the intended `0x09` reset, then an
unexpected `0x10` chip LP watchdog reset. After `0x09`, the SDK
loaded the factory app and reached its PSRAM memory-test success
line. It never emitted the TRACE post-reset header. After
`0x10`, the diagnostic reported an unexpected reset reason and
halted. **FAIL for the single-reset boot criterion. SRAM and
cursor retention are INCONCLUSIVE.** The wrapper restored
factory and verified it, Linux and the partition table against
preflight. See `physical-evidence.sha256`.

This symptom matches the qualified DEBUG96 and IPC startup
failure. The specific Timer Group 0 APB state was not captured in
this run. The corrective candidate calls the existing
`p4_rwdt_apb_recover()` and `p4_rwdt_apb_restore()` helpers around
the unmodified SDK `esp_clk_init()` only in the stopped TRACE
RWDT profile. A single-reset repeat is needed before comparing
the recovered SRAM and cursor. [Qualified APB recovery](debug96-timg0-apb-recovery.md)

The APB recovery retry built with the same configuration. The
link map confirms that SDK CPU startup resolves the clock wrapper,
which calls the original `esp_clk_init()`. The SRAM interval is
unchanged and outside the app image segments. The candidate BIN
digest is
`bd3579ac1e3eee554644742df20c567896afd62de5d2e0ababbeefc1e7279d8c`.
The retry uses the same UART comparator and full partition
restoration procedure. Its local entry point is
`bash backups/trace-rwdt-stopped-apb.BIgYl0/run-board.sh`.

### Stopped TRACE repeat with APB recovery

The authorized retry on ESP32-P4 revision v1.3 ran the
autonomous U-mode control and produced one `0x09` RWDT reset.
The loader reached the recovery export without a second reset.

| Check | Before RWDT | After RWDT | Result |
| --- | --- | --- | --- |
| Internal SRAM capture at `[0x4ff16c80, 0x4ff17c80)` | 4096-byte buffer | All 4096 bytes match | PASS |
| Hardware cursor | `0x4ff16d80`, 256-byte prefix | `0x00000000` | FAIL |
| Encoder state | FIFO 1, raw interrupts 0 | FIFO 1, raw interrupts 0 | Idle |
| Known ECALL through SP store | Continuous decode | Same continuous decode using the host's measured pre-reset cursor | PASS with pre-reset metadata |

Using the pre-reset cursor on the byte-identical recovered SRAM
produced an identical ESPT file and decoded target window. This
qualifies only reconstruction of the stopped capture with host
metadata. Recovering a live capture requires an independent,
validated way to bound and order its bytes after the hardware
cursor is lost. No active TRACE reset or Linux IPC experiment
was run.

The strict comparator returned failure because it requires hardware
cursor retention. The wrapper restored the original factory image
and verified it, Linux and the partition table against preflight.
The UART, comparison, both decodes and restoration are covered
by `backups/trace-rwdt-stopped-apb.BIgYl0/physical-evidence.sha256`.

## Active TRACE recovery candidate

`P4_CPU_TRACE_ACTIVE_TEST` adds an opt-in control to the stopped
RWDT profile, including its qualified APB startup recovery.
The candidate arms the same one-shot RWDT before starting TRACE.
The verified U-mode ECALL saves the usual trap frame. The handler
samples the working encoder's cursor, FIFO and flags into a separate
cache-aligned SRAM witness and parks in an IRAM `wfi` loop with
machine interrupts masked. This profile leaves TRACE running and
keeps UART quiet between trace start and the watchdog reset. An
unexpected return from the park loop fails the control.

The capture SRAM and the witness occupy
`[0x4ff16cc0, 0x4ff17cc0)` and
`[0x4ff16c80, 0x4ff16cc0)`, respectively. Both are `.noinit`
NOBITS and have no overlap with the serialized candidate or
resident bootloader segments or audited bootloader BSS. The
capture buffer begins with a known fill byte and uses linear mode
with no auto-restart. Recovery exports raw SRAM before
reinitializing the encoder. The comparator derives a conservative
decode limit from the last word that differs from fill, with at
least 64 unchanged bytes at the end. This is a lower bound, since
a trace word could equal the fill. The witness verifies the
encoder was working and serves only as a cross-check on that
bound. The recovered hardware cursor and witness cursor are not
used as the decoder length.

Accept this bounded control only for one `0x09` reset, a ROM saved
PC inside the linked park routine, a working and non-overflowed
pre-reset witness, an idle recovered encoder, a bounded capture
prefix, and a continuous cause-8 decode from the ECALL through the
saved-SP store. A partial packet or gap after that window has
separate provenance. A gap inside it, a missing witness, an
unexpected reset, or an exhausted buffer leaves the active control
unqualified. This linear test does not qualify a circular trace or
an unbounded Linux stall.

| Check | Result | Evidence |
| --- | --- | --- |
| ESP-IDF 5.5.1 build, linked park and buffer layout | PASS | Local archive `backups/trace-rwdt-active.bB1JFJ/` |
| Conservative prefix inference and malformed-frame rejection | PASS | Host fixtures using archived TRACE bytes and synthetic reset metadata |
| Active recovery and vector decode on ESP32-P4 | NOT TESTED | Requires authorized factory flash and reset |

The candidate BIN digest is
`b4726d2e43e239deb6a6753ee0df212040d971196d7f6463e9cf945544b6ba08`.
With explicit owner authorization, run
`bash backups/trace-rwdt-active.bB1JFJ/run-board.sh` from the
repository root. The wrapper verifies the current partition
digests and board identity, temporarily writes only factory at
`0x10000`, captures the two boots over UART at 115200 baud and
restores the original factory partition. It verifies factory,
Linux and the partition table on either outcome. Preserve the
raw log and run `decode-active.sh` on a valid recovery frame
before assigning the physical outcome.

### Physical active TRACE recovery

The authorized ESP32-P4 revision v1.3 CPU0 run produced one
`0x09` RWDT reset. ROM saved PC `0x4ff05d38` is inside the
linked park routine. The retained witness recorded an active
encoder at cursor `0x4ff16d90`, FIFO status 3, and raw interrupt
status 0. No pre-reset stop or trace dump was recorded.

The actual hardware cursor read zero after reset. The last
changed word provided a conservative 576-byte decode prefix
and the remaining 3520 bytes retained the fill pattern. The
decoder used that bound independently of the witness cursor.
It reported 223 instructions, two syncs, one trap and five
gaps. The known cause-8 ECALL at `0x48010028` decoded through
the vector at `0x4ff021c0` and the incoming SP store at
`0x4ff021ec`, with no intervening gaps. This is a PASS for
active recovery in the bounded linear CPU0 control. It does
not establish an exact final cursor or qualify a circular
capture, general workload tracing or Linux IPC.

The original factory partition was restored. The factory,
Linux and partition-table digests matched preflight. Evidence
is in `backups/trace-rwdt-active.bB1JFJ/physical-evidence.sha256`.

## Comparator window control

`P4_CPU_TRACE_FILTER_TEST` adds a default-off standalone profile
to qualify the CPU0 TRACE instruction-address comparator before
using it on the Linux stall. Mode 3 with equal instruction-address
matches is intended to trace from the primary match through the
secondary boundary. The first candidate requests both match
notifications, checks MMIO readback, and uses a 4096-byte linear buffer
at `[0x4ff15440, 0x4ff16440)`. It uses the existing stop, drain, and
UART export path after the known ECALL. The two assembly symbols
label existing instructions. The profile excludes diagnostic RWDT
reset to test the comparator independently.
[Comparator modes](https://documentation.espressif.com/esp32-p4-chip-revision-v1.3_technical_reference_manual_en.pdf#page=172)
[Comparator registers](https://documentation.espressif.com/esp32-p4-chip-revision-v1.3_technical_reference_manual_en.pdf#page=186)

The linked payload places the primary match at the first instruction
of the `a7` setup at runtime PC `0x48010020`, followed by the ECALL
at `0x48010028`. The secondary match is at `0x4ff021f0`, immediately
after the incoming SP store at `0x4ff021ec`. The CPU0 vector begins at
`0x4ff021c0`. The linked instructions and relocated payload bytes
were checked against the exact candidate ELF.

The archived Linux BusyBox BFLT places the producer read setup and
ECALL at text offsets `0x41fc` and `0x4200`, and the consumer ioctl
pair at `0x3b92` and `0x3b94`. The ioctl setup uses a compressed
instruction. No BFLT relocation touches either pair. The archived
Linux vector's next instruction after saving the incoming SP is
`lw sp,24(tp)` at ELF address `0x181c14`. A later Linux profile must
derive the actual addresses from the chosen role's load address and
the exact loaded kernel. It also needs a positive control for each
target, and must account for repeated matches, full buffers and
gaps before interpreting a stalled trace.

| Check | Result | Evidence |
| --- | --- | --- |
| ESP-IDF 5.5.1 build, image checksum, linked markers, and SRAM buffer placement | PASS | Local archive `backups/trace-filter-window.CCN06G/` |
| Window checker accepts the expected sequence and rejects an out-of-window instruction | PASS | Host fixture derived from an archived unfiltered decode, `host-fixture-check.log` |
| Physical comparator notifications | PASS | Both comparator PCs reported in the raw packets |
| Physical comparator window with notifications enabled | FAIL | 22 instructions before the primary and 141 after the secondary |

From the repository root, activate the pinned ESP-IDF environment
with `. third-party/esp-idf/export.sh`, then build with the archived
`sdkconfig` in a fresh build directory:

```bash
run="$PWD/backups/trace-filter-window.CCN06G"
idf.py -C bootloader/esp32p4 -B "$run/rebuild" \
  -D "SDKCONFIG=$run/sdkconfig" \
  -D P4_CPU_TRACE_TEST=ON -D P4_CPU_TRACE_FILTER_TEST=ON \
  -D P4_CPU_TRACE_RWDT_TEST=OFF -D P4_CPU_TRACE_ACTIVE_TEST=OFF build
```

The verified candidate BIN SHA-256 is
`c2d37b1174c17ba60a1afb8f0df6f1d221ebeed4f6acdb22e094c6f22155137e`.
With explicit authorization, run
`bash backups/trace-filter-window.CCN06G/run-board.sh`. The wrapper
checks the board identity and original partition digests, temporarily
writes factory at `0x10000`, verifies the write, resets into the
control, and captures UART at 115200 baud. On exit it restores factory
and verifies the partition table, factory, and Linux against the
originals. The recovery image is `factory-before.bin` in the same
archive.

Run `bash backups/trace-filter-window.CCN06G/decode-filter.sh` after
the UART export. Acceptance requires a single power-on boot,
successful autonomous and U-mode controls, exact comparator PCs, a
valid cursor and drained FIFO without full or overflow, and a cause-8
trace continuous from the linked primary match through the incoming
SP store. The secondary match may appear as the final instruction.
Decoded instructions outside those bounds, missing required PCs, a
gap inside the window, or an unexpected reset fail the control.

### Physical result with notifications enabled

The authorized ESP32-P4 revision v1.3 CPU0 run booted once
with reset reason `0x01`. The timer rearm stress, U-mode, and
autonomous controls passed. TRACE exported a 272-byte capture prefix
with an empty FIFO and no full or overflow flag. The decoder verified
the application ELF and reconstructed the cause-8 ECALL continuously
through the incoming SP store. Raw packet 5 at byte 52 notified the
primary PC `0x48010020`. Packet 9 at byte 90 notified the secondary
PC `0x4ff021f0`.

The decoder reconstructed 173 instructions in total, including 22
before the primary match and 141 after the secondary. The strict
window check failed. The revision v1.3 TRM distinguishes notification
from instruction filtering: the notification setting can bypass
qualification. The minimal retry clears both notification bits and
keeps the validated comparator PCs, match mode and capture mechanism.
The retry needs a separate physical run before Linux integration.
[TRM filter configuration](https://documentation.espressif.com/esp32-p4-chip-revision-v1.3_technical_reference_manual_en.pdf#page=173)

The wrapper restored factory and verified all three original flash
digests. The raw UART, extracted bytes, decoder output, notification
check and restoration logs are covered by
`backups/trace-filter-window.CCN06G/physical-evidence.sha256`.

### Qualification retry with notifications cleared

The ESP-IDF 5.5.1 build passed. The linked candidate writes and
checks comparator control value `0x00030000`, confirming mode 3
with both notifications disabled. The comparator addresses,
payload bytes, vector prefix and buffer placement match the first
candidate. The image checksum and embedded validation hash passed.
The BIN SHA-256 is
`7d990417ed9c0ab17a62350f423dfd7c5dc216c5fafd46783034994fdfb5119e`.
The build command above applies with
`run="$PWD/backups/trace-filter-qualify.JXCfid"`.

With owner authorization, run
`bash backups/trace-filter-qualify.JXCfid/run-board.sh` and then
`bash backups/trace-filter-qualify.JXCfid/decode-filter.sh`.
The flash offset, UART settings, restoration procedure and strict
decoded-window criteria are the same as the first candidate.
The build artifacts and static evidence are covered by
`backups/trace-filter-qualify.JXCfid/preflight.sha256`.

The authorized physical retry passed on ESP32-P4 revision v1.3 CPU0.
There was one `0x01` boot. The timer rearm stress and the U-mode
and autonomous controls passed. TRACE stopped with an 80-byte
capture prefix, a drained FIFO and clear full and overflow flags.
The exact ELF decode contains 10 instructions, beginning at the
primary match in U-mode at `0x48010020` and ending at the secondary
match at `0x4ff021f0`. It includes the cause-8 ECALL at
`0x48010028` and the saved-SP store at `0x4ff021ec`. The two
decoder gaps bracket the capture. There are no gaps or unexpected
instructions inside the window.

The original factory partition was restored. The factory, Linux
and partition-table digests matched preflight. Evidence is in
`backups/trace-filter-qualify.JXCfid/physical-evidence.sha256`.
This qualifies one filtered standalone ECALL with a software stop.
Filtered capture across RWDT, repeated comparator windows and a
stalled Linux IPC trace remain untested.

## Filtered capture across RWDT

The combined standalone control enables the qualified comparator
with notifications cleared and uses the existing active RWDT
profile. The filter closes at the secondary PC after the incoming
SP store. The known ECALL handler checks its frame and enters the
existing IRAM park routine with the TRACE trigger still on. The
reset path exports retained bytes and a pre-reset witness before
reinitializing the encoder. The watchdog setup and clock recovery
are the same as in the active control.

The ESP-IDF 5.5.1 build and binary checks passed. The linked
comparator PCs, payload bytes and vector prefix match the stopped
filtered control. The buffer occupies `[0x4ff16cc0, 0x4ff17cc0)`
and the witness occupies `[0x4ff16c80, 0x4ff16cc0)`, both in
`.noinit` and clear of the serialized images and audited BSS.
The park routine occupies `[0x4ff05d02, 0x4ff05d62)`.

```bash
. third-party/esp-idf/export.sh
run="$PWD/backups/trace-filter-rwdt.bHytTz"
idf.py -C bootloader/esp32p4 -B "$run/rebuild" \
  -D "SDKCONFIG=$run/sdkconfig" \
  -D P4_CPU_TRACE_TEST=ON -D P4_CPU_TRACE_FILTER_TEST=ON \
  -D P4_CPU_TRACE_RWDT_TEST=ON -D P4_CPU_TRACE_ACTIVE_TEST=ON build
```

The candidate BIN SHA-256 is
`ae7870e757afee5d276e25370ccd10732d35c0356822a4da7790b26b221c35e9`.
With separate owner authorization, run
`bash backups/trace-filter-rwdt.bHytTz/run-board.sh` and then
`bash backups/trace-filter-rwdt.bHytTz/decode-filter.sh`.
The runner verifies board identity and candidate and recovery
digests, writes only the factory slot at `0x10000`, verifies the
write and records UART at 115200 baud. Its exit handler restores
`factory-before.bin` from the archive and verifies factory, Linux
and the partition table against preflight.

Accept one `0x01` boot and one `0x09` RWDT reset, a ROM saved PC
in the linked park routine, a working and non-overflowed pre-reset
TRACE witness, an idle recovered encoder, and a bounded prefix
derived from the last word that differs from fill. Require the exact
ELF decode to start at the expected U-mode primary, include the
cause-8 ECALL and saved-SP store, and end at the secondary match
with the qualification-end packet and no interior gaps. Any extra
reset, loss of trace, or decode outside the window fails the control.
Repeated matches and recovery when the second comparator is never
reached remain outside this control.

### Physical result with TRACE armed

The authorized ESP32-P4 revision v1.3 CPU0 run produced one
`0x01` boot and one `0x09` RWDT reset. The timer rearm stress
passed. The ROM saved PC `0x4ff05d58` lies in the park routine
reached by the ECALL handler after its frame checks. The retained
witness recorded cursor `0x4ff16d00`, FIFO status `0x3` (working
and empty) and zero interrupt flags. The recovered hardware
cursor was zero. The first 64 SRAM bytes matched the stopped
filtered reference byte-for-byte, and all remaining 4032 bytes
held the fill pattern. The host used the last changed word,
independently of the witness, as its 64-byte decode bound.

The exact ELF decode recovered the cause-8 ECALL, vector entry
and its first conditional branch. It then hit a partial packet
at offset 57 with seven of eight bytes available. The next byte
in the stopped reference completes that packet and precedes the
qualification-end packet. Recovery through the SP store is
**FAIL** for this configuration, even though the handler reached
the park routine. The pre-reset cursor already ended at byte 64,
so the evidence points to the active capture ending before the
complete packet was committed to SRAM. The data do not establish
which part of the encoder or writer held the missing bytes.
Do not extend the decode bound using fill or bytes borrowed from
the stopped reference.

Factory was restored and all three region digests matched.
The host fixture, target logs, raw bytes and strict failed
decode are archived under `backups/trace-filter-rwdt.bHytTz/`.
Static and target evidence are covered by `preflight.sha256`
and `physical-evidence.sha256`.

A follow-up can isolate `TRACE_RESET_ENA`. The ESP32-P4
revision v1.3 TRM describes reporting the last instruction and
ending the trace on a hart reset when this bit is enabled. Whether
the diagnostic RWDT gives the encoder time to commit those bytes
before its own reset, or permits post-reset writes before export,
requires measurement. Use the same filtered control and require
the complete original window, its closing packet and a single
RWDT reset. Linux attribution remains gated on complete evidence.
[TRACE reset behavior](https://documentation.espressif.com/esp32-p4-chip-revision-v1.3_technical_reference_manual_en.pdf#page=172)

### Hart reset signal candidate

`P4_CPU_TRACE_RESET_SIGNAL_TEST` is default-off and requires the
filtered active RWDT control. It adds only `TRACE_RESET_ENA` to
the pre-capture encoder configuration and checks the full register
readback. Recovery samples `TRACE_CONFIG` before exporting the
buffer to distinguish the recovered configuration from the
configuration that was in force before reset. The comparator
addresses, fill pattern, watchdog, and acceptance criteria are
the same as for the combined control.

The ESP-IDF 5.5.1 build passed. The linked binary writes and
verifies `0x00000012` in `TRACE_CONFIG`. The buffer, witness,
park routine and linked instruction window match the combined
control. The image checksum and embedded validation hash passed.
The BIN SHA-256 is
`71605be771597017c1570c8f02622aec31658118621e4764f77b1a7545dbbf8f`.

```bash
. third-party/esp-idf/export.sh
run="$PWD/backups/trace-reset-signal.lgZRP6"
idf.py -C bootloader/esp32p4 -B "$run/rebuild" \
  -D "SDKCONFIG=$run/sdkconfig" \
  -D P4_CPU_TRACE_TEST=ON -D P4_CPU_TRACE_FILTER_TEST=ON \
  -D P4_CPU_TRACE_RWDT_TEST=ON -D P4_CPU_TRACE_ACTIVE_TEST=ON \
  -D P4_CPU_TRACE_RESET_SIGNAL_TEST=ON build
```

With explicit authorization, run
`bash backups/trace-reset-signal.lgZRP6/run-board.sh` and then
`bash backups/trace-reset-signal.lgZRP6/decode-filter.sh`.
The runner verifies the board and original digests, temporarily
flashes only factory at `0x10000`, verifies it, captures UART at
115200 baud and uses `factory-before.bin` to restore factory on
exit. It verifies the original factory, Linux and partition table.
The expected run has one `0x01` boot, one `0x09` reset, a working
pre-reset witness, an idle recovered encoder and a complete
10-instruction window with the qualification-end packet. Report a
partial packet, unexpected reset, or captured instructions outside
the known window as a failed control.

### Physical result with the hart reset signal enabled

The authorized ESP32-P4 revision v1.3 CPU0 run produced one
`0x01` boot and one `0x09` RWDT reset. The timer rearm stress
passed. The ROM saved PC `0x4ff05d58`, active witness cursor
`0x4ff16d00`, FIFO status `0x3`, and zero interrupt flags all
matched the run with the bit cleared. The recovered
`TRACE_CONFIG` and hardware cursor both read zero.

The 4096 recovered SRAM bytes matched the previous run
byte-for-byte. The conservative 64-byte prefix yielded the
same cause-8 ECALL, vector entry and conditional branch.
The decoder again had seven of eight bytes in the packet at
offset 57. The required saved-SP store and closing packet
could not be decoded. **FAIL** for full-window recovery with
this RWDT path. The result does not distinguish an absent
sideband event from an event that never reached SRAM.

Factory was restored and the factory, Linux and partition-table
digests matched. Evidence and byte comparisons are archived
under `backups/trace-reset-signal.lgZRP6/`. The manifests
`preflight.sha256` and `physical-evidence.sha256` cover build,
host fixtures, raw UART, extracted bytes, the failed decode and
restoration. The host fixtures accepted the earlier complete
capture and rejected the earlier partial capture with synthetic
reset-config and park metadata.

For the next standalone control, keep the same primary match and
move the secondary match later along the known machine-mode
handler path, leaving the encoder armed at RWDT. This tests whether
subsequent trace packets can move the saved-SP instruction away from
the unwritten tail. Decode the required ECALL-to-SP prefix
continuously and use the exact linked secondary and the pre-reset
witness to bound the experiment. A successful longer control would
qualify positive evidence for that path. An absent event near the
end of a stalled Linux capture still requires independent evidence.

### Later secondary match candidate

`P4_CPU_TRACE_LATE_MATCH_TEST` requires the filtered active RWDT
profile. It keeps the same primary match and selects the linked
entry of `p4_cpu_trace_park_active` as the secondary match. The
reset sideband is disabled to isolate the comparator change. The
ECALL handler still checks its frame before entering the park
routine. The build reuses the same watchdog, memory layout and
raw recovery path.

The ESP-IDF 5.5.1 build passed. The linked second argument to
`p4_cpu_trace_begin` is the park entry at `0x4ff05d02`. The
primary, vector and saved-SP instructions match the short-window
reference. The decoder checker accepted an archived path fixture
with a partial tail and rejected an inserted gap before the C
handler. The candidate BIN SHA-256 is
`cc1a3a7dc378c40c2520995ca787ab061ded13ba16212f487253cf128fd7f8af`.

```bash
. third-party/esp-idf/export.sh
run="$PWD/backups/trace-filter-late-match.yfLvnk"
idf.py -C bootloader/esp32p4 -B "$run/rebuild" \
  -D "SDKCONFIG=$run/sdkconfig" \
  -D P4_CPU_TRACE_TEST=ON -D P4_CPU_TRACE_FILTER_TEST=ON \
  -D P4_CPU_TRACE_RWDT_TEST=ON -D P4_CPU_TRACE_ACTIVE_TEST=ON \
  -D P4_CPU_TRACE_RESET_SIGNAL_TEST=OFF -D P4_CPU_TRACE_LATE_MATCH_TEST=ON build
```

With explicit authorization, run
`bash backups/trace-filter-late-match.yfLvnk/run-board.sh` and
`bash backups/trace-filter-late-match.yfLvnk/decode-filter.sh`.
The runner verifies the original regions and candidate identity,
writes factory at `0x10000`, verifies it and captures UART at
115200 baud. On exit it restores factory from `factory-before.bin`
and verifies the original factory, Linux and partition table.

Require one `0x01` boot and one `0x09` RWDT reset, the saved PC in
the linked park routine, a working and non-overflowed pre-reset
witness, an idle recovered encoder, and a fill-derived bounded
prefix. Decode the exact ELF and require the cause-8 trap and
continuous PC sequence from the primary match through the incoming
SP store and the C ECALL handler entry. Reject decoded instructions
inside the park routine past the secondary match. A partial packet
after the proven prefix does not invalidate that positive
observation. Report the comparator closing packet separately if
present. Any gap inside the required prefix fails the control.

### Physical result with the later secondary match

The authorized ESP32-P4 revision v1.3 CPU0 run produced one
`0x01` boot and one `0x09` RWDT reset. The timer rearm stress
passed. The ROM saved PC `0x4ff05d58` was inside the linked park
routine. The witness observed cursor `0x4ff16d80`, FIFO status
`0x3` and zero full or overflow flags. After reset the hardware
cursor read zero and the recovered encoder was idle. The CPU0
buffer contained a conservative 192-byte prefix, with 3904 bytes
of trailing fill.

The exact ELF decode reconstructed 138 instructions with one
cause-8 trap. After the initial disabled marker, execution
decoded continuously from the U-mode primary at `0x48010020`,
through the ECALL at `0x48010028`, the incoming SP store at
`0x4ff021ec`, and the C ECALL handler entry at `0x4ff04b9c`.
The last decoded instruction was the handler branch at
`0x4ff04c3e`. **PASS** for positive recovery of the ECALL-to-handler
prefix. The secondary instruction at `0x4ff05d02` and the
qualification-end packet did not decode, so exact tail recovery
remains unqualified. An unfinished or missing event at the end of
a capture remains ambiguous.

Factory was restored and all three region digests matched.
The build, checker fixtures, UART, raw TRACE bytes, exact decode,
and restoration are covered by `preflight.sha256` and
`physical-evidence.sha256` in
`backups/trace-filter-late-match.yfLvnk/`.

The next Linux experiment should first qualify the positive
one-byte control for each role-specific target. Use the actual
BFLT text address for that process and the matching kernel ELF
to locate the later machine-mode boundary. Only then seek a
stalled 64 KiB capture. Keep negative observations at an
unqualified capture tail inconclusive.

## Linux one-byte positive control

The [incremental diagnostic patch](../../../patches/linux/esp32p4/experimental/ipc-cpu-trace-positive.patch)
adds a default-off `CONFIG_ESP32P4_IPC_CPU_TRACE` for the
existing CPU0 NOMMU recorder profile. A `read` or `ioctl`
command to `/proc/p4_ipc_trace` selects one role and arms
the existing RWDT deadline. At the selected BFLT exec, the
capture verifies the two instruction encodings at the expected
text offsets and programs the start PC from the actual mapping.
The comparator closes at the linked C ECALL trace hook. The hook
stops and drains TRACE only for the selected task, EPC and syscall.
After the standard `stop` command, root can read the binary
metadata and capture bytes from `/proc/p4_cpu_trace`.

The buffer is an aligned part of the Linux image's PSRAM BSS.
This keeps allocation and lifetime under Linux ownership.
The revision v1.3 TRM documents PSRAM as a TRACE writer target.
The driver reuses the native Linux cache-maintenance routine
before programming TRACE and before reading captured bytes.
Physical PSRAM TRACE writes and readback are part of this test.
The standalone TRACE SRAM results do not qualify them.
[TRACE encoder memory targets](https://documentation.espressif.com/esp32-p4-chip-revision-v1.3_technical_reference_manual_en.pdf#page=173)

Use the Linux v6.18 and ESP32-P4 patch series recorded in the
[kernel baseline](../../../patches/linux/esp32p4/README.md).
Apply `experimental/ipc-retained-trace.patch` followed by
`experimental/ipc-cpu-trace-positive.patch`. Install the shared
headers from `include/p4linux/` and copy `lib/p4fr/p4fr_core.c`
to `arch/riscv/kernel/p4_ipc_recorder.c` in the test source tree.
Start with the exact archived role-control config and enable
`ESP32P4_IPC_CPU_TRACE` with `scripts/config`. Build
`olddefconfig Image` with `ARCH=riscv CROSS_COMPILE=riscv64-linux-gnu-`
and package the Image with `scripts/p4mkimage.py`.

The control runs `/usr/bin/head -c 1 /dev/zero | /usr/bin/wc -c`
twice, selecting a single role per run. Require exit zero, one byte,
matching BFLT PID and addresses, a drained FIFO without full or
overflow, and a continuous exact-ELF decode of the selected U-mode
ECALL through the incoming-SP store and C hook. An unexpected
reset, missing role, or missing window fails the relevant control.
The candidate test archive is
`backups/phase5-ipc-trace-positive.JLDkNo/`. With explicit
authorization, `run-board.sh` verifies the recovery images,
temporarily flashes factory at `0x10000` and Linux at
`0x110000`, captures UART at 115200 baud, and restores the
original factory and Linux images. It verifies both full partitions
and the partition table against preflight. Before writing, it
also verifies the unchanged initramfs and DTB against the archived
inputs. The BusyBox extracted from that initramfs matches the
archived BFLT by SHA-256. Run the archived `decode-linux.py`
separately for the `read` and `ioctl` captures, with
`PYTHONPATH=tests/esp32p4` from the repository root.

The Linux 6.18 RV32 build passed with Debian GCC 14.2.0. The only
effective configuration change was `CONFIG_ESP32P4_IPC_CPU_TRACE=y`.
The 3,154,712-byte Image passed P4IMG header and payload CRC checks.
The linked, aligned TRACE data occupies
`[0x482e8240, 0x482e9240)` in writable Linux BSS. The loaded
kernel ends at `0x48302318`, below the initramfs at `0x48400000`.
The P4IMG SHA-256 is
`4c2b5e561e5bcdb4d0d041268b75c973b2c5ff3a74336f651529e20792b76f9d`.

The host checker passed both archived role mappings with the
relocated candidate ELF. Synthetic decode checks accepted the
expected instruction sequence and rejected an inserted gap.
Static inspection verified the two selected opcode pairs and
excluded BFLT relocations overlapping them. Build inputs,
candidate hashes, linked disassembly and host verification are
covered by `inputs.sha256`, `candidate.sha256` and
`preflight.sha256` in the test archive.

### First board attempt and host harness correction

The producer one-byte pipeline printed `1` and exited zero.
Its Flight Recorder ring was full at 252 records. The arm record
had been overwritten, while both BFLT role records, their first
U-mode returns and the stop record remained. The shared harness
required the overwritten arm record and exited before requesting
the TRACE buffer. The candidate images verified after flashing
and both original partitions and the partition table matched
after restoration. The archive is `board-first-attempt/` under
the Linux positive test archive.

For the same-image retry, the shell emits an arm marker immediately
after the selected command succeeds. The test verifies that marker,
the positive workload, both BFLT role records and the stop record.
It tolerates an overwritten arm record in this collector only.
The host runs the pipeline directly in the existing shell, without
the previous extra subshell.

### Same-image physical retry

The authorized ESP32-P4 revision v1.3 CPU0 retry verified the
partition table, original factory and Linux, and the unchanged
initramfs and DTB before writing. Both one-byte alias pipelines
printed `1` and exited zero. The recorder retained both BFLT
roles and their first U-mode returns. One initial POWERON was
observed over UART and there was no RWDT reset during the test.

| Target | Generation | Selected PID | U-mode primary | ECALL | TRACE bytes |
| --- | --- | --- | --- | --- | --- |
| Producer read | 1 | 36 | `0x4920423c` | `0x49204240` | 128 |
| Consumer ioctl | 2 | 41 | `0x49503bd2` | `0x49503bd4` | 128 |

Both stopped captures had a drained FIFO and clear full and
overflow flags. The PSRAM capture, role attribution and continuous
decode through the cause-8 trap at `0x48182180` and saved-SP store
at `0x48182190` passed. The pinned packet reconstructor produced
99 instructions per role and reported the same two
`unexplained_jump` gaps after the saved-SP store, before the C
trace hook at `0x48009400`. The predefined uninterrupted
ECALL-to-C criterion is **FAIL** for both controls.

Both raw streams contain address-only packets at offsets 93
and 110. Their addresses match the linked calls to
`do_trap_ecall_u` at `0x4817d53e` and to the C trace hook.
The preceding branch packets and linked `c.jalr` and
`auipc`/`jalr` sequences were checked independently. This
narrows the discrepancy to reconstruction across those calls.
The two gaps remain visible in the strict result. Reproduce
and resolve them against the archived bytes before interpreting
a 64 KiB stall capture.
[TRACE Format 2 packet](https://documentation.espressif.com/esp32-p4-chip-revision-v1.3_technical_reference_manual_en.pdf#page=168)

The wrapper restored factory and Linux and verified both full
partitions and the partition table against preflight. Evidence
is in `physical-evidence.sha256` in the Linux test archive.
The archived `decode-physical-packets.py` reproduces the strict
result with the pinned packet decoder, the exact application
ELF hash and the runtime executable overlay. It omits DWARF
indexing, which is unnecessary for the runtime PC checks.

### Offline replay of the Linux call boundaries

The unmodified Espressif 0.3.0 packet reconstructor reproduced
both gaps from the unchanged archive. When it sees another
address packet, it queues the previous ambiguous report as a
possible return to that same PC. In these captures, the queued
PC is a conditional branch already traversed using its branch
bit. At the next indirect call, that queued PC overrides the
destination in the new address packet. The reported gaps follow
from the resulting divergence. The generic Efficient Trace
ambiguity rule covers real repeated PCs in loops. The observed
branch reports in this control can be checked against the exact
executed path.
[Efficient Trace 2.0 address disambiguation](https://docs.riscv.org/reference/debug-trace-ras/e-trace/v2.0.2/_attachments/riscv-trace-spec.pdf#page=45)

The host replay first verifies the original physical evidence
manifest and the two linked call targets against their raw
address packets. A bounded walk then follows each of the six
single-branch reports to its exact linked branch PC, consumes
its branch bit and uses the next address-only packet at the
corresponding indirect call. The walk rejects unexplained control
transfers and requires the expected cause-8 trap and C hook.
Separately, a replay through the pinned decoder marks those six
verified branch reports as boundaries in memory. It does not
change the ESPT on disk or the installed decoder.

Both replay paths agree on 89 instruction PCs per role from
the initial U-mode instruction through the C hook at
`0x48009400`, including the saved-SP store at `0x48182190`.
The original strict checker passes on this replay. A changed
branch address, a changed call destination and an omitted call
packet are each rejected for both roles. **PASS** for offline
reconstruction of the two archived positive controls. The
unmodified decoder failure remains recorded. The override is
restricted to these hash-verified captures and cannot be
applied by offset to a new or stalled trace.

From the repository root, reproduce the replay with:

```bash
run=backups/phase5-ipc-trace-positive.JLDkNo
PYTHONPATH=tests/esp32p4:backups/trace-preflight.lBS5Zf/python \
  python3 "$run/call-replay/replay-linux-calls.py"
```

The replay, result log, reconstructed windows and hashes are
in `call-replay/` under the Linux positive test archive.
No new board execution or flash write was needed.

The next on-device prerequisite is native Linux TRACE recovery
across RWDT. The stopped Linux control's PSRAM buffer is in
the kernel image's BSS and its lifetime belongs to that boot.
Use a reserved range with checked bootloader and kernel
ownership, and qualify recovery on a controlled Linux ECALL
before interpreting a 64 KiB stall capture. Preserve packet
loss and undecodable tails as explicit limits on attribution.

## Linux stopped capture across RWDT

The opt-in `CONFIG_ESP32P4_IPC_CPU_TRACE_RETAINED` profile
uses the previously exercised internal SRAM span
`[0x4ff16c80, 0x4ff17cc0)`. The first 64 bytes hold the
stopped metadata and the next 4096 bytes hold TRACE data.
The loader's `P4_IPC_CPU_TRACE_RECOVERY` profile reserves the
full span from the ESP-IDF heap, uses the existing IPC RWDT
clock recovery, and exports the committed capture on reset
reason `0x09` before loading Linux. Linux uses native L1
cache maintenance for the retained span. The existing
stopped PSRAM profile remains separately selectable.

Run the one-byte alias pipeline with the producer `read`
selected. Preserve the stopped buffer and role records over
UART. Arm the existing idle RWDT without selecting another
TRACE capture. Require one `0x09` reset, a complete loader
export of the same 4160 bytes, the next Flight Recorder
generation, and a return to the Linux prompt. Missing
bytes, a digest mismatch or an additional reset fail the
control. The active encoder and 64 KiB stall remain separate
validation steps.

Build the prior Linux positive control with the new retained
patch and shared ABI header, enable
`ESP32P4_IPC_CPU_TRACE_RETAINED` and build `olddefconfig Image`
with `ARCH=riscv CROSS_COMPILE=riscv64-linux-gnu-`. Build
the existing native loader with ESP-IDF 5.5.1 and
`P4_LINUX_BOOT=ON`, `P4_LINUX_ENTER=ON`,
`P4_IPC_RETAINED_TRACE=ON` and `P4_IPC_CPU_TRACE_RECOVERY=ON`.
The evidence archive is `backups/phase5-ipc-trace-rwdt.AZ3Tue/`.

With explicit authorization, run
`bash backups/phase5-ipc-trace-rwdt.AZ3Tue/run-board.sh`.
It verifies the board identity, original regions, initramfs
and DTB, temporarily flashes factory at `0x10000` and Linux
at `0x110000`, and monitors UART at 115200 baud. It restores
both original partition images on exit and verifies both
full partitions and the partition table against preflight.

The Linux 6.18 RV32 and ESP-IDF 5.5.1 builds passed. The linked
loader heap table reserves the entire interval, and its load
segments and BSS and the audited resident bootloader's ranges
do not overlap it. The linked Linux writer sets the encoder
start to `0x4ff16cc0` and commits the cache line at
`0x4ff16c80`. The P4IMG and loader checksum checks passed.
The host recovered a complete synthetic UART frame built from
the archived TRACE bytes and rejected missing and duplicate rows.

The candidate P4IMG SHA-256 is
`36c59b06cc1e90842612cd7cad036dce7f493aee26f49242c7cf9f3a22150d50`.
The loader BIN SHA-256 is
`b0bc87078256664ce2a38948b558ffdb21106281b3fdad52988fd15de14ff085`.
The archive's `candidate.sha256` and `preflight.sha256` identify
the exact test inputs.

### Physical stopped Linux recovery

The authorized ESP32-P4 revision v1.3 CPU0 run booted once
with reason `0x01`. The one-byte producer-read pipeline
printed `1` and exited zero. The generation-1 role record
identified PID 36. TRACE stopped with a 128-byte valid prefix,
an empty FIFO and clear full and overflow flags. The subsequent
idle deadline caused exactly one `0x09` RWDT reset. The ROM
and loader returned the same saved PC, `0x4817d150`.

The loader recovered all 4160 bytes, including the metadata
and full 4096-byte buffer, and exported the generation-2
Flight Recorder. Linux returned to the interactive shell.
The host compared the full dumps byte-for-byte. Both had
SHA-256 `7f15d126fb571b69793426e34a3ccea8dbf0d6a06693e178c6a26db80e674488`.
The exact ELF decode confirmed the cause-8 ECALL at
`0x49204240`, vector entry at `0x48182200`, and the saved-SP
store at `0x48182210` with no gap in that prefix.

**PASS** for stopped Linux TRACE recovery across one idle
RWDT. Factory and Linux were restored and verified against
their full preflight digests, and the partition table matched.
The UART, dumps, decoder output and restoration are covered
by `backups/phase5-ipc-trace-rwdt.AZ3Tue/physical-evidence.sha256`.
Recovery with the Linux encoder still armed requires its own
control before interpreting the tail of a 64 KiB stall capture.

## Linux active capture across RWDT

The retained profile accepts `read+` and `ioctl+` commands
to select an active capture. It publishes the selected BFLT
task and comparators in the shared SRAM header before arming
TRACE. The secondary match uses a linked marker after the C
ECALL checkpoint and before Linux enters the syscall body.
The return to the selected U-mode PC records the cursor, FIFO
status and completed-call count without stopping the encoder.
The stopped profile continues to use its original commands
and metadata.

The host arms `read+`, runs the one-byte alias pipeline and
lets the existing diagnostic watchdog expire without issuing
the stop command. Require pipeline output one, a zero status,
one RWDT reset, a matching Flight Recorder generation and
BFLT role, and a working, non-overflowed witness for the
completed call. Derive a conservative prefix from the last
SRAM word changed from the fill pattern. The exact ELF must
decode the selected synchronous U-mode ECALL and saved-SP
store without a gap between them. Later undecodable packets
and the unwritten tail do not establish non-execution.

The archived runner is
`bash backups/phase5-ipc-trace-active.MaW7nk/run-board.sh`.
It verifies the board identity, original flash regions and
candidate hashes, writes factory at `0x10000` and Linux at
`0x110000`, and monitors at 115200 baud. It restores both
partition images and verifies them and the partition table
on exit. The larger workload remains gated on this control.

### Physical active producer control

The producer completed the one-byte pipeline with status zero.
One RWDT recovered an active CPU0 capture with a 192-byte
conservative prefix and 3904 trailing fill bytes. The witness
reported one completed return, FIFO status `0x3`, and no
interrupt loss flags. The exact ELF decoded cause 8 at
`0x49204240` through the saved-SP store at `0x48182350`
without a gap in that interval. **PASS** for positive Linux
prefix recovery with the encoder armed. Factory and Linux were
restored and all three region digests matched. Evidence is in
`backups/phase5-ipc-trace-active.MaW7nk/physical-evidence.sha256`.

### 64 KiB differential capture

Use the same verified firmware and run the original alias
pipeline with 65536 producer bytes. Select one comparator
role per attempt. The producer's active positive control
passed. The runner qualifies the consumer with its own one-byte
active control before selecting its 64 KiB windows.
The host records pipeline completion or the first missing
completion marker, one diagnostic RWDT, matching roles and
Flight Recorder, the retained bytes and the ROM saved PC.

Use the existing test deadline for both a completed and a
stalled run. Require zero pipeline status and count 65536
to classify completion. A missing completion marker records
the stall for analysis. Decode only measured prefixes, and
reject an exhausted buffer or missing provenance as grounds
for attribution. Absence of a final packet does not establish
an absent ECALL or vector entry.

`bash backups/phase5-ipc-trace-stall.dQWAFS/run-board.sh`
uses the same flash offsets, verification and restoration
procedure as the active positive control.

The initial 4096-byte series reproduced two 64 KiB stalls and
one completion with the producer comparator. Each capture filled
the entire buffer. In the first stall ROM saved the producer's
read ECALL after 36864 bytes in each direction. In the second,
ROM saved the consumer's read ECALL after 65536 written and
53248 read. Both role assignments came from the same-generation
BFLT records and agreed with the last scheduler switch.
The one-byte ioctl control actually completed two selected calls.
The initial host criterion demanded one and left the ioctl
stress cases gated. Both partitions and the table verified
after restoration. The raw series is in
`backups/phase5-ipc-trace-stall.dQWAFS/physical-evidence.sha256`.

### Wider active buffer and consumer read

The follow-up reserves a 16 KiB linear TRACE buffer for active
captures while keeping the stopped control at 4096 bytes.
It adds a `wcr+` selection for the consumer's relocated BusyBox
read wrapper. The producer and consumer read offsets and
instruction checks are identical, and role selection uses their
distinct BFLT paths. The loader's full reservation ends at
`0x4ff1acc0` and is checked against the exact loader and
resident bootloader segments and BSS.

The same-image physical series first runs the one-byte control
for each read role. It requires the complete-call witnesses and
the corresponding gap-free ECALL-to-SP prefixes. It then
alternates up to three 64 KiB runs per qualified role. It
preserves the full SRAM dump and same-generation Flight Recorder
and keeps its conservative fill-derived decode bound. No stall
attribution may be based on a missing or exhausted tail.

The runner at
`bash backups/phase5-ipc-trace-wide.NqVQBI/run-board.sh`
uses the original flash regions and recovery procedure
described above. The UART collector checks the 16448-byte
active header and buffer and its exact framing.

#### Physical wider capture results

Both one-byte pipelines passed on ESP32-P4 revision v1.3.
The producer control retained 192 bytes and one completed
read. The consumer retained 384 bytes and two completed
reads. Each covered the exact cause-8 trap through the first
store of user SP without a gap in that interval.

| Case | Pipeline | ROM PC at RWDT | TRACE observation |
| --- | --- | --- | --- |
| `02-read` | Stalled | Consumer read ECALL | Producer buffer exhausted |
| `03-wcr` | Stalled | Producer read ECALL | 1856 bytes retained, 10 consumer ECALL prefixes, 9 return witnesses |
| `04-read` | Stalled | Consumer read ECALL | Producer buffer exhausted |
| `05-wcr` | Completed, 65536 bytes | Linux idle | 3152 bytes retained, 17 consumer ECALL prefixes and return witnesses |
| `06-read` | Completed, 65536 bytes | Linux idle | Producer buffer exhausted |
| `07-wcr` | Completed, 65536 bytes | Linux idle | 3152 bytes retained, 17 consumer ECALL prefixes and return witnesses |

In `03-wcr`, both tasks had transferred 36864 bytes. The
tenth consumer read reached the vector and stored user SP.
The last recorder entries show the consumer waiting on an
empty pipe and the switch to the producer at the reset PC.
The trace was armed for the consumer's relocated wrapper.
This establishes consumer progress through vector entry and
the pipe wait. The producer's final trap boundary remains
unresolved. Both other stalls saved the consumer's ECALL
while the producer filter was selected. Each role assignment
agrees with the last scheduler switch and same-generation
BFLT bounds. The known decoder gaps after the user-SP store
and the truncated active tail limit later instruction claims.

**PASS** for both positive prefix controls. **FAIL** for
physical 64 KiB IPC, with three stalls and three completions.
Final stalled ECALL coverage is **INCONCLUSIVE**. Each case
produced one diagnostic `0x09` and a matching retained ring.
The decoder reproduced all eight archived CSVs and esptool
verified the original factory, Linux and partition table
digests after restoration. QEMU was not run for this iteration.
Candidate provenance and checks are in `preflight.sha256` and
the board runs and host analysis are in `physical-evidence.sha256`,
both under `backups/phase5-ipc-trace-wide.NqVQBI/`.

#### Pre-reset CPU0 observation

The next diagnostic collects CPU0's live `dpc`, `dcsr`, trap
CSRs and selected general registers over JTAG before reset.
It requires the native ESP32-P4 USB/JTAG path on the board.
The host currently sees only the CH343 UART bridge. First
qualify a non-resetting attach and sample a known running
state. Then sample the original 64 KiB workload only after
its completion marker fails to appear. Compare the observed
privilege and PC with the exact relocated BFLT and linked
Linux vector. Interpret trap CSRs together with that context
because they can refer to an earlier trap. Native JTAG and
the relevant USB-C connector are described in the
[Espressif guide](https://docs.espressif.com/projects/esp-idf/en/v5.3.6/esp32p4/api-guides/jtag-debugging/configure-builtin-jtag.html)
and the [Waveshare board reference](https://docs.waveshare.com/ESP32-P4-Module-DEV-KIT#hardware-description).
The saved privilege and halt reason are decoded from `dcsr`.
[RISC-V Debug Specification](https://docs.riscv.org/reference/debug/_attachments/riscv-debug-specification.pdf#page=56)

A snapshot in U-mode at the selected wrapper places the
observed stop on the user side of the vector. A snapshot in
M-mode with cause 8 and the same `mepc` establishes trap
delivery and gives a linked machine instruction to inspect.
An unsuccessful halt request leaves the distinction open.

OpenOCD 0.12.0-esp32-20250707 reached USB discovery and
reported that the native interface could not be found or
opened. USB enumeration showed the CH343 bridge and no
Espressif USB/JTAG device. Physical attachment is **BLOCKED**.
The host mock covered register parsing and the control and
stall paths in `backups/phase5-ipc-jtag.ZGmA5n/observe-ipc.py`.

A read-only UART ROM session confirmed the ESP32-P4 revision
and checked the USB and JTAG eFuses. `USB_PHY_SEL` and
`DIS_USB_JTAG` both read zero. Five USB samples during ROM
download mode contained the same devices as the initial running
system. The board resumed normal boot via RTS. The project
owner confirmed that this setup has no usable JTAG/debug USB
connection. Continue recovery over UART. Evidence is under
`backups/phase5-ipc-jtag-attach.RRXyZI/`.

#### Shorten the TRACE window before the recorder hook

The three exhausted producer buffers have identical TRACE
payloads, including `06-read`, which completed. The retained
headers identify different generations. The offline inspection
of the measured interior found the first five producer ECALL
packets at the same offsets in all three captures. The long
third window reconstructs thousands of instructions in
`crc32_word` from the exact linked ELF. This repeated CRC work
is part of the recorder instrumentation. Dropping the exhausted
tail leaves these earlier positive observations available.
See `full-prefix-evidence.sha256` in
`backups/phase5-ipc-trace-wide.NqVQBI/`.

Move the active TRACE secondary match to the instruction
after frame setup and before `p4_ipc_trace_entry_frame`.
Keep the recorder events and existing stopped capture path.
First require the two one-byte controls to decode the same
gap-free ECALL-to-SP prefix and return witnesses. For 64 KiB,
require at least one complete producer run with retained
space and all completed-read prefixes before using the
shortened capture to interpret an attributable stall. The
absence of a final packet remains insufficient to infer the
absence of trap delivery.

The experiment applied `ipc-cpu-trace-short.patch` after
`ipc-cpu-trace-wide.patch` in the Linux 6.18 diagnostic tree. Rebuild with
`make -C "$src" O="$build" ARCH=riscv CROSS_COMPILE=riscv64-linux-gnu- Image`.
The host verifies the linked order of the user-SP store,
the new comparator address and the recorder call. The same
loader, initramfs and DTB are used. The archived runner is
`bash backups/phase5-ipc-trace-short.lZsZOH/run-board.sh` and
uses the partition verification, UART and recovery procedure
from the wider capture.

#### Isolate the active capture from software entry markers

The short producer control completed and retained one
return witness and 64 bytes. Its last usable packet decodes
the taken branch to the user-SP store. The following frame
is truncated before the store can be confirmed. The runner
held the producer stress cases at that gate.

The short consumer control retained 128 bytes and decoded
both ECALL-to-SP windows. All three 64 KiB consumer-filtered
pipelines completed. In each, 1024 retained bytes covered 16
ECALL-to-SP prefixes for 17 return witnesses. The shortened
window therefore failed the full-prefix criterion for the
producer control and the complete consumer stress captures.
The stall was not reproduced in those three consumer trials.
The decoder reproduced the five retained rings and the original
factory, Linux and partition table digests verified. See
`backups/phase5-ipc-trace-short.lZsZOH/physical-evidence.sha256`.

Restore the secondary match in the Linux C handler. Apply
`ipc-cpu-trace-probe-isolation.patch` after the wider-buffer
patch. The active commands omit producer registration for
the older software entry hooks while retaining Flight Recorder
pipe, scheduler and BFLT role events. Stopped, ordinary and
hold captures continue to register the producer. This leaves
the previously qualified active closing point available without
tracing per-entry recorder checksum work. Repeat the two
positive controls, record which producer captures fit, and
check each stalled ROM PC against the selected BFLT role.

The candidate Linux image passed the RV32 ELF and P4IMG checks.
The object code confirms that the active flag bypasses producer
publication while the pipe event is still recorded. The `.text`
sections of the baseline and candidate translation units are
byte-identical when built with retained TRACE disabled. The
archived build and runner are under
`backups/phase5-ipc-trace-no-entry-crc.wuej9u/`.

##### Physical isolated-probe result

Both one-byte controls recovered the selected ECALL and saved-SP
store. Three 64 KiB runs completed and three stalled. The complete
producer run preserved all 16 ECALL-to-SP prefixes in 2960 bytes,
and the complete consumer read controls preserved 17 prefixes in
3152 bytes. The previous producer saturation did not recur.

In `02-read`, the saved PC `0x49204240` and last switch identify
the selected producer PID 36. Both sides had transferred 4096
bytes. The retained prefix was 384 bytes, exactly the cursor
recorded by the second return witness. Both earlier ECALLs decoded
through the saved-SP store. No new changed word or packet was
recovered for the final invocation in the same wrapper. The active
capture cannot account for packets that were never committed to
SRAM, so this evidence does not establish whether the final trap
was delivered.

The other two stalls saved the PC `0x49603bd4` at the consumer
`ioctl` ECALL. Both had written 65536 bytes before any pipe read.
The selected filters were `wcr+` and `read+`. Use the same candidate
with `ioctl+` to cover the consumer startup path from its own
one-byte control. The local follow-up runner is
`bash backups/phase5-ipc-trace-ioctl.RbCJkU5/run-board.sh`.

**PASS** for bounded positive read prefixes under load.
Physical IPC remains **FAIL** and the final trap in the
attributable `02-read` stall remains **INCONCLUSIVE**. The host
reproduced the eight ring CSVs without the superseded software
entry markers. Every case produced one diagnostic RWDT.
Esptool verified the restored factory and Linux partitions
and the partition table. Evidence is in
`backups/phase5-ipc-trace-no-entry-crc.wuej9u/physical-evidence.sha256`.

##### Physical ioctl-focused repeat

The one-byte control passed through the saved-SP store in both
consumer `ioctl` windows. The follow-up ran the same loader,
kernel, DTB and initramfs. One 64 KiB pipeline completed and
two stalled. Every attempt retained 384 bytes with two
consumer `ioctl` return witnesses and 16000 untouched bytes.
The stalled PCs were `0x49604240` at the consumer read ECALL
and `0x49204240` at the producer read ECALL. Neither stall
stopped at the selected consumer `ioctl` instruction.

**PASS** for positive `ioctl` capture during the original
workload. Physical IPC remains **FAIL**. Attribution of the
final syscall from this filtered capture remains **INCONCLUSIVE**.
The next evidence needed is the pre-reset PC and privilege from
an independent CPU0 attachment.

Esptool verified the restored factory and Linux partitions
and the partition table. Linux `6.18.0-p4linux-debug+` answered
`uname -r` and returned to the root prompt. The baseline kernel
interleaved its wait logs with the UART marker, so the host checked
the version line and the following prompt in the raw capture.
USB enumeration still showed the CH343 bridge and no native
Espressif USB/JTAG interface. No new QEMU run was performed.
The physical and host evidence is in
`backups/phase5-ipc-trace-ioctl.RbCJkU5/physical-evidence.sha256`.

#### Cycle-based synchronization over UART

The active captures can end at the last committed SRAM block.
Test whether denser synchronization preserves more of the start
of a window before RWDT. Keep the existing comparator bounds,
buffer placement and RWDT profile. Change only active TRACE to
cycle synchronization at a threshold of 16 cycles. Verify the
register readback and save it in the active capture header so the
host can check the observed setting. The register is documented
in the [ESP32-P4 revision v1.3 TRM](https://documentation.espressif.com/esp32-p4-chip-revision-v1.3_technical_reference_manual_en.pdf#page=187).

Require each one-byte control to retain the selected cause-8 trap,
its incoming-SP store and an additional machine-mode sync. Compare
packet and cursor positions with the preceding control. Gate the
64 KiB runs on those checks. An unwritten or partial final block
remains insufficient to infer absent trap delivery.

Both physical one-byte controls passed with the cycle setting.
The producer retained 160 bytes, with seven machine-mode syncs.
The consumer retained 304 bytes, with thirteen machine-mode syncs.
The decoded first SP store uses the packet at offset 48 in both
cases, compared with offset 57 in the preceding controls. The
first cause-8 packet stays at offset 35.

The candidate applies `ipc-cpu-trace-resync.patch` after the
probe-isolation patch. Its archived runner is
`bash backups/phase5-ipc-trace-resync.LCD2hG/run-board.sh`.
The runner reuses the factory and Linux flash verification and
recovery procedures from the wider capture.

**PASS** for positive prefixes and the additional syncs. Two
64 KiB pipelines completed, each with all 16 producer prefixes
in 2320 bytes. Four pipelines stalled. Three reset PCs matched
the producer read ECALL while TRACE selected the consumer. One
matched the consumer read ECALL while TRACE selected the producer.
Each consumer-filtered stall retained one more consumer entry
than return witnesses, and the recorder shows the corresponding
consumer pipe wait. The final ECALL remains **INCONCLUSIVE**.
IPC remains **FAIL**. Factory and Linux were restored and all
three region digests verified. The eight retained ring CSVs were
reproduced from the raw captures. See
`backups/phase5-ipc-trace-resync.LCD2hG/physical-evidence.sha256`.

#### One-shot interrupt context over UART

The diagnostic `snap` command arms the existing RWDT and a
single monotonic high-resolution timer for 1000 ms. The timer
uses the native Linux clockevent already qualified in Phase 5.
Its hard-IRQ callback records event `0x718` with the interrupted
EPC, the saved `mstatus` and the current PID from the interrupt
context. Pipe and scheduler recorder events remain available.
The test uses the same UART recovery path and original flash
recovery images. It does not depend on selecting an applet for
TRACE.

Require a one-byte completion, one RWDT reset and one nonzero
snapshot PC before running the 64 KiB cases. A captured interrupt
context establishes service of the scheduled callback. An absent
event leaves timer execution, exception delivery and recorder
progress unresolved. Compare any captured context to the BFLT
bounds and the final ROM PC before attributing the stall.

The candidate applies `ipc-timer-snapshot.patch` after the
cycle synchronization patch. The `snap` command starts the
timer and Flight Recorder without arming hardware TRACE. The
archived runner is
`bash backups/phase5-ipc-timer-snapshot.Ua7yER/run-board.sh`.
The Linux build and RV32 image checks passed. The linked
callback reads the architecture's `__irq_regs` and records
event `0x718`. No new QEMU run was performed.

##### Physical timed context results

| Case | Pipeline | ROM PC | Timer snapshot | Pipe bytes read/written |
| --- | --- | --- | --- | --- |
| `00-snap` | Completed | `0x4817d3b0` | `default_idle_call`, M-mode, PID 0 | 1 / 1 |
| `01-snap` | Stalled | `0x49204240` | No committed snapshot | 40960 / 40960 |
| `02-snap` | Stalled | `0x49204240` | No committed snapshot | 40960 / 40960 |
| `03-snap` | Stalled | `0x49603bd4` | No committed snapshot | 0 / 65536 |

The positive snapshot committed 360016264 `mcycle` ticks
after the arm record. Each stall ring started at sequence 1
and retained 96, 96 and 102 events, respectively, against
a capacity of 252. The last committed event in each stall
occurred within 31 million ticks of the arm record. The ROM
PCs map to the producer read ECALL in the first two stalls
and the consumer ioctl ECALL in the third. The timer witness
is **PASS** in the control and **INCONCLUSIVE** in the stalls.
The absence of the snapshot in the intact rings leaves CPU0
interrupt delivery, callback progress and recorder publication
unresolved. Physical IPC remains **FAIL**.

Each case produced one RWDT reset. The host decoder reproduced
all four retained CSVs. Esptool verified the restored factory and
Linux partitions and the partition table, and the original kernel
`6.18.0-p4linux-debug+` responded over UART. Evidence is in
`backups/phase5-ipc-timer-snapshot.Ua7yER/physical-evidence.sha256`.

The next prerequisite for this timed-snapshot run was an independently
qualified pre-reset observer. The LP CPU was selected for an isolated diagnostic
because it can execute separately from CPU0. Access to the
specific observation registers, safe snapshot timing and retained
storage across RWDT require standalone qualification before any
Linux diagnostic uses it.
[ESP32-P4 revision v1.3 TRM](https://documentation.espressif.com/esp32-p4-chip-revision-v1.3_technical_reference_manual_en.pdf#page=189)

The timed-snapshot loader had `CONFIG_ULP_COPROC_ENABLED` disabled.
ESP-IDF reserves LP code and data at the beginning of LP SRAM
and clears the reservation when loading an LP program. The
project recorder begins at `0x50108080`. Any integrated LP
observer therefore needs a verified disjoint layout before
the default loading procedure can be used. The existing
recorder address and retention procedure remain the reference.
[Project memory map](../../hardware/memory-map.md)

The isolated LP test subsequently passed. The native Linux follow-up
uses the same kernel P4IMG, a disjoint LP allocation and a separate
validation gate for the reset boundary.
[Standalone qualification](lp-observer.md) · [Native Linux follow-up](ipc-lp-observer.md)
