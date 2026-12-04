#!/usr/bin/env bash
# Reusable U880 battery-drain & thermal soak script (runs on the tablet).
# Logs battery %, voltage, current, power, battery/SoC temps, GPU clock/busy,
# cpufreq cooling states, and UPower WarningLevel every INTERVAL seconds (fsynced
# per row so data survives even a hard brownout), while optionally applying a
# moderate or heavy CPU+GPU load and inhibiting idle/sleep.
#
# Usage on the tablet (e.g. via systemd-run --unit=u880-drain-test):
#   u880-battery-drain-test.sh [--load none|moderate|heavy] [--interval 10] [--log /root/u880-drain.log]
#
# Stop early:
#   systemctl stop u880-drain-test   (or Ctrl-C if run in foreground)
set -u

LOAD="moderate"
INTERVAL=10
LOG="/root/u880-drain.log"
INHIBIT=1

while [ $# -gt 0 ]; do
  case "$1" in
    --load)     LOAD="${2:?}"; shift 2 ;;
    --interval) INTERVAL="${2:?}"; shift 2 ;;
    --log)      LOG="${2:?}"; shift 2 ;;
    --no-inhibit) INHIBIT=0; shift ;;
    -h|--help)
      sed -n '2,12p' "$0"
      exit 0
      ;;
    *) echo "Unknown arg: $1" >&2; exit 2 ;;
  esac
done

PIDS=""
cleanup() {
  for p in $PIDS; do
    kill "$p" 2>/dev/null || true
  done
  wait 2>/dev/null || true
  exit 0
}
trap cleanup INT TERM EXIT

# Hold sleep/idle inhibition so PowerDevil / swayidle won't suspend mid-test.
if [ "$INHIBIT" = 1 ] && command -v systemd-inhibit >/dev/null 2>&1; then
  systemd-inhibit --what=idle:sleep --who=u880-drain-test --why="Battery drain / thermal test" sleep infinity &
  PIDS="$PIDS $!"
fi

# Start optional CPU + GPU load
start_gpu_load() {
  local sock rdir wd uid user
  for sock in /run/user/[0-9]*/wayland-[0-9]; do
    [ -S "$sock" ] || continue
    rdir=$(dirname "$sock")
    wd=$(basename "$sock")
    uid=$(basename "$rdir")
    user=$(id -nu "$uid" 2>/dev/null) || continue
    if command -v glmark2-es2-wayland >/dev/null 2>&1; then
      su -s /bin/sh "$user" -c \
        "XDG_RUNTIME_DIR=$rdir WAYLAND_DISPLAY=$wd exec glmark2-es2-wayland --off-screen --run-forever -b build -b shading -b texture" \
        >/dev/null 2>&1 &
      PIDS="$PIDS $!"
    fi
    break
  done
}

case "$LOAD" in
  none) ;;
  moderate)
    if command -v stress-ng >/dev/null 2>&1; then
      stress-ng --cpu 4 --cpu-load 60 --quiet &
      PIDS="$PIDS $!"
    fi
    start_gpu_load
    ;;
  heavy)
    if command -v stress-ng >/dev/null 2>&1; then
      stress-ng --cpu 8 --cpu-load 90 --quiet &
      PIDS="$PIDS $!"
    fi
    start_gpu_load
    ;;
  *) echo "Invalid --load: $LOAD (expected none|moderate|heavy)" >&2; exit 2 ;;
esac

exec python3 -u - "$LOG" "$INTERVAL" <<'PY'
import glob, os, subprocess, sys, time

log_path = sys.argv[1]
interval = float(sys.argv[2])
bat_dir = "/sys/class/power_supply/qcom-battmgr-bat"

def r(path, default=""):
    try:
        with open(path) as f:
            return f.read().strip()
    except OSError:
        return default

def get_upower_warning():
    try:
        out = subprocess.check_output(
            ["busctl", "get-property", "org.freedesktop.UPower",
             "/org/freedesktop/UPower/devices/DisplayDevice",
             "org.freedesktop.UPower.Device", "WarningLevel"],
            stderr=subprocess.DEVNULL, text=True, timeout=2
        ).strip()
        return out.split()[-1] if out else ""
    except Exception:
        return ""

header = "timestamp,uptime_s,status,capacity_pct,voltage_v,current_a,power_w,batt_c,soc_max_c,soc_zone,gpu_mhz,gpu_busy,cdev_states,upower_warning\n"
need_hdr = not os.path.exists(log_path) or os.path.getsize(log_path) == 0
f = open(log_path, "a", encoding="ascii")
if need_hdr:
    f.write(header)
    f.flush()
    os.fsync(f.fileno())

while True:
    ts = time.strftime("%Y-%m-%dT%H:%M:%S")
    up = r("/proc/uptime", "0").split()[0]
    status = r(f"{bat_dir}/status", "?")
    cap = r(f"{bat_dir}/capacity", "")
    uv = int(r(f"{bat_dir}/voltage_now", "0") or 0)
    ua = int(r(f"{bat_dir}/current_now", "0") or 0)
    bt = int(r(f"{bat_dir}/temp", "0") or 0) / 10.0
    vv = uv / 1e6
    ia = ua / 1e6
    pw = vv * abs(ia)

    soc_max, soc_zone = 0.0, ""
    for z in glob.glob("/sys/class/thermal/thermal_zone*"):
        t = r(f"{z}/type")
        if t.startswith(("cpu", "gpuss", "nsph", "ddr", "video", "mdmss", "camera", "aoss")):
            try:
                val = int(r(f"{z}/temp", "0")) / 1000.0
                if val > soc_max:
                    soc_max, soc_zone = val, t
            except ValueError:
                pass

    gpu_mhz, gpu_busy = "", ""
    gs = r("/run/u880-gpu.txt")
    if gs:
        parts = gs.split()
        if len(parts) >= 3:
            gpu_mhz = parts[0]
            gpu_busy = parts[2].rstrip("%")

    cdevs = []
    for c in sorted(glob.glob("/sys/class/thermal/cooling_device*")):
        if r(f"{c}/type").startswith("cpufreq-"):
            cdevs.append(r(f"{c}/cur_state", "?"))

    warn = get_upower_warning()
    line = f"{ts},{up},{status},{cap},{vv:.3f},{ia:.3f},{pw:.2f},{bt:.1f},{soc_max:.1f},{soc_zone},{gpu_mhz},{gpu_busy},{'/'.join(cdevs)},{warn}\n"
    f.write(line)
    f.flush()
    os.fsync(f.fileno())
    time.sleep(interval)
PY
