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
            kcm.refreshAudio()
            if (currentIndex === 2) kcm.refreshDisplaySensors()
        }
        QQC2.TabButton { text: i18n("Audio Redirect") }
        QQC2.TabButton { text: i18n("Auracast") }
        QQC2.TabButton { text: i18n("Speakers") }
    }

    StackLayout {
        Layout.fillWidth: true
        currentIndex: root.subTab
        readonly property Item activeItem: currentIndex >= 0 && currentIndex < children.length ? children[currentIndex] : null
        implicitHeight: activeItem ? activeItem.implicitHeight : 0

        // Sub-tab 0: Bluetooth Audio Redirect (A2DP Source)
        ColumnLayout {
            spacing: 0

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                type: Kirigami.MessageType.Error
                text: kcm.a2dpError
                visible: kcm.a2dpError.length > 0
            }

            FormCard.FormHeader { title: i18n("Bluetooth Audio Redirect (A2DP Source)") }
            FormCard.FormCard {
                FormCard.FormSwitchDelegate {
                    text: i18n("Send Audio to PC")
                    description: kcm.a2dpBusy
                        ? i18n("Restarting WirePlumber & connecting…")
                        : (kcm.a2dpOn
                            ? i18n("A2DP Source-only mode active (tablet acts as audio source)")
                            : i18n("Normal Bluetooth roles active"))
                    enabled: !kcm.a2dpBusy
                    checked: kcm.a2dpOn
                    onToggled: kcm.setA2dp(checked, targetCombo.currentValue ? targetCombo.currentValue : "", autoConnectSwitch.checked)
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormComboBoxDelegate {
                    id: targetCombo
                    text: i18n("Target PC")
                    textRole: "label"
                    valueRole: "mac"
                    model: kcm.a2dpTargets
                    enabled: !kcm.a2dpBusy
                    onActivated: function(idx) {
                        if (kcm.a2dpTargets && idx >= 0 && idx < kcm.a2dpTargets.length) {
                            kcm.refreshA2dpCodecs(kcm.a2dpTargets[idx].mac)
                        }
                    }
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormComboBoxDelegate {
                    id: codecCombo
                    text: i18n("Bluetooth Codec")
                    description: kcm.a2dpCodecs && kcm.a2dpCodecs.length > 0
                        ? i18n("Opus avoids dropouts when PC also uses BT headphones")
                        : i18n("Connect to the target PC to select an A2DP codec")
                    textRole: "label"
                    valueRole: "profile"
                    model: kcm.a2dpCodecs
                    currentIndex: {
                        if (!kcm.a2dpCodecs) return -1
                        for (let i = 0; i < kcm.a2dpCodecs.length; i++) {
                            if (kcm.a2dpCodecs[i].profile === kcm.a2dpActiveCodec) return i
                        }
                        return -1
                    }
                    enabled: !kcm.a2dpBusy && kcm.a2dpCodecs && kcm.a2dpCodecs.length > 0
                    onActivated: function(idx) {
                        const mac = targetCombo.currentValue
                        if (mac && kcm.a2dpCodecs && idx >= 0 && idx < kcm.a2dpCodecs.length) {
                            kcm.setA2dpCodec(mac, kcm.a2dpCodecs[idx].profile)
                        }
                    }
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormSwitchDelegate {
                    id: autoConnectSwitch
                    text: i18n("Auto-connect & Route Audio")
                    description: i18n("Connect to the selected PC and set it as default output")
                    checked: true
                    enabled: !kcm.a2dpBusy
                }

                FormCard.FormDelegateSeparator { visible: kcm.a2dpOn }

                FormCard.FormButtonDelegate {
                    text: i18n("Reconnect & Route Audio")
                    icon.name: "view-refresh"
                    trailingLogo.visible: false
                    visible: kcm.a2dpOn
                    enabled: !kcm.a2dpBusy && Boolean(targetCombo.currentValue)
                    onClicked: kcm.reconnectA2dp(targetCombo.currentValue)
                }
            }

            FormCard.FormHeader { title: i18n("Audio Output") }
            FormCard.FormCard {
                FormCard.FormTextDelegate { text: i18n("Active Output"); description: kcm.activeSink }
                FormCard.FormDelegateSeparator {}
                FormCard.FormButtonDelegate {
                    text: i18n("Refresh Devices & Output")
                    icon.name: "view-refresh"
                    trailingLogo.visible: false
                    enabled: !kcm.a2dpBusy
                    onClicked: kcm.refreshAudio()
                }
            }
        }

        // Sub-tab 1: LE Audio Auracast Broadcast
        ColumnLayout {
            spacing: 0

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                type: Kirigami.MessageType.Error
                text: kcm.auracastError
                visible: kcm.auracastError.length > 0
            }

            FormCard.FormHeader { title: i18n("LE Audio Auracast Broadcast") }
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
        }

        // Sub-tab 2: Built-in Speakers Auto-Rotation
        ColumnLayout {
            spacing: 0

            FormCard.FormHeader { title: i18n("Built-in Speakers (2× AW88261)") }
            FormCard.FormCard {
                FormCard.FormSwitchDelegate {
                    text: i18n("Speaker Auto-Rotation")
                    description: i18n("Automatically swaps Left/Right channels when rotating the tablet")
                    checked: kcm.speakerRotateOn
                    onToggled: kcm.setSpeakerRotate(checked)
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormTextDelegate {
                    text: i18n("Current Channel Map")
                    description: kcm.speakerMapText
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormButtonDelegate {
                    text: i18n("Refresh Speaker State")
                    icon.name: "view-refresh"
                    trailingLogo.visible: false
                    onClicked: kcm.refreshDisplaySensors()
                }
            }
        }
    }
}
