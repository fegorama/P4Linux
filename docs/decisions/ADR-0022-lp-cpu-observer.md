---
id: ADR-0022
status: accepted
validation: pass
recorded: 2026-12-14
decision-date: 2026-12-14
---

# ADR-0022 — Qualify the LP CPU as an independent diagnostic observer

## Context and problem statement

UART exposes the retained IPC state after RWDT. CPU0 recorded a
scheduled interrupt context during a small positive control, with
no corresponding record in three IPC stalls. The bench has no
usable external debug connection. The root cause requires an
observation that can progress while CPU0 is parked or stalled.
[Timed CPU0 evidence](../validation/esp32p4/trace-preflight.md#physical-timed-context-results)

## Decision drivers and constraints

Use native RV32 on both processors. Keep the existing Flight
Recorder and its LP RAM allocation. Verify any LP program and its
stack against the recorder and LP ROM allocations. Read CPU0
observation registers without changing CPU0's trap ABI or opening
additional memory permissions. Recover through the same UART and
RWDT path used by the existing diagnostics.

## Considered options

- Retain the CPU0 timer snapshot for its qualified positive use.
  It cannot guarantee progress during a CPU0 stall.
- Attach an external debugger. The current bench lacks a usable
  debug interface.
- Qualify the ESP32-P4 LP CPU as a separate observation processor.
  Its bus access and the retained snapshot require physical proof.

## Decision outcome

The owner approved an isolated LP CPU qualification on 2026-12-14.
Use a temporary factory image to test the CPU0 Debug Assistant PC
and SP from the LP core. Place the LP program, stack and sample in
an audited window beyond the recorder. Deliberately park CPU0 in
a known executable interval, with interrupts masked, and use one
RWDT reset to recover the sample. This diagnostic uses ESP-IDF
for bootstrap and remains separate from the Linux runtime.

## Consequences

The observation adds LP SRAM ownership and a second bus master
while sampling. Qualify 32-bit accesses, order the command and
commit, and verify physical recovery before considering a Linux
profile. Record the PC and SP meanings within the exercised scope.
The Debug Assistant sample contains PC and SP. Current CPU0
privilege remains unobserved.

## Validation

Require RV32 linked images with disjoint retained allocations,
LP startup acknowledgement, a PC in the linked CPU0 park range,
a current-run sample checksum, an unchanged recorder fingerprint,
one RWDT reset and verified restoration. All criteria passed on
ESP32-P4 v1.3. Future changes that use this mechanism in Linux
require their own physical regression checks.
[Standalone LP CPU validation](../validation/esp32p4/lp-observer.md)

The native Linux follow-up recovered the one-byte transfer and a
valid LP ring, whose contents were produced during post-reset
startup. The corrected build brackets each sample with read-only
checks of the HP reset cause. The physical retry passed the one-byte
control and recovered valid samples before RWDT in all three
64 KiB stalls. The samples consistently pointed to a read ECALL.
The capture qualifies the observer in this native diagnostic
profile. The IPC defect and the trap-entry boundary remain open.
[Native Linux follow-up](../validation/esp32p4/ipc-lp-observer.md)

The standalone U-mode read ECALL control independently verified
the first vector CSR exchange and calibrated the LP last-exception
PC. The register held the instruction immediately preceding the
ECALL, matching the displacement in the archived Linux stalls.
Attribution to the final invocation and first vector instruction
in the stalled workload remains inconclusive.
[Physical ECALL control](../validation/esp32p4/ipc-lp-observer.md#physical-ecall-control-2026-12-15)

In the standalone circular TRACE fixture, the LP observed cursor
wraps, stopped and drained the encoder while CPU0 was parked,
then retained the physical ring and write cursor across one RWDT.
The decoded stream recovered the unique final read ECALL and
its vector prefix. The native one-byte follow-up independently
qualified pre-RWDT ring retention after six observed wraps. The
recoverable native stream contained no attributable trap prefix for
either role, leaving native TRACE coverage open.
[Circular physical results](../validation/esp32p4/ipc-trace-cause.md#circular-physical-results-2026-12-15)
[Native circular regression](../validation/esp32p4/ipc-trace-cause.md#native-circular-regression-2026-12-15)

The LP also issued a valid pre-RWDT drain in response to a committed
consumer EOF record. The reduced 56-sample context ring continued
after the drain and matched the ROM saved PC. The earlier drain
qualified the event stop mechanism. Native TRACE vector coverage
remains open.
[EOF-triggered results](../validation/esp32p4/ipc-trace-cause.md#eof-triggered-physical-results-2026-12-15)

In a later native one-byte control, the LP sampled the retained
producer vector counters on both sides of the TRACE enable write.
Both snapshots were 0/0, and the same-run recorder ended at 1/1
for the expected read EPC and PID. This qualifies the LP ordering
witness for that run. It does not qualify TRACE vector coverage:
the 16 KiB ring wrapped once and retained no attributable trap.
[Producer ordering control](../validation/esp32p4/ipc-trace-cause.md#producer-trace-ordering-control-2026-12-15)

With a 20-microsecond recorder poll and stop at the producer pipe
write entry, the LP drained a checksum-valid 16 KiB ring containing
the read ECALL and first-vector prefix. Its later 52 context
samples matched the ROM saved PC, and the original flash and Linux
boot were restored. This qualifies the LP stop and recovery in
that scoped native control; no consumer or stalled 64 KiB coverage
was exercised.
[Write-entry control](../validation/esp32p4/ipc-trace-cause.md#producer-pipe-write-entry-control-2026-12-15)

The LP cross-role one-byte control retained two verified consumer
read vector prefixes after eight ring wraps while its later 51
context samples matched the ROM saved PC. In the subsequent three
64 KiB trials, the LP observed no consumer read stop in one stall,
a valid early stop in another stall, and a late second-read stop
in a completed transfer. Thus event-triggered drain is qualified
for the positive control and one early stress window, but cannot
guarantee a final stalled IPC window. Reset-triggered drain was
NOT TESTED in those trials.
[Cross-role and stress evidence](../validation/esp32p4/ipc-trace-cause.md#early-producer-start-to-consumer-read-2026-12-15)

A standalone reset-triggered qualification then observed the RWDT
cause, drained the FIFO, and retained a checksum-valid 256-byte TRACE
copy. The post-reset write cursor read zero, outside its configured
ring. The full positive control is FAIL and a final ECALL cannot yet
be attributed. The initial short-poll run also failed before reaching
the reset boundary. The LP observer decision remains accepted for its
previously validated sampling and event-stop scopes; reset-triggered
TRACE head recovery is not qualified. Validate a retained pre-reset
cursor before applying this path to native Linux IPC.
[Reset-triggered physical control](../validation/esp32p4/ipc-trace-cause.md#reset-triggered-lp-trace-drain-control-2026-12-15)

The LP subsequently retained an in-ring cursor and ECALL count before
RWDT in the same standalone control. The sampled counter was two below
the final count, while the hardware cursor after reset remained zero.
The scoped pre-reset measurement passed, but decoding from that
candidate cursor found no synchronization anchor or attributable trap.
The decision's native sampling and event-stop scopes are unchanged;
reset-triggered final-ECALL recovery remains unqualified.
[Pre-reset cursor measurement](../validation/esp32p4/ipc-trace-cause.md#pre-reset-cursor-measurement-2026-12-15)

A 256-byte active-until-RWDT control with packet-count sync at
interval 16 retained no decodable anchor at any aligned candidate
head. A separate 1 KiB standalone control stopped and drained TRACE
from LP before RWDT, preserving the exact stopped cursor, a valid
checksum and a synchronized read ECALL with the first two vector
instructions. This qualifies the LP pre-reset stop and recovery in
that standalone scope. CPU0 executed 83,923 further ECALLs before
RWDT, so the control does not attribute the final reset-time ECALL.
Native Linux needs a deadline-based stop and its own role controls.
[Pre-reset stop result](../validation/esp32p4/ipc-trace-cause.md#reset-synchronization-and-pre-reset-stop-2026-12-15)

The native Linux diagnostic now has a fallback LP stop at sequence
1200 after ARM. The corrected 48-slot LP context ring preserved a
384-byte stack margin and passed the one-byte consumer control.
Three normal-profile 64 KiB stalls stopped on early consumer events,
so they did not exercise the fallback. A separate deadline-only LP
profile stopped at sequence 1200 before RWDT, preserved a valid
16 KiB cursor and checksum, and restored the original images. This
qualifies the bounded LP stop in the temporary native profile; it
does not qualify final producer ECALL attribution.
[Native deadline result](../validation/esp32p4/ipc-trace-cause.md#native-lp-deadline-stop-2026-12-15)

The LP observer then stopped at sequence 16 in one stalled native
64 KiB run after ten consecutive samples at the producer read EPC
and a confirming PC/reset-cause read. The 44-slot context ring and
the 16 KiB TRACE copy passed integrity checks. The host's sampled
cursor-wrap count missed at least one wrap, established offline by
written bytes after the stopped head in the ring initialized to
`0xa5`. This qualifies the bounded stable-PC stop in that temporary
profile. The original automated parser gate failed before the
offline correction, and a second 64 KiB run completed without
exercising this stop. The decision does not establish final producer
trap delivery or packet retention.
[Stable-stop result](../validation/esp32p4/ipc-trace-cause.md#native-stable-producer-pc-lp-stop-2026-12-15)

A same-configuration one-byte producer control later stopped on the
first producer write entry, retained a checksum-valid 16 KiB stream
and decoded the producer read ECALL/vector prefix. The LP observed
one cursor wrap, corroborated by the initialized ring's written
suffix. This validates the producer control window; it does not
change the stalled run's unresolved final-trap attribution.
[Producer control](../validation/esp32p4/ipc-trace-cause.md#stable-profile-producer-trace-control-2026-12-15)

The LP observer subsequently retained two vector-counter passes at
the stable producer-PC stop in one stalled 64 KiB run. Both passes,
the recorder generation, a second PC read and the reset cause were
stable, and the post-RWDT counters matched. A 43-slot ring preserved
the audited LP stack margin. This qualifies the scoped stop-time
snapshot; it does not identify the hardware cause of the stalled
producer ECALL. Two other trials completed and did not exercise the
snapshot. The implementation is archived in an isolated profile;
its normal event-stop one-byte regression and versioned integration
remain NOT TESTED. The 364-byte LP stack margin is only 12 bytes
above the static minimum and requires another audit after any
layout or toolchain change.
[Stable-stop counters](../validation/esp32p4/ipc-trace-cause.md#vector-counters-at-stable-lp-stop-2026-12-15)
