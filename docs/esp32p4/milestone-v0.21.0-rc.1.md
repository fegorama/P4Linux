# v0.21.0-rc.1 native integration baseline

This source candidate records the Phase 5 CPU0 integration baseline
after the autonomous BSP and DEBUG96 qualification. It includes the
Linux 6.18 RV32 NOMMU patch series, periodic and high-resolution
one-shot configurations, the BFLT BusyBox profile and initramfs build
inputs. The ESP32-P4 runtime uses CLIC, SYSTIMER and UART0 after the
PSRAM handoff. [Architecture](../architecture/native-linux-integration.md)

The [reconstruction procedure](../../patches/linux/esp32p4/README.md)
pins the upstream kernel revision and records the patch order and
packaging steps. The [artifact manifest](../../configs/phase5/reference.sha256)
records the historical image digests. The earlier physical validation
covers scoped native clockevent workloads. The sequential kernel-log workaround passed 100 physical repetitions. The IPC workload remains a
release blocker. See the [clockevent results](../validation/esp32p4/phase5-native-physical-regression.md)
and [IPC evidence](../validation/esp32p4/phase5-ipc-pipeline.md).

The Flight Recorder source, ABI tests and DEBUG96 diagnostic
configurations accompany the source baseline. Their qualification
covers the single-writer v1 profile and the observed RWDT reset domain.
[DEBUG96 results](../validation/esp32p4/debug96-fr-consolidation.md)
