#!/usr/bin/env bash
# Package clean, redistributable GPL-2.0 kernel release artifacts (zero proprietary firmware).
#
# Usage:
#   scripts/package-kernel-release.sh [--kernel-dir <dir>] [--modules-out <dir>] [--dtb <file>] [--config <file>] [--out-dir <dir>]
set -euo pipefail

M=$(cd "$(dirname "$0")/.." && pwd)

KERNEL_DIR="$M/linux-7.4-rc4"
MODULES_OUT="$M/modules-out"
DTB="$M/stage1/dtb2-u880.dtb"
CONFIG=""
OUT_DIR=""

usage() {
    cat >&2 <<'EOF'
Usage:
  scripts/package-kernel-release.sh [options]

Package redistributable GPL-2.0 kernel, DTB, config, and stripped modules into
a release directory with SHA256SUMS. Aborts if required UFS/fastrpc modules are
missing, vermagic mismatches, or any proprietary firmware blobs are found.

Options:
  --kernel-dir <dir>    Built Linux kernel tree (default: <repo>/linux-7.4-rc4)
  --modules-out <dir>   Staging root from modules_install (default: <repo>/modules-out)
  --dtb <file>          Device tree blob (default: <repo>/stage1/dtb2-u880.dtb)
  --config <file>       Kernel config file (default: <repo>/kernel/u880-7.4.config, or <kernel-dir>/.config)
  --out-dir <dir>       Output directory (default: <repo>/out/release-<release>)
  -h, --help            Show this help message
EOF
    exit 2
}

while [ "$#" -gt 0 ]; do
    case "$1" in
        --kernel-dir)
            KERNEL_DIR=${2:?missing --kernel-dir value}
            shift 2
            ;;
        --modules-out)
            MODULES_OUT=${2:?missing --modules-out value}
            shift 2
            ;;
        --dtb)
            DTB=${2:?missing --dtb value}
            shift 2
            ;;
        --config)
            CONFIG=${2:?missing --config value}
            shift 2
            ;;
        --out-dir)
            OUT_DIR=${2:?missing --out-dir value}
            shift 2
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

[ -d "$KERNEL_DIR" ] || { echo "Error: kernel dir not found: $KERNEL_DIR" >&2; exit 1; }
KERNEL_DIR=$(cd "$KERNEL_DIR" && pwd)

RELEASE_FILE="$KERNEL_DIR/include/config/kernel.release"
[ -s "$RELEASE_FILE" ] || { echo "Error: missing kernel.release at $RELEASE_FILE (is the kernel built?)" >&2; exit 1; }
RELEASE=$(tr -d '[:space:]' < "$RELEASE_FILE")
[ -n "$RELEASE" ] || { echo "Error: empty kernel.release in $RELEASE_FILE" >&2; exit 1; }

IMAGE_GZ="$KERNEL_DIR/arch/arm64/boot/Image.gz"
[ -s "$IMAGE_GZ" ] || { echo "Error: missing kernel image: $IMAGE_GZ" >&2; exit 1; }

[ -d "$MODULES_OUT" ] || { echo "Error: modules-out dir not found: $MODULES_OUT" >&2; exit 1; }
MODULES_OUT=$(cd "$MODULES_OUT" && pwd)
MOD_SRC="$MODULES_OUT/lib/modules/$RELEASE"
[ -d "$MOD_SRC/kernel" ] || { echo "Error: missing module tree: $MOD_SRC/kernel" >&2; exit 1; }

REQUIRED_MODS=(
    "kernel/drivers/ufs/host/ufs-qcom.ko"
    "kernel/drivers/soc/qcom/qcom_ice.ko"
    "kernel/drivers/phy/qualcomm/phy-qcom-qmp-ufs.ko"
    "kernel/drivers/misc/fastrpc.ko"
)
for rel_mod in "${REQUIRED_MODS[@]}"; do
    [ -s "$MOD_SRC/$rel_mod" ] || { echo "Error: missing required module: $MOD_SRC/$rel_mod" >&2; exit 1; }
done

if command -v modinfo >/dev/null 2>&1; then
    for vm_mod in "kernel/drivers/ufs/host/ufs-qcom.ko" "kernel/drivers/misc/fastrpc.ko"; do
        vermagic=$(modinfo -F vermagic "$MOD_SRC/$vm_mod" 2>/dev/null || true)
        case "$vermagic" in
            "$RELEASE "*) ;;
            *)
                echo "Error: vermagic mismatch on $vm_mod: got '$vermagic', expected prefix '$RELEASE '" >&2
                exit 1
                ;;
        esac
    done
