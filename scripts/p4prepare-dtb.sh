#!/usr/bin/env bash

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

DTS="$ROOT/device-tree/esp32p4/p4linux-esp32p4.dts"
DTB="$ROOT/build/esp32p4/dtb/p4linux-esp32p4.dtb"
INITRAMFS="$ROOT/build/buildroot-qemu/images/rootfs.cpio"

INITRD_START=$((0x48400000))
INITRD_LIMIT=$((0x48800000))

INITRD_SIZE=$(stat -c '%s' "$INITRAMFS")
INITRD_END=$((INITRD_START + INITRD_SIZE))

if (( INITRD_SIZE == 0 || INITRD_END > INITRD_LIMIT )); then
    echo "ERROR: Invalid initramfs size" >&2
    exit 1
fi

mkdir -p "$(dirname "$DTB")"

dtc -I dts -O dtb -o "$DTB" "$DTS"

fdtput -t x "$DTB" /chosen linux,initrd-start \
    "$(printf '%x' "$INITRD_START")"

fdtput -t x "$DTB" /chosen linux,initrd-end \
    "$(printf '%x' "$INITRD_END")"

printf 'Initramfs size : %d bytes\n' "$INITRD_SIZE"
printf 'Initramfs start: 0x%08x\n' "$INITRD_START"
printf 'Initramfs end  : 0x%08x\n' "$INITRD_END"

echo "Device Tree: $DTB"

echo "DTB verification:"

fdtget -t x "$DTB" /chosen linux,initrd-start
fdtget -t x "$DTB" /chosen linux,initrd-end

echo "DTB PREPARATION SUCCESS"

