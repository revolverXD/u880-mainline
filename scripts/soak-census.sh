#!/bin/bash
# What is actually ON, and how many milliamps, in the two idle states that matter:
#   1 desktop up, panel on        2 desktop up, panel powered down (bl_power=4)
#   3 no desktop (sddm stopped), panel powered down
# Current is read from the gauge's IBAT register (current_now), sampled for a minute: a steady state
# needs no long coulomb window, and IBAT is immune to the fuel-gauge re-estimation steps.
B=/sys/class/power_supply/qcom-battmgr-bat
blank(){ for f in /sys/class/backlight/*/bl_power; do echo 4 > $f 2>/dev/null; done; }
on(){ awk '$2=="on"||$2=="ON"{print $1}' /sys/kernel/debug/pm_genpd/pm_genpd_summary | tr '\n' ' '; }
bus(){ for d in /sys/class/devfreq/*; do [ -r $d/cur_freq ] && printf "%s=%s " "$(basename $d)" "$(cat $d/cur_freq)"; done; }
clk(){ awk '/mdss|disp_cc|gpu_gx/{if ($3+0>0) c++} END{print c+0}' /sys/kernel/debug/clk/clk_summary; }
idle(){ for s in /sys/devices/system/cpu/cpu0/cpuidle/state*; do printf "%s:%s/%sms " "$(cat $s/name)" "$(cat $s/usage)" "$(cat $s/time)"; done; }
state(){ echo "== $1"; local v=$(cat $B/voltage_now) i j=()
  for n in $(seq 1 12); do j+=($(cat $B/current_now)); sleep 5; done
  i=$(printf '%s\n' "${j[@]}" | sort -n | sed -n 7p)
  echo "   IBAT median ${i}uA at ${v}uV = $(( ${i#-} * v / 1000000000 ))mW"
  echo "   genpd on: $(on)"
  echo "   devfreq: $(bus)"
  echo "   display/gpu clks with enable_count>0: $(clk)"; echo "   cpuidle: $(idle)"; }

state "1 desktop, panel on"
blank; sleep 20; state "2 desktop, panel powered down (bl_power=$(cat /sys/class/backlight/*/bl_power))"
systemctl stop sddm; sleep 25; blank; sleep 20; state "3 no desktop, panel powered down (bl_power=$(cat /sys/class/backlight/*/bl_power))"
systemctl start sddm
