#!/usr/bin/env bash
# Rootlessly extract all U880 proprietary firmware and sensor configs from the stock
# firmware package (or unpacked images directory) into an Arch-style FWDIR overlay
# ready for scripts/build-rootfs-image.sh.
#
# Usage:
#   scripts/extract-firmware.sh <stock.zip | stock-images-dir> <out-fwdir> \
#       [--persist <persist.img>] [--stage-initramfs] [--skip-verify]
set -euo pipefail

M="$(cd "$(dirname "$0")/.." && pwd)"

usage() {
    cat >&2 <<'EOF'
Usage:
  scripts/extract-firmware.sh <stock.zip | stock-images-dir> <out-fwdir> \
      [--persist <persist.img>] [--stage-initramfs] [--skip-verify]

Arguments:
  <stock.zip | stock-images-dir>
      Path to U880_B14_V3.0L.1_0311.zip OR an unpacked directory containing
      vendor.img, modem.img, and bluetooth.img (plus optional dsp.img).
  <out-fwdir>
      Destination overlay directory laid out like / (usr/lib/firmware/...).

Options:
  --persist <persist.img>
      Also extract sensor calibration & registry from your EDL persist backup.
  --stage-initramfs
      Copy the 3 Adreno GPU firmware files into stage1/initramfs/lib/firmware/qcom/.
  --skip-verify
      Skip sha256sum verification against tablet-rootfs/FIRMWARE.sha256.
EOF
    exit 2
}

if [ "$#" -lt 2 ]; then
    usage
fi

SRC_INPUT="$1"
OUT="$2"
shift 2

PERSIST_IMG=""
STAGE_INITRAMFS=0
SKIP_VERIFY=0

while [ "$#" -gt 0 ]; do
    case "$1" in
        --persist)
            [ "$#" -ge 2 ] || usage
            PERSIST_IMG="$2"
            shift 2
            ;;
        --stage-initramfs)
            STAGE_INITRAMFS=1
            shift
            ;;
        --skip-verify)
            SKIP_VERIFY=1
            shift
            ;;
        -h|--help)
            usage
            ;;
        *)
            echo "Unknown option: $1" >&2
            usage
            ;;
    esac
done

NEED_TOOLS=(debugfs mcopy mdir python3)
if [ -f "$SRC_INPUT" ]; then
    NEED_TOOLS+=(unzip)
fi
if [ "$SKIP_VERIFY" = 0 ]; then
    NEED_TOOLS+=(sha256sum)
fi

MISSING_TOOLS=()
for t in "${NEED_TOOLS[@]}"; do
    command -v "$t" >/dev/null 2>&1 || MISSING_TOOLS+=("$t")
done
if [ "${#MISSING_TOOLS[@]}" -gt 0 ]; then
    echo "Missing required host tool(s): ${MISSING_TOOLS[*]}" >&2
    echo "Install e2fsprogs mtools python3 unzip (or on NixOS: nix-shell -p e2fsprogs mtools python3 unzip)" >&2
    exit 1
fi

TMP_WORK="$(mktemp -d)"
trap 'rm -rf "$TMP_WORK"' EXIT

if [ -f "$SRC_INPUT" ]; then
    echo "[1/7] Unpacking vendor/modem/bluetooth/dsp images from zip..."
    UNPACK_DIR="$TMP_WORK/zip"
    mkdir -p "$UNPACK_DIR"
    mapfile -t ZIP_LIST < <(unzip -Z1 "$SRC_INPUT" | grep -E '(^|/)(vendor|modem|bluetooth|dsp)\.img$' || true)
    if [ "${#ZIP_LIST[@]}" -eq 0 ]; then
        echo "No vendor.img / modem.img / bluetooth.img found inside $SRC_INPUT" >&2
        exit 1
    fi
    unzip -q -j -d "$UNPACK_DIR" "$SRC_INPUT" "${ZIP_LIST[@]}"
    IMG_DIR="$UNPACK_DIR"
elif [ -d "$SRC_INPUT" ]; then
    if [ -f "$SRC_INPUT/vendor.img" ]; then
        IMG_DIR="$SRC_INPUT"
    elif [ -d "$SRC_INPUT/images" ] && [ -f "$SRC_INPUT/images/vendor.img" ]; then
        IMG_DIR="$SRC_INPUT/images"
    else
        echo "Could not find vendor.img in $SRC_INPUT" >&2
        exit 1
    fi
else
    echo "Input not found: $SRC_INPUT" >&2
    exit 1
fi

VENDOR_IMG="$IMG_DIR/vendor.img"
MODEM_IMG="$IMG_DIR/modem.img"
BT_IMG="$IMG_DIR/bluetooth.img"
DSP_IMG="$IMG_DIR/dsp.img"

for req in "$VENDOR_IMG" "$MODEM_IMG" "$BT_IMG"; do
    if [ ! -f "$req" ]; then
        echo "Missing required stock image: $req" >&2
        exit 1
    fi
done

mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"

