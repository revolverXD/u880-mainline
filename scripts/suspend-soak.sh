#!/usr/bin/env bash
# scripts/suspend-soak.sh - repeat real s2idle cycles unattended, to catch the rare
# suspend-entry wedge (2026-12-03: 1 of 7 power-key cycles died inside the early suspend
# path with no trace at all; 2 more cycles completed, and every PM callback returned 0).
#
# Each cycle goes to sleep through /sys/power/state and wakes itself with the RTC alarm,
# so nobody has to press a key. If it wedges, the tablet stops answering and only a long
# power-key press recovers it: do not run this when nobody is at the tablet.
#
# usage: U880_HOST=<ip> scripts/suspend-soak.sh [cycles=10] [awake_s=20] [asleep_s=25]
# Evidence kept: a PC-side journal capture (it survives the tablet dying, and over Wi-Fi it
# re-connects after every cycle because the radio is down while asleep), plus the tablet's
# pstore console, which with pm_debug_messages=1 ends at the last driver the suspend path
# reached. Run it over Wi-Fi, not with the cable in: "cable connected" is a known s2idle
# test artefact here (2026-11-29, cycles aborted in 0.2 s).
# Not the field path exactly: this writes /sys/power/state directly, so no logind and no
# WM screen blank before the suspend. The PM core and the driver callbacks are the same.
set -u
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
N=${1:-10} AWAKE=${2:-20} ASLEEP=${3:-25}
mkdir -p "$here/../logs"
log=$(cd "$here/.." && pwd)/logs/suspend-soak-$(date +%F-%H%M).log
pkill -f 'journalctl -f -o short-precise' 2>/dev/null
nohup setsid env RSSH="$here/rssh.sh" LOGF="$log" bash -c '
  while :; do "$RSSH" "journalctl -f -o short-precise -n 0" >>"$LOGF" 2>&1; sleep 3; done' >/dev/null 2>&1 &
capture=$!
echo "soak: $N cycles, awake ${AWAKE}s, asleep ${ASLEEP}s; journal capture -> $log"
"$here/rssh.sh" 'echo 1 > /sys/power/pm_debug_messages; echo 1 > /sys/power/pm_print_times; echo "armed pm_debug_messages=$(cat /sys/power/pm_debug_messages) pm_print_times=$(cat /sys/power/pm_print_times)"'
for i in $(seq 1 "$N"); do
  out=$(timeout $((ASLEEP + 60)) "$here/rssh.sh" '
    s=/sys/power/suspend_stats
    echo 0 > /sys/class/rtc/rtc0/wakealarm
    echo $(( $(cat /sys/class/rtc/rtc0/since_epoch) + '"$ASLEEP"' )) > /sys/class/rtc/rtc0/wakealarm
    echo freeze > /sys/power/state
    echo 0 > /sys/class/rtc/rtc0/wakealarm
    echo "success=$(cat $s/success) fail=$(cat $s/fail) last_failed_step=[$(cat $s/last_failed_step)] last_failed_dev=[$(cat $s/last_failed_dev)] errno=$(cat $s/last_failed_errno)"' 2>&1)
  rc=$?
  echo "cycle $i $(date +%T) rc=$rc $out"
  if [ "$rc" -ne 0 ]; then
    echo "cycle $i: the tablet did not answer. Press the power key. If it stays black, long-press to reboot, then read $log and /sys/fs/pstore/console-ramoops-0 for the last PM step."
    break
  fi
  sleep "$AWAKE"
done
kill -- -"$capture" 2>/dev/null
