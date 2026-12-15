#!/usr/bin/env bash
set -euo pipefail

project=$(cd "$(dirname "$0")" && pwd)
run=$(cd "$1" && pwd)
board="$run/board"
candidate="$run/candidate/p4linux_lp_observer.bin"
python="$HOME/.espressif/python_env/idf5.5_py3.13_env/bin/python"
flash=("$python" -m esptool --chip esp32p4 -p /dev/ttyACM0 -b 460800)
original=(0x8000 "$board/partitions-before.bin" 0x10000 "$board/factory-before.bin" 0x110000 "$board/linux-before.bin")
keep=(--flash_mode keep --flash_freq keep --flash_size keep)

(cd "$run" && sha256sum --quiet -c preflight.sha256)
(cd "$board" && sha256sum --quiet -c recovery.sha256)
test "$(stat -c %s "$candidate")" -le $((0x100000))
"${flash[@]}" verify_flash "${original[@]}" >"$board/verify-before.log" 2>&1
grep -q 'ESP32-P4 (revision v1.3)' "$board/verify-before.log"
observed_mac=$(grep '^MAC: ' "$board/verify-before.log")
expected_mac=$(grep '^MAC: ' "$board/recovery-origin.log")
test "$observed_mac" = "$expected_mac"

restore() {
    status=$?
    trap - EXIT INT TERM
    if (cd "$board" && sha256sum --quiet -c recovery.sha256) &&
       "${flash[@]}" --after no_reset write_flash "${keep[@]}" \
           0x10000 "$board/factory-before.bin" >"$board/restore.log" 2>&1 &&
       "${flash[@]}" --after hard_reset verify_flash "${original[@]}" \
           >"$board/verify-restored.log" 2>&1; then
        echo "Original factory, Linux and partition table verified"
        exit "$status"
    fi
    echo "Restoration failed. Full recovery image available in $board" >&2
    exit 2
}

trap restore EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
"${flash[@]}" --after no_reset write_flash "${keep[@]}" 0x10000 "$candidate" >"$board/flash.log" 2>&1
"${flash[@]}" --after hard_reset verify_flash 0x10000 "$candidate" >"$board/verify-candidate.log" 2>&1
"$python" "$project/capture.py" "$board/serial.log"
