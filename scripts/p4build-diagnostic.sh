#!/usr/bin/env bash

set -euo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"

KBUILD="${P4LINUX_KBUILD:-$ROOT/build/linux-esp32p4}"

GEN_CPIO="$KBUILD/usr/gen_init_cpio"

TEMPLATE="$ROOT/rootfs/diagnostic/initramfs.list.in"

BINARY="$ROOT/build/apps/p4init"

OUT="$ROOT/build/initramfs"

LIST="$OUT/diagnostic.list"

CPIO="$OUT/diagnostic.cpio"

echo "[P4BUILD] Building diagnostic userspace"

make -C "$ROOT/apps/p4init"

if [[ ! -x "$GEN_CPIO" ]]; then
    echo "[ERROR] gen_init_cpio not found: $GEN_CPIO" >&2
    exit 1
fi

if [[ ! -f "$BINARY" ]]; then
    echo "[ERROR] Diagnostic binary not found" >&2
    exit 1
fi

mkdir -p "$OUT"

sed "s|@P4INIT_BINARY@|$BINARY|g" \
    "$TEMPLATE" > "$LIST"

"$GEN_CPIO" "$LIST" > "$CPIO.tmp"

mv "$CPIO.tmp" "$CPIO"

echo "[P4BUILD] Diagnostic initramfs generated"

file "$BINARY"

ls -lh "$CPIO"

sha256sum "$CPIO"

echo "[P4BUILD] SUCCESS"
