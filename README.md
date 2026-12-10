# P4Linux

Native Linux port for the Espressif ESP32-P4 SoC.

## Project goals

- Native RISC-V RV32 execution.
- Linux kernel without MMU.
- No CPU emulation.
- No underlying RTOS during kernel execution.
- BusyBox-based userspace.
- SD card storage and Ethernet networking.
- Reproducible build system.

## Target hardware

- ESP32-P4
- 32 MiB PSRAM
- 16 MiB flash
- Waveshare ESP32-P4-Module-DEV-KIT

## Development environment

- Debian 13 (Trixie)
- GCC RISC-V cross-compilation toolchain
- GNU Make
- GDB
- QEMU
- ESP-IDF
- Buildroot

## Project status

The latest qualified native release is `v0.20.0-native-uart`. The [v0.21.0-rc.1 source candidate](docs/esp32p4/milestone-v0.21.0-rc.1.md) records the current Phase 5 baseline. Earlier physical milestones established a native Linux 6.18 boot and functional diagnostic userspace. DEBUG96 validated Flight Recorder retention and RWDT recovery on physical hardware. The Phase 4 CPU0 BSP qualification passed. Phase 5 native Linux integration is active.

## Documentation

- [Current status and handover](PROJECT_STATUS.md)
- [Roadmap and phase gates](ROADMAP.md)
- [System architecture](docs/architecture/README.md)
- [Hardware reference](docs/hardware/README.md)
- [Verification and validation](docs/validation/README.md)
- [Architecture Decision Records](docs/decisions/README.md)
- [Engineering guidelines](AGENTS.md)
