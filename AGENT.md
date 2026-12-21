# AGENT.md: rebuilding and maintaining the U880 mainline port

Guidance for any AI agent or maintainer working on mainline Linux `7.4.0-u880e` (`7.4` final / `7.4.x`, with `7.4.0-rc4-u880e` fallback and legacy `7.3.1`) + Arch Linux ARM + KDE Plasma Mobile 6.8 for the **Alldocube iPlay 70 mini Ultra (U880, Qualcomm SM7675 "Cliffs")**.

Read `README.md` first (status tables, Quick Start, repository map, and full step-by-step reference), then read the header comment of any script before running it.

## Rules that override everything else

1. **Ask the user before any action that wipes the tablet, writes a partition, or reboots the device** (`dd` to `boot_a`/`boot_b`, formatting `userdata`/`archdata`, anything over EDL or `fastboot`). Show the exact command, the target block device/slot, and the backup taken first.
2. **Firmware & partition safety:**
   - **Never** tick/run QFIL/EDL `"Erase all before download"`.
   - **Never** write `abl`, `xbl`, `vendor_boot`, `dtbo`, or `vbmeta` from Linux. Only `boot_a`/`boot_b` are written by the boot scripts here.
   - **Never** flash stock images one partition at a time in fastboot; recovery uses the full-stock EDL XMLs (`rawprogram_all.xml` + `patch0.xml`). *(The one exception is the GSI/unlock step flashing stock `vbmeta`/`vbmeta_system` on slots `a` & `b` in `fastbootd`.)*
   - **`V3.0L.4_20260314` vs `V3.0L.1_0311`:** L.4 adds ABL anti-tamper that blocks direct `abl.elf` replacement. A **locked** L.4 tablet can first back up partitions and downgrade over EDL to full stock `U880_B14_V3.0L.1_0311` (`rawprogram_all.xml` + `patch0.xml`, no rollback block while locked — verified on the reference unit before unlocking). Once unlocked, **never** let the tablet take a stock OTA.
3. **Never commit, upload, or print private keys, signing keys, or passwords.** Default image passwords `alarm`/`root` must be changed on any new install.
4. **Never commit or publish proprietary binaries/weights.** Vendor firmware (`gen71100_*`, `adsp2.*`, `cdsp.*`, `qca6750/*`, `msbtfw12.*`, `vpu30_2v.mbn`, `aw882xx_acf.bin`, etc.), stock images, `abl.elf` unlock files, packed `boot.img` files containing GPU blobs, QAIRT SDKs, model weights, and upstream Linux source trees stay out of git (`.gitignore` is a whitelist) and out of GitHub Releases.
5. **Report outcomes truthfully.** Verify after every edit; if a check fails or was skipped, report the exact command and output without extrapolating.

## Environment, paths, and tablet access

- **Paths & layout:** Legacy scripts hardcode `/home/USER/External/work/src/mainline` and sibling `../LineageOS/` (`clang-r574158` and `system/tools/mkbootimg`); newer scripts resolve their own repo root (`$M`). When working from another checkout location, run the two `sed` lines in `README.md` ("Paths") temporarily without committing them.
- **Host build tools:**
  - **NixOS:** `scripts/build-kernel-nix.sh` builds `Image`, `Image.gz`, modules, and `INSTALL_MOD_STRIP=1 modules_install` using Nix unwrapped Clang 21 + Rust + `bindgen`; wrap DTB/initramfs/boot-image helpers in `nix-shell -p dtc cpio python3 kmod` when those tools are not on `PATH`.
  - **Ubuntu / `aosp` container / standard Linux:** uses `LLVM=-18` (GitHub Actions Ubuntu 24.04) or `LLVM=1` Clang 21 + `rustup` + `bindgen-cli 0.72.1`, or Android `clang-r574158` under `$SRC/LineageOS/`. Other host tools: `dtc`, `fastboot`, `adb` (`android-tools`), `e2fsprogs`, `mtools`, `unzip`, `libarchive` (`bsdtar`), `cpio`, `zstd`, `python3`, and `bkerler/edl`.
- **Reaching the tablet:**
  - **Wi-Fi SSH:** `U880_HOST=<ip> scripts/rssh.sh '<cmd>'`. Wi-Fi / `s2idle` latency can spike, so use `-o ConnectTimeout=30 -o ServerAliveInterval=10` and wrap long on-device builds/benchmarks in `systemd-inhibit --what=idle:sleep`.
  - **USB gadget Ethernet:** `172.16.42.2` (PC side `172.16.42.1/24`), or link-local IPv6 (`ssh root@fe80::<tablet>%<iface>`). Keep NetworkManager profile `u880-usb` scoped with empty `connection.interface-name` and `match.interface-name enp*u*` so it never hijacks the PC's wired NIC. USB Ethernet does not survive suspend and needs a direct PC USB port (no hubs).
  - Do not run interactive `btmgmt` subcommands over SSH without `timeout`. Do not use `pkill -f <pattern>` when `<pattern>` appears in your own SSH command line.

