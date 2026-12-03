#!/usr/bin/env bash
# scripts/observe-tablet.sh - watch the tablet for a while without touching it: a journal
# capture on the PC side, plus a state snapshot at the start and end. No suspend commands.
#
# usage: U880_HOST=<ip> scripts/observe-tablet.sh [seconds=3000]
# The capture re-connects when the link drops, so it also works over Wi-Fi, where the radio
# is off while the tablet sleeps: a "[observer reconnect]" marker plus a journal gap is the
# sign that the tablet suspended on its own. Nothing here wakes or drives the tablet, so if
# it wedges, a power key press is the only way back.
set -u
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
SECS=${1:-3000}
mkdir -p "$here/../logs"
log=$(cd "$here/.." && pwd)/logs/observe-$(date +%F-%H%M).log

snap() {
  "$here/rssh.sh" 'echo "up=$(cut -d" " -f1 /proc/uptime) boot=$(cat /proc/sys/kernel/random/boot_id | cut -c1-8) s2idle_ok=$(cat /sys/power/suspend_stats/success) s2idle_fail=$(cat /sys/power/suspend_stats/fail) wakeup_count=$(cat /sys/power/wakeup_count) rtc_alarm=[$(cat /sys/class/rtc/rtc0/wakealarm)] batt=$(cat /sys/class/power_supply/qcom-battmgr-bat/capacity)% status=$(cat /sys/class/power_supply/qcom-battmgr-bat/status) temp=$(cat /sys/class/thermal/thermal_zone*/temp 2>/dev/null | tr "\n" " ")"' 2>&1 | tee -a "$log"
}

echo "observe: ${SECS}s, no suspend commands; log -> $log"
snap
nohup setsid env RSSH="$here/rssh.sh" LOGF="$log" bash -c '
  while :; do "$RSSH" "journalctl -f -o short-precise -n 0" >>"$LOGF" 2>&1; echo "[observer reconnect $(date +%T)]" >>"$LOGF"; sleep 3; done' >/dev/null 2>&1 &
obs=$!
sleep "$SECS"
snap
kill -- -"$obs" 2>/dev/null
echo "stopped at $(date +%T): $(wc -l < "$log") lines in $log"
