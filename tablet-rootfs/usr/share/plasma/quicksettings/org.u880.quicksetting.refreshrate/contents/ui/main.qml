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

    readonly property var rates: [60, 90, 120, 144]
    readonly property var descriptions: [
        "60 Hz · Power saving",
        "90 Hz · Smooth & efficient",
        "120 Hz · High refresh",
        "144 Hz · Ultra-smooth gaming"
    ]
    property int hz: 60
    property int currentIndex: {
        const idx = rates.indexOf(hz);
        return idx >= 0 ? idx : 0;
    }

    readonly property string getCmd: "/usr/local/bin/u880-refresh-rate get"

    text: "Refresh Rate"
    icon: "video-display"
    status: root.hz + " Hz"
    enabled: root.hz > 60
    settingsCommand: "/usr/local/bin/u880-tools --tab display"

    function refreshState() {
        exec.connectSource(root.getCmd);
    }

    function applyRateIndex(idx) {
        if (idx < 0 || idx >= root.rates.length) {
            return;
        }
        const targetHz = root.rates[idx];
        if (targetHz === root.hz) {
            return;
        }
        root.hz = targetHz;
        exec.connectSource("/usr/local/bin/u880-refresh-rate set " + targetHz);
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
            if (MobileShellState.ShellDBusClient.isActionDrawerOpen) {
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
            if (exitCode === 0 && out.length > 0) {
                const parsed = parseInt(out, 10);
                if (root.rates.indexOf(parsed) >= 0) {
                    root.hz = parsed;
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
            rateSlider.value = root.currentIndex;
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

                // Backdrop tap closes the overlay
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

                            // Consume taps on non-control areas of the card so they don't hit the backdrop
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
                                        source: "video-display"
                                        Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                                        Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                                    }

                                    Kirigami.Heading {
                                        level: 3
                                        text: "Refresh Rate"
                                        Layout.fillWidth: true
                                    }

                                    PlasmaComponents.Label {
                                        text: root.hz + " Hz"
                                        font.bold: true
                                        color: Kirigami.Theme.highlightColor
                                    }
                                }

                                PlasmaComponents.Slider {
                                    id: rateSlider
                                    Layout.fillWidth: true
                                    from: 0
                                    to: 3
                                    stepSize: 1
                                    snapMode: Controls.Slider.SnapAlways

                                    Component.onCompleted: value = root.currentIndex

                                    onMoved: {
                                        root.applyRateIndex(Math.round(value));
                                    }

                                    Connections {
                                        target: root
                                        function onCurrentIndexChanged() {
                                            if (!rateSlider.pressed) {
                                                rateSlider.value = root.currentIndex;
                                            }
                                        }
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Kirigami.Units.smallSpacing

                                    Repeater {
                                        model: root.rates
                                        delegate: PlasmaComponents.AbstractButton {
                                            required property int index
                                            required property int modelData

                                            Layout.fillWidth: true
                                            implicitHeight: stopLabel.implicitHeight + Kirigami.Units.smallSpacing * 2

                                            onClicked: {
                                                rateSlider.value = index;
                                                root.applyRateIndex(index);
                                            }

                                            contentItem: PlasmaComponents.Label {
                                                id: stopLabel
                                                text: modelData + " Hz"
                                                horizontalAlignment: index === 0 ? Text.AlignLeft : (index === root.rates.length - 1 ? Text.AlignRight : Text.AlignHCenter)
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
                                    text: "Display & Sensors Settings"
                                }
                            }

                            onClicked: {
                                MobileShell.ShellUtil.executeCommand("/usr/local/bin/u880-tools --tab display");
                                overlayWindow.close();
                            }
                        }
                    }
                }
            }
        }
    }
}
