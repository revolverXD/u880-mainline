# Building and Porting a New Mainline Kernel for U880

Step-by-step guide to rebasing, compiling, packing, installing, and verifying a new mainline Linux kernel release for the **Alldocube iPlay 70 mini Ultra (U880, Qualcomm SM7675 / Cliffs)**.

---

## 1. Overview & Layout

This repository does **not** commit full Linux source trees. Instead, the kernel port is tracked as:

| File | Purpose |
|---|---|
| `kernel/u880-kernel-delta-7.4.patch` | Complete unified diff against pristine upstream `linux-7.4-rc4` (all U880 drivers, SoC fixes, and SM7675 backports) |
| `kernel/u880-7.4.config` | Production `.config` for `7.4.0-rc4-u880e` |
| `dts/u880.dts` | Production device tree source (compiled to DTB via `dtc`) |
| `scripts/build-kernel-nix.sh` | Cross-compiles `Image.gz` + modules using Nix's unwrapped `clang` (`LLVM=1 ARCH=arm64 LOCALVERSION=-u880e`) |
| `scripts/build-dtb-from-dts.sh` | Compiles `dts/u880.dts` into a `.dtb` |
| `scripts/make-boot-image.sh` | Packs `Image.gz` + initramfs + DTB into a v2 Android `boot.img` |
| `scripts/snapshot-kernel-delta.py` | Regenerates `kernel/u880-kernel-delta-<ver>.patch` and `kernel/u880-<ver>.config` from `<pristine>` vs `<working>` |

Keep upstream source trees **outside** the git repo (e.g. `../k75/` next to `../k74/`):

```text
../k75/
├── pristine/linux-7.5/     # Unmodified upstream tarball (for diffing/snapshotting)
├── linux-7.5/              # Working tree with U880 delta applied
├── modules-out/            # Staging dir for `make modules_install`
└── img/                    # Built boot-*.img artifacts
```

---

## 2. Prerequisites

- **NixOS host** (or Nix installed) with `nix-shell` — `scripts/build-kernel-nix.sh` automatically pulls `clang-unwrapped`, `lld`, `llvm`, `openssl`, `kmod`, etc.
- **`mkbootimg.py`** — defaults to `../LineageOS/system/tools/mkbootimg/mkbootimg.py`. If missing:
  ```bash
  git clone https://android.googlesource.com/platform/system/tools/mkbootimg ../mkbootimg
  export MKBOOTIMG=../mkbootimg/mkbootimg.py
  ```
- **Working SSH to the tablet** via `./scripts/rssh.sh` (USB `172.16.42.2`, or Wi-Fi `U880_HOST=192.168.X.Y ./scripts/rssh.sh`).
- **A known-good `boot_b` backup** on your host (for `fastboot` recovery if the new kernel fails to boot).

---

## 3. Fetch & Unpack the New Upstream Kernel

Replace `7.5` below with your target kernel version (e.g. `7.5-rc1`, `7.5.0`, etc.):

```bash
VER=7.5
WORK=../k75
mkdir -p "$WORK/pristine" "$WORK/img"

# Download and unpack twice: one pristine reference, one working tree
curl -LO "https://cdn.kernel.org/pub/linux/kernel/v7.x/linux-${VER}.tar.xz"
tar -xf "linux-${VER}.tar.xz" -C "$WORK/pristine"
tar -xf "linux-${VER}.tar.xz" -C "$WORK"
```

---

## 4. Apply the U880 Kernel Delta & Resolve Conflicts

Apply the previous release's delta onto the new working tree:

```bash
cd "$WORK/linux-${VER}"
patch -p1 --no-backup-if-mismatch < /path/to/mainline/kernel/u880-kernel-delta-7.4.patch
```

Check for rejected hunks:

```bash
find . -name '*.rej'
```

### Reviewing conflicts
When moving to a newer upstream kernel, rejects usually fall into two categories:
1. **Already merged upstream** — drop the rejected hunk (verify the upstream code has the equivalent fix).
2. **Context shift / API rename** — port the hunk manually using the `.rej` file and the old working tree (`../k74/linux-7.4-rc4`) as reference.