mkdir -p \
    "$OUT/usr/lib/firmware/qcom/vpu" \
    "$OUT/usr/lib/firmware/qcom/u880" \
    "$OUT/usr/lib/firmware/qca6750" \
    "$OUT/usr/lib/firmware/ath11k/WCN6750/hw1.0" \
    "$OUT/usr/lib/firmware/updates/ath11k/WCN6750/hw1.0" \
    "$OUT/usr/lib/firmware/qca" \
    "$OUT/usr/share/qcom/u880/sensors" \
    "$OUT/usr/share/qcom/u880/socinfo"

echo "[2/7] Extracting GPU, Video (Iris), and Speaker Amp firmware from vendor.img..."
for f in gen71100_sqe.fw gen71100_gmu.bin gen71100_zap.mbn; do
    debugfs -R "dump /firmware/$f $OUT/usr/lib/firmware/qcom/$f" "$VENDOR_IMG" >/dev/null
    [ -s "$OUT/usr/lib/firmware/qcom/$f" ] || { echo "Failed extracting /firmware/$f from vendor.img" >&2; exit 1; }
done
debugfs -R "dump /firmware/vpu30_2v.mbn $OUT/usr/lib/firmware/qcom/vpu/vpu30_2v.mbn" "$VENDOR_IMG" >/dev/null
[ -s "$OUT/usr/lib/firmware/qcom/vpu/vpu30_2v.mbn" ] || { echo "Failed extracting vpu30_2v.mbn" >&2; exit 1; }
debugfs -R "dump /firmware/aw882xx_acf.bin $OUT/usr/lib/firmware/aw882xx_acf.bin" "$VENDOR_IMG" >/dev/null
[ -s "$OUT/usr/lib/firmware/aw882xx_acf.bin" ] || { echo "Failed extracting aw882xx_acf.bin" >&2; exit 1; }

echo "[3/7] Extracting ADSP, CDSP, and Wi-Fi 6 (qca6750) firmware from modem.img..."
mapfile -t MODEM_ENTRIES < <(MTOOLS_SKIP_CHECK=1 mdir -b -i "$MODEM_IMG" ::/image | tr -d '\r')
DSP_COPY=()
for entry in "${MODEM_ENTRIES[@]}"; do
    base="${entry##*/}"
    case "$base" in
        adsp2*|cdsp.*|cdsp_dtb.*|cdspr.jsn)
            DSP_COPY+=("$entry")
            ;;
    esac
done
if [ "${#DSP_COPY[@]}" -eq 0 ]; then
    echo "No ADSP/CDSP firmware files found in $MODEM_IMG ::/image" >&2
    exit 1
fi
MTOOLS_SKIP_CHECK=1 mcopy -n -o -i "$MODEM_IMG" "${DSP_COPY[@]}" "$OUT/usr/lib/firmware/qcom/u880/"

MTOOLS_SKIP_CHECK=1 mcopy -n -o -i "$MODEM_IMG" "::/image/qca6750/*" "$OUT/usr/lib/firmware/qca6750/"
cp -f "$OUT/usr/lib/firmware/qca6750/regdb.bin" "$OUT/usr/lib/firmware/ath11k/WCN6750/hw1.0/regdb.bin"
python3 "$M/scripts/make-ath11k-board2.py" \
    "$OUT/usr/lib/firmware/qca6750/bdwlan.elf" \
    "$OUT/usr/lib/firmware/updates/ath11k/WCN6750/hw1.0/board-2.bin" \
    "bus=ahb,qmi-chip-id=1,qmi-board-id=255"

echo "[4/7] Extracting Bluetooth 5.4 firmware from bluetooth.img..."
MTOOLS_SKIP_CHECK=1 mcopy -n -o -i "$BT_IMG" \
    "::/image/msbtfw12.mbn" "::/image/msbtfw12.tlv" "::/image/msnv12.bin" \
    "$OUT/usr/lib/firmware/qca/"

echo "[5/7] Extracting Hexagon CDSP shells (dsp.img) and ADSP sensor config + socinfo..."
if [ -f "$DSP_IMG" ]; then
    DSP_STAGE="$TMP_WORK/dsp"
    mkdir -p "$DSP_STAGE" "$OUT/usr/share/qcom/u880/dsp/cdsp" "$OUT/usr/lib/dsp"
    debugfs -R "rdump /cdsp $DSP_STAGE" "$DSP_IMG" >/dev/null 2>&1
    [ -d "$DSP_STAGE/cdsp" ] || { echo "Failed extracting /cdsp from $DSP_IMG" >&2; exit 1; }
    cp -a "$DSP_STAGE/cdsp/." "$OUT/usr/share/qcom/u880/dsp/cdsp/"
    chmod 0644 "$OUT/usr/share/qcom/u880/dsp/cdsp/"*
    ln -sfn /usr/share/qcom/u880/dsp/cdsp "$OUT/usr/lib/dsp/cdsp"
else
    echo "  Note: dsp.img not found, skipping /usr/share/qcom/u880/dsp/cdsp (needed later for Hexagon NPU)."
