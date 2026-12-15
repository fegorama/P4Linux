---
id: ADR-0021
status: accepted
validation: partial
recorded: 2026-12-12
decision-date: 2026-12-14
---

# ADR-0021 — Evaluate hardware instruction trace for the IPC vector prefix

## Context and problem statement

The native IPC stall can save a PC at a userspace ECALL while
both ADR-0020 checkpoint words remain clear. The existing
software checkpoint depends on the TP/MSCRATCH exchange, the
incoming SP store and the destination load. The saved ROM PC
and the software checkpoints leave the earliest prefix unresolved.

## Decision drivers and constraints

Observe CPU0 exception delivery and the first instructions of the
actual vector without changing live register values. Keep trace
confined to diagnostics and bound its memory, runtime impact and
capture window. Recovery after the diagnostic RWDT expiry needs
physical evidence for the selected memory and boot path.

## Considered options

- Extend the existing software checkpoint to both task roles.
  This improves attribution after the initial SP store.
- Add a software shim before the SP store. The existing scratch
  exchange consumes the documented scratch location. An extra
  save location and its exception behavior need qualification.
- Use the ESP32-P4 instruction trace encoder. The revision v1.3
  TRM describes exception events and control-flow information in
  the CPU trace interface. Packet decoding and reset recovery are
  additional prerequisites.
  [Espressif CPU trace](https://documentation.espressif.com/esp32-p4-chip-revision-v1.3_technical_reference_manual_en.pdf#page=148)
  [Espressif Trace Encoder](https://documentation.espressif.com/esp32-p4-chip-revision-v1.3_technical_reference_manual_en.pdf#page=181)

## Decision outcome

The project owner authorized implementing and compiling the
isolated CPU0 prototype on 2026-12-14. This decision covers
standalone diagnostic acquisition. Linux integration and
flashing remain separate.

Qualify TRACE on CPU0 independently of Linux. Use a short
deterministic U-mode ECALL workload and a bounded trace buffer
whose placement and writer access are verified. Establish a
packet-decoding path using the exact diagnostic ELF. Measure
whether the decoder reconstructs the known ECALL, its delivery,
and execution across the first vector store. Keep CPU halt and
stall behavior disabled for the observation.

Then repeat with the existing diagnostic RWDT recovery profile.
Prove that the required trace bytes and write-position metadata
survive or can be reconstructed across reset, and that recovery
does not overwrite them. A failure at this boundary keeps TRACE
out of the Linux stall procedure until a validated extraction
path is available.

## Consequences

The hardware path could observe the trap before any Linux store.
It adds an encoder, a reserved memory interval, packet provenance
and export requirements to the diagnostic profile. Capture loss,
buffer wrap, missing synchronization or unknown write position
would make a negative observation inconclusive. Keep physical
addresses and code flow in local evidence.

## Validation

| Check | Environment and build | Result | Evidence |
| --- | --- | --- | --- |
| Decode a known U-mode ECALL and its first machine instructions | ESP32-P4 revision v1.3, CPU0 standalone BSP | PASS | [Physical CPU0 capture](../validation/esp32p4/trace-preflight.md#physical-cpu0-capture--2026-12-14) |
| Recover stopped buffer bytes and decode the known window after one RWDT reset | CPU0 stopped trace with pre-reset metadata | PASS | [APB recovery repeat](../validation/esp32p4/trace-preflight.md#stopped-trace-repeat-with-apb-recovery) |
| Recover the hardware write cursor after one RWDT reset | CPU0 stopped trace | FAIL | [APB recovery repeat](../validation/esp32p4/trace-preflight.md#stopped-trace-repeat-with-apb-recovery) |
| Recover a trace that is still active at reset | ESP32-P4 revision v1.3 CPU0, bounded linear trace | PASS | [Physical active recovery](../validation/esp32p4/trace-preflight.md#physical-active-trace-recovery) |
| Identify both instruction-address comparator matches | CPU0 standalone BSP, notifications enabled | PASS | [Physical comparator result](../validation/esp32p4/trace-preflight.md#physical-result-with-notifications-enabled) |
| Bound a known ECALL and vector prefix with instruction-address comparators | CPU0 standalone BSP, notifications enabled | FAIL | [Physical comparator result](../validation/esp32p4/trace-preflight.md#physical-result-with-notifications-enabled) |
| Bound the ECALL and vector prefix with notifications disabled | ESP32-P4 revision v1.3 CPU0, standalone BSP, stopped linear TRACE | PASS | [Physical qualification retry](../validation/esp32p4/trace-preflight.md#qualification-retry-with-notifications-cleared) |
| Recover a filtered capture after RWDT with the encoder armed | ESP32-P4 revision v1.3 CPU0 standalone BSP, bounded linear TRACE | FAIL | [Physical filtered recovery](../validation/esp32p4/trace-preflight.md#physical-result-with-trace-armed) |
| Recover the filtered window with the TRACE hart reset sideband enabled | ESP32-P4 revision v1.3 CPU0 standalone BSP, same RWDT | FAIL | [Physical reset-signal result](../validation/esp32p4/trace-preflight.md#physical-result-with-the-hart-reset-signal-enabled) |
| Recover the ECALL-to-handler prefix with a later secondary match | ESP32-P4 revision v1.3 CPU0 standalone BSP, active TRACE across RWDT | PASS for positive prefix | [Physical later-match result](../validation/esp32p4/trace-preflight.md#physical-result-with-the-later-secondary-match) |
| Capture positive producer read and consumer ioctl ECALLs through the saved-SP store | ESP32-P4 Linux CPU0, stopped PSRAM capture, one-byte pipeline | PASS | [Physical positive retry](../validation/esp32p4/trace-preflight.md#same-image-physical-retry) |
| Decode the same Linux windows continuously through the C hook | ESP32-P4 Linux CPU0, pinned packet decoder | FAIL | [Physical positive retry](../validation/esp32p4/trace-preflight.md#same-image-physical-retry) |
| Reconstruct the two archived Linux positive windows through the C hook | Host, exact Linux ELF and packet-by-packet verification | PASS for archived controls | [Offline call replay](../validation/esp32p4/trace-preflight.md#offline-replay-of-the-linux-call-boundaries) |
| Recover a stopped Linux CPU0 TRACE buffer after an idle RWDT | Linux positive producer control and recovery loader, reserved internal SRAM | PASS | [Physical stopped Linux recovery](../validation/esp32p4/trace-preflight.md#physical-stopped-linux-recovery) |
| Recover the Linux vector prefix with TRACE armed at RWDT | Linux positive producer control and recovery loader, 4 KiB of reserved internal SRAM | PASS for positive prefix | [Physical active Linux control](../validation/esp32p4/trace-preflight.md#physical-active-producer-control) |
| Correlate a stalled IPC window with early roles and the exact ELF | Linux CPU0 experimental profile, 4 KiB of reserved internal SRAM | INCONCLUSIVE for the final ECALL | [Active 64 KiB differential capture](../validation/esp32p4/trace-preflight.md#64-kib-differential-capture) |
| Recover producer and consumer read prefixes with TRACE armed | Linux one-byte controls, 16 KiB of reserved internal SRAM | PASS for both roles | [Physical wider capture](../validation/esp32p4/trace-preflight.md#physical-wider-capture-results) |
| Cover the final syscall of a stalled 64 KiB run | Linux CPU0, alternating producer and consumer filters | INCONCLUSIVE. Each stall saved a PC in the other role. | [Physical wider capture](../validation/esp32p4/trace-preflight.md#physical-wider-capture-results) |
| Close the active TRACE window before the Linux recorder entry hook | Linux CPU0, shorter two-role control | FAIL. The active tail omits required producer and consumer stress instructions. | [Short-window results](../validation/esp32p4/trace-preflight.md#isolate-the-active-capture-from-software-entry-markers) |
| Fit the completed 64 KiB read windows while preserving the active capture boundary | Linux CPU0 with the earlier software entry markers omitted during active TRACE | PASS for complete producer and consumer runs | [Physical isolated-probe result](../validation/esp32p4/trace-preflight.md#physical-isolated-probe-result) |
| Identify the final producer trap in a stall at the selected ECALL | Linux CPU0, bounded producer TRACE with room left in SRAM | INCONCLUSIVE. The retained stream ends at the earlier return witness. | [Physical isolated-probe result](../validation/esp32p4/trace-preflight.md#physical-isolated-probe-result) |
| Observe the consumer ioctl in the original workload | Linux CPU0, isolated probe and ioctl filter | PASS for positive prefixes. The two stalls ended at read ECALLs outside this filter. | [Physical ioctl-focused repeat](../validation/esp32p4/trace-preflight.md#physical-ioctl-focused-repeat) |
| Move the saved-SP decode earlier in the retained stream | Linux CPU0, active TRACE with cycle synchronization | PASS for positive controls. All four stress stalls ended outside the selected role. | [Cycle-based synchronization](../validation/esp32p4/trace-preflight.md#cycle-based-synchronization-over-uart) |
| Observe CPU0 through a scheduled interrupt during stalled IPC | Native one-shot clockevent with an independent later RWDT | PASS for the idle control. INCONCLUSIVE for the three stalls, which committed no timed snapshot. | [Physical timed context results](../validation/esp32p4/trace-preflight.md#physical-timed-context-results) |

The host preflight verified Espressif decoder 0.3.0 against
public ESP32-C5 Efficient Trace 2.0 captures and reconstructed
the address mapping of the archived ESP32-P4 BSP control.
The stopped-buffer and active-capture RWDT checks have distinct
acceptance criteria. The first standalone physical capture and decode passed.
[Preflight evidence and run design](../validation/esp32p4/trace-preflight.md)

The standalone cause-8 control decoded the first vector step after
two distinct U-mode read ECALLs. The LP stopped TRACE, drained its
FIFO and recovered the prefix after one RWDT. This qualifies the
address-independent filter and LP drain for the standalone case.
[TRACE cause and LP recovery evidence](../validation/esp32p4/ipc-trace-cause.md#standalone-physical-results-2026-12-15)

Both native one-byte linear controls reached the terminal cursor
and failed the prefix coverage gate. Running immediately after ARM
still exhausted the 16 KiB buffer. In a separate standalone loop
control, the LP observed two wraps and drained the encoder before
RWDT. The recovered ring preserved the distinct final ECALL and the
first two vector instructions. A native circular one-byte control
is required before using this profile for the three 64 KiB trials.
[Circular and native linear evidence](../validation/esp32p4/ipc-trace-cause.md)

On the same Linux image, the circular one-byte control retained all
16 KiB after six observed wraps. It passed workload and checksum checks
and failed the prefix coverage gate for both roles. Joining the split
frame at the physical seam recovered packet-index continuity without
recovering any trap packets. The native stress trials remain gated.
[Native circular regression](../validation/esp32p4/ipc-trace-cause.md#native-circular-regression-2026-12-15)

Moving the LP stop to the consumer EOF reduced the window to context
sample 7. The retained ring had already wrapped eight times and the
recoverable stream again contained no trap packets. The start
boundary remains a variable for the next scoped control.
[EOF-triggered results](../validation/esp32p4/ipc-trace-cause.md#eof-triggered-physical-results-2026-12-15)

The role-triggered native control started TRACE at the first
committed producer mapping and stopped at consumer EOF. It retained
the complete physical ring after three observed wraps. Neither
physical region contained a verified packet anchor, so vector
coverage for the two Linux roles remains unqualified.
[Role-triggered result](../validation/esp32p4/ipc-trace-cause.md#role-triggered-native-control-2026-12-15)

Packet-count resynchronization at a count of 16 recovered a
decodable tail after the native ring wrapped five times. Neither
role's read trap survived in that tail. The control confirms
the synchronization configuration within its diagnostic scope
and leaves native vector coverage unqualified.
[Periodic synchronization result](../validation/esp32p4/ipc-trace-cause.md#periodic-synchronization-control-2026-12-15)

A native producer-only window between BFLT user return and the
one-byte pipe write return retained synchronized TRACE after one
wrap. It did not recover the producer read trap. The software
witness cannot place the first read ECALL after this LP start,
and the ring may have overwritten an earlier packet. Producer
vector coverage remains unqualified.
[Producer-window result](../validation/esp32p4/ipc-trace-cause.md#producer-window-control-2026-12-15)

An LP witness around the TRACE enable write observed producer
vector counters at 0/0 both before and after arming. The same-run
retained recorder ended at 1/1 for the expected read EPC and PID.
Thus the read vector entry was recorded after enable in this run.
The ring wrapped once and still retained no attributable read trap
or first-vector instruction. This narrows the timing ambiguity but
does not prove whether the packet was emitted and overwritten.
Native producer coverage remains FAIL; consumer coverage and 64 KiB
trials remain NOT TESTED. The next control closes TRACE at producer
pipe write entry.
[Ordering control](../validation/esp32p4/ipc-trace-cause.md#producer-trace-ordering-control-2026-12-15)

Moving the LP stop to the producer's first pipe write entry and
polling recorder events every 20 microseconds retained a verified
cause-8 trap at the producer read EPC and the first two vector
instructions in the unchanged Linux one-byte workload. The ring
wrapped once, but the attributed prefix survived. Producer
one-byte coverage is PASS for this bounded diagnostic profile.
Consumer coverage and 64 KiB trials remain NOT TESTED; this
positive control does not identify the stalled IPC cause.
[Producer write-entry result](../validation/esp32p4/ipc-trace-cause.md#producer-pipe-write-entry-control-2026-12-15)

A consumer BFLT user-return trigger armed TRACE after both one-byte
consumer vector entries had already returned, despite the event
preceding the first recorded pipe read entry. That control failed
consumer coverage. Reusing the earlier producer user-return trigger
and stopping at the first consumer read entry recovered two
attributed consumer read traps and their first two vector
instructions on the identical Linux image. Consumer one-byte
coverage is PASS for that separate early-start profile. The ring
wrapped eight times, and the physical stop did not exclude the
second consumer read.
[Consumer controls](../validation/esp32p4/ipc-trace-cause.md#consumer-user-return-control-2026-12-15)

Three 64 KiB trials with the early consumer stop produced functional
FAIL, FAIL and PASS. Only the second retained a verified early
consumer prefix; the first had no read stop, and the third selected
the second read after TRACE started too late for the first. None
covered the final stalled ECALL. A reset-triggered LP drain needs
separate qualification before using active TRACE to attribute that
boundary. The IPC cause remains unresolved.
[Three-trial result](../validation/esp32p4/ipc-trace-cause.md#three-64-kib-functional-and-early-trace-trials-2026-12-15)

That separate qualification found the hardware cursor at zero after
RWDT, even when LP drained and retained the active ring. A standalone
pre-reset LP stop instead preserved an exact 1 KiB head and a
synchronized latest-traced read ECALL with both first vector
instructions. CPU0 continued executing after the stop. This
qualifies the bounded stop mechanism, not the final IPC boundary;
native Linux one-byte controls and a stalled 64 KiB capture remain
required.
[Reset and pre-stop evidence](../validation/esp32p4/ipc-trace-cause.md#reset-synchronization-and-pre-reset-stop-2026-12-15)

A native deadline-only LP control later retained an exact 16 KiB
cursor before RWDT in a stalled 64 KiB Linux workload. Its decoded
stream held a consumer read vector prefix, while both LP and ROM PC
identified the producer read ECALL at the stop and reset boundaries.
No producer trap packet was attributed in that capture. The bounded
stop mechanism passed; final producer vector coverage failed for the
observed stream and the IPC root cause remains inconclusive. The
normal profile still needs a controlled stop near the producer EPC.
[Native deadline result](../validation/esp32p4/ipc-trace-cause.md#native-lp-deadline-stop-2026-12-15)

A temporary stable-PC LP control later stopped TRACE after ten
consecutive producer-EPC samples in one stalled native 64 KiB run,
well before the fallback deadline and RWDT. Its checksum-valid
16 KiB stream decoded a consumer prefix after the host parser was
corrected to infer a missed wrap from the initialized ring contents.
It still contained no attributable producer prefix. A repeat with
the same firmware completed 64 KiB and did not exercise the stable
stop. The stop mechanism is qualified for the stalled run, while
producer TRACE coverage and the final IPC cause remain open.
[Stable-stop result](../validation/esp32p4/ipc-trace-cause.md#native-stable-producer-pc-lp-stop-2026-12-15)

The same 44-slot observer and TRACE configuration then passed a
bounded one-byte producer read-prefix control when LP stopped on
the first producer pipe write entry. The stopped 16 KiB ring had
one directly observed wrap and an independently written suffix;
its decoded stream contained the producer ECALL and first two vector
instructions. This qualifies packet capture for that control, but
does not identify the producer's final trap in the earlier stalled
64 KiB run. Compare vector counters at the stable LP stop with the
stopped stream and post-RWDT counters in the next trial.
[Producer control](../validation/esp32p4/ipc-trace-cause.md#stable-profile-producer-trace-control-2026-12-15)

In a later stalled 64 KiB run, two LP reads at the stable producer
EPC found the producer vector counters at 9/9 with no pending EPC;
the post-RWDT state was identical. The consumer remained at 9/8
with its read EPC pending. A valid stopped TRACE copy held one
consumer prefix and no producer prefix. This narrows the missing
producer packet to an interval with no recorded producer vector
entry, but does not establish whether the ECALL was taken. The
initial host parser rejected the physical run due to a wrong
recorder generation offset; corrected offline analysis of the
unchanged records qualified the counter snapshot. Existing reset
and LP records do not include CPU0 `mstatus` or `mcause`, so the
absence of a producer TRACE packet cannot distinguish an untaken
ECALL from a stall before the vector marker. The next control must
first regress the archived snapshot source in the normal one-byte
profile.
[Stable-stop counters](../validation/esp32p4/ipc-trace-cause.md#vector-counters-at-stable-lp-stop-2026-12-15)

## References

- [ADR-0020](ADR-0020-ipc-entry-checkpoint.md)
- [Early role and TRACE audit](../validation/esp32p4/phase5-ipc-retained-trace.md#early-bflt-role-identification-and-vector-trace-feasibility)
