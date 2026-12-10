# Interrupt controller

The BSP and Linux use the ESP32-P4 CLIC with the CPU0 interrupt matrix. A peripheral matrix source and its destination CLIC hardware IRQ are separate identifiers. The Linux IRQ domain can assign a separate software IRQ number.

| Device | Matrix source | CLIC HWIRQ | Evidence |
| --- | --- | --- | --- |
| SYSTIMER target 0 | 53 | 27 | [BSP header](../../bsp/esp32p4/include/p4_systimer.h) and [v0.18.0](../esp32p4/milestone-v0.18.0.md) |
| UART0 | 31 | 28 | [v0.20.0](../esp32p4/milestone-v0.20.0.md) and [DTS](../../device-tree/esp32p4/p4linux-esp32p4.dts) |
| Software IRQ diagnostic | 79 | 26 | [BSP header](../../bsp/esp32p4/include/p4_clic.h) |

The DTS describes the CLIC node and consumer interrupt assignments. Its separate matrix node is disabled. The kernel programs routing through platform code as recorded by kernel revision `ceba5acca`. Project revisions `d5bbe52` and `8aa5a4f` record standalone CLIC and early Linux interrupt delivery. [ADR-0004](../decisions/ADR-0004-native-clic.md)

CPU1 routing behavior, inter-core interrupt handling and concurrent interrupt ownership are UNVERIFIED in the single-core Linux profile. [SMP evaluation](../decisions/ADR-0017-multicore-support.md)