Key U880 subsystems in the delta to pay attention to:
- **SoC / PMIC / Clocks / Interconnect:** `drivers/clk/qcom/clk-alpha-pll.c`, `drivers/rtc/rtc-pm8xxx.c` + `drivers/rtc/class.c`, `drivers/of/property.c` (`qtb500` proxy skip).
- **GPU / Display:** `drivers/gpu/drm/msm/` (Adreno 732 `0x43030b00` + `ADRENO_QUIRK_IFPC` + `a750_ifpc_reglist`, `msm_drv.c`, `msm_gpu.c` `gpu_engine_ns`, `msm_gem.c`, `msm_gem_shrinker.c`, DSI panel driver).
- **Wi-Fi (WCN6750):** `drivers/net/wireless/ath/ath11k/` (`dp_rx.c` HTT `0x30`, `mac.c` P2P concurrency).
- **Storage (UFS MCQ):** `drivers/ufs/core/ufshcd.c`.
- **Camera / VCM:** `drivers/media/platform/qcom/camss/`, `drivers/i2c/busses/i2c-qcom-cci.c`, `drivers/media/i2c/dw9714.c`, sensor drivers (`ov13b10`, `gc05a2`).
- **Audio:** `sound/core/pcm_drm_eld.c`, WCD9395 / LPASS codecs.

Clean up `.rej` and `.orig` files once resolved:

```bash
find . -name '*.rej' -o -name '*.orig' -delete
```

---

## 5. Port `.config`

Copy the previous config and update it for the new release with `olddefconfig`:

```bash
cp kernel/u880-7.4.config "$WORK/linux-${VER}/.config"
./scripts/build-kernel-nix.sh "$WORK/linux-${VER}" "olddefconfig"
```

If you want to inspect newly introduced options interactively, run `oldconfig` or `menuconfig` instead.

Verify the resulting release string:

```bash
./scripts/build-kernel-nix.sh "$WORK/linux-${VER}" "kernelrelease"
# Example output: 7.5.0-u880e
```

---

## 6. Build the Kernel Image & Modules

Run `scripts/build-kernel-nix.sh` with `MODULES_OUT` set so `Image.gz` and stripped modules are produced in one pass:

```bash
rm -rf "$WORK/modules-out"
MODULES_OUT="$WORK/modules-out" \
  ./scripts/build-kernel-nix.sh "$WORK/linux-${VER}" "Image.gz modules"
```

What this produces:
- Compressed kernel image: `$WORK/linux-${VER}/arch/arm64/boot/Image.gz`
- Stripped kernel modules: `$WORK/modules-out/lib/modules/<kernelrelease>/`

---

## 7. Build the DTB (and Initramfs if Changed)

Compile the DTB from `dts/u880.dts`:

```bash
nix-shell -p dtc --run "bash scripts/build-dtb-from-dts.sh $WORK/img/u880.dtb"
```

For the initramfs, reuse the existing working ramdisk (`stage1/initramfs.cpio.gz` or `../k74/img/ramdisk-74.cpio.gz`). You only need to rebuild it with `scripts/build-initramfs.sh` if initramfs hooks or early-boot scripts changed.

---

## 8. Pack `boot.img`

Pack the Android v2 boot image with `NOIGNORE=1` (releases unused bootloader clocks/PDs/regulators for `s2idle`) and `ROOT=ufs`:

```bash
NOIGNORE=1 \
KIMAGE="$WORK/linux-${VER}/arch/arm64/boot/Image.gz" \
RAMDISK=../k74/img/ramdisk-74.cpio.gz \
ROOT=ufs \
bash scripts/make-boot-image.sh "$WORK/img/u880.dtb" "$WORK/img/boot-${VER}.img"
```

Useful `make-boot-image.sh` flags:
- `NOIGNORE=1` — **Required for production** (drops `clk_ignore_unused`, `pd_ignore_unused`, `regulator_ignore_unused`).
- `DEV=1` — Keeps `debugfs` enabled for bring-up/profiling. Omit for production (`debugfs=off`).
- `ROOT=sd,ufs` — Tries an SD card rootfs first, then falls back to internal UFS.

Check the image size (must fit comfortably inside the 64 MiB `boot_b` partition) and record its SHA-256:

```bash
ls -lh "$WORK/img/boot-${VER}.img"
sha256sum "$WORK/img/boot-${VER}.img"
```

---

## 9. Install Modules & Flash `boot_b`

