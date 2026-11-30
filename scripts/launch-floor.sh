#!/bin/bash
# Floor test: what does s2idle cost with NO desktop session (sddm stopped, so no Kwin/GPU, no
# pipewire/audio/ADSP client, no bluetoothd)? The desktop's glink/ipcc/uart0 churn is what made two
# identical 900 s runs read 82 mA and 100 mA. Radio stays ON: the Android 26 mA reference had Wi-Fi
# associated, and sp6 (81.7 mA) had it on.
# Run detached; it stops the desktop, so the screen goes black for ~12 min and comes back by itself.
nohup setsid systemd-inhibit --what=idle env S=600 AW=60 POSTWAKE=20 THZ=19209889 \
  PRE="systemctl stop sddm; sleep 8" \
  bash -c 'sleep 20; s=$(cat /sys/class/power_supply/qcom-battmgr-bat/status)
           if [ "$s" != Discharging ]; then echo "ABORT: battery status is $s, cable still in" > /root/floor.log; exit 1; fi
           echo "== boot $(uname -r) start $(date -Is); uptime $(cat /proc/uptime)" > /root/floor.log
           bash /root/s2idle-power.sh /root/floor.log
           systemctl start sddm
           sync' >/root/floor.out 2>&1 </dev/null &
sleep 3; pgrep -af systemd-inhibit | cut -c1-60; date +%T
