// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard

ColumnLayout {
    id: root
    required property var kcm
    property int subTab: 0
    spacing: 0

    Timer {
        interval: 3000
        repeat: true
        running: root.visible
        onTriggered: kcm.refreshDisplaySensors()
    }

    QQC2.TabBar {
        Layout.fillWidth: true
        currentIndex: root.subTab
        onCurrentIndexChanged: {
            root.subTab = currentIndex
            kcm.refreshDisplaySensors()
        }
        QQC2.TabButton { text: i18n("Display") }
        QQC2.TabButton { text: i18n("Sensors & Cover") }
    }

    StackLayout {
        Layout.fillWidth: true
        currentIndex: root.subTab
        readonly property Item activeItem: currentIndex >= 0 && currentIndex < children.length ? children[currentIndex] : null
        implicitHeight: activeItem ? activeItem.implicitHeight : 0

        // Sub-tab 0: Display & ALS Auto-Brightness
        ColumnLayout {
            spacing: 0

            FormCard.FormHeader { title: i18n("Panel Refresh Rate") }
            FormCard.FormCard {
                FormCard.FormComboBoxDelegate {
                    text: i18n("Refresh Rate")
                    description: i18n("8.8\" BOE DSI-1 panel · Synced with the Refresh Rate Quick Setting")
                    textRole: "label"
                    valueRole: "val"
                    model: [
                        { val: 60,  label: i18n("60 Hz · Power saving") },
                        { val: 90,  label: i18n("90 Hz · Smooth & efficient") },
                        { val: 120, label: i18n("120 Hz · High refresh") },
                        { val: 144, label: i18n("144 Hz · Ultra-smooth gaming") }
                    ]
                    currentIndex: {
                        for (let i = 0; i < model.length; i++) {
                            if (model[i].val === kcm.refreshRate) return i
                        }
                        return 0
                    }
                    onActivated: function(idx) { kcm.setRefreshRate(model[idx].val) }
                }
            }

            FormCard.FormHeader { title: i18n("Ambient Light Auto-Brightness") }
            FormCard.FormCard {
                FormCard.FormSwitchDelegate {
                    text: i18n("ALS Auto-Brightness (u880-autobrightness)")
                    description: i18n("Drives backlight smoothly from the ADSP JSA1130 ambient light sensor")
                    checked: kcm.autoBrightnessOn
                    onToggled: kcm.setAutoBrightness(checked)
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormTextDelegate {
                    text: i18n("Live Ambient Light")
                    description: kcm.luxText
                }
            }

            FormCard.FormHeader { title: i18n("On-Screen Keyboard") }
            FormCard.FormCard {
                FormCard.FormSwitchDelegate {
                    text: i18n("Auto-Hide OSK with Physical Keyboard")
                    description: i18n("Automatically turns off KWin Virtual Keyboard when a USB or Bluetooth keyboard is connected")
                    checked: kcm.oskAutoHideOn
                    onToggled: kcm.setOskAutoHide(checked)
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormTextDelegate {
                    text: i18n("Connected External Keyboards")
                    description: kcm.oskKeyboardText
                }
            }
        }

        // Sub-tab 1: Sensors, Hall Cover & 6-Axis Gyro
        ColumnLayout {
            spacing: 0

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                type: Kirigami.MessageType.Information
                text: kcm.sensorStatusText
                visible: kcm.sensorStatusText.length > 0
            }

            FormCard.FormHeader { title: i18n("Smart Cover & Motion") }
            FormCard.FormCard {
                FormCard.FormSwitchDelegate {
                    text: i18n("Smart Cover / Hall Lid Switch")
                    description: kcm.hallLidState
                    checked: kcm.hallLidOn
                    onToggled: kcm.setHallLid(checked)
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormSwitchDelegate {
                    text: i18n("6-Axis Gyro / DSU Motion Server")
                    description: kcm.gyroServerOn
                        ? i18n("Active on 127.0.0.1:26760 (Cemu / Dolphin / Steam gyro aiming)")
                        : i18n("Stopped — start on demand for motion-controlled games")
                    checked: kcm.gyroServerOn
                    onToggled: kcm.setGyroServer(checked)
                }
            }

            FormCard.FormHeader { title: i18n("ADSP Sensor Telemetry & Recovery") }
            FormCard.FormCard {
                FormCard.FormTextDelegate { text: i18n("Orientation (qmi8658)"); description: kcm.orientationText }
                FormCard.FormDelegateSeparator {}
                FormCard.FormTextDelegate { text: i18n("Ambient Light (JSA1130)"); description: kcm.luxText }
                FormCard.FormDelegateSeparator {}
                FormCard.FormButtonDelegate {
                    text: i18n("Restart Sensor Stack")
                    description: kcm.sensorActionBusy
                        ? i18n("Restarting hexagonrpcd-adsp-sensorspd & iio-sensor-proxy…")
                        : i18n("One-tap recovery if auto-rotate or ALS stops responding")
                    icon.name: "view-refresh"
                    trailingLogo.visible: false
                    enabled: !kcm.sensorActionBusy
                    onClicked: kcm.restartSensorStack()
                }
            }
        }
    }
}
