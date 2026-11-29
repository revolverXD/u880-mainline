#!/bin/bash
# One s2idle cycle, with the sleep time proven from dmesg instead of from /proc/uptime.
# /proc/uptime arithmetic is useless here: the s2idle loop can abort 0.2 s after "PM: suspend entry"
# and uptime keeps running, which made every 2026-11-29 "standby" number measure an awake tablet.
# Run on the tablet as root:  [S=60] [W=0] bash s2idle-once.sh /root/once.log
#   S = seconds to stay suspended (PMIC RTC alarm wakes it; the alarm is exact while the AP stays awake,
#       but 2026-11-29 measured it firing 0.26 s after "PM: suspend entry", so use S=0 to avoid it)
#   S = 0 means no timed wake: the PMIC RTC wake IRQ is disabled and the power button wakes the tablet
#   W = extra seconds to wait awake before reading the battery counter (the fuel gauge cache is stale
#       for ~1 min after resume, see NOTES 2026-10-29), 0 = skip the battery part
set -u
S=${S:-60}; W=${W:-0}; L=${1:-/root/s2idle-once.log}
R=/sys/class/rtc/rtc0
e(){ printf '%s %s\n' "$(date +%T)" "$*" | tee -a "$L"; }
: > "$L"
B=/sys/class/power_supply/qcom-battmgr-bat
e "start kernel=$(uname -r) mem_sleep=$(tr -d '\n' < /sys/power/mem_sleep) pm_debug=$(cat /sys/power/pm_debug_messages) usb_online=$(cat /sys/class/power_supply/qcom-battmgr-usb/online 2>/dev/null) batt=$(cat $B/capacity)% $(cat $B/voltage_now)V"
ic(){ awk '{s=0; for(i=2;i<=NF;i++) s+=$i; t+=s} END{print t}' <(grep -E "^ +[0-9]+:" /proc/interrupts); }
i0=$(ic)
echo 0 > $R/wakealarm
if [ "$S" -gt 0 ]; then echo "+$S" > $R/wakealarm; e "alarm armed at rtc=$(cat $R/time) wakealarm=$(cat $R/wakealarm)"
else for f in /sys/devices/platform/soc/*spmi*/*/*/*@0:rtc@*/power/wakeup; do echo disabled > $f; e "rtc wake IRQ off: $f"; done; e "wake it with the power button"
fi
q0=$(cat /sys/power/wakeup_count); c0=$(cat $B/charge_counter 2>/dev/null)
echo mem > /sys/power/state; e "state rc=$?"
sleep 3
e "resume wakeirq=$(cat /sys/power/pm_wakeup_irq) uptime=$(cut -d' ' -f1 /proc/uptime)"
e "the cycle this script caused (dmesg is the only honest clock here):"
dmesg | grep -E "PM: suspend (entry|exit)|Triggering wakeup|Wakeup pending, aborting|active wakeup source" | tail -8 >> "$L"
tail -8 "$L"
python3 - "$L" <<'PY'
import re,sys
en=x=None
for l in open(sys.argv[1]):
    m=re.search(r"\[\s*([\d.]+)\] PM: suspend (entry|exit)",l)
    if not m: continue
    if m.group(2)=="entry": en=float(m.group(1))
    elif en is not None: x=float(m.group(1)); en=None
print("SLEEP WINDOW %s" % ("%.2f s" % (x-en) if x is not None else "NOT FOUND -> the machine did not resume (crash or hang)"))
PY
i1=$(ic); q1=$(cat /sys/power/wakeup_count)
e "interrupts during the window: $((i1-i0)) (that is $(python3 -c "print(f'{($i1-$i0)/max($S,1):.2f}/s')")) per suspend-second; wakeup_count +$((q1-q0))"
if [ "$W" -gt 0 ]; then sleep $W; c1=$(cat $B/charge_counter); e "charge over the cycle: $((c1-c0)) uAh (window ${S}s sleep + ${W}s awake before the read; the gauge quantum is 845-5070 uAh)"; fi
e "done"
