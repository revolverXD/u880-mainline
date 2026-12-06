// SPDX-License-Identifier: GPL-2.0-or-later

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts

import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import org.kde.kcmutils as KCM

KCM.SimpleKCM {
    id: root

    topPadding: 0
    bottomPadding: Kirigami.Units.largeSpacing
    leftPadding: 0
    rightPadding: 0

    header: QQC2.TabBar {
        id: tabBar
        currentIndex: kcm.initialTab

        QQC2.TabButton {
            text: i18n("Charge Bypass")
            icon.name: "battery-good-charging"
        }
        QQC2.TabButton {
            text: i18n("Audio Redirect")
            icon.name: "audio-speakers"
        }
        QQC2.TabButton {
            text: i18n("Auracast")
            icon.name: "network-bluetooth"
        }

        onCurrentIndexChanged: {
            if (currentIndex === 0) {
                kcm.refreshBattery()
            } else {
                kcm.refreshAudio()
            }
        }
    }

    StackLayout {
        id: stack
        width: parent.width
        currentIndex: tabBar.currentIndex

        readonly property Item activeItem: currentIndex >= 0 && currentIndex < children.length
            ? children[currentIndex] : null
        implicitHeight: activeItem ? activeItem.implicitHeight : 0

        // Tab 0: Charge Bypass
        ColumnLayout {
            id: bypassPage
            spacing: 0

            Timer {
                interval: 2000
                repeat: true
                running: tabBar.currentIndex === 0 && root.visible
                onTriggered: kcm.refreshBattery()
            }

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                type: Kirigami.MessageType.Error
                text: kcm.bypassError
                visible: kcm.bypassError.length > 0
            }

            FormCard.FormHeader {
                title: i18n("Hardware Charge Bypass")
            }

            FormCard.FormCard {
                FormCard.FormSwitchDelegate {
                    text: i18n("Charge Bypass")
                    description: kcm.bypassOn
                        ? i18n("USB powers the tablet directly; battery charging inhibited")
                        : i18n("Normal charging active")
                    checked: kcm.bypassOn
                    onToggled: kcm.setBypass(checked)
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormTextDelegate {
                    text: i18n("Battery")
                    description: kcm.batteryText
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormTextDelegate {
                    text: i18n("USB Power")
                    description: kcm.usbText
                }
            }

            FormCard.FormHeader {
                title: i18n("Battery Charge Limit")
            }

            FormCard.FormCard {
                FormCard.FormComboBoxDelegate {
                    id: limitCombo
                    text: i18n("Stop Charging At")
                    description: i18n("ADSP hardware SoC threshold (100% disables cap)")
                    textRole: "label"
                    valueRole: "val"
                    model: [
                        { val: 100, label: i18n("Off (100%)") },
                        { val: 80, label: i18n("80%") },
                        { val: 85, label: i18n("85%") },
                        { val: 90, label: i18n("90%") }
                    ]
                    currentIndex: {
                        const idx = model.findIndex(item => item.val === kcm.chargeLimit)
                        return idx >= 0 ? idx : 0
                    }
                    onActivated: index => {
                        kcm.setChargeLimit(model[index].val)
                    }
                }
            }
        }

        // Tab 1: Audio Redirect (A2DP)
        ColumnLayout {
            id: a2dpPage
            spacing: 0

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                type: Kirigami.MessageType.Error
                text: kcm.a2dpError
                visible: kcm.a2dpError.length > 0
            }

            FormCard.FormHeader {
                title: i18n("Bluetooth Audio Redirect (A2DP)")
            }

            FormCard.FormCard {
                FormCard.FormSwitchDelegate {
                    text: i18n("Audio Redirect (A2DP)")
                    description: kcm.a2dpBusy
                        ? i18n("Applying Bluetooth roles…")
                        : (kcm.a2dpOn
                            ? i18n("A2DP Source-only active so desktop PCs accept audio")
                            : i18n("Normal dual-role PC Bluetooth mode"))
                    enabled: !kcm.a2dpBusy
                    checked: kcm.a2dpOn
                    onToggled: {
                        const mac = targetCombo.currentValue ? targetCombo.currentValue : ""
                        kcm.setA2dp(checked, mac, autoConnectSwitch.checked)
                    }
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormComboBoxDelegate {
                    id: targetCombo
                    text: i18n("Target PC")
                    textRole: "label"
                    valueRole: "mac"
                    model: kcm.a2dpTargets
                    enabled: !kcm.a2dpBusy
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormSwitchDelegate {
                    id: autoConnectSwitch
                    text: i18n("Auto-connect & Route Audio")
                    description: i18n("Connect to the selected PC and set it as default output")
                    checked: true
                    enabled: !kcm.a2dpBusy
                }

                FormCard.FormDelegateSeparator {
                    visible: kcm.a2dpOn
                }

                FormCard.FormButtonDelegate {
                    text: i18n("Reconnect & Route Audio")
                    icon.name: "view-refresh"
                    visible: kcm.a2dpOn
                    enabled: !kcm.a2dpBusy && Boolean(targetCombo.currentValue)
                    onClicked: kcm.reconnectA2dp(targetCombo.currentValue)
                }
            }

            FormCard.FormHeader {
                title: i18n("Audio Output")
            }

            FormCard.FormCard {
                FormCard.FormTextDelegate {
                    text: i18n("Active Output")
                    description: kcm.activeSink
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormButtonDelegate {
                    text: i18n("Refresh Devices & Output")
                    icon.name: "view-refresh"
                    enabled: !kcm.a2dpBusy
                    onClicked: kcm.refreshAudio()
                }
            }
        }

        // Tab 2: Auracast
        ColumnLayout {
            id: auracastPage
            spacing: 0

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                type: Kirigami.MessageType.Error
                text: kcm.auracastError
                visible: kcm.auracastError.length > 0
            }

            FormCard.FormHeader {
                title: i18n("LE Audio Auracast Broadcast")
            }

            FormCard.FormCard {
                FormCard.FormSwitchDelegate {
                    text: i18n("Auracast Broadcast")
                    description: kcm.auracastBusy
                        ? i18n("Restarting WirePlumber…")
                        : (kcm.auracastOn
                            ? i18n("Broadcast sink active; play audio to transmit")
                            : i18n("Off — no broadcast sink or BLE advertisement active"))
                    enabled: !kcm.auracastBusy
                    checked: kcm.auracastOn
                    onToggled: {
                        const preset = qualityCombo.currentValue ? qualityCombo.currentValue : "48_2_1"
                        kcm.setAuracast(checked, nameField.text, preset, codeField.text)
                    }
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormTextFieldDelegate {
                    id: nameField
                    label: i18n("Broadcast Name")
                    text: "U880 Auracast"
                    enabled: !kcm.auracastOn && !kcm.auracastBusy
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormComboBoxDelegate {
                    id: qualityCombo
                    text: i18n("Audio Quality")
                    textRole: "label"
                    valueRole: "val"
                    model: [
                        { val: "48_2_1", label: i18n("48 kHz Stereo LC3 (High Quality)") },
                        { val: "24_2_1", label: i18n("24 kHz Stereo LC3 (Standard)") },
                        { val: "16_2_1", label: i18n("16 kHz Stereo LC3 (Voice)") }
                    ]
                    currentIndex: 0
                    enabled: !kcm.auracastOn && !kcm.auracastBusy
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormPasswordFieldDelegate {
                    id: codeField
                    label: i18n("Passphrase (Optional)")
                    placeholderText: i18n("Leave blank for open broadcast")
                    enabled: !kcm.auracastOn && !kcm.auracastBusy
                }
            }

            FormCard.FormHeader {
                title: i18n("Audio Output")
            }

            FormCard.FormCard {
                FormCard.FormTextDelegate {
                    text: i18n("Active Output")
                    description: kcm.activeSink
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormButtonDelegate {
                    text: i18n("Refresh Output")
                    icon.name: "view-refresh"
                    enabled: !kcm.auracastBusy
                    onClicked: kcm.refreshAudio()
                }
            }
        }
    }
}
