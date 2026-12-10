# Watchdog and reset

The loader disables the inherited RTC watchdog before the diagnostic monitor or Linux handoff. The monitor validates the retained buffer before arming RWDT stage 0 with `WDT_STAGE_ACTION_RESET_SYSTEM` and 1,500,000 ticks. Stages 1 through 3 are disabled in this diagnostic path. The timeout in seconds is UNVERIFIED for the archived clock conditions. [Loader](../../bootloader/esp32p4/main/loader.c) · [Monitor](../../bsp/esp32p4/src/p4_flight_recorder.c)

In the archived diagnostic runs ROM reports `rst:0x9 (HP_SYS_LP_WDT_RESET)`. The recorder survives that observed reset. The incomplete-write command invalidates the slot and leaves the event unpublished before arming RWDT. The recovery test checks that the partial event remains invalid and that its sequence can be reused. This is a staged incomplete write before reset. [V&V evidence](../validation/esp32p4/README.md) · [ADR-0010](../decisions/ADR-0010-rwdt-diagnostic-reset.md)

The loader also reads a ROM-saved PC in the retention and recorder profiles. DEBUG67 records that value on exercised reset paths. Ownership and validity across other silicon and reset causes are UNVERIFIED. A full reset-domain matrix, power-loss behavior and Linux watchdog ownership are TBD. [Production watchdog proposal](../decisions/ADR-0016-production-watchdog.md)
