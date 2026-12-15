# Verification and validation

- [Native BSP consolidation audit](bsp-consolidation.md) records subsystem maturity, SDK dependencies and the Phase 4 acceptance gate.
- [Test strategy](test-strategy.md) defines evidence classes, results and regression gates.
- [Phase 5 IPC pipeline regression](esp32p4/phase5-ipc-pipeline.md) records the historical failures and the reproducible workload.
- [Phase 5 IPC capture without JTAG](esp32p4/phase5-ipc-retained-trace.md) records retained-trace verification, physical IPC comparisons and qualification of the pre-stack marker.
- [CPU0 TRACE preflight](esp32p4/trace-preflight.md) records host decoder checks, the reference ECALL mapping and the planned capture and recovery tests.
- [Standalone LP CPU observer](esp32p4/lp-observer.md) records the RV32 sample of parked CPU0 and its recovery over RWDT.
- [Native Linux LP observer](esp32p4/ipc-lp-observer.md) records the IPC observer control, the reset-boundary check and recovery evidence.
- [Retained vector witness](esp32p4/ipc-vector-witness.md) records per-role read entry and return counts and the last-call correlation with LP.
- [TRACE cause filter and LP drain](esp32p4/ipc-trace-cause.md) records standalone and native Linux controls, including the bounded LP deadline and stable producer-PC stops and their unresolved final producer coverage.
- [QEMU evidence](qemu/README.md) records RV32 virt baselines and their scope.
- [ESP32-P4 evidence](esp32p4/README.md) records physical BOOT and selected DEBUG runs, including the DEBUG96 scenarios found in the archive.
- [Run template](TEMPLATE.md) captures reproducible evidence for new runs.

[PROJECT_STATUS.md](../../PROJECT_STATUS.md) identifies the active milestone. [ROADMAP.md](../../ROADMAP.md) defines phase deliverables and gates. [ADRs](../decisions/README.md) record architectural approval separately from test results.
