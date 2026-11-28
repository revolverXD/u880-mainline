#!/bin/sh
# microSD across s2idle (F47): writes a file, suspends with rtcwake, checks the device,
# the mount, the data and the controller error count afterwards.
# Run it detached over ssh - the link drops while the tablet is suspended:
#   nohup sh /root/sd-s2idle-test.sh > /dev/null 2>&1 &   then after ~50 s: cat /root/sd-s2idle.log
L=${L:-/root/sd-s2idle.log}
F=${F:-/home/USER/sd/s2idle-test.bin}
{
  echo "=== before ==="
  ls /dev/mmcblk1* 2>&1
  dmesg | grep -E 'mmc1: new' | tail -1
  echo "errcount_before=$(dmesg | grep -cE 'mmc1: (tuning|error|crc|timeout)')"
  head -c 67108866 /dev/urandom > "$F" && sync
  sha256sum "$F" > /root/sd-s2idle.sha
  echo "=== 64 MiB read before suspend ==="
  dd if="$F" of=/dev/null bs=1M count=64 iflag=direct 2>&1 | tail -1
  echo "=== rtcwake -m mem -s 20 ==="
  rtcwake -m mem -s 20; echo "rtcwake_rc=$?"
  date
  echo "=== after wake ==="
  ls /dev/mmcblk1* 2>&1
  mount | grep mmcblk1 || echo "NOT MOUNTED ANYMORE"
  dmesg | tail -60 | grep -E 'mmc1|mmcblk1|sdhci' || echo "no mmc messages after wake"
  echo "=== verify the file survived ==="
  sha256sum -c /root/sd-s2idle.sha 2>&1
  echo "=== 64 MiB read after wake, three times (the first one is a ramp) ==="
  for i in 1 2 3; do dd if="$F" of=/dev/null bs=1M count=64 iflag=direct 2>&1 | tail -1; done
  echo "errcount_after=$(dmesg | grep -cE 'mmc1: (tuning|error|crc|timeout)')"
  rm -f "$F"
  echo "=== done ==="
} > "$L" 2>&1
