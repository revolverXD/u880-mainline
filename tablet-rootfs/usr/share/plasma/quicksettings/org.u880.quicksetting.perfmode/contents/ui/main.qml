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

    readonly property var profiles: ["power-saver", "balanced", "performance"]
    readonly property var labels: ["Power Saving", "Normal", "Performance"]
    readonly property var icons: [
        "battery-profile-powersave",
        "battery-profile-balanced",
        "battery-profile-performance"
    ]
    readonly property var descriptions: [
        "CPU ≤ 1.48 GHz · GPU ≤ 500 MHz · Max battery",
        "Balanced full clocks · Everyday use",
        "Raised CPU/GPU floors · Gaming"
    ]

    property string profile: "balanced"
    property int currentIndex: {
        const idx = profiles.indexOf(profile);
        return idx >= 0 ? idx : 1;
    }

    readonly property string getCmd: "/usr/local/bin/u880-perf-mode get"

    text: "Performance"
    icon: root.icons[root.currentIndex]
    status: root.labels[root.currentIndex]
    enabled: root.profile === "performance"
    settingsCommand: "plasma-open-settings kcm_powerdevilprofilesconfig"

    function refreshState() {
        exec.connectSource(root.getCmd);
    }

    function applyProfileIndex(idx) {
        if (idx < 0 || idx >= root.profiles.length) {
            return;
        }
        const target = root.profiles[idx];
        if (target === root.profile) {
            return;
        }
        root.profile = target;
        exec.connectSource("/usr/local/bin/u880-perf-mode set " + target);
    }

    function toggle() {
        MobileShellState.ShellDBusClient.closeActionDrawer();
        root.refreshState();
        osd.open();
    }

    Component.onCompleted: refreshState()

    Connections {
        target: MobileShellState.ShellDBusClient
        function onIsActionDrawerOpenChanged(visible) {
            if (visible) {
                root.refreshState();
            }
        }
    }

    Plasma5Support.DataSource {
        id: exec
        engine: "executable"
        connectedSources: []
        onNewData: function(source, data) {
            const out = (data["stdout"] || "").trim();
            const exitCode = data["exit code"];
            disconnectSource(source);
            if (exitCode === 0 && root.profiles.indexOf(out) >= 0) {
                root.profile = out;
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
            modeSlider.value = root.currentIndex;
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
                                spacing: Kirigami.Units.largeSpacing

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Kirigami.Units.largeSpacing

                                    Kirigami.Icon {
                                        source: root.icons[root.currentIndex]
                                        Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                                        Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                                    }

                                    Kirigami.Heading {
                                        level: 3
                                        text: "Performance Mode"
                                        Layout.fillWidth: true
                                    }

                                    PlasmaComponents.Label {
                                        text: root.labels[root.currentIndex]
                                        font.bold: true
                                        color: Kirigami.Theme.highlightColor
                                    }
                                }

                                PlasmaComponents.Slider {
                                    id: modeSlider
                                    Layout.fillWidth: true
                                    from: 0
                                    to: 2
                                    stepSize: 1
                                    snapMode: Controls.Slider.SnapAlways

                                    Component.onCompleted: value = root.currentIndex

                                    onMoved: {
                                        root.applyProfileIndex(Math.round(value));
                                    }

                                    Connections {
                                        target: root
                                        function onCurrentIndexChanged() {
                                            if (!modeSlider.pressed) {
                                                modeSlider.value = root.currentIndex;
                                            }
                                        }
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Kirigami.Units.smallSpacing

                                    Repeater {
                                        model: root.labels
                                        delegate: PlasmaComponents.AbstractButton {
                                            required property int index
                                            required property string modelData

                                            Layout.fillWidth: true
                                            implicitHeight: modeLabel.implicitHeight + Kirigami.Units.smallSpacing * 2

                                            onClicked: {
                                                modeSlider.value = index;
                                                root.applyProfileIndex(index);
                                            }

                                            contentItem: PlasmaComponents.Label {
                                                id: modeLabel
                                                text: modelData
                                                horizontalAlignment: index === 0 ? Text.AlignLeft : (index === 2 ? Text.AlignRight : Text.AlignHCenter)
                                                font.bold: index === root.currentIndex
                                                color: index === root.currentIndex ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
                                                opacity: index === root.currentIndex ? 1.0 : 0.75
                                            }
                                        }
                                    }
                                }

                                PlasmaComponents.Label {
                                    Layout.fillWidth: true
                                    text: root.descriptions[root.currentIndex]
                                    horizontalAlignment: Text.AlignHCenter
                                    opacity: 0.75
                                    font: Kirigami.Theme.smallFont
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
                                    source: "settings-configure"
                                }
                                PlasmaComponents.Label {
                                    text: "Open power settings"
                                }
                            }

                            onClicked: {
                                MobileShell.ShellUtil.executeCommand("plasma-open-settings kcm_powerdevilprofilesconfig");
                                overlayWindow.close();
                            }
                        }
                    }
                }
            }
        }
    }
}
