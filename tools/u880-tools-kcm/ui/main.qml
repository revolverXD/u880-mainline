// SPDX-License-Identifier: GPL-2.0-or-later

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts

import org.kde.kirigami as Kirigami
import org.kde.kcmutils as KCM

KCM.AbstractKCM {
    id: root

    readonly property var kcmObj: kcm

    topPadding: 0
    bottomPadding: 0
    leftPadding: 0
    rightPadding: 0
    framedView: false

    property int activeMainTab: kcmObj.initialTab

    readonly property var mainTabs: [
        { title: i18n("Power"),    icon: "battery-good-charging" },
        { title: i18n("Display"),  icon: "video-display" },
        { title: i18n("Audio"),    icon: "audio-speakers" },
        { title: i18n("Sound EQ"), icon: "view-media-equalizer" },
        { title: i18n("Hardware"), icon: "preferences-system" },
        { title: i18n("Services"), icon: "cpu" }
    ]

    function selectMainTab(idx) {
        activeMainTab = idx
        if (idx === 0) {
            kcm.refreshBattery()
            kcm.refreshPlugConfig()
            kcm.refreshPerf()
        } else if (idx === 1) {
            kcm.refreshDisplaySensors()
        } else if (idx === 2) {
            kcm.refreshAudio()
            kcm.refreshDisplaySensors()
        } else if (idx === 3) {
            kcm.refreshDsp()
        } else if (idx === 4) {
            kcm.refreshHardware()
        } else if (idx === 5) {
            kcm.refreshNpu()
            kcm.refreshServices()
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // Vertical Main Navigation Rail
        Rectangle {
            id: rail
            Layout.fillHeight: true
            Layout.preferredWidth: Math.min(Kirigami.Units.gridUnit * 6.5, Math.max(Kirigami.Units.gridUnit * 4.5, root.width * 0.22))
            color: Kirigami.Theme.alternateBackgroundColor

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: Kirigami.Units.smallSpacing
                spacing: Kirigami.Units.smallSpacing

                Repeater {
                    model: root.mainTabs
                    delegate: QQC2.ItemDelegate {
                        required property var modelData
                        required property int index
                        readonly property bool isSelected: index === root.activeMainTab

                        Layout.fillWidth: true
                        highlighted: isSelected
                        padding: Kirigami.Units.smallSpacing

                        onClicked: root.selectMainTab(index)

                        contentItem: ColumnLayout {
                            spacing: 2
                            Kirigami.Icon {
                                Layout.alignment: Qt.AlignHCenter
                                source: modelData.icon
                                Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                                Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                            }
                            QQC2.Label {
                                Layout.alignment: Qt.AlignHCenter
                                Layout.fillWidth: true
                                text: modelData.title
                                horizontalAlignment: Text.AlignHCenter
                                elide: Text.ElideRight
                                font.bold: isSelected
                                font.pointSize: Kirigami.Theme.smallFont.pointSize
                            }
                        }
                    }
                }

                Item { Layout.fillHeight: true }
            }
        }

        Kirigami.Separator {
            Layout.fillHeight: true
            Layout.preferredWidth: 1
        }

        // Scrollable Right Pane (each main tab owns its own horizontal sub-tabs)
        QQC2.ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true

            StackLayout {
                id: mainStack
                width: parent.width
                currentIndex: root.activeMainTab
                readonly property Item activeItem: currentIndex >= 0 && currentIndex < children.length
                    ? children[currentIndex] : null
                implicitHeight: activeItem ? activeItem.implicitHeight + Kirigami.Units.largeSpacing : 0

                PowerTab {
                    kcm: root.kcmObj
                    subTab: root.kcmObj.initialTab === 0 ? root.kcmObj.initialSubTab : 0
                }
                DisplaySensorsTab {
                    kcm: root.kcmObj
                    subTab: root.kcmObj.initialTab === 1 ? root.kcmObj.initialSubTab : 0
                }
                AudioBtTab {
                    kcm: root.kcmObj
                    subTab: root.kcmObj.initialTab === 2 ? root.kcmObj.initialSubTab : 0
                }
                SoundEqTab {
                    kcm: root.kcmObj
                }
                HardwareTab {
                    kcm: root.kcmObj
                    subTab: root.kcmObj.initialTab === 4 ? root.kcmObj.initialSubTab : 0
                }
                ServicesTab {
                    kcm: root.kcmObj
                    subTab: root.kcmObj.initialTab === 5 ? root.kcmObj.initialSubTab : 0
                }
            }
        }
    }
}
