# P4Linux v0.18.0-systimer-linux

Date: 2026-12-03
Linux baseline: v6.18
Kernel development commit: 80af47496

## Implemented components

- Native Linux RV32 NOMMU in M-mode.
- Native ESP32-P4 52-bit SYSTIMER at 16 MHz.
- Native clocksource and sched_clock.
- CPU0 interrupt matrix routing.
- SYSTIMER source 53 routed to CLIC HWIRQ 27.
- Linux generic IRQ domain integration.
- Periodic and one-shot clockevent implementation.
- Kernel tick configured at 250 Hz.
- No CPU emulation.
- No resident FreeRTOS scheduler.

## Physical hardware validation

- PSRAM: 32 MiB.
- Native clocksource registration: PASS.
- Native clocksource selection: PASS.
- Native clockevent registration: PASS.
- Early CLIC hardware self-test: PASS.
- Previous boot stall after futex initialization resolved.
- Initramfs unpacking: PASS.
- Initrd memory release: PASS.
- Kernel initialization reaches PID 1 execution attempt.

## Boot milestones

Times relative to the kernel sched_clock:

- Clockevent registration: 32.808 ms.
- Early CLIC self-test success: 104.366 ms.
- Futex initialization: 187.951 ms.
- Native clocksource selection: 227.766 ms.
- Initramfs unpacking: 263.271 ms.
- Initrd memory release: 408.423 ms.
- PID 1 execution attempt: 419.653 ms.

## QEMU regression

- Linux NOMMU with 32 MiB: PASS.
- CLINT and PLIC: PASS.
- UART 16550A: PASS.
- BusyBox login: PASS.
- Dynamic memory allocation: PASS.
- File operations: PASS.
- Timer and sleep: PASS.
- Native application exit status: 0.

## Known limitations

- PID 1 encounters an instruction access fault in U-mode.
- Fault address: 0x48f0011a.
- Exception cause: 1.
- PMP permissions are the primary suspected cause.
- Periodic interrupt frequency requires direct measurement.
- One-shot clockevents require Linux hardware validation.
- Full UART/TTY driver remains pending.
- Complete kernel/userspace memory isolation is not implemented.

## Next milestone

v0.19.0: Native Linux userspace execution on ESP32-P4.
