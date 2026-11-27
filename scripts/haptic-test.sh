#!/usr/bin/env bash
# Labelled event-based haptic test for the owner: an on-screen notification names
# each pulse 3 s before it plays, so "the third one was too long" is answerable.
# One event per trigger through scripts/fb-once.py (see that file for why fbcli
# and `gdbus call` both mislead here).
#
# usage: scripts/haptic-test.sh [event ...]     # default: the tuned set
set -u
cd "$(dirname "$0")/.."
S="runuser -u USER -- env XDG_RUNTIME_DIR=/run/user/1001 DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1001/bus"

./scripts/rssh.sh 'cat > /tmp/fb-once.py; chmod 644 /tmp/fb-once.py' < scripts/fb-once.py

notify() {
  ./scripts/rssh.sh "$S gdbus call --session --dest org.freedesktop.Notifications \
    --object-path /org/freedesktop/Notifications --method org.freedesktop.Notifications.Notify \
    \"haptic-test\" 0 \"\" \"$1\" \"\" \"[]\" \"{}\" 6000 >/dev/null"
}

EVENTS=("$@")
if [ ${#EVENTS[@]} -eq 0 ]; then
  EVENTS=(key-pressed notification-new-generic message-new-instant phone-incoming-call)
fi

for e in "${EVENTS[@]}"; do
  notify "$e -- BUZZ IN 3"
  sleep 3
  ./scripts/rssh.sh "$S python3 /tmp/fb-once.py $e"
  sleep 3
done
echo "done: ${#EVENTS[@]} events, one pulse each"
