#!/usr/bin/env bash
# Reproducible helper documenting and deploying the U880 Hexagon NPU userspace stack:
#   1. Extracts stock CRM-matched CDSP shells from dsp.img (/cdsp/*) to /usr/share/qcom/u880/dsp/cdsp/
#   2. Clones and builds https://github.com/qualcomm/fastrpc (libcdsprpc + cdsprpcd) on the tablet
#   3. Extracts aarch64-oe-linux-gcc11.2 + hexagon-v75/v73 runtime from a QAIRT SDK zip to /opt/qairt
#
# Usage:
#   DSP_IMG=/path/to/dsp.img QAIRT_ZIP=/path/to/v2.53.0.261127.zip U880_HOST=192.168.X.Y scripts/install-npu-fastrpc.sh
set -euo pipefail

M="$(cd "$(dirname "$0")/.." && pwd)"
U880_HOST="${U880_HOST:-192.168.X.Y}"
DSP_IMG="${DSP_IMG:-$M/../recovery/stock/U880_B14_V3.0L.1_0311/images/dsp.img}"
QAIRT_ZIP="${QAIRT_ZIP:-}"

rssh() {
    U880_HOST="$U880_HOST" "$M/scripts/rssh.sh" "$@"
}

if [ ! -f "$DSP_IMG" ]; then
    echo "Missing dsp.img at $DSP_IMG (set DSP_IMG=...)" >&2
    exit 1
fi

echo "[1/4] Extracting stock /cdsp shells from $DSP_IMG..."
TMP_DSP="$(mktemp -d)"
trap 'rm -rf "$TMP_DSP"' EXIT
debugfs -R "rdump /cdsp $TMP_DSP" "$DSP_IMG" >/dev/null
tar -C "$TMP_DSP/cdsp" -cf - . | rssh 'mkdir -p /usr/share/qcom/u880/dsp/cdsp /usr/lib/dsp && tar -C /usr/share/qcom/u880/dsp/cdsp -xpf - && chown -R root:root /usr/share/qcom/u880/dsp && chmod 0755 /usr/share/qcom/u880/dsp /usr/share/qcom/u880/dsp/cdsp && chmod 0644 /usr/share/qcom/u880/dsp/cdsp/* && ln -sfn /usr/share/qcom/u880/dsp/cdsp /usr/lib/dsp/cdsp'

echo "[2/4] Building and installing qualcomm/fastrpc on tablet..."
rssh 'mkdir -p /usr/local/src && if [ ! -d /usr/local/src/fastrpc/.git ]; then git clone --depth=1 https://github.com/qualcomm/fastrpc.git /usr/local/src/fastrpc; fi && cd /usr/local/src/fastrpc && ./gitcompile --prefix=/usr/local && make install && rm -f /usr/lib/udev/rules.d/60-fastrpc.rules /usr/lib/systemd/system/adsprpcd*.service /usr/lib/systemd/system/sdsprpcd.service /usr/lib/systemd/system/gdsp*.service /usr/lib/systemd/system/cdsp1rpcd.service /usr/lib/systemd/system/cdsprpcd*.service && ldconfig'

echo "[3/4] Deploying U880 systemd, udev, profile, and u880-npu-check..."
chmod 0755 "$M/tablet-rootfs/usr/local/bin/u880-npu-check"
tar -C "$M/tablet-rootfs" -cf - \
    etc/systemd/system/cdsprpcd.service \
    etc/udev/rules.d/80-u880-fastrpc.rules \
    etc/ld.so.conf.d/u880-npu.conf \
    etc/profile.d/u880-npu.sh \
    usr/local/bin/u880-npu-check | \
rssh 'tar -C / -xpf - && chmod 0644 /etc/systemd/system/cdsprpcd.service /etc/udev/rules.d/80-u880-fastrpc.rules /etc/ld.so.conf.d/u880-npu.conf /etc/profile.d/u880-npu.sh && chmod 0755 /usr/local/bin/u880-npu-check && setfacl -m g:fastrpc:rw /dev/dma_heap/system && udevadm control --reload && systemctl daemon-reload && systemctl enable --now cdsprpcd.service && ldconfig'

if [ -n "$QAIRT_ZIP" ]; then
    [ -f "$QAIRT_ZIP" ] || { echo "Missing QAIRT_ZIP=$QAIRT_ZIP" >&2; exit 1; }
    echo "[4/4] Extracting and deploying QAIRT ARM64 + Hexagon v73/v75 runtime..."
    TMP_QAIRT="$(mktemp -d)"
    TOP_DIR="$(unzip -Z1 "$QAIRT_ZIP" | head -n 1 | cut -d/ -f1-2)"
    unzip -q -d "$TMP_QAIRT" "$QAIRT_ZIP" \
        "$TOP_DIR/bin/aarch64-oe-linux-gcc11.2/*" \
        "$TOP_DIR/lib/aarch64-oe-linux-gcc11.2/*" \
        "$TOP_DIR/lib/hexagon-v75/*" \
        "$TOP_DIR/lib/hexagon-v73/*" \
        "$TOP_DIR/include/QNN/*"
    tar -C "$TMP_QAIRT/$TOP_DIR" -cf - . | rssh 'rm -rf /opt/qairt && mkdir -p /opt/qairt && tar -C /opt/qairt -xpf - && chown -R root:root /opt/qairt && chmod -R a+rX /opt/qairt && ldconfig'
    rm -rf "$TMP_QAIRT"
else
    echo "[4/4] Skipping QAIRT SDK deploy (pass QAIRT_ZIP=/path/to/vX.Y.Z.zip to install /opt/qairt)."
fi
