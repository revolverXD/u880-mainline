#!/usr/bin/env bash
# Build and install patched iio-sensor-proxy 3.9 on the U880 tablet (/usr/local/lib/iio-sensor-proxy)
# to eliminate the D-Bus/libssc startup race that poisons KWin ClaimAccelerometer() on restart.
set -euo pipefail

M="$(cd "$(dirname "$0")/.." && pwd)"
U880_HOST="${U880_HOST:-192.168.X.Y}"
PATCH="$M/sensors/iio-sensor-proxy-3.9-fix-startup-race.patch"
DROPIN="$M/tablet-rootfs/etc/systemd/system/iio-sensor-proxy.service.d/u880-patched.conf"

rssh() {
    U880_HOST="$U880_HOST" "$M/scripts/rssh.sh" "$@"
}

echo "[1/3] Streaming patch and systemd drop-in to tablet..."
tar -C "$M" -cf - \
    "sensors/iio-sensor-proxy-3.9-fix-startup-race.patch" \
    "tablet-rootfs/etc/systemd/system/iio-sensor-proxy.service.d/u880-patched.conf" | \
rssh '
set -e
rm -rf /tmp/iio-sensor-proxy-stage
mkdir -p /tmp/iio-sensor-proxy-stage
tar -C /tmp/iio-sensor-proxy-stage -xpf -
install -d -m 0755 /etc/systemd/system/iio-sensor-proxy.service.d
install -m 0644 /tmp/iio-sensor-proxy-stage/tablet-rootfs/etc/systemd/system/iio-sensor-proxy.service.d/u880-patched.conf \
    /etc/systemd/system/iio-sensor-proxy.service.d/u880-patched.conf
'

echo "[2/3] Fetching, patching, and building iio-sensor-proxy 3.9 on tablet..."
rssh '
set -e
mkdir -p /usr/local/src
if [ ! -d /usr/local/src/iio-sensor-proxy/.git ]; then
    git clone --depth=1 --branch 3.9 https://gitlab.freedesktop.org/hadess/iio-sensor-proxy.git /usr/local/src/iio-sensor-proxy
fi
cd /usr/local/src/iio-sensor-proxy
git reset --hard HEAD
git apply --check /tmp/iio-sensor-proxy-stage/sensors/iio-sensor-proxy-3.9-fix-startup-race.patch
git apply /tmp/iio-sensor-proxy-stage/sensors/iio-sensor-proxy-3.9-fix-startup-race.patch
rm -rf build /tmp/iio-sensor-proxy-stage
meson setup build --prefix=/usr/local -Dssc-support=enabled
ninja -C build src/iio-sensor-proxy
install -d -m 0755 /usr/local/lib
install -m 0755 build/src/iio-sensor-proxy /usr/local/lib/iio-sensor-proxy
'

echo "[3/3] Reloading systemd and restarting iio-sensor-proxy.service..."
rssh '
set -e
systemctl daemon-reload
systemctl restart iio-sensor-proxy.service
systemctl is-active iio-sensor-proxy.service
'
