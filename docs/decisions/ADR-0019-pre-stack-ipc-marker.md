---
id: ADR-0019
status: accepted
validation: pass
recorded: 2026-12-11
decision-date: 2026-12-11
---

# ADR-0019 — Retain a pre-stack IPC trap marker

## Context and problem statement

The Phase 5 stall repeated at the producer read ECALL. Earlier
calls committed the assembly-dispatch, C-entry and user-return
events. No assembly-dispatch event committed after the final
switch to the producer. That event depends on a valid kernel
stack and a completed register frame.

## Decision drivers and constraints

Keep the diagnostic CPU0-only, preserve live registers and avoid
accessing the kernel stack for the new marker. Preserve the existing
recorder layout, event commits and ring recovery. The diagnostic
must tolerate an RWDT reset at any point in the marker lifecycle.

## Considered options

- Keep the current marker. It exercises exception dispatch and
  conversion to a saved Linux frame, with no visibility before
  the kernel stack loads.
- Add a separate retained object. This requires an independently
  verified LP RAM allocation and export path.
- Use one reserved word in the diagnostic recorder header. The
  existing raw export includes the word, and the v1 validator does
  not interpret reserved words. This assigns diagnostic meaning to
  a currently reserved field.

## Decision outcome

The project owner approved this diagnostic use of the reserved word
on 2026-12-11.

Qualify one header word as an opt-in, diagnostic-only pending
marker. Clear it on arm. At the existing store of user SP through
kernel TP, the entry code can temporarily use SP, whose original
value has been saved. Filter the machine cause, the saved-context
origin and syscall number using that scratch register and the
live syscall number. Use a task-local destination published only
for the selected producer and clear it before a new arm or stop.
Hold a task reference while that destination is published. Fork
must clear inherited marker state. Publish and revoke the
destination under the existing CPU0 IRQ exclusion.

When the predicate matches, write the unchanged syscall number
through the destination and order that store before loading the
kernel stack. Clear the word only after the later ring marker has
committed. Interpret the word alongside the generation and retained
events. If a reset interrupts clearing, a corresponding committed
ring event takes precedence over the pending word. A zero word
alone does not establish that the processor failed to take the trap.

## Consequences

The marker still depends on the initial scratch exchange and the
store of user SP through kernel TP. It covers the following stack
load and frame construction without adding a C call to that path.
The early diagnostic output contains a syscall number and uses the
existing local UART capture. Scope excludes an enabled production
writer and concurrent harts.

## Validation

Verify the linked SP and TP use, instruction ordering, producer
publication and revocation, fork handling, and loader export.
Exercise an RWDT boundary with the marker pending and repeat the
one-byte, idle and 64 KiB controls. Require a completed 64 KiB
trace with the word cleared and its subsequent ring event intact.
On a stall correlate the marker, generation, later ring events
and exact BFLT PC.

The linked instruction checks, one-byte control, idle expiry
and controlled pending-word retention passed on the diagnostic
profile. All three 64 KiB runs stalled. Two of those runs
recorded a pre-stack observation on an earlier producer read
and retained zero at reset. The 2026-12-12 repeat met the remaining 64 KiB criterion with
exit zero, 65536 bytes per pipe side, the paired vector and
pre-stack events and a cleared word. The same run reproduced
two stalls at the producer read ECALL. The scoped diagnostic
validation passes and the IPC root cause remains open.
[Completion evidence](../validation/esp32p4/phase5-ipc-retained-trace.md#pre-stack-completion-repeat--2026-12-12)
[Physical evidence](../validation/esp32p4/phase5-ipc-retained-trace.md#pre-stack-physical-results--2026-12-11)

## References

- [Recorder ABI](ADR-0009-flight-recorder-abi.md)
- [Retained IPC diagnosis](ADR-0018-ipc-retained-trace.md)
- [Linked entry and physical evidence](../validation/esp32p4/phase5-ipc-retained-trace.md#machine-mode-entry-follow-up)