## Key workflows and scripts

- **Firmware extraction (rootless):**
  - `scripts/extract-firmware.sh <U880_B14_V3.0L.1_0311.zip|images_dir> <fwdir> [--persist <persist.bin>] [--stage-initramfs]` extracts vendor/modem/bluetooth blobs, verifies all 157 hashes against `tablet-rootfs/FIRMWARE.sha256`, stages 18 Hexagon CDSP shells + sensor configs/registry + socinfo, and optionally stages `gen71100_*` into `stage1/initramfs/`.
  - `scripts/build-rootfs-image.sh` ensures `/var/lib/hexagonrpcd` is owned by `fastrpc` (`961:961`).
- **Kernel & delta (`7.4` final):**
  - Canonical files: `kernel/u880-kernel-delta-7.4.patch` (rebased onto upstream Linux `v7.4` final; upstream merged the `fastrpc.c` release-cycle leak fix and the `hci_sync.c` periodic-adv connectable check, leaving only the Auracast `LE_EXT_ADV_NON_CONN_IND` hunk in `hci_sync.c`) + `kernel/u880-7.4.config` (pinned `LOCALVERSION=-u880e`, AppArmor LSM, `CONFIG_RUST=y`, `CONFIG_ANDROID_BINDER_IPC_RUST=y` for Waydroid, `CONFIG_DEVMEM` off). Legacy 7.3.1 files omit the `-7.4` suffix.
  - Options that change `struct module` (e.g. `KPROBES`) require a new release name and matching `/usr/lib/modules/<release>`, or out-of-tree/installed modules refuse to load.
  - After editing the kernel tree, regenerate **only** the `-7.4` delta: `SUFFIX=-7.4 python3 scripts/snapshot-kernel-delta.py <pristine linux-7.4> <modified tree>`, then validate with `patch -p1 --dry-run` against the pristine `v7.4` tree before committing.
  - `scripts/package-kernel-release.sh` packages redistributable GPL-2.0 release assets (`Image-<rel>.gz`, `dtb2-u880.dtb`, `modules-<rel>.tar.zst`, `config-<rel>`, `SHA256SUMS`), stripping `build`/`source` symlinks and aborting if UFS/`fastrpc.ko` modules are missing, `vermagic` mismatches, or any `lib/firmware` blobs exist.
  - `.github/workflows/build-kernel-release.yml` checks upstream `git.kernel.org` every 6 hours for new `v7.4-rc*`, `v7.4`, and `v7.4.*` tags (using `endsWith(github.repository, '/u880-mainline')` so `export-public.sh` owner redaction does not disable scheduled runs), compiles with `LLVM=-18` + Rust + `bindgen-cli`, packages via `scripts/package-kernel-release.sh`, and publishes a GPL-2.0 GitHub Release (e.g. `kernel-7.4.0-u880e`).
- **Private → public export:**
  - Development happens in the private repo (`u880-mainline-private`); `scripts/export-public.sh --push` scrubs private identifiers/logs, verifies 0 scrubbed hits and 0 firmware files, and pushes clean commits to public `OWNER/u880-mainline`. Never commit unredacted private notes or personal identifiers into exported files.
- **DTB & boot image:**
  - `scripts/build-dtb-from-dts.sh` compiles `dts/u880.dts` -> `stage1/dtb2-u880.dtb`. Always check `dtc -I dtb -O dts` diffs and recompile `stage1/dtb2-u880.dtb` after editing `dts/u880.dts`.
  - `scripts/build-initramfs.sh` packs `stage1/initramfs/` (auto-creating empty `dev proc sys newroot tmp` dirs) with matching `qcom_ice.ko`, `phy-qcom-qmp-ufs.ko`, `ufs-qcom.ko`, and locally extracted `gen71100_*` blobs.
  - `scripts/make-boot-image.sh` packs `Image.gz` (default, ~16 MiB; uncompressed `Image` also boots) + `initramfs.cpio.gz` + `dtb2-u880.dtb` with header v2 and verified cmdline (`ROOT=sd,ufs` for first microSD boot; `DEV=1` only for temporary debugfs measurements). Never hand-type `mkbootimg`.
