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

    QQC2.TabBar {
        Layout.fillWidth: true
        currentIndex: root.subTab
        onCurrentIndexChanged: {
            root.subTab = currentIndex
            kcm.refreshHardware()
        }
        QQC2.TabButton { text: i18n("Torch & Haptics") }
        QQC2.TabButton { text: i18n("USB-C & System") }
    }

    StackLayout {
        Layout.fillWidth: true
        currentIndex: root.subTab
        readonly property Item activeItem: currentIndex >= 0 && currentIndex < children.length ? children[currentIndex] : null
        implicitHeight: activeItem ? activeItem.implicitHeight : 0

        // Sub-tab 0: Rear Flashlight LED & Haptics
        ColumnLayout {
            spacing: 0

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                type: Kirigami.MessageType.Information
                text: kcm.hardwareStatusText
                visible: kcm.hardwareStatusText.length > 0
            }

            FormCard.FormHeader { title: i18n("Rear Flashlight Torch") }
            FormCard.FormCard {
                FormCard.FormSwitchDelegate {
                    text: i18n("Flashlight LED")
                    description: kcm.flashBrightness > 0
                        ? i18n("On (%1% · %2 / %3)", Math.round(kcm.flashBrightness * 100 / kcm.flashMaxBrightness), kcm.flashBrightness, kcm.flashMaxBrightness)
                        : i18n("Off (remembers %1% · synced with Flashlight Quick Tile)", Math.round(kcm.flashSavedBrightness * 100 / kcm.flashMaxBrightness))
                    checked: kcm.flashBrightness > 0
                    onToggled: kcm.toggleFlash(checked)
                }

                FormCard.FormDelegateSeparator {}

                FormCard.AbstractFormDelegate {
                    background: null
                    contentItem: RowLayout {
                        Layout.fillWidth: true
                        QQC2.Label {
                            text: i18n("Brightness (%1%)", Math.round(kcm.flashBrightness * 100 / kcm.flashMaxBrightness))
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 7
                        }
                        QQC2.Slider {
                            Layout.fillWidth: true
                            from: 0
                            to: kcm.flashMaxBrightness
                            stepSize: 5
                            value: kcm.flashBrightness
                            onMoved: kcm.setFlashBrightness(Math.round(value))
                        }
                    }
                }
            }

            FormCard.FormHeader { title: i18n("Haptics & Vibration") }
            FormCard.FormCard {
                FormCard.FormComboBoxDelegate {
                    text: i18n("Feedbackd Haptic Profile")
                    description: i18n("ERM vibration motor (pm8xxx_vib_ffmemless)")
                    textRole: "label"
                    valueRole: "val"
                    model: [
                        { val: "full",   label: i18n("Full (OSK & notifications)") },
                        { val: "quiet",  label: i18n("Quiet (reduced haptics)") },
                        { val: "silent", label: i18n("Silent (vibration off)") }
                    ]
                    currentIndex: {
                        for (let i = 0; i < model.length; i++) {
                            if (model[i].val === kcm.hapticProfile) return i
                        }
                        return 0
                    }
                    onActivated: function(idx) { kcm.setHapticProfile(model[idx].val) }
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormButtonDelegate {
                    text: i18n("Test Vibration")
                    description: kcm.hapticProfile === "silent"
                        ? i18n("Silent profile active — vibration muted")
                        : i18n("Trigger a %1 haptic pulse via u880-rumble", kcm.hapticProfile)
                    icon.name: "notifications"
                    trailingLogo.visible: false
                    onClicked: kcm.testRumble()
                }
            }
        }

        // Sub-tab 1: USB-C / DP & System DSP / A-B Slot Health
        ColumnLayout {
            spacing: 0

            FormCard.FormHeader { title: i18n("USB-C & DisplayPort Alt-Mode") }
            FormCard.FormCard {
                FormCard.FormTextDelegate { text: i18n("USB-C Role"); description: kcm.usbcRoleText }
                FormCard.FormDelegateSeparator {}
                FormCard.FormTextDelegate { text: i18n("DisplayPort (card1-DP-1)"); description: kcm.dpStatusText }
                FormCard.FormDelegateSeparator {}
                FormCard.FormTextDelegate { text: i18n("USB-PD Power"); description: kcm.usbText }
                FormCard.FormDelegateSeparator {}
                FormCard.FormButtonDelegate {
                    text: i18n("Retrain USB-C SuperSpeed Link")
                    description: i18n("Runs u880-usb-ss-retrain if USB3/DP dock orientation stalls")
                    icon.name: "view-refresh"
                    trailingLogo.visible: false
                    onClicked: kcm.retrainUsbC()
                }
            }

            FormCard.FormHeader { title: i18n("Qualcomm DSPs & A/B Boot Slot") }
            FormCard.FormCard {
                FormCard.FormTextDelegate { text: i18n("Remoteprocs (ADSP / CDSP / WPSS)"); description: kcm.remoteprocText }
                FormCard.FormDelegateSeparator {}
                FormCard.FormTextDelegate { text: i18n("Kernel & Boot Slot"); description: kcm.systemInfoText }
                FormCard.FormDelegateSeparator {}
                FormCard.FormButtonDelegate {
                    text: i18n("Refresh Hardware Info")
                    icon.name: "view-refresh"
                    trailingLogo.visible: false
                    onClicked: {
                        kcm.refreshHardware()
                        kcm.refreshBattery()
                    }
                }
            }
        }
    }
}
