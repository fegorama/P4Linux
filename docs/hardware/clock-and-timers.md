# Clocks and timers

| Facility | Established value | Scope |
| --- | --- | --- |
| SYSTIMER unit 0 | 52-bit counter, configured at 16 MHz | [BSP definitions](../../bsp/esp32p4/include/p4_systimer.h), [DTS](../../device-tree/esp32p4/p4linux-esp32p4.dts) and [v0.18.0](../esp32p4/milestone-v0.18.0.md). |
| SYSTIMER target 0 | CPU0 matrix source 53 to CLIC HWIRQ 27 | Linux clockevent routing. The milestone records a 250 Hz kernel tick configuration. |
| Machine cycle counter | Split RV32 `mcycleh` and `mcycle` | The [diagnostic reader](../../bsp/esp32p4/src/p4_cycle.c) uses high-low-high sampling. DEBUG95 reports roughly 360 MHz against the nominal software delay. |
| UART0 clock | 40 MHz XTAL in the validated setup | BOOT14 board and divisor evidence. [UART milestone](../esp32p4/milestone-v0.20.0.md) |

Linux uses SYSTIMER for clocksource and `sched_clock` and its target for periodic and one-shot event support. The v0.18.0 record reports registration and selection. The paired Phase 5 run measured periodic IRQ delivery against host time and confirmed Linux one-shot rearm over 30 sleeps. Independent clocksource drift, long-duration behavior and idle or frequency-change guarantees remain open. [Phase 5 physical run](../validation/esp32p4/phase5-linux-systimer.md#dedicated-physical-run) The DEBUG95 cycle measurements are diagnostic results. [Timing baseline](../decisions/ADR-0005-systimer-baseline.md) · [Definitive clocksource proposal](../decisions/ADR-0013-definitive-clocksource.md)
