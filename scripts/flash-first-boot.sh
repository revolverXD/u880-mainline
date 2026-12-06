#!/usr/bin/env bash
# Safely flash the first Linux boot image (e.g. stage1/u880-boot-sd.img) to boot_b
# via Qualcomm ABL fastboot on the U880, keeping Android untouched on slot A.
#
# Usage:
#   scripts/flash-first-boot.sh <boot.img> [--dry-run] [--no-reboot]
set -euo pipefail

MAX_BOOT_BYTES=100663296   # 96 MiB = boot_b partition size (24576 * 4096 B sectors)

usage() {
    cat >&2 <<'EOF'
Usage:
  scripts/flash-first-boot.sh <boot.img> [--dry-run] [--no-reboot]

Safely validates an Android boot image, verifies the tablet is in unlocked
ABL fastboot mode (NOT XBL's hardware-key fastboot and NOT fastbootd), asks
for confirmation, flashes boot_b, switches active slot to b, and reboots.

Options:
  --dry-run     Validate image & check device state without writing anything.
  --no-reboot   Do not run 'fastboot reboot' after flashing and set_active b.
EOF
    exit 2
}

if [ "$#" -lt 1 ]; then
    usage
fi

IMG=""
DRY_RUN=0
NO_REBOOT=0

while [ "$#" -gt 0 ]; do
    case "$1" in
        --dry-run)
            DRY_RUN=1
            shift
            ;;
        --no-reboot)
            NO_REBOOT=1
            shift
            ;;
        -h|--help)
            usage
            ;;
        -*)
            echo "Unknown option: $1" >&2
            usage
            ;;
        *)
            if [ -n "$IMG" ]; then
                echo "Unexpected extra argument: $1" >&2
                usage
            fi
            IMG="$1"
            shift
            ;;
    esac
done

[ -n "$IMG" ] || usage
[ -f "$IMG" ] || { echo "Boot image not found: $IMG" >&2; exit 2; }

SIZE="$(stat -c %s "$IMG")"
if [ "$SIZE" -le 0 ] || [ "$SIZE" -gt "$MAX_BOOT_BYTES" ]; then
    echo "Invalid boot image size: $SIZE bytes (expected 1..$MAX_BOOT_BYTES bytes)" >&2
    exit 2
fi

MAGIC="$(head -c 8 "$IMG" | tr -d '\0' || true)"
if [ "$MAGIC" != "ANDROID!" ]; then
    echo "Invalid boot image header in $IMG (expected 'ANDROID!' magic at offset 0)" >&2
    exit 2
fi

IMG_SHA="$(sha256sum "$IMG" | cut -c1-64)"
echo "Boot image : $IMG"
echo "Size       : $SIZE bytes"
echo "SHA-256    : $IMG_SHA"

command -v fastboot >/dev/null 2>&1 || {
    echo "Missing 'fastboot' (install android-tools, or on NixOS: nix-shell -p android-tools)" >&2
    exit 1
}

fb_present() {
    timeout 5 fastboot devices 2>/dev/null | grep -q .
}

adb_present() {
    command -v adb >/dev/null 2>&1 && adb devices 2>/dev/null | grep -q '[[:space:]]device$'
}

if ! fb_present; then
    if adb_present; then
        echo "Android device detected over ADB."
        if [ "$DRY_RUN" = 1 ]; then
            echo "[dry-run] Would run: adb reboot bootloader (to enter ABL fastboot)"
            echo "[dry-run] Planned writes:"
            echo "  fastboot flash boot_b $IMG"
            echo "  fastboot set_active b"
            [ "$NO_REBOOT" = 1 ] || echo "  fastboot reboot"
            echo "Dry run complete — nothing written."
            exit 0
        fi
        echo "Rebooting into ABL fastboot via 'adb reboot bootloader'..."
        adb reboot bootloader
        FOUND=0
        for _ in $(seq 1 30); do
            if fb_present; then
                FOUND=1
                break
            fi
            sleep 2
        done
        if [ "$FOUND" != 1 ]; then
            echo "Timed out waiting for fastboot after 'adb reboot bootloader'." >&2
            exit 3
        fi
    elif [ "$DRY_RUN" = 1 ]; then
        echo "[dry-run] No fastboot/ADB device attached."
        echo "[dry-run] Planned commands once tablet is in ABL fastboot (adb reboot bootloader):"
        echo "  fastboot oem device-info"
        echo "  fastboot flash boot_b $IMG"
        echo "  fastboot set_active b"
        [ "$NO_REBOOT" = 1 ] || echo "  fastboot reboot"
        echo "Dry run complete — nothing written."
        exit 0
    else
        echo "No tablet found in fastboot or ADB." >&2
        echo "Boot into Android with USB debugging on, plug USB-C directly into the PC, and run:" >&2
        echo "  adb reboot bootloader" >&2
        echo "(Do NOT use Vol- + Power: XBL fastboot refuses flashing.)" >&2
        exit 3
    fi
fi

echo "Checking ABL fastboot and unlock state ('fastboot oem device-info')..."
set +e
DEV_INFO="$(timeout 10 fastboot oem device-info 2>&1)"
INFO_RC=$?
set -e
printf '%s\n' "$DEV_INFO"
if [ "$INFO_RC" -ne 0 ] || ! printf '%s\n' "$DEV_INFO" | grep -qi 'Device unlocked:[[:space:]]*true'; then
    echo >&2
    echo "Aborting: tablet is NOT in unlocked ABL fastboot!" >&2
    echo "Possible reasons:" >&2
    echo "  1. You entered XBL fastboot (Vol- + Power), which rejects oem/flash commands." >&2
    echo "  2. You are in fastbootd ('adb reboot fastboot') instead of bootloader ('adb reboot bootloader')." >&2
    echo "  3. The bootloader has not been unlocked yet (see README Detailed Step 1)." >&2
    echo "Note: if Linux is already running and you entered fastboot via Linux 'reboot bootloader'," >&2
    echo "ABL refuses 'fastboot flash' — use scripts/flash-boot-b-dd.sh from Linux instead." >&2
    exit 4
fi

CUR_SLOT="$(timeout 10 fastboot getvar current-slot 2>&1 | tr '\r' '\n' | awk -F': ' '/current-slot:/{print $2}' || true)"
[ -n "$CUR_SLOT" ] && echo "Current slot: $CUR_SLOT"

echo
echo "Planned operations:"
echo "  1. fastboot flash boot_b $IMG"
echo "  2. fastboot set_active b"
if [ "$NO_REBOOT" = 1 ]; then
    echo "  3. (skipping reboot due to --no-reboot)"
else
    echo "  3. fastboot reboot"
fi

if [ "$DRY_RUN" = 1 ]; then
    echo
    echo "Dry run complete — nothing written."
    exit 0
fi

printf "\nType 'FLASH' to write boot_b and switch active slot to b: "
read -r CONFIRM
if [ "$CONFIRM" != "FLASH" ]; then
    echo "Aborted by user — nothing written."
    exit 1
fi

fastboot flash boot_b "$IMG"
fastboot set_active b
if [ "$NO_REBOOT" != 1 ]; then
    fastboot reboot
fi

echo
echo "Done: boot_b flashed and slot B set active."
echo "Note: ABL gives 7 tries on slot B before falling back to Android on slot A."
echo "Once booted, u880-boot-success.service marks slot B successful after 90 s."
echo "Connect over USB Ethernet: ssh root@172.16.42.2"
