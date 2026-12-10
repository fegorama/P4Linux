---
id: ADR-0018
status: accepted
validation: pass
recorded: 2026-12-10
decision-date: 2026-12-10
---

# ADR-0018 — Recover native IPC traces from LP RAM after RWDT

## Context

The native pipeline can stall with no response to UART, Ctrl-C or
SysRq. The board in use has no accessible JTAG. Both clockevent
profiles reproduce the failure. A full nonblocking pipe in one
process passes. [IPC validation](../validation/esp32p4/phase5-ipc-pipeline.md)

## Decision outcome

Use a dedicated diagnostic loader and kernel with the existing Flight
Recorder v1 buffer. Before Linux handoff, the loader should export the
previous buffer without formatting it and preserve the ROM reset cause
and saved PC. During the monitored window, Linux should commit sparse
IPC milestones to that buffer from CPU0. Use a single bounded writer
with local IRQ exclusion. Interrupt paths must never spin waiting for
a writer they interrupted. Keep UART output outside the recorded path.

Use the diagnostic RWDT system reset as a one-shot deadline for an
explicitly armed run. A normal completion should mark the end and
disarm the deadline. After expiry the loader should remain disarmed
while preserving and exporting the capture. The measured timeout,
reset cause, reader placement and loader-to-kernel ownership are
prerequisites. Qualify them against the existing DEBUG96 profile
before exercising a stall. [Scoped RWDT decision](ADR-0010-rwdt-diagnostic-reset.md)

## Alternatives and consequences

Live serial tracing can perturb the scheduling window and shares the
console path that becomes unresponsive. GPIO markers and an external
logic analyzer could provide independent live progress if suitable
pins and equipment are available. They provide fewer details about
task and pipe state. LP RAM records can carry sequence, event,
location and two arguments through the exercised RWDT reset.

The proposal reuses the v1 layout within a separate diagnostic image
and adds a Linux writer context. The owner approved this diagnostic context and separately authorized the bounded physical test and restoration on 2026-12-10. Existing
outside-scope uses, layout and production watchdog policy stay governed
by [ADR-0009](ADR-0009-flight-recorder-abi.md) and
[ADR-0016](ADR-0016-production-watchdog.md). Exposing kernel PCs and
task identifiers is appropriate only on the local diagnostic console.

## Validation

First demonstrate that a bounded successful workload leaves complete
marked records. Then force one controlled timeout and require exactly
one observed RWDT reset, a readable buffer with the expected run
identity and preserved committed records. Finally run the known IPC
reproducer and correlate last committed milestones with the exact
kernel ELF. An observed ROM saved PC has separate provenance and may
point at an interrupt handler, idle or ROM. Its interpretation depends
on the reset path.

The [capture plan](../validation/esp32p4/phase5-ipc-retained-trace.md)
records the checks, recovery prerequisites and host decoder. The
corrected profile passed the scoped physical control, idle expiry
and stall capture after reusing the qualified Timer Group 0 APB
recovery operation. The IPC defect remains open.
