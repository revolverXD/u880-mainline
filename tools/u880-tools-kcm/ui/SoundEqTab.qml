// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard

// Tab 4: Sound EQ (Lightweight PipeWire DSP)
ColumnLayout {
    required property var kcm
    id: soundPage
    spacing: 0

    property var draftCfg: ({})
    property bool syncingFromKcm: false

    function cloneCfg(src) {
        try {
            return JSON.parse(JSON.stringify(src || {}))
        } catch (e) {
            return {}
        }
    }

    function ensureDraft() {
        if (!draftCfg || !draftCfg.eq) {
            draftCfg = cloneCfg(kcm.dspConfig)
        }
        if (!draftCfg.eq) {
            draftCfg.eq = [
                {type: "highpass", freq: 120, gain: 0, q: 0.71},
                {type: "bell", freq: 64, gain: 0, q: 1.0},
                {type: "bell", freq: 125, gain: 0, q: 1.0},
                {type: "bell", freq: 250, gain: 0, q: 1.0},
                {type: "bell", freq: 500, gain: 0, q: 1.0},
                {type: "bell", freq: 1000, gain: 0, q: 1.0},
                {type: "bell", freq: 2000, gain: 0, q: 1.0},
                {type: "bell", freq: 4000, gain: 0, q: 1.0},
                {type: "bell", freq: 8000, gain: 0, q: 1.0},
                {type: "hishelf", freq: 16000, gain: 0, q: 0.71}
            ]
        }
        while (draftCfg.eq.length < 10) {
            draftCfg.eq.push({type: "off", freq: 1000, gain: 0, q: 0.71})
        }
        if (!draftCfg.bass) draftCfg.bass = {enable: false, amount: 0, harmonics: 5, scope: 160, floor: 90}
        if (!draftCfg.stereo) draftCfg.stereo = {enable: false, width: 0}
        if (!draftCfg.compressor) draftCfg.compressor = {enable: false, threshold: -18, ratio: 2.5, knee: 6, attack: 12, release: 80, makeup: 0}
        if (!draftCfg.limiter) draftCfg.limiter = {enable: true, threshold: -1, release: 5}
        if (draftCfg.output_gain === undefined) draftCfg.output_gain = 0
        if (draftCfg.input_gain === undefined) draftCfg.input_gain = 0
        if (draftCfg.eq_enable === undefined) draftCfg.eq_enable = false
    }

    function syncFromKcm() {
        syncingFromKcm = true
        draftCfg = cloneCfg(kcm.dspConfig)
        ensureDraft()
        syncingFromKcm = false
    }

    function scheduleApply() {
        if (syncingFromKcm) return
        applyTimer.restart()
    }

    function eqBand(idx) {
        ensureDraft()
        return draftCfg.eq[idx] || {type: "off", freq: 1000, gain: 0, q: 0.71}
    }

    function setEqField(idx, field, val) {
        ensureDraft()
        const next = cloneCfg(draftCfg)
        next.eq[idx][field] = val
        draftCfg = next
        scheduleApply()
    }

    function setSectionField(section, field, val) {
        ensureDraft()
        const next = cloneCfg(draftCfg)
        next[section][field] = val
        draftCfg = next
        scheduleApply()
    }

    function setTopField(field, val) {
        ensureDraft()
        const next = cloneCfg(draftCfg)
        next[field] = val
        draftCfg = next
        scheduleApply()
    }

    Component.onCompleted: syncFromKcm()

    Connections {
        target: kcm
        function onDspChanged() {
            if (!applyTimer.running) {
                soundPage.syncFromKcm()
            }
        }
    }

    Timer {
        id: applyTimer
        interval: 90
        repeat: false
        onTriggered: kcm.applyDspConfig(soundPage.draftCfg)
    }

    Kirigami.InlineMessage {
        Layout.fillWidth: true
        Layout.margins: Kirigami.Units.largeSpacing
        type: Kirigami.MessageType.Error
        text: kcm.dspError
        visible: kcm.dspError.length > 0
    }

    FormCard.FormHeader {
        title: i18n("Sound Mode & Presets")
    }

    FormCard.FormCard {
        FormCard.FormComboBoxDelegate {
            id: presetCombo
            text: i18n("Active Preset")
            description: kcm.dspActivePreset === "Off"
                ? i18n("Bypassed (0% DSP CPU) — auto-follows active output sink")
                : i18n("Running in-process inside PipeWire on the active output sink")
            model: {
                const list = kcm.dspPresets ? kcm.dspPresets.slice() : ["Off"]
                if (kcm.dspActivePreset === "Custom" && list.indexOf("Custom") === -1) {
                    list.push("Custom")
                }
                return list
            }
            currentIndex: {
                const idx = model.indexOf(kcm.dspActivePreset)
                return idx >= 0 ? idx : 0
            }
            enabled: !kcm.dspBusy
            onActivated: function(idx) {
                const chosen = model[idx]
                if (chosen && chosen !== "Custom") {
                    kcm.setDspPreset(chosen)
                }
            }
        }

        FormCard.FormDelegateSeparator {}

        FormCard.FormTextDelegate {
            text: i18n("Presets Folder")
            description: kcm.dspPresetsDir + "\n" + i18n("Saved presets are written here as <Name>.json. Drop new U880 or EasyEffects .json files here, then tap Refresh.")
        }

        FormCard.FormDelegateSeparator {}

        FormCard.AbstractFormDelegate {
            background: null
            contentItem: RowLayout {
                spacing: Kirigami.Units.smallSpacing

                QQC2.Button {
                    text: i18n("Open Folder")
                    icon.name: "document-open-folder"
                    onClicked: kcm.openDspPresetsDir()
                }

                QQC2.Button {
                    text: i18n("Refresh Presets")
                    icon.name: "view-refresh"
                    enabled: !kcm.dspBusy
                    onClicked: kcm.refreshDsp()
                }

                Item { Layout.fillWidth: true }
            }
        }

        FormCard.FormDelegateSeparator {}

        FormCard.FormTextFieldDelegate {
            id: savePresetField
            label: i18n("Save Current Settings As Preset")
            placeholderText: i18n("e.g. Headphones Warm")
            enabled: !kcm.dspBusy
        }

        FormCard.FormDelegateSeparator {}

        FormCard.AbstractFormDelegate {
            background: null
            contentItem: RowLayout {
                spacing: Kirigami.Units.smallSpacing

                QQC2.Button {
                    text: i18n("Save Preset")
                    icon.name: "document-save"
                    enabled: !kcm.dspBusy && savePresetField.text.trim().length > 0
                    onClicked: {
                        soundPage.ensureDraft()
                        kcm.saveDspPreset(savePresetField.text.trim(), soundPage.draftCfg)
                        savePresetField.text = ""
                    }
                }

                QQC2.Button {
                    text: i18n("Delete Active")
                    icon.name: "edit-delete"
                    enabled: !kcm.dspBusy && kcm.dspActivePreset !== "Off" && kcm.dspActivePreset !== "Custom"
                    onClicked: kcm.deleteDspPreset(kcm.dspActivePreset)
                }

                Item { Layout.fillWidth: true }

                QQC2.Button {
                    text: i18n("Bypass (Off)")
                    icon.name: "audio-volume-muted"
                    enabled: !kcm.dspBusy && kcm.dspActivePreset !== "Off"
                    onClicked: kcm.setDspPreset("Off")
                }
            }
        }
    }

    FormCard.FormHeader {
        title: i18n("10-Band Parametric Equalizer")
    }

    FormCard.FormCard {
        FormCard.FormSwitchDelegate {
            text: i18n("Enable Equalizer")
            checked: !!(soundPage.draftCfg && soundPage.draftCfg.eq_enable)
            onToggled: soundPage.setTopField("eq_enable", checked)
        }

        Repeater {
            model: 10
            delegate: ColumnLayout {
                required property int index
                readonly property var band: soundPage.eqBand(index)
                readonly property var typeNames: ["Off", "Hi-Pass", "Bell", "Lo-Shelf", "Hi-Shelf", "Lo-Pass"]
                readonly property var typeKeys: ["off", "highpass", "bell", "loshelf", "hishelf", "lowpass"]
                readonly property bool hasGain: band.type === "bell" || band.type === "loshelf" || band.type === "hishelf"

                Layout.fillWidth: true
                spacing: 0
                visible: !!(soundPage.draftCfg && soundPage.draftCfg.eq_enable)

                FormCard.FormDelegateSeparator {}

                FormCard.AbstractFormDelegate {
                    background: null
                    contentItem: ColumnLayout {
                        spacing: Kirigami.Units.smallSpacing

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Kirigami.Units.smallSpacing

                            QQC2.Label {
                                text: i18n("Band %1", index + 1)
                                font.bold: true
                            }

                            QQC2.ComboBox {
                                model: typeNames
                                currentIndex: Math.max(0, typeKeys.indexOf(band.type))
                                onActivated: function(i) {
                                    soundPage.setEqField(index, "type", typeKeys[i])
                                }
                            }

                            Item { Layout.fillWidth: true }

                            QQC2.Label {
                                text: band.type === "off"
                                    ? i18n("Off")
                                    : (Math.round(band.freq) + " Hz" + (hasGain ? (" · " + (band.gain >= 0 ? "+" : "") + Number(band.gain).toFixed(1) + " dB") : "") + " · Q " + Number(band.q).toFixed(2))
                                opacity: 0.8
                                font.pointSize: Kirigami.Theme.smallFont.pointSize
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            visible: band.type !== "off"
                            spacing: Kirigami.Units.smallSpacing

                            QQC2.Label {
                                text: i18n("Freq")
                                Layout.preferredWidth: Kirigami.Units.gridUnit * 2.5
                            }
                            QQC2.Slider {
                                Layout.fillWidth: true
                                from: Math.log(40)
                                to: Math.log(16000)
                                value: Math.log(Math.max(40, Math.min(16000, band.freq)))
                                onMoved: soundPage.setEqField(index, "freq", Math.round(Math.exp(value)))
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            visible: hasGain
                            spacing: Kirigami.Units.smallSpacing

                            QQC2.Label {
                                text: i18n("Gain")
                                Layout.preferredWidth: Kirigami.Units.gridUnit * 2.5
                            }
                            QQC2.Slider {
                                Layout.fillWidth: true
                                from: -12.0
                                to: 12.0
                                stepSize: 0.5
                                value: band.gain
                                onMoved: soundPage.setEqField(index, "gain", Math.round(value * 2) / 2)
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            visible: band.type !== "off"
                            spacing: Kirigami.Units.smallSpacing

                            QQC2.Label {
                                text: i18n("Q")
                                Layout.preferredWidth: Kirigami.Units.gridUnit * 2.5
                            }
                            QQC2.Slider {
                                Layout.fillWidth: true
                                from: 0.3
                                to: 5.0
                                stepSize: 0.05
                                value: band.q
                                onMoved: soundPage.setEqField(index, "q", Math.round(value * 20) / 20)
                            }
                        }
                    }
                }
            }
        }
    }

    FormCard.FormHeader {
        title: i18n("Bass Enhancer & Stereo Width")
    }

    FormCard.FormCard {
        FormCard.FormSwitchDelegate {
            text: i18n("Bass Enhancer")
            description: i18n("Psychoacoustic harmonic bass synthesis for small speakers & headphones")
            checked: !!(soundPage.draftCfg && soundPage.draftCfg.bass && soundPage.draftCfg.bass.enable)
            onToggled: soundPage.setSectionField("bass", "enable", checked)
        }

        FormCard.AbstractFormDelegate {
            background: null
            visible: !!(soundPage.draftCfg && soundPage.draftCfg.bass && soundPage.draftCfg.bass.enable)
            contentItem: ColumnLayout {
                spacing: Kirigami.Units.smallSpacing
                RowLayout {
                    Layout.fillWidth: true
                    QQC2.Label { text: i18n("Amount (%1 dB)", Number(soundPage.draftCfg.bass.amount).toFixed(1)); Layout.preferredWidth: Kirigami.Units.gridUnit * 8 }
                    QQC2.Slider {
                        Layout.fillWidth: true
                        from: 0.0; to: 10.0; stepSize: 0.5
                        value: soundPage.draftCfg.bass.amount
                        onMoved: soundPage.setSectionField("bass", "amount", Math.round(value * 2) / 2)
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    QQC2.Label { text: i18n("Harmonics (%1)", Number(soundPage.draftCfg.bass.harmonics).toFixed(1)); Layout.preferredWidth: Kirigami.Units.gridUnit * 8 }
                    QQC2.Slider {
                        Layout.fillWidth: true
                        from: 0.0; to: 10.0; stepSize: 0.5
                        value: soundPage.draftCfg.bass.harmonics
                        onMoved: soundPage.setSectionField("bass", "harmonics", Math.round(value * 2) / 2)
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    QQC2.Label { text: i18n("Scope (%1 Hz)", Math.round(soundPage.draftCfg.bass.scope)); Layout.preferredWidth: Kirigami.Units.gridUnit * 8 }
                    QQC2.Slider {
                        Layout.fillWidth: true
                        from: 60; to: 260; stepSize: 5
                        value: soundPage.draftCfg.bass.scope
                        onMoved: soundPage.setSectionField("bass", "scope", Math.round(value))
                    }
                }
            }
        }

        FormCard.FormDelegateSeparator {}

        FormCard.FormSwitchDelegate {
            text: i18n("Stereo Widener")
            description: i18n("Mid/Side stereo stage expansion")
            checked: !!(soundPage.draftCfg && soundPage.draftCfg.stereo && soundPage.draftCfg.stereo.enable)
            onToggled: soundPage.setSectionField("stereo", "enable", checked)
        }

        FormCard.AbstractFormDelegate {
            background: null
            visible: !!(soundPage.draftCfg && soundPage.draftCfg.stereo && soundPage.draftCfg.stereo.enable)
            contentItem: RowLayout {
                Layout.fillWidth: true
                QQC2.Label {
                    text: i18n("Width (%1%)", Math.round(soundPage.draftCfg.stereo.width * 100))
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 8
                }
                QQC2.Slider {
                    Layout.fillWidth: true
                    from: -1.0; to: 1.0; stepSize: 0.05
                    value: soundPage.draftCfg.stereo.width
                    onMoved: soundPage.setSectionField("stereo", "width", Math.round(value * 20) / 20)
                }
            }
        }
    }

    FormCard.FormHeader {
        title: i18n("Dynamics (Compressor & Limiter)")
    }

    FormCard.FormCard {
        FormCard.FormSwitchDelegate {
            text: i18n("Dynamic Compressor")
            description: i18n("Evens out quiet dialogue / footsteps and loud peaks")
            checked: !!(soundPage.draftCfg && soundPage.draftCfg.compressor && soundPage.draftCfg.compressor.enable)
            onToggled: soundPage.setSectionField("compressor", "enable", checked)
        }

        FormCard.AbstractFormDelegate {
            background: null
            visible: !!(soundPage.draftCfg && soundPage.draftCfg.compressor && soundPage.draftCfg.compressor.enable)
            contentItem: ColumnLayout {
                spacing: Kirigami.Units.smallSpacing
                RowLayout {
                    Layout.fillWidth: true
                    QQC2.Label { text: i18n("Threshold (%1 dB)", Number(soundPage.draftCfg.compressor.threshold).toFixed(0)); Layout.preferredWidth: Kirigami.Units.gridUnit * 8 }
                    QQC2.Slider {
                        Layout.fillWidth: true
                        from: -40; to: 0; stepSize: 1
                        value: soundPage.draftCfg.compressor.threshold
                        onMoved: soundPage.setSectionField("compressor", "threshold", Math.round(value))
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    QQC2.Label { text: i18n("Ratio (%1:1)", Number(soundPage.draftCfg.compressor.ratio).toFixed(1)); Layout.preferredWidth: Kirigami.Units.gridUnit * 8 }
                    QQC2.Slider {
                        Layout.fillWidth: true
                        from: 1.0; to: 10.0; stepSize: 0.5
                        value: soundPage.draftCfg.compressor.ratio
                        onMoved: soundPage.setSectionField("compressor", "ratio", Math.round(value * 2) / 2)
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    QQC2.Label { text: i18n("Makeup (%1 dB)", Number(soundPage.draftCfg.compressor.makeup).toFixed(1)); Layout.preferredWidth: Kirigami.Units.gridUnit * 8 }
                    QQC2.Slider {
                        Layout.fillWidth: true
                        from: -6.0; to: 12.0; stepSize: 0.5
                        value: soundPage.draftCfg.compressor.makeup
                        onMoved: soundPage.setSectionField("compressor", "makeup", Math.round(value * 2) / 2)
                    }
                }
            }
        }

        FormCard.FormDelegateSeparator {}

        FormCard.FormSwitchDelegate {
            text: i18n("Peak Limiter")
            description: i18n("Prevents distortion and clipping on boosted presets")
            checked: !!(soundPage.draftCfg && soundPage.draftCfg.limiter && soundPage.draftCfg.limiter.enable)
            onToggled: soundPage.setSectionField("limiter", "enable", checked)
        }

        FormCard.AbstractFormDelegate {
            background: null
            visible: !!(soundPage.draftCfg && soundPage.draftCfg.limiter && soundPage.draftCfg.limiter.enable)
            contentItem: RowLayout {
                Layout.fillWidth: true
                QQC2.Label { text: i18n("Ceiling (%1 dB)", Number(soundPage.draftCfg.limiter.threshold).toFixed(1)); Layout.preferredWidth: Kirigami.Units.gridUnit * 8 }
                QQC2.Slider {
                    Layout.fillWidth: true
                    from: -6.0; to: 0.0; stepSize: 0.5
                    value: soundPage.draftCfg.limiter.threshold
                    onMoved: soundPage.setSectionField("limiter", "threshold", Math.round(value * 2) / 2)
                }
            }
        }

        FormCard.FormDelegateSeparator {}

        FormCard.AbstractFormDelegate {
            background: null
            contentItem: RowLayout {
                Layout.fillWidth: true
                QQC2.Label {
                    text: i18n("Output Gain (%1 dB)", Number(soundPage.draftCfg ? soundPage.draftCfg.output_gain : 0).toFixed(1))
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 8
                }
                QQC2.Slider {
                    Layout.fillWidth: true
                    from: -12.0; to: 12.0; stepSize: 0.5
                    value: soundPage.draftCfg ? soundPage.draftCfg.output_gain : 0
                    onMoved: soundPage.setTopField("output_gain", Math.round(value * 2) / 2)
                }
            }
        }
    }
}
