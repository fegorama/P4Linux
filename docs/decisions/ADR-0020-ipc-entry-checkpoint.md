---
id: ADR-0020
status: accepted
validation: pass
recorded: 2026-12-12
decision-date: 2026-12-12
---

# ADR-0020 — Record selected-task progress before the IPC trap filter

## Context and problem statement

The latest two producer stalls left the ADR-0019 pending word
clear. Both retained traces stopped after selecting the producer,
with the ROM PC at its read ECALL. The vector and frame markers
share syscall and origin predicates.

## Decision drivers and constraints

Keep the native CPU0 profile opt-in and retain the Flight Recorder
v1 layout. Preserve live registers and avoid using the kernel
stack at the new checkpoint. Bound retained writes and preserve
the existing one-shot reset and recovery path.

## Considered options

- Keep the existing marker and its current visibility.
- Record progress after obtaining the published destination, then
  inspect the saved frame ahead of exception dispatch.
- Observe the first vector instruction independently of TP and
  stack state. The reference board has no accessible JTAG, and a
  software shim at that point would require separate qualification
  of its register preservation and trap entry assumptions.

## Decision outcome

The project owner authorized implementing the second option
after reviewing the linked entry audit on 2026-12-12. This
extends ADR-0019 using `reserved[1]` as a progress checkpoint.
Store the live kernel TP through the existing published
destination before the syscall and privilege predicates. Preserve
`reserved[0]` and its normal and held-mode semantics.

Once the frame is available, clear the progress checkpoint before
dispatch. After learning the selected producer's read EPC, allow one
pair of raw-cause and syscall records per generation for a frame at
that EPC which fails the read-ECALL predicate. A complete pair
contains the saved EPC, raw CLIC cause, MSTATUS, PID and A7. An IRQ
at that EPC is an IRQ observation. A partial pair is insufficient
for attribution.

## Consequences

The checkpoint depends on the scratch exchange, SP save and task
destination load. A zero value leaves the trap delivery and early
entry prefix unresolved. A nonzero value alone indicates progress
for the selected task. Attribution to an ECALL requires frame
evidence. The checkpoint adds retained stores and fences to
entries for the selected producer while the diagnostic is armed,
which can affect scheduling. Keep the captured TP and frame data
on the local diagnostic path.

## Validation

Verify the linked SP and TP use, store and clear ordering, and raw
frame offsets. Verify that clean completion, idle expiry and the
existing held-word reset preserve their scoped acceptance criteria.
Use a known predicate-miss control before relying on predicate-miss
classification on hardware. The existing held-mode workload
requires one real non-read U-mode ECALL from the selected producer
after its first recorded read. This control uses the same frame
hook without changing the saved frame or the syscall dispatch.
Reproduce the 64 KiB stall and use the
generation, task, frame and reset PC together. The checkpoint does
not extend hardware qualification outside the tested CPU0 profile.

The incremental build, linked inspection and host capture checks
passed. The physical run passed the one-byte, idle and held
controls, including a real producer `write` ECALL rejected by the
read filter. All three 64 KiB attempts stalled and left both
words clear in the initial run. The same-image repeat completed
the 64 KiB control with exit zero, the required event pair and
both words clear. The scoped diagnostic validation passes.
IPC still reproduces and QEMU execution of this candidate remains
NOT TESTED.
[Completion repeat](../validation/esp32p4/phase5-ipc-retained-trace.md#completion-repeat-on-the-same-checkpoint-image)

The per-role retained checkpoint passed the one-byte control and
one 64 KiB completion. Two 64 KiB producer stalls left its pending
word clear while preserving an outstanding consumer read. This
qualifies the checkpoint for recording a reached pre-stack path.
Execution of the first vector instruction in the final producer
ECALL remains inconclusive.
[Per-role vector witness](../validation/esp32p4/ipc-vector-witness.md#physical-results-2026-12-15)

## References

- [ADR-0019](ADR-0019-pre-stack-ipc-marker.md)
- [Linked entry audit](../validation/esp32p4/phase5-ipc-retained-trace.md#linked-entry-audit-of-the-completion-repeat--2026-12-12)
- [Host capture harness](../../tests/esp32p4/ipc_retained_trace.py)