> **CRITICAL SAFETY RULES**
> - **Never** write `abl`, `xbl`, `vendor_boot`, `dtbo`, or `vbmeta` from Linux.
> - **Always** install `/lib/modules/<kernelrelease>/` **before** rebooting into the new kernel, otherwise Wi-Fi, GPU, touch, audio, and camera modules will fail to load.
> - **Always** back up the current `boot_b` (`/dev/sde40`) before flashing, and keep a copy on the host for `fastboot` recovery.

### 9.1 Copy modules onto the tablet

```bash
KREL=$(ls "$WORK/modules-out/lib/modules/")
tar -C "$WORK/modules-out/lib/modules" -cf - "$KREL" \
  | ./scripts/rssh.sh "tar -C /lib/modules -xf - && depmod -a '$KREL'"
```

### 9.2 Upload `boot.img` and back up current `boot_b`

```bash
cat "$WORK/img/boot-${VER}.img" | ./scripts/rssh.sh "cat > /root/boot-${VER}.img"

./scripts/rssh.sh "
  mkdir -p /root/u880-backup
  dd if=/dev/sde40 of=/root/u880-backup/boot_b-before-${VER}.img bs=4M status=none
  sha256sum /root/boot-${VER}.img
"
```

### 9.3 Flash `/dev/sde40` (`boot_b`) and verify readback

Udev marks `/dev/sde` read-only by default, so unlock it only for the write and re-lock immediately afterward:

```bash
./scripts/rssh.sh "
  set -e
  IMG=/root/boot-${VER}.img
  SZ=\$(stat -c %s \"\$IMG\")
  blockdev --setrw /dev/sde /dev/sde40
  dd if=\"\$IMG\" of=/dev/sde40 bs=4M conv=fsync
  sync
  blockdev --setro /dev/sde40 /dev/sde
  head -c \"\$SZ\" /dev/sde40 | sha256sum
"
```

Confirm the readback SHA-256 matches your host `sha256sum "$WORK/img/boot-${VER}.img"` **before** rebooting.

### 9.4 Reboot into the new kernel

```bash
./scripts/rssh.sh "sync && reboot"
```

---

## 10. Post-Boot Verification Checklist

Once the tablet boots back up and SSH is reachable:

```bash
./scripts/rssh.sh "
  uname -a
  dmesg -l err,warn | tail -n 40
  cat /sys/module/msm/parameters/eviction_can_block
  iw dev wlan0 link
  gdbus introspect --system --dest net.hadess.SensorProxy --object-path /net/hadess/SensorProxy | grep -E 'Has|Accelerometer'
"
```

Verify interactively:
- [ ] `uname -r` matches the new `<kernelrelease>` (e.g. `7.5.0-u880e`)
- [ ] Display at 144 Hz, touch, brightness, auto-rotation, and speakers work
- [ ] GPU acceleration + Adreno 732 IFPC (`glmark2-es2-wayland` runs cleanly with 0 GMU/SMMU faults in `dmesg`)
- [ ] Wi-Fi (`ath11k`) connects with 0 `htt event` warnings and survives `systemctl suspend`
- [ ] `systemctl suspend` enters `s2idle` cleanly and wakes via power button with sensors, touch, Wi-Fi, and audio intact
- [ ] Cameras work (only test when screen is on, `bl_power == 0`)

---

## 11. Rollback / Recovery

If the new kernel fails to boot:

1. Hold **Power + Volume Down** (or let the bootloader fall back) to enter **Fastboot** mode.
2. Flash your known-good backup to `boot_b`:
   ```bash
   nix-shell -p android-tools --run "
     fastboot flash boot_b ../k74/img/boot-7.4rc4-ifpc.img
     fastboot set_active b
     fastboot reboot
   "
   ```
3. To boot stock Android instead:
   ```bash
   nix-shell -p android-tools --run "fastboot set_active a && fastboot reboot"
   ```

---

## 12. Snapshot the New Delta for Git

Once the new kernel is live-verified, snapshot the patch and config back into `kernel/`:

```bash
SUFFIX="-${VER}" python3 scripts/snapshot-kernel-delta.py \
  "$WORK/pristine/linux-${VER}" \
  "$WORK/linux-${VER}"
```

This writes:
- `kernel/u880-kernel-delta-${VER}.patch`
- `kernel/u880-${VER}.config`

> Note: Never commit full Linux source trees, `*.img` files, or vendor firmware to git. Only commit the delta patch, config, `dts/u880.dts`, scripts, and docs.
