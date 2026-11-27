#!/usr/bin/python3
r"""Trigger one feedbackd event and hold the D-Bus name until it has played.

Run this in the desktop session (it needs $DBUS_SESSION_BUS_ADDRESS).

Two things make the obvious tools wrong here:
- `gdbus call ... TriggerFeedback` exits at once, and feedbackd ends the event
  when the client vanishes ("Ending event ... since :1.313 vanished"), so
  nothing is felt.
- the timeout is in ms and feedbackd repeats the theme pattern until it expires:
  150 on a 150 ms pattern gave 3 pulses, 10 and 100 gave none. -1 is what an
  application passes: the pattern plays exactly once.
"""
import sys
import time

import gi
gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib

if len(sys.argv) < 2:
    print(__doc__)
    sys.exit(1)

event = sys.argv[1]
timeout = int(sys.argv[2]) if len(sys.argv) > 2 else -1

bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
res = bus.call_sync(
    "org.sigxcpu.Feedback", "/org/sigxcpu/Feedback", "org.sigxcpu.Feedback",
    "TriggerFeedback",
    GLib.Variant("(ssa{sv}i)", ("u880-fb-once", event, {}, timeout)),
    None, Gio.DBusCallFlags.NONE, -1, None)
print("feedback id:", res.unpack()[0])
time.sleep(2.0)
