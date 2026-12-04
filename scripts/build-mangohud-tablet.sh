#!/usr/bin/env bash
# Reproducibly build and install MangoHud v0.8.1 (with mangoapp + mangohudctl)
# natively on the U880 tablet (Arch Linux ARM aarch64), since Arch ARM repos do not ship mangohud.
# Usage: U880_HOST=<ip> scripts/build-mangohud-tablet.sh
set -euo pipefail

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
REPO=$(cd "$HERE/.." && pwd)
PATCH="$REPO/patches/u880/mangohud-0001-gcc16-sstream.patch"
TAG="v0.8.1"

[ -f "$PATCH" ] || { echo "Missing patch: $PATCH" >&2; exit 1; }

"$HERE/rssh.sh" "
set -euo pipefail
pacman -S --needed --noconfirm base-devel git meson ninja cmake glslang python-mako vulkan-headers glfw glew spdlog nlohmann-json wayland-protocols libxkbcommon
mkdir -p /root/src
rm -rf /root/src/MangoHud
git clone --depth 1 --branch '$TAG' https://github.com/flightlessmango/MangoHud.git /root/src/MangoHud
"

cat "$PATCH" | "$HERE/rssh.sh" 'git -C /root/src/MangoHud apply -'

"$HERE/rssh.sh" '
set -euo pipefail
cd /root/src/MangoHud
meson setup build \
  --prefix=/usr/local \
  --buildtype=release \
  -Dmangoapp=true \
  -Dmangohudctl=true \
  -Dwith_nvml=disabled \
  -Dwith_xnvctrl=disabled \
  -Dwith_wayland=enabled \
  -Dwith_x11=enabled \
  -Dwith_dbus=enabled
ninja -C build -j6
ninja -C build install
ln -sf /usr/local/share/vulkan/implicit_layer.d/MangoHud.aarch64.json /usr/share/vulkan/implicit_layer.d/MangoHud.aarch64.json
ldconfig
sync
which mangoapp mangohud mangohudctl
'