fi

if [ ! -s "$DTB" ]; then
    if command -v dtc >/dev/null 2>&1; then
        echo "DTB not found at $DTB; compiling from dts/u880.dts..."
        mkdir -p "$(dirname "$DTB")"
        bash "$M/scripts/build-dtb-from-dts.sh" "$DTB"
    else
        echo "Error: missing DTB at $DTB and dtc is not on PATH" >&2
        exit 1
    fi
fi
[ -s "$DTB" ] || { echo "Error: empty or missing DTB: $DTB" >&2; exit 1; }

if [ -z "$CONFIG" ]; then
    if [ -s "$M/kernel/u880-7.4.config" ]; then
        CONFIG="$M/kernel/u880-7.4.config"
    else
        CONFIG="$KERNEL_DIR/.config"
    fi
fi
[ -s "$CONFIG" ] || { echo "Error: missing config file: $CONFIG" >&2; exit 1; }

command -v zstd >/dev/null 2>&1 || { echo "Error: zstd is required on PATH" >&2; exit 1; }
command -v sha256sum >/dev/null 2>&1 || { echo "Error: sha256sum is required on PATH" >&2; exit 1; }

[ -n "$OUT_DIR" ] || OUT_DIR="$M/out/release-$RELEASE"
mkdir -p "$OUT_DIR"
OUT_DIR=$(cd "$OUT_DIR" && pwd)

TMP_DIR=$(mktemp -d)
trap 'rm -rf "$TMP_DIR"' EXIT

mkdir -p "$TMP_DIR/lib/modules"
cp -a "$MOD_SRC" "$TMP_DIR/lib/modules/$RELEASE"
STAGED_MOD="$TMP_DIR/lib/modules/$RELEASE"

# Strip host build/source symlinks so no build machine paths leak into the tarball.
rm -f "$STAGED_MOD/build" "$STAGED_MOD/source"

# Safety scan: refuse to package any proprietary firmware blobs or lib/firmware directories.
FW_HITS=$(find "$TMP_DIR" \( -path '*/lib/firmware' -o -path '*/lib/firmware/*' -o -name 'gen71100_*' -o -name '*.mbn' -o -name '*.elf' -o -name '*.fw' \) -print)
if [ -n "$FW_HITS" ]; then
    echo "Error: refusing to package proprietary firmware entries:" >&2
    printf '%s\n' "$FW_HITS" >&2
    exit 1
fi

MOD_TAR="modules-$RELEASE.tar.zst"
IMG_OUT="Image-$RELEASE.gz"
CFG_OUT="config-$RELEASE"
DTB_OUT="dtb2-u880.dtb"

tar --sort=name --owner=0 --group=0 --numeric-owner -C "$TMP_DIR" -cf - "lib/modules/$RELEASE" \
    | zstd -f -19 -T0 -q -o "$OUT_DIR/$MOD_TAR"

cp "$IMAGE_GZ" "$OUT_DIR/$IMG_OUT"
cp "$DTB" "$OUT_DIR/$DTB_OUT"
cp "$CONFIG" "$OUT_DIR/$CFG_OUT"

(
    cd "$OUT_DIR"
    LC_ALL=C sha256sum "$IMG_OUT" "$CFG_OUT" "$DTB_OUT" "$MOD_TAR" > SHA256SUMS
)

echo "== Packaged release artifacts for $RELEASE in $OUT_DIR =="
ls -lh "$OUT_DIR/$IMG_OUT" "$OUT_DIR/$CFG_OUT" "$OUT_DIR/$DTB_OUT" "$OUT_DIR/$MOD_TAR" "$OUT_DIR/SHA256SUMS"
echo ""
echo "== SHA256SUMS =="
cat "$OUT_DIR/SHA256SUMS"
echo ""
echo "== Publish example =="
echo "gh release create kernel-$RELEASE -R OWNER/u880-mainline --target main \\"
echo "  --title \"Linux $RELEASE Prebuilt Kernel, DTB & Modules\" \\"
echo "  \"$OUT_DIR/$IMG_OUT\" \\"
echo "  \"$OUT_DIR/$DTB_OUT\" \\"
echo "  \"$OUT_DIR/$MOD_TAR\" \\"
echo "  \"$OUT_DIR/$CFG_OUT\" \\"
echo "  \"$OUT_DIR/SHA256SUMS\""
