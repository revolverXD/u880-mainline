// SPDX-License-Identifier: GPL-2.0-or-later
// U880 override for Plasma Mobile's Flashlight Quick Setting:
// uses /usr/local/bin/u880-flashlight so toggling on restores the saved brightness level.

import QtQuick

import org.kde.plasma.plasma5support as Plasma5Support
import org.kde.plasma.private.mobileshell.quicksettingsplugin as QS
import org.kde.plasma.private.mobileshell.state as MobileShellState

QS.QuickSetting {
    id: root

    property int brightness: 0
    readonly property string getCmd: "/usr/local/bin/u880-flashlight get"

    text: i18n("Flashlight")
    icon: root.brightness > 0 ? "flashlight-on" : "flashlight-off"
    status: root.brightness > 0 ? Math.round(root.brightness * 100 / 255) + "%" : i18n("Off")
    enabled: root.brightness > 0
    available: true
    settingsCommand: "/usr/local/bin/u880-tools --tab hardware"

    function refreshState() {
        exec.connectSource(root.getCmd)
    }

    function toggle() {
        exec.connectSource("/usr/local/bin/u880-flashlight toggle")
    }

    Component.onCompleted: refreshState()

    Connections {
        target: MobileShellState.ShellDBusClient
        function onIsActionDrawerOpenChanged() {
            if (MobileShellState.ShellDBusClient.isActionDrawerOpen) {
                root.refreshState()
            }
        }
    }

    Plasma5Support.DataSource {
        id: exec
        engine: "executable"
        connectedSources: []
        onNewData: function(source, data) {
            const out = (data["stdout"] || "").trim()
            const exitCode = data["exit code"]
            disconnectSource(source)
            if (exitCode === 0 && out.length > 0) {
                const parsed = parseInt(out, 10)
                if (!isNaN(parsed)) {
                    root.brightness = parsed
                }
            }
        }
    }
}
