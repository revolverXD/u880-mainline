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

    property var plugDraft: ({})
    property bool syncingPlug: false

    function syncPlug() {
        syncingPlug = true
        try {
            plugDraft = JSON.parse(JSON.stringify(kcm.plugConfig || {}))
        } catch (e) {
            plugDraft = {}
        }
        if (plugDraft.enabled === undefined) plugDraft.enabled = false
        if (plugDraft.auto_bypass === undefined) plugDraft.auto_bypass = false
        if (plugDraft.caffeine === undefined) plugDraft.caffeine = false
        if (plugDraft.refresh_rate === undefined) plugDraft.refresh_rate = ""
        if (plugDraft.perf_mode === undefined) plugDraft.perf_mode = ""
        if (plugDraft.sound_mode === undefined) plugDraft.sound_mode = ""
        if (plugDraft.on_plug_cmd === undefined) plugDraft.on_plug_cmd = ""
        if (plugDraft.on_unplug_cmd === undefined) plugDraft.on_unplug_cmd = ""
        syncingPlug = false
    }

    function updatePlug(key, val) {
        if (syncingPlug) return
        const next = JSON.parse(JSON.stringify(plugDraft))
        next[key] = val
        plugDraft = next
        kcm.savePlugConfig(plugDraft)
    }

    Component.onCompleted: syncPlug()

    Connections {
        target: kcm
        function onPlugConfigChanged() { root.syncPlug() }
    }

    Timer {
        interval: 2500
        repeat: true
        running: root.visible
        onTriggered: {
            kcm.refreshBattery()
            if (root.subTab === 1) kcm.refreshPerf()
        }
    }

    QQC2.TabBar {
        id: subBar
        Layout.fillWidth: true
        currentIndex: root.subTab
        onCurrentIndexChanged: {
            root.subTab = currentIndex
            if (currentIndex === 0) kcm.refreshBattery()
            else kcm.refreshPerf()
        }
        QQC2.TabButton { text: i18n("Charge & Auto") }
        QQC2.TabButton { text: i18n("Perf & Thermals") }
    }

    StackLayout {
        Layout.fillWidth: true
        currentIndex: root.subTab
        readonly property Item activeItem: currentIndex >= 0 && currentIndex < children.length ? children[currentIndex] : null
        implicitHeight: activeItem ? activeItem.implicitHeight : 0

        // Sub-tab 0: Charge Bypass, Charge Limit & Plug-In Automation
        ColumnLayout {
            spacing: 0

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                type: Kirigami.MessageType.Error
                text: kcm.bypassError || kcm.plugError
                visible: (kcm.bypassError && kcm.bypassError.length > 0) || (kcm.plugError && kcm.plugError.length > 0)
            }

            FormCard.FormHeader { title: i18n("Hardware Charge Bypass") }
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
                FormCard.FormTextDelegate { text: i18n("Battery"); description: kcm.batteryText }
                FormCard.FormDelegateSeparator {}
                FormCard.FormTextDelegate { text: i18n("USB Power"); description: kcm.usbText }
            }

            FormCard.FormHeader { title: i18n("Battery Charge Limit") }
            FormCard.FormCard {
                FormCard.FormComboBoxDelegate {
                    id: limitCombo
                    text: i18n("Stop Charging At")
                    description: i18n("ADSP hardware SoC threshold (100% disables cap)")
                    textRole: "label"
                    valueRole: "val"
                    model: [
                        { val: 100, label: i18n("100% (No Limit)") },
                        { val: 90,  label: i18n("90%") },
                        { val: 85,  label: i18n("85%") },
                        { val: 80,  label: i18n("80% (Recommended)") }
                    ]
                    currentIndex: {
                        for (let i = 0; i < model.length; i++) {
                            if (model[i].val === kcm.chargeLimit) return i
                        }
                        return 0
                    }
                    onActivated: function(idx) { kcm.setChargeLimit(model[idx].val) }
                }
            }

            FormCard.FormHeader { title: i18n("Plug-In Automation (u880-plug-watch)") }
            FormCard.FormCard {
                FormCard.FormSwitchDelegate {
                    text: i18n("Enable Plug-In Automation")
                    description: i18n("Automatically apply settings when plugged in and restore on unplug")
                    checked: !!root.plugDraft.enabled
                    onToggled: root.updatePlug("enabled", checked)
                }

                FormCard.FormDelegateSeparator { visible: !!root.plugDraft.enabled }

                FormCard.FormSwitchDelegate {
                    visible: !!root.plugDraft.enabled
                    text: i18n("Auto Charge Bypass on Plug")
                    description: i18n("Turn Charge Bypass ON when plugged in and OFF when unplugged")
                    checked: !!root.plugDraft.auto_bypass
                    onToggled: root.updatePlug("auto_bypass", checked)
                }

                FormCard.FormDelegateSeparator { visible: !!root.plugDraft.enabled }

                FormCard.FormSwitchDelegate {
                    visible: !!root.plugDraft.enabled
                    text: i18n("Enable Caffeine While Plugged In")
                    description: i18n("Prevent screen blanking and suspend while connected to USB power")
                    checked: !!root.plugDraft.caffeine
                    onToggled: root.updatePlug("caffeine", checked)
                }

                FormCard.FormDelegateSeparator { visible: !!root.plugDraft.enabled }

                FormCard.FormComboBoxDelegate {
                    visible: !!root.plugDraft.enabled
                    text: i18n("Plugged-In Refresh Rate")
                    textRole: "label"
                    valueRole: "val"
                    model: [
                        { val: "",    label: i18n("Unchanged") },
                        { val: "60",  label: i18n("60 Hz") },
                        { val: "90",  label: i18n("90 Hz") },
                        { val: "120", label: i18n("120 Hz") },
                        { val: "144", label: i18n("144 Hz") }
                    ]
                    currentIndex: {
                        for (let i = 0; i < model.length; i++) {
                            if (model[i].val === root.plugDraft.refresh_rate) return i
                        }
                        return 0
                    }
                    onActivated: function(idx) { root.updatePlug("refresh_rate", model[idx].val) }
                }

                FormCard.FormDelegateSeparator { visible: !!root.plugDraft.enabled }

                FormCard.FormComboBoxDelegate {
                    visible: !!root.plugDraft.enabled
                    text: i18n("Plugged-In Performance Mode")
                    textRole: "label"
                    valueRole: "val"
                    model: [
                        { val: "",            label: i18n("Unchanged") },
                        { val: "power-saver", label: i18n("Power Saving") },
                        { val: "balanced",    label: i18n("Balanced") },
                        { val: "performance", label: i18n("Performance") }
                    ]
                    currentIndex: {
                        for (let i = 0; i < model.length; i++) {
                            if (model[i].val === root.plugDraft.perf_mode) return i
                        }
                        return 0
                    }
                    onActivated: function(idx) { root.updatePlug("perf_mode", model[idx].val) }
                }

                FormCard.FormDelegateSeparator { visible: !!root.plugDraft.enabled }

                FormCard.FormComboBoxDelegate {
                    visible: !!root.plugDraft.enabled
                    text: i18n("Plugged-In Sound Mode")
                    model: {
                        const list = [i18n("(Unchanged)")]
                        const presets = kcm.dspPresets || []
                        for (let i = 0; i < presets.length; i++) list.push(presets[i])
                        return list
                    }
                    currentIndex: {
                        if (!root.plugDraft.sound_mode) return 0
                        const idx = model.indexOf(root.plugDraft.sound_mode)
                        return idx >= 0 ? idx : 0
                    }
                    onActivated: function(idx) {
                        root.updatePlug("sound_mode", idx === 0 ? "" : model[idx])
                    }
                }

                FormCard.FormDelegateSeparator { visible: !!root.plugDraft.enabled }

                FormCard.FormTextFieldDelegate {
                    id: plugCmdField
                    visible: !!root.plugDraft.enabled
                    label: i18n("On-Plug Custom Command (Optional)")
                    placeholderText: i18n("e.g. notify-send 'Docked'")
                    text: root.plugDraft.on_plug_cmd || ""
                    onEditingFinished: root.updatePlug("on_plug_cmd", text)
                }

                FormCard.FormDelegateSeparator { visible: !!root.plugDraft.enabled }

                FormCard.FormTextFieldDelegate {
                    id: unplugCmdField
                    visible: !!root.plugDraft.enabled
                    label: i18n("On-Unplug Custom Command (Optional)")
                    placeholderText: i18n("e.g. notify-send 'On Battery'")
                    text: root.plugDraft.on_unplug_cmd || ""
                    onEditingFinished: root.updatePlug("on_unplug_cmd", text)
                }
            }
        }

        // Sub-tab 1: Performance & Thermals
        ColumnLayout {
            spacing: 0

            FormCard.FormHeader { title: i18n("Performance Profile") }
            FormCard.FormCard {
                FormCard.FormComboBoxDelegate {
                    text: i18n("Power Profile")
                    description: i18n("Synced with the Performance Quick Setting")
                    textRole: "label"
                    valueRole: "val"
                    model: [
                        { val: "power-saver", label: i18n("Power Saving (CPU ≤ 1.48 GHz, GPU ≤ 500 MHz)") },
                        { val: "balanced",    label: i18n("Balanced (Everyday use)") },
                        { val: "performance", label: i18n("Performance (Raised CPU/GPU floors)") }
                    ]
                    currentIndex: {
                        for (let i = 0; i < model.length; i++) {
                            if (model[i].val === kcm.perfMode) return i
                        }
                        return 1
                    }
                    onActivated: function(idx) { kcm.setPerfMode(model[idx].val) }
                }
            }

            FormCard.FormHeader { title: i18n("Live Telemetry") }
            FormCard.FormCard {
                FormCard.FormTextDelegate { text: i18n("Temperatures"); description: kcm.thermalText }
                FormCard.FormDelegateSeparator {}
                FormCard.FormTextDelegate { text: i18n("Adreno 735 GPU"); description: kcm.gpuText }
                FormCard.FormDelegateSeparator {}
                FormCard.FormTextDelegate { text: i18n("ZRAM Swap"); description: kcm.zramText }
                FormCard.FormDelegateSeparator {}
                FormCard.FormComboBoxDelegate {
                    text: i18n("ZRAM Size")
                    description: i18n("Compressed RAM swap (restarts u880-zram.service)")
                    model: ["2G", "4G", "6G", "8G", "10G", "12G"]
                    currentIndex: {
                        const idx = model.indexOf(kcm.zramSize)
                        return idx >= 0 ? idx : 2
                    }
                    onActivated: function(idx) { kcm.setZramSize(model[idx]) }
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormButtonDelegate {
                    text: i18n("Refresh Telemetry")
                    icon.name: "view-refresh"
                    trailingLogo.visible: false
                    onClicked: kcm.refreshPerf()
                }
            }
        }
    }
}
