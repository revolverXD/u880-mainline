// SPDX-License-Identifier: GPL-2.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtQuick.Window

import org.kde.kirigami as Kirigami
import org.kde.layershell 1.0 as LayerShell
import org.kde.plasma.components 3.0 as PlasmaComponents
import org.kde.plasma.plasma5support as Plasma5Support
import org.kde.plasma.private.mobileshell as MobileShell
import org.kde.plasma.private.mobileshell.quicksettingsplugin as QS
import org.kde.plasma.private.mobileshell.state as MobileShellState

QS.QuickSetting {
    id: root

    property string activePreset: "Off"
    property var presets: ["Off"]
    property bool busy: false

    readonly property string statusCmd: "/usr/local/bin/u880-sound-mode status"

    text: "Sound Mode"
    icon: "view-media-equalizer"
    status: root.busy ? "Applying…" : (root.activePreset === "Off" ? "Off (Bypass)" : root.activePreset)
    enabled: root.activePreset !== "Off"
    settingsCommand: "/usr/local/bin/u880-tools --tab sound"

    function shellQuote(arg) {
        return "'" + String(arg).replace(/'/g, "'\\''") + "'";
    }

    function refreshState() {
        exec.connectSource(root.statusCmd);
    }

    function selectPreset(preset) {
        if (root.busy) {
            return;
        }
        root.busy = true;
        root.activePreset = preset;
        exec.connectSource("/usr/local/bin/u880-sound-mode set " + shellQuote(preset));
    }

    function toggle() {
        MobileShellState.ShellDBusClient.closeActionDrawer();
        root.refreshState();
        osd.open();
    }

    Component.onCompleted: refreshState()

    Connections {
        target: MobileShellState.ShellDBusClient
        function onIsActionDrawerOpenChanged() {
            if (MobileShellState.ShellDBusClient.isActionDrawerOpen && !root.busy) {
                root.refreshState();
            }
        }
    }

    Plasma5Support.DataSource {
        id: exec
        engine: "executable"
        connectedSources: []
        onNewData: function(source, data) {
            const out = (data["stdout"] || "");
            const exitCode = data["exit code"];
            disconnectSource(source);

            if (source === root.statusCmd) {
                if (exitCode === 0) {
                    const lines = out.split(/\r?\n/);
                    const list = [];
                    let active = "Off";
                    for (let i = 0; i < lines.length; i++) {
                        const line = lines[i];
                        if (line.indexOf("active=") === 0) {
                            active = line.substring(7).trim() || "Off";
                        } else if (line.indexOf("preset=") === 0) {
                            const p = line.substring(7).trim();
                            if (p.length > 0) {
                                list.push(p);
                            }
                        }
                    }
                    if (list.length > 0) {
                        root.presets = list;
                    }
                    root.activePreset = active;
                }
            } else {
                root.busy = false;
                if (exitCode === 0) {
                    const applied = out.trim();
                    if (applied.length > 0) {
                        root.activePreset = applied;
                    }
                } else {
                    root.refreshState();
                }
            }
        }
    }

    property var osd: Window {
        id: overlayWindow

        width: Screen.width
        height: Screen.height
        visible: false

        LayerShell.Window.scope: "overlay"
        LayerShell.Window.anchors: LayerShell.Window.AnchorTop
        LayerShell.Window.layer: LayerShell.Window.LayerOverlay
        LayerShell.Window.exclusionZone: -1
        LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityOnDemand

        readonly property color backgroundColor: Qt.darker(
            Qt.rgba(Kirigami.Theme.backgroundColor.r, Kirigami.Theme.backgroundColor.g, Kirigami.Theme.backgroundColor.b, 0.92),
            1.05
        )

        Kirigami.Theme.colorSet: Kirigami.Theme.Complementary
        Kirigami.Theme.inherit: false

        color: backgroundColor

        function open() {
            visible = true;
            container.state = "open";
            MobileShell.ShellUtil.setInputTransparent(overlayWindow, false);
            focusScope.forceActiveFocus();
        }

        function close() {
            container.state = "closed";
            if (visible) {
                MobileShell.ShellUtil.setInputTransparent(overlayWindow, true);
            }
        }

        Component.onCompleted: {
            container.state = "closed";
            visible = false;
        }

        FocusScope {
            id: focusScope
            anchors.fill: parent
            Keys.onEscapePressed: overlayWindow.close()

            Item {
                id: container
                anchors.fill: parent

                property real offset: -Kirigami.Units.gridUnit * 2
                property real cardScale: 0.95

                state: "closed"
                states: [
                    State {
                        name: "open"
                        PropertyChanges { target: container; offset: 0; cardScale: 1.0; opacity: 1.0 }
                        PropertyChanges { target: overlayWindow; color: overlayWindow.backgroundColor }
                    },
                    State {
                        name: "closed"
                        PropertyChanges { target: container; offset: -Kirigami.Units.gridUnit * 2; cardScale: 0.95; opacity: 0.0 }
                        PropertyChanges { target: overlayWindow; color: "transparent" }
                    }
                ]

                transitions: Transition {
                    SequentialAnimation {
                        ParallelAnimation {
                            PropertyAnimation { properties: "offset,cardScale,opacity,color"; easing.type: Easing.OutQuint; duration: Kirigami.Units.veryLongDuration }
                        }
                        ScriptAction {
                            script: {
                                if (container.state === "closed") {
                                    overlayWindow.visible = false;
                                }
                            }
                        }
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: overlayWindow.close()
                }

                ColumnLayout {
                    id: cards
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.top: parent.top
                    anchors.topMargin: Kirigami.Units.gridUnit * 2
                    width: Math.min(Kirigami.Units.gridUnit * 22, parent.width - Kirigami.Units.gridUnit * 2)
                    spacing: Kirigami.Units.largeSpacing

                    transform: [
                        Translate { y: container.offset },
                        Scale {
                            origin.x: Math.round(cards.width / 2)
                            origin.y: Math.round(cards.height / 2)
                            xScale: container.cardScale
                            yScale: container.cardScale
                        }
                    ]

                    MobileShell.PopupCard {
                        Layout.fillWidth: true
                        implicitWidth: cards.width

                        contentItem: Item {
                            implicitWidth: mainCol.implicitWidth
                            implicitHeight: mainCol.implicitHeight

                            MouseArea {
                                anchors.fill: parent
                            }

                            ColumnLayout {
                                id: mainCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                spacing: Kirigami.Units.smallSpacing

                                RowLayout {
                                    Layout.fillWidth: true
                                    Layout.bottomMargin: Kirigami.Units.smallSpacing
                                    spacing: Kirigami.Units.largeSpacing

                                    Kirigami.Icon {
                                        source: "view-media-equalizer"
                                        Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                                        Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                                    }

                                    Kirigami.Heading {
                                        level: 3
                                        text: "Sound Mode"
                                        Layout.fillWidth: true
                                    }

                                    PlasmaComponents.Label {
                                        text: root.activePreset
                                        font.bold: true
                                        color: Kirigami.Theme.highlightColor
                                    }
                                }

                                Flickable {
                                    id: listFlick
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: Math.min(presetCol.implicitHeight, Kirigami.Units.gridUnit * 15)
                                    contentHeight: presetCol.implicitHeight
                                    clip: true
                                    boundsBehavior: Flickable.StopAtBounds

                                    ColumnLayout {
                                        id: presetCol
                                        width: listFlick.width
                                        spacing: Kirigami.Units.smallSpacing

                                        Repeater {
                                            model: root.presets
                                            delegate: PlasmaComponents.ItemDelegate {
                                                required property string modelData
                                                readonly property bool isCurrent: modelData === root.activePreset

                                                Layout.fillWidth: true
                                                highlighted: isCurrent
                                                enabled: !root.busy

                                                onClicked: {
                                                    root.selectPreset(modelData);
                                                }

                                                contentItem: RowLayout {
                                                    spacing: Kirigami.Units.largeSpacing

                                                    PlasmaComponents.Label {
                                                        text: modelData === "Off" ? "Off (Bypass)" : modelData
                                                        font.bold: isCurrent
                                                        Layout.fillWidth: true
                                                    }

                                                    Kirigami.Icon {
                                                        source: "checkmark"
                                                        visible: isCurrent
                                                        Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                                                        Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    MobileShell.PopupCard {
                        Layout.alignment: Qt.AlignHCenter

                        contentItem: PlasmaComponents.ToolButton {
                            contentItem: RowLayout {
                                spacing: Kirigami.Units.largeSpacing
                                Kirigami.Icon {
                                    Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                                    Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                                    source: "view-media-equalizer"
                                }
                                PlasmaComponents.Label {
                                    text: "Sound EQ Settings"
                                }
                            }

                            onClicked: {
                                MobileShell.ShellUtil.executeCommand("/usr/local/bin/u880-tools --tab sound");
                                overlayWindow.close();
                            }
                        }
                    }
                }
            }
        }
    }
}