- **Safe flashing:**
  - **First install from Android:** `adb reboot bootloader` enters **ABL fastboot** (`Vol- + Power` enters XBL fastboot, which refuses `flash`/`oem`; `adb reboot fastboot` enters `fastbootd`). Use `scripts/flash-first-boot.sh <boot.img>` (validates `ANDROID!` header/size, checks unlocked ABL via `fastboot oem device-info`, prompts explicitly, flashes `boot_b`, runs `fastboot set_active b`, keeps Android intact on `boot_a`).
  - **Updates from running Linux:** ABL disables `fastboot flash` once booting Linux, so use `U880_HOST=<ip> scripts/flash-boot-b-dd.sh <boot.img> <backup-name>`. It backs up `/dev/sde40`, writes and SHA-256 verifies the new image, and clears the GPT `successful` bit so ABL retries up to 7 times before falling back. `tablet-rootfs/usr/local/bin/u880-boot-success` (`u880-boot-success.service`) re-marks `boot_b` successful 90 s after a healthy session starts.
  - If an unbootable image gets stuck, use EDL + GPT offsets (`scripts/u880-ab.py` reads GPT headers/tails cleanly; `edl setactiveslot` is broken on this unit — use `u880-ab.py` + `edl setbootablestoragedrive 1|2`).
- **Userspace & key subsystems:**
  - **Rootfs mirror:** `tablet-rootfs/` is synced via `scripts/tablet-config.sh` (`status`, `push`, `pull`); `USER` placeholders map to `TABLET_USER` on push. Keep the tablet and `tablet-rootfs/` in sync.
  - **U880 Tools KCM (`tools/u880-tools-kcm/`):** Kirigami System Settings module (`kcm_u880tools.so`) covering Display (`u880-display-ctl`), Power & Charge Bypass (`charge_behaviour` / `u880-charge-mode`), Controls/Audio (`u880-gyro`, `u880-hall-lid`), and **Hexagon NPU** (`u880-llm-server.service` toggle + Web UI launcher).
  - **Hexagon NPU (CDSP / HTP V73):** deployed via `scripts/install-npu-fastrpc.sh`. Upstream `drivers/misc/fastrpc.c` in early Linux 7.4 RCs had a reference-cycle leak (`fl -> fl->pending -> ctx -> fl`) on `-ERESTARTSYS`/`-ETIMEDOUT` leaving RAM + 32-bit IOVA pinned; fixed upstream in Linux 7.4 final. User access to `/dev/fastrpc-cdsp` for `user@1001.service` relies on `tablet-rootfs/etc/udev/rules.d/70-u880-npu-uaccess.rules` (`70 < 73-seat-late.rules`). Local LLM runner `tablet-rootfs/usr/local/bin/u880-llm` pins `GGML_HEXAGON_NHMX=0` (V73 HMX causes numeric corruption on Gemma 4), `GGML_HEXAGON_MBUF=256M`, `--no-host`.
  - **Sensors & auto-rotation:** upstream `iio-sensor-proxy 3.9` races `libssc` startup against D-Bus name ownership (`net.hadess.SensorProxy`), leaving KWin without orientation/ambient light if restarted while running. Fix lives in `sensors/iio-sensor-proxy-3.9-fix-startup-race.patch`, built natively to `/usr/local/lib/iio-sensor-proxy` via `scripts/install-iio-sensor-proxy-fix.sh` + `tablet-rootfs/etc/systemd/system/iio-sensor-proxy.service.d/u880-patched.conf`.
  - **Touchscreen (`NT36523N`):** `drm_panel_follower` lifecycle, `iovcc-supply`, deep sleep, and ESD filtering in `dts/u880.dts` + `kernel/u880-kernel-delta-7.4.patch`.

## Verification checklist after a kernel or DT change

- `uname -r` matches expected `7.4.0-u880e` (or `7.4.*-u880e`), AppArmor is active (`cat /sys/module/apparmor/parameters/enabled` prints `Y`, `aa-status` shows enforcing profiles), and `zcat /proc/config.gz` (or `.config`) has `CONFIG_DEVMEM` off, `CONFIG_RUST=y`, and `CONFIG_ANDROID_BINDER_IPC_RUST=y`.
- If `kernel/u880-kernel-delta-7.4.patch` changed: `patch -p1 --dry-run` against pristine source exits `0`.
- Display & GPU: `/sys/class/drm/card1-DSI-1` exists; `dmesg | grep "UBWC programmed"` shows `STATIC=0x103e CTRL_2=0x2 PRED=0x1`; scanout modifier in `/sys/kernel/debug/dri/1/state` (temporary `DEV=1` boot image) is `0x500000000000001`; 4 modes in `modetest -M msm -p`; `scripts/dpms-fuzz.sh` clean; verify the physical panel visually (with a camera if needed — compositor screenshots can hide UBWC/panel glitches).
- Thermal, connectivity, audio, sensors, NPU: all thermal zones have trips and cooling devices; `bluetoothctl show` shows the factory BT address from `persist/nv/macbt` and `btmgmt info` lists `connectable`; speakers (`HiFi`) and USB/DP sinks work; `monitor-sensor` / D-Bus reports `AccelerometerOrientation` and `LightLevel` cleanly across `systemctl restart iio-sensor-proxy.service`; `/dev/fastrpc-cdsp` works and shows zero DMA-buf/context leaks across repeated runs or `SIGINT`; no `stuck at` / `frame done timeout` / `gpu fault` bursts in `dmesg`.

