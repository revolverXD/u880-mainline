#!/bin/bash
# Which power domains does the desktop session hold open? Three states, diffed:
#  1 desktop running, screen on
#  2 desktop running, screen powered down (FB_BLANK_POWERDOWN) - the state of the 82 mA sp6 run
#  3 sddm stopped, screen powered down - the state of the 33 mA floor run
# The 2 vs 3 diff names the subsystem that costs the ~50 mA between the two measurements.
G=/sys/kernel/debug/pm_genpd/pm_genpd_summary
snap(){ grep -E "^[^ ].*[[:space:]]on([[:space:]]|$)" $G | awk '{print $1}' | sort > "$1"; }
blank(){ for f in /sys/class/backlight/*/bl_power; do echo 4 > $f 2>/dev/null; done; }

snap /tmp/g1
blank; sleep 25; snap /tmp/g2
systemctl stop sddm; sleep 20; blank; sleep 40; snap /tmp/g3
systemctl start sddm
echo "== domains on in 1 but not 2 (what DPMS-off releases)"
comm -23 /tmp/g1 /tmp/g2
echo "== domains on in 2 but not 3 (what the SESSION holds)"
comm -23 /tmp/g2 /tmp/g3
echo "== domains on in 3 only (what fbcon/no-master opens)"
comm -13 /tmp/g1 /tmp/g3
echo "== counts: 1=$(wc -l < /tmp/g1) 2=$(wc -l < /tmp/g2) 3=$(wc -l < /tmp/g3)"