fi

SNS_STAGE="$TMP_WORK/sensors"
mkdir -p "$SNS_STAGE"
debugfs -R "rdump /etc/sensors $SNS_STAGE" "$VENDOR_IMG" >/dev/null 2>&1 || true
if [ -d "$SNS_STAGE/sensors" ]; then
    cp -a "$SNS_STAGE/sensors/." "$OUT/usr/share/qcom/u880/sensors/"
    rm -f "$OUT/usr/share/qcom/u880/sensors/hals.conf"
    if [ -f "$OUT/usr/share/qcom/u880/sensors/sns_reg_config" ] && [ ! -e "$OUT/usr/share/qcom/u880/sensors/sns_reg.conf" ]; then
        mv "$OUT/usr/share/qcom/u880/sensors/sns_reg_config" "$OUT/usr/share/qcom/u880/sensors/sns_reg.conf"
    fi
fi

# Static SM7675 / U880 socinfo strings expected by hexagonrpcd
printf 'Snapdragon\n' > "$OUT/usr/share/qcom/u880/socinfo/family"
printf 'QRD\n'        > "$OUT/usr/share/qcom/u880/socinfo/hw_platform"
printf 'CLIFFS7P\n'   > "$OUT/usr/share/qcom/u880/socinfo/machine"
printf 'Unknown\n'    > "$OUT/usr/share/qcom/u880/socinfo/platform_subtype"
printf '0\n'          > "$OUT/usr/share/qcom/u880/socinfo/platform_subtype_id"
printf '65536\n'      > "$OUT/usr/share/qcom/u880/socinfo/platform_version"
printf '1.0\n'        > "$OUT/usr/share/qcom/u880/socinfo/revision"
printf '643\n'        > "$OUT/usr/share/qcom/u880/socinfo/soc_id"

if [ -n "$PERSIST_IMG" ]; then
    [ -f "$PERSIST_IMG" ] || { echo "Missing persist image: $PERSIST_IMG" >&2; exit 1; }
    echo "[6/7] Extracting persist sensor calibration/registry from $PERSIST_IMG..."
    P_STAGE="$TMP_WORK/persist"
    mkdir -p "$P_STAGE" "$OUT/usr/share/qcom/u880/persist-sensors" "$OUT/var/lib/hexagonrpcd/persist-sensors"
    debugfs -R "rdump /sensors $P_STAGE" "$PERSIST_IMG" >/dev/null 2>&1
    if [ -d "$P_STAGE/sensors" ]; then
        cp -a "$P_STAGE/sensors/." "$OUT/usr/share/qcom/u880/persist-sensors/"
        cp -a "$P_STAGE/sensors/." "$OUT/var/lib/hexagonrpcd/persist-sensors/"
        if [ -d "$P_STAGE/sensors/registry/registry" ]; then
            mkdir -p "$OUT/usr/share/qcom/u880/sensors/registry"
            cp -a "$P_STAGE/sensors/registry/registry/." "$OUT/usr/share/qcom/u880/sensors/registry/"
        fi
    fi
else
    echo "[6/7] Skipping persist sensors (pass --persist <persist.img> to include sensor registry)."
fi

if [ "$STAGE_INITRAMFS" = 1 ]; then
    echo "Staging Adreno GPU firmware into stage1/initramfs/lib/firmware/qcom/..."
    mkdir -p "$M/stage1/initramfs/lib/firmware/qcom"
    cp -f \
        "$OUT/usr/lib/firmware/qcom/gen71100_sqe.fw" \
        "$OUT/usr/lib/firmware/qcom/gen71100_gmu.bin" \
        "$OUT/usr/lib/firmware/qcom/gen71100_zap.mbn" \
        "$M/stage1/initramfs/lib/firmware/qcom/"
fi

if [ "$SKIP_VERIFY" = 0 ]; then
    echo "[7/7] Verifying SHA-256 checksums against tablet-rootfs/FIRMWARE.sha256..."
    EXPECTED="$(grep -cve '^\s*\(#\|$\)' "$M/tablet-rootfs/FIRMWARE.sha256")"
    set +e
    VERIFY_OUT="$(cd "$OUT" && sha256sum -c "$M/tablet-rootfs/FIRMWARE.sha256" 2>&1)"
    VERIFY_RC=$?
    set -e
    OK_COUNT="$(printf '%s\n' "$VERIFY_OUT" | grep -c ': OK$' || true)"
    echo "Verified $OK_COUNT / $EXPECTED files OK in $OUT"
    if [ "$VERIFY_RC" -ne 0 ]; then
        echo "Warning: some checksums differed (expected only if your stock firmware is not U880_B14_V3.0L.1_0311):" >&2
        printf '%s\n' "$VERIFY_OUT" | grep -v ': OK$' | head -n 20 >&2
    fi
else
    echo "[7/7] Skipping SHA-256 verification (--skip-verify)."
fi

echo "Done: firmware overlay ready at $OUT"