## Pitfalls that cost days (do not re-learn them)

- **Rebuilding one `.ko` without `rustc` strips `CONFIG_RUST=y` / `CONFIG_ANDROID_BINDER_IPC_RUST=y` from `.config`:** Always copy `kernel/u880-7.4.config` back before building full kernels, modules, or Waydroid-capable images.
- **Keep `LOCALVERSION=-u880e` pinned:** Mismatched `vermagic` makes initramfs UFS modules fail to load (blue hang) or breaks display probe (`dispcc`).
- **Always validate `kernel/u880-kernel-delta-7.4.patch` with `patch -p1 --dry-run` after editing it:** A single missing context line or wrong hunk header count breaks CI and clean rebuilds.
- **Recompile `stage1/dtb2-u880.dtb` whenever `dts/u880.dts` changes:** `stage1/*.dtb` is git-ignored, so an old file on disk silently packs a stale DTB.
- **Never pack `.config` with `CONFIG_DEVMEM=y` into production, and never hand-pack `mkbootimg`:** Compare unpacked `mkbootimg` headers (`unpack_bootimg.py`) against a known-good image before flashing.
- **No volatile RAM boot (`fastboot boot`):** Neither XBL nor ABL supports `fastboot boot`; always keep backups and `/root/u880-backup/` ready, and flash `boot_b` cleanly.
- **`misc` partition & EDL sectors:** Read sector offsets from live GPT (`printgpt`), never notes. Stock GPT has a 1 MiB `misc` on LUN 0; repartitioned Linux layouts may not, leaving cold failed boots unlogged outside host `journalctl -k`.
- **Never read unclocked/unpowered PP/DSC/DISPCC registers via `/dev/mem` or regmap debugfs:** Resets the SoC. Writing live MDSS UBWC registers breaks scanout (`FD_MESA_DEBUG=noubwc` is the emergency display workaround).
- **Display wedge (`mdss_gdsc status stuck at`) fix:** Depends on MMCX proxy vote in `u880_mdss_pd_on/off` (`dispcc`) + 500 ms autosuspend in `msm_mdss`. Re-run `scripts/dpms-fuzz.sh` after any change there.
- **Session restarts:** `loginctl terminate-user` + `systemctl restart getty@tty1` races KWin autologin (zero-screen state); reboot instead.
- **Wi-Fi / Bluetooth:** `u880-bt-addr.service` must run to set factory BT MAC before pairing; never stop `remoteproc0` (`wlan0` disappears until reboot).
- **Thermal:** SM7675 heats 2.5–5 °C/s under full load; keep DT cooling maps and `u880-thermal-guard` active.
- **Audio & BLE:** Never share a DisplayPort PCM inside the speakers UCM verb (`HiFi` drops); check `~/.local/state/wireplumber/` for stale `pro-audio` state. Refresh GATT cache in nRF Connect after BLE service edits.
- **Snapshots (`SUFFIX=-7.4`):** Running `scripts/snapshot-kernel-delta.py` without `SUFFIX=-7.4` overwrites the legacy `7.3.1` delta/config.
- **Cameras:** Never start camera streaming with the panel off (RPMh `MM0` vote times out and wedges `apps_rsc`).
- **Git empty dirs & `uaccess` rule ordering:** `scripts/build-initramfs.sh` creates `dev proc sys newroot tmp` because git drops empty dirs; systemd `uaccess` rules must sort before `73-seat-late.rules` (e.g. `70-*`).
- **Steam:** Disable shader pre-caching in Steam settings (replays ~1M pipelines across all cores for hours).

## Fresh install & style of work

- Fresh install follows `README.md` Quick Start (or detailed Steps 0–11): microSD first (`ROOT=sd,ufs`), `pacman -Syu`, reboot, then internal UFS install (`ROOT=ufs`). The rescue shell without display/USB modules cannot format partitions over USB on 7.4. Set the clock from the PC before running `pacman` (`date -s @$(date +%s)`) since there is no persistent RTC. After `pacman -Syu` upgrades `systemd`, wait until `pgrep pacman` is empty before rebooting. Cards failing SDR104 tuning (`-110`) need `sdhci-caps-mask <0x3 0x0>` in DT; never kill a `dd` stuck in uninterruptible D state.
- Keep commits focused with clear *why*, tested commands, and exact scope; keep temporary logs (`logs/`) and hardware dumps out of git.
- AI agents authoring or co-authoring commits should include an explicit `Co-Authored-By:` trailer in the commit message.
