#!/usr/bin/python3
r"""Turn a `strace -f -tt -e trace=write -p $(pgrep -x feedbackd)` log into an
EV_FF play/stop timeline, so the length of a haptic pattern can be measured on
the actuator instead of guessed from the theme.

usage: ff-timeline.py <strace-log> [seconds]

Lines are matched by the ff-memless payload: input_event type 0x15 (EV_FF) with
the effect id, then value 1 = play, 0 = stop. strace prints those bytes escaped,
so the text to match is "\25\0\0\0\<id>\0...". The delta column is the time from
the previous event, which is what a pattern's duration looks like from userspace.

shortcut: only effect id 0 is matched (all ff-memless allocates here); widen the
pattern if a second effect id ever shows up.
"""
import re
import sys

PAT = re.compile(
    r'\d+ (\d\d):(\d\d):(\d\d)\.(\d\d\d\d\d\d) write\((\d+), ".*\\25\\0\\0\\0\\(\d)'
)

def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 1
    limit = float(sys.argv[2]) if len(sys.argv) > 2 else 0.0
    prev = None
    t0 = None
    for line in open(sys.argv[1], errors="replace"):
        m = PAT.search(line)
        if not m:
            continue
        h, mi, s, us, fd, val = (m.group(i) for i in range(1, 7))
        t = int(h) * 3600 + int(mi) * 60 + int(s) + int(us) / 1e6
        if t0 is None:
            t0 = prev = t
        if limit and t - t0 > limit:
            break
        print(f"fd{fd} {(t - prev) * 1000:8.1f} ms  {'PLAY' if int(val) else 'STOP'}")
        prev = t
    return 0


if __name__ == "__main__":
    sys.exit(main())
