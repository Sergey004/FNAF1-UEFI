#!/usr/bin/env bash
#
# run_qemu.sh - boot the game in QEMU with OVMF.
#
# The ESP is a directory that QEMU exposes as a virtual FAT drive, so the
# game image and the pak are copied into it before the machine starts.
#
# Usage: ./run_qemu.sh [--headless] [--debug] [--esp DIR] [--timeout SEC]
#
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

BUILD_DIR="$SCRIPT_DIR/build"
ESP_DIR="$SCRIPT_DIR/esp"
OVMF_CODE="${OVMF_CODE:-/usr/share/OVMF/OVMF_CODE_4M.fd}"
OVMF_VARS="${OVMF_VARS:-/usr/share/OVMF/OVMF_VARS_4M.fd}"
PAK="${PAK:-../fnaf1.pak}"

HEADLESS=0
DEBUG=0
TIMEOUT=120

while [ $# -gt 0 ]; do
    case "$1" in
        --headless) HEADLESS=1; shift ;;
        --debug)   DEBUG=1; shift ;;
        --esp)     ESP_DIR="$2"; shift 2 ;;
        --timeout) TIMEOUT="$2"; shift 2 ;;
        *) echo "unknown argument: $1" >&2; exit 2 ;;
    esac
done

if [ ! -f "$BUILD_DIR/BOOTX64.EFI" ]; then
    echo "BOOTX64.EFI is missing; run 'make uefi' first" >&2
    exit 1
fi

for file in "$OVMF_CODE" "$OVMF_VARS"; do
    if [ ! -f "$file" ]; then
        echo "firmware file is missing: $file" >&2
        exit 1
    fi
done

# The firmware writes to the variable store, so it needs a writable copy.
WORK_VARS="$BUILD_DIR/OVMF_VARS.fd"
cp "$OVMF_VARS" "$WORK_VARS"
chmod u+w "$WORK_VARS"

# Assemble the ESP.
mkdir -p "$ESP_DIR/EFI/BOOT" "$ESP_DIR/drivers"
cp "$BUILD_DIR/BOOTX64.EFI" "$ESP_DIR/EFI/BOOT/BOOTX64.EFI"

if [ -f "$PAK" ]; then
    # The game looks for the pak next to its own image.
    cp "$PAK" "$ESP_DIR/EFI/BOOT/fnaf1.pak"
    echo "pak: $PAK"
else
    echo "pak not found at $PAK; the game will report the missing data" >&2
fi

# AudioDxe is optional; it comes from OpenCore and is not in the repository.
if [ -f "$ESP_DIR/drivers/AudioDxe.efi" ]; then
    echo "AudioDxe: present"
else
    echo "AudioDxe: absent, the game will run without sound"
fi

QEMU_ARGS=(
    -machine q35
    -m 2G
    -enable-kvm  
    -device intel-iommu
    -cpu host
    -drive "if=pflash,format=raw,readonly=on,file=$OVMF_CODE"
    -drive "if=pflash,format=raw,file=$WORK_VARS"
    -drive "format=raw,file=fat:rw:$ESP_DIR"
    -serial mon:stdio
    -no-reboot
    -nic none
    # The USB tablet gives the firmware a real absolute pointer.
    -usb
    -device usb-tablet
    -device intel-hda
    -device hda-output
    -device ac97
)

if [ "$HEADLESS" -eq 1 ]; then
    QEMU_ARGS+=(-display none)
else
    QEMU_ARGS+=(-display gtk)
fi

if [ "$DEBUG" -eq 1 ]; then
    echo "starting QEMU in debug mode; press Ctrl-A X to quit"
    exec qemu-system-x86_64 "${QEMU_ARGS[@]}" -s -S
fi

echo "starting QEMU (timeout ${TIMEOUT}s)"
exec timeout "$TIMEOUT" qemu-system-x86_64 "${QEMU_ARGS[@]}"
