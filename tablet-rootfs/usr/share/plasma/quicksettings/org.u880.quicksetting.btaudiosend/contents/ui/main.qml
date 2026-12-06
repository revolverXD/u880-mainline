// SPDX-License-Identifier: GPL-2.0-or-later

import QtQuick
import org.kde.plasma.plasma5support as Plasma5Support
import org.kde.plasma.private.mobileshell.quicksettingsplugin as QS
import org.kde.plasma.private.mobileshell.state as MobileShellState

QS.QuickSetting {
    id: root

    property bool active: false
    property bool busy: false
    readonly property string statusCmd: "test -f \"$HOME/.config/wireplumber/wireplumber.conf.d/98-u880-bt-audio-send.conf\""
    readonly property string startCmd: "/usr/local/bin/u880-bt-audio-send start --auto"
    readonly property string stopCmd: "/usr/local/bin/u880-bt-audio-send stop --auto"

    text: "Audio Redirect (A2DP)"
    icon: "audio-speakers"
    enabled: root.active
    status: root.busy ? (root.active ? "Stopping…" : "Starting…") : (root.active ? "On" : "Off")
    settingsCommand: "/usr/local/bin/u880-bt-audio-send-ui"

    function checkState() {
        exec.connectSource(root.statusCmd);
    }

    function toggle() {
        if (root.busy) {
            return;
        }
        root.busy = true;
        exec.connectSource(root.active ? root.stopCmd : root.startCmd);
    }

    Component.onCompleted: checkState()

    Connections {
        target: MobileShellState.ShellDBusClient
        function onIsActionDrawerOpenChanged(visible) {
            if (visible && !root.busy) {
                root.checkState();
            }
        }
    }

    Plasma5Support.DataSource {
        id: exec
        engine: "executable"
        connectedSources: []
        onNewData: function(source, data) {
            const exitCode = data["exit code"];
            disconnectSource(source);
            if (source === root.statusCmd) {
                root.active = (exitCode === 0);
                root.busy = false;
            } else {
                root.checkState();
            }
        }
    }
}
