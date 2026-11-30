#!/bin/bash
# Deep-sleep prize measurement, run ON the tablet: battery power in "screen off, awake" vs "s2idle",
# plus what actually fires inside the sleep window. No debugfs needed, so it runs on the production image.
# usage: [S=120] [AW=$((S+POSTWAKE))] [POSTWAKE=30] [PRE='cmd'] [THZ=arch-timer-Hz] bash /root/s2idle-power.sh [log]
# S = seconds to ask s2idle for. AW = seconds of awake, screen-off baseline (phase A). Keep AW short
# (300) and S long (900): sleep current is resolved by (B - awake_part_of_B), not by A-B.
# The tablet must be ON BATTERY (status=Discharging); a charging cable makes charge_counter useless
# and, measured 2026-11-29, a connected cable also makes suspend abort.
# Wakes itself with an RTC alarm (that is pm_wakeup_irq 117 = pm8xxx_rtc_alarm on this build).
S=${S:-120}; PW=${POSTWAKE:-30}; AW=${AW:-$((S+PW))}; L=${1:-/root/s2idle-power.log}
B=/sys/class/power_supply/qcom-battmgr-bat
V=$(cat $B/voltage_now)   # uV, read once. mA is the honest number: the gauge sags under load.
pw() { python3 -c 'import sys
d,s,v=int(sys.argv[1]),int(sys.argv[2]),int(sys.argv[3])/1e6
print(f" -> {d/s*3600/1000:6.1f} mA  {d/s*3600*v/1000:6.0f} mW")' "$1" "$2" "$V"; }
snap() { cat $B/charge_counter; }
idle() { for c in /sys/devices/system/cpu/cpu*/cpuidle/state*; do printf "%s %s %s %s\n" "${c#/sys/devices/system/cpu/}" "$(cat $c/name)" "$(cat $c/time 2>/dev/null)" "$(cat $c/usage 2>/dev/null)"; done; }
# AOP/RPMH sleep counters (qcom_stats). "Accumulated Duration" is in arch timer ticks (the driver adds
# arch_timer_read_counter() deltas), so divide by the counter frequency for seconds.
qs(){ for s in /sys/kernel/debug/qcom_stats/*; do [ -f "$s" ] || continue; printf "%s " "$(basename $s)"; awk '/^Count:/{c=$2} /^Accumulated Duration:/{d=$3} END{print c+0, d+0}' "$s"; done; }
irqdiff() { python3 -c 'import sys
def rd(f):
  d={}; cpu=0
  for l in open(f):
    p=l.split()
    if not p: continue
    if p[0].startswith("CPU"): cpu=len(p); continue
    if not p[0].rstrip(":").isdigit(): continue
    n=int(p[0][:-1]); v=[int(x) for x in p[1:1+cpu] if x.isdigit()]
    d[n]=(sum(v)," ".join(p[-2:]))
  return d
a,b=rd(sys.argv[1]),rd(sys.argv[2])
out=[(b[n][0]-a.get(n,(0,""))[0],n,b[n][1]) for n in b]
for d,n,name in sorted(out,reverse=True):
  if d>0: print(f"  irq{n}: +{d}  {name}")
' "$1" "$2"; }
{ echo "== start $(date +%T) status=$(cat $B/status) cap=$(cat $B/capacity)% V=${V}uV mem_sleep='$(cat /sys/power/mem_sleep)' bl_power=$(cat /sys/class/backlight/*/bl_power 2>/dev/null)"
  echo "== A: awake, screen off, ${AW}s"
} > $L
eval "${PRE:-}"
# FB_BLANK_POWERDOWN (4), not just blanked-but-powered (0). A powered panel plus live DSI link is tens
# of mA: sp8 read 145.5 mA with bl_power=0 against sp6's 81.7 mA with bl_power=4, same setup.
for f in /sys/class/backlight/*/bl_power; do [ "$(cat $f 2>/dev/null)" = 4 ] || echo 4 > $f 2>/dev/null; done
sleep 2
echo "   backlight after PRE: $(for f in /sys/class/backlight/*/bl_power; do printf "%s=%s " "${f#/sys/class/backlight/}" "$(cat $f 2>/dev/null)"; done)"
A0=$(snap); cp /proc/interrupts /tmp/sp.i0
sleep $AW
A1=$(snap); cp /proc/interrupts /tmp/sp.i1; idle > /tmp/sp.idle0
# Self-check of the gauge: the coulomb counter is an estimate (Android's own history jumped 111 mAh
# while charging). Printed raw: sign convention is whatever the driver reports, µAh/s == µA.
CUR=$(for i in 1 2 3 4 5; do cat $B/current_now 2>/dev/null; sleep 1; done | tr '
' ' ')
{ echo "   A: -$(($A0-$A1)) uAh in ${AW}s$(pw $(($A0-$A1)) $AW)  [gauge IBAT samples: ${CUR}]"
  echo "== B: s2idle ${S}s (RTC alarm +${S}), then ${PW}s awake before the second read"
} >> $L
echo 0 > /sys/class/rtc/rtc0/wakealarm
# The PMIC RTC device must be an allowed wake source or the alarm never wakes the suspended AP
# (s2idle-once.sh S=0 leaves it disabled; measured 2026-11-29: a +180s alarm slept 656 s and only the power button woke it).
for f in /sys/devices/platform/soc/*spmi*/*/*/*@0:rtc@*/power/wakeup; do echo enabled > $f; done
for f in /sys/devices/platform/soc/*spmi*/*/*/*@0:rtc@*/power/wakeup; do echo "  rtc wake source: $(cat $f) $f" >> $L; done
echo "+$S" > /sys/class/rtc/rtc0/wakealarm
echo 1 > /sys/power/pm_debug_messages   # the kernel's own sleep accounting (timekeeping_debug)
T0=$(date +%s)
qs > /tmp/sp.q0
systemctl suspend
cp /proc/interrupts /tmp/sp.i2   # at the wake instant: separates "during suspend" from "after resume"
qs > /tmp/sp.q1
sleep $PW
T1=$(date +%s)
A2=$(snap); W=$((T1-T0))
# The kernel's own sleep accounting for this cycle: "<asleep s> <intervals> <wake irq>"
ASLP=$(journalctl -b 0 -k --no-pager --since "@$T0" 2>/dev/null | awk '
    /PM: suspend entry/ {en=1}
    /Timekeeping suspended for/ {if (en) {split($0,p,"suspended for "); split(p[2],a," "); s+=a[1]; n++}}
    /Triggering wakeup from/ {if (en) wk=$(NF-1)" "$NF}
    /PM: suspend exit/ {en=0}
    END {if (n) printf "%.3f %d %s\n", s, n, wk}' | tail -1)
{ echo "   resume $(date +%T) wall-window=${W}s wake-irq=$(cat /sys/power/pm_wakeup_irq 2>&1)"
  echo "   B: -$(($A1-$A2)) uAh in ${W}s$(pw $(($A1-$A2)) $W)  (phase A window was ${AW}s)"
  echo "   verified asleep time in this cycle (kernel timekeeping accounting): ${ASLP:-none}"
  python3 -c 'import sys
b_uAh,W,sa=int(sys.argv[1]),int(sys.argv[2]),float(sys.argv[3])
a_uAh,AW=int(sys.argv[4]),int(sys.argv[5])
r=a_uAh/AW                       # uAh per second while awake, screen off
if sa>0:
    sleep=b_uAh-r*(W-sa)         # subtract the awake part of the B window
    print(f"   SLEEP RATE ESTIMATE: {sleep/1000/(sa/3600):6.1f} mA over {sa:.0f} s verified asleep "
          f"(awake baseline {r*3600/1000:.1f} mA, awake part of B = {W-sa:.0f} s)")
else:
    print("   no verified sleep in this cycle, no rate")' "$((A1-A2))" "$W" "${ASLP%% *}" "$((A0-A1))" "$AW"
  echo "== saving A-B = $(( (A0-A1) - (A1-A2) )) uAh over equal windows"
  echo "== qcom_stats deltas over the suspend (count, duration in arch timer ticks)"
  if [ -s /tmp/sp.q0 ]; then
    paste /tmp/sp.q0 /tmp/sp.q1 | awk -v hz=${THZ:-0} '{dc=$5-$2; dd=$6-$3; if(dc||dd) printf "  %-12s count +%d  duration +%d%s\n", $1, dc, dd, (hz&&dd?sprintf(" = %.1f s", dd/hz):"")}'
  else
    echo "   no qcom_stats (production image has debugfs=off): use the DEV=1 boot image"
  fi
  echo "== irqs during A (awake)"; irqdiff /tmp/sp.i0 /tmp/sp.i1
  echo "== irqs during B (the suspend itself only)"; irqdiff /tmp/sp.i1 /tmp/sp.i2
  echo "== irqs in the ${PW}s after resume"; irqdiff /tmp/sp.i2 /proc/interrupts
  echo "== cpuidle residency delta over B (ms, entries)"
  idle > /tmp/sp.idle1
  paste /tmp/sp.idle0 /tmp/sp.idle1 | awk '$8!="" && ($7-$3)>1000 {printf "  %s %s: +%d ms  +%d entries\n",$1,$2,$7-$3,$8-$4}'
  echo "== suspend_stats"; for f in success fail last_failed_dev max_freeze_time_ms avg_suspend_time_ms; do echo "   $f=$(cat /sys/power/suspend_stats/$f 2>/dev/null)"; done
  echo "== wakeup_sources with activity (needs debugfs)"
  awk 'NR>1 && $6!=0 {printf "  %s count=%s last_activity_ms=%s\n",$1,$6,$5}' /sys/kernel/debug/wakeup_sources 2>/dev/null \
    || echo "   no debugfs (production image): use a DEV=1 boot image for this and for /sys/kernel/debug/qcom_stats"
  echo DONE
} >> $L
cat $L
