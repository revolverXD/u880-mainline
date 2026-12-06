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
        QQC2.TabButton {
            text: i18n("Hexagon NPU")
            icon.name: "cpu"
        }

        onCurrentIndexChanged: {
            if (currentIndex === 0) {
                kcm.refreshBattery()
                kcm.refreshSysmon()
            } else if (currentIndex === 1 || currentIndex === 2) {
                kcm.refreshAudio()
            } else {
                kcm.refreshNpu()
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

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                type: Kirigami.MessageType.Error
                text: kcm.sysmonError
                visible: kcm.sysmonError.length > 0
            }

            FormCard.FormHeader {
                title: i18n("Live System Monitor")
            }

            FormCard.FormCard {
                FormCard.FormSwitchDelegate {
                    text: i18n("Persistent Usage Notification")
                    description: kcm.sysmonNotifyBusy
                        ? i18n("Updating u880-sysmon-notify.service…")
                        : i18n("Show live CPU, GPU, and RAM bars in the notification drawer (pauses when screen is off)")
                    checked: kcm.sysmonNotifyOn
                    enabled: !kcm.sysmonNotifyBusy
                    onToggled: {
                        const intervalVal = sysmonIntervalCombo.currentValue !== undefined ? sysmonIntervalCombo.currentValue : kcm.sysmonInterval
                        kcm.setSysmonNotify(checked, intervalVal)
                    }
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormComboBoxDelegate {
                    id: sysmonIntervalCombo
                    text: i18n("Update Interval")
                    textRole: "label"
                    valueRole: "val"
                    model: [
                        { val: 1, label: i18n("1 second") },
                        { val: 2, label: i18n("2 seconds (default)") },
                        { val: 5, label: i18n("5 seconds") },
                        { val: 10, label: i18n("10 seconds") }
                    ]
                    currentIndex: {
                        const idx = model.findIndex(item => item.val === kcm.sysmonInterval)
                        return idx >= 0 ? idx : 1
                    }
                    enabled: !kcm.sysmonNotifyBusy
                    onActivated: index => {
                        kcm.setSysmonInterval(model[index].val)
                    }
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormButtonDelegate {
                    text: i18n("Open System Monitor")
                    icon.name: "utilities-system-monitor"
                    onClicked: kcm.openSystemMonitor()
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

        // Tab 3: Hexagon NPU
        ColumnLayout {
            id: npuPage
            spacing: 0

            function collectLlmConfig() {
                const parsedPort = parseInt(portField.text, 10)
                const portVal = (!isNaN(parsedPort) && parsedPort >= 1024 && parsedPort <= 65535)
                    ? parsedPort : 8080
                return {
                    modelsDir: modelsDirField.text,
                    modelPath: modelCombo.currentValue ? modelCombo.currentValue : kcm.llmServerModel,
                    lazyLoad: lazyLoadSwitch.checked,
                    idleSeconds: idleCombo.currentValue !== undefined ? idleCombo.currentValue : kcm.llmIdleSeconds,
                    reasoning: reasoningCombo.currentValue ? reasoningCombo.currentValue : kcm.llmReasoning,
                    ctx: ctxCombo.currentValue ? ctxCombo.currentValue : kcm.llmServerCtx,
                    flashAttn: flashAttnCombo.currentValue ? flashAttnCombo.currentValue : kcm.llmFlashAttn,
                    kvCache: kvCacheCombo.currentValue ? kvCacheCombo.currentValue : kcm.llmKvCache,
                    parallel: parallelCombo.currentValue ? parallelCombo.currentValue : kcm.llmParallel,
                    port: portVal,
                    lanAccess: lanSwitch.checked,
                    webUi: webUiSwitch.checked,
                    jinja: jinjaSwitch.checked,
                    hfToken: hfTokenField.text,
                    extraArgs: extraArgsField.text
                }
            }

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                type: Kirigami.MessageType.Error
                text: kcm.npuError
                visible: kcm.npuError.length > 0
            }

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                type: Kirigami.MessageType.Positive
                text: kcm.npuResultText
                visible: kcm.npuResultText.length > 0
            }

            FormCard.FormHeader {
                title: i18n("Hexagon NPU (HTP0)")
            }

            FormCard.FormCard {
                FormCard.FormTextDelegate {
                    text: i18n("Hardware & Daemon")
                    description: kcm.npuStatusText
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormButtonDelegate {
                    text: i18n("Validate NPU (QNN HTP)")
                    description: kcm.npuActionBusy
                        ? kcm.npuActionLabel
                        : i18n("Verify Hexagon V73 CDSP core and run QNN unit test")
                    icon.name: "dialog-ok-apply"
                    enabled: !kcm.npuActionBusy
                    onClicked: kcm.runNpuCheck()
                }
            }

            FormCard.FormHeader {
                title: i18n("Local AI Server (llama.cpp on HTP0)")
            }

            FormCard.FormCard {
                FormCard.FormSwitchDelegate {
                    text: i18n("Local AI Server")
                    description: kcm.llmServerBusy
                        ? i18n("Updating u880-llm-server.service…")
                        : (kcm.llmServerOn
                            ? i18n("Serving on http://%1:%2", kcm.llmLanAccess ? "0.0.0.0" : "127.0.0.1", kcm.llmServerPort)
                            : ((lazyLoadSwitch.checked || kcm.npuModels.length > 0 || extraArgsField.text.trim().length > 0)
                                ? i18n("Off — start to run local llama.cpp server on NPU")
                                : i18n("No .gguf models found in Models Directory")))
                    enabled: !kcm.llmServerBusy && !kcm.npuActionBusy
                             && (kcm.llmServerOn
                                 || (kcm.npuReady && (lazyLoadSwitch.checked || kcm.npuModels.length > 0 || extraArgsField.text.trim().length > 0)))
                    checked: kcm.llmServerOn
                    onToggled: kcm.setLlmServer(checked, npuPage.collectLlmConfig())
                }

                FormCard.FormDelegateSeparator {
                    visible: kcm.llmServerOn && !kcm.llmServerBusy && kcm.llmWebUi
                }

                FormCard.FormButtonDelegate {
                    text: i18n("Open Web Chat")
                    description: i18n("Launch browser at http://127.0.0.1:%1", kcm.llmServerPort)
                    icon.name: "internet-web-browser"
                    visible: kcm.llmServerOn && !kcm.llmServerBusy && kcm.llmWebUi
                    onClicked: Qt.openUrlExternally("http://127.0.0.1:" + kcm.llmServerPort)
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormButtonDelegate {
                    text: kcm.llmServerOn ? i18n("Apply & Restart Server") : i18n("Save Settings")
                    description: kcm.llmServerOn
                        ? i18n("Write settings to llm-server.env and restart the running server")
                        : i18n("Write settings to ~/.config/u880/llm-server.env")
                    icon.name: kcm.llmServerOn ? "view-refresh" : "document-save"
                    enabled: !kcm.llmServerBusy && !kcm.npuActionBusy
                    onClicked: {
                        const cfg = npuPage.collectLlmConfig()
                        if (kcm.llmServerOn) {
                            kcm.restartLlmServer(cfg)
                        } else {
                            kcm.saveLlmConfig(cfg)
                        }
                    }
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormSwitchDelegate {
                    text: i18n("Start on Boot")
                    description: kcm.llmStartOnBoot
                        ? i18n("u880-llm-server.service enabled for graphical user login")
                        : i18n("Manual start only")
                    checked: kcm.llmStartOnBoot
                    enabled: !kcm.llmServerBusy
                    onToggled: kcm.setLlmStartOnBoot(checked, npuPage.collectLlmConfig())
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormSwitchDelegate {
                    id: lazyLoadSwitch
                    text: i18n("Start Without Loading Model (On-Demand)")
                    description: i18n("Router mode (--models-dir): 0 NPU RAM at startup, loads models on request")
                    checked: kcm.llmLazyLoad
                    enabled: !kcm.llmServerBusy && !kcm.npuActionBusy
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormComboBoxDelegate {
                    id: idleCombo
                    text: i18n("Unload Model When Idle")
                    description: i18n("Put server to sleep / release memory after inactivity (--sleep-idle-seconds)")
                    textRole: "label"
                    valueRole: "val"
                    model: [
                        { val: 0, label: i18n("Off") },
                        { val: 60, label: i18n("1 minute") },
                        { val: 300, label: i18n("5 minutes") },
                        { val: 600, label: i18n("10 minutes") },
                        { val: 1800, label: i18n("30 minutes") }
                    ]
                    currentIndex: {
                        const idx = model.findIndex(item => item.val === kcm.llmIdleSeconds)
                        return idx >= 0 ? idx : 0
                    }
                    enabled: !kcm.llmServerBusy && !kcm.npuActionBusy
                }
            }

            FormCard.FormHeader {
                title: i18n("Model & Storage")
            }

            FormCard.FormCard {
                FormCard.FormTextFieldDelegate {
                    id: modelsDirField
                    label: i18n("Models Directory")
                    placeholderText: "~/models"
                    text: kcm.llmModelsDir
                    enabled: !kcm.llmServerBusy && !kcm.npuActionBusy
                    onEditingFinished: kcm.scanModelsDir(text)
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormComboBoxDelegate {
                    id: modelCombo
                    text: i18n("Model")
                    description: lazyLoadSwitch.checked
                        ? i18n("Ignored in on-demand mode — all models in Models Directory are available")
                        : (kcm.npuModels.length > 0
                            ? i18n("Selected GGUF model preloaded at server start")
                            : i18n("No .gguf files found in %1", kcm.llmModelsDir))
                    textRole: "label"
                    valueRole: "path"
                    model: kcm.npuModels
                    currentIndex: {
                        const idx = model.findIndex(item => item.path === kcm.llmServerModel)
                        return idx >= 0 ? idx : 0
                    }
                    enabled: !kcm.llmServerBusy && !kcm.npuActionBusy && !lazyLoadSwitch.checked && kcm.npuModels.length > 0
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormPasswordFieldDelegate {
                    id: hfTokenField
                    label: i18n("Hugging Face Token (HF_TOKEN)")
                    placeholderText: i18n("Optional — saved locally with 0600 permissions")
                    text: kcm.llmHfToken
                    enabled: !kcm.llmServerBusy && !kcm.npuActionBusy
                }
            }

            FormCard.FormHeader {
                title: i18n("Inference & Server Flags")
            }

            FormCard.FormCard {
                FormCard.FormComboBoxDelegate {
                    id: reasoningCombo
                    text: i18n("Reasoning / Thinking")
                    description: i18n("Controls --reasoning flag (auto detects from model chat template)")
                    textRole: "label"
                    valueRole: "val"
                    model: [
                        { val: "auto", label: i18n("Auto (template default)") },
                        { val: "on", label: i18n("On") },
                        { val: "off", label: i18n("Off") }
                    ]
                    currentIndex: {
                        const idx = model.findIndex(item => item.val === kcm.llmReasoning)
                        return idx >= 0 ? idx : 0
                    }
                    enabled: !kcm.llmServerBusy && !kcm.npuActionBusy
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormComboBoxDelegate {
                    id: ctxCombo
                    text: i18n("Context Length")
                    textRole: "label"
                    valueRole: "val"
                    model: [
                        { val: 2048, label: i18n("2048 tokens") },
                        { val: 4096, label: i18n("4096 tokens") },
                        { val: 8192, label: i18n("8192 tokens") },
                        { val: 16384, label: i18n("16384 tokens") },
                        { val: 32768, label: i18n("32768 tokens") }
                    ]
                    currentIndex: {
                        const idx = model.findIndex(item => item.val === kcm.llmServerCtx)
                        return idx >= 0 ? idx : 1
                    }
                    enabled: !kcm.llmServerBusy && !kcm.npuActionBusy
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormComboBoxDelegate {
                    id: flashAttnCombo
                    text: i18n("Flash Attention (-fa)")
                    textRole: "label"
                    valueRole: "val"
                    model: [
                        { val: "on", label: i18n("On (recommended for HTP0)") },
                        { val: "auto", label: i18n("Auto") },
                        { val: "off", label: i18n("Off") }
                    ]
                    currentIndex: {
                        const idx = model.findIndex(item => item.val === kcm.llmFlashAttn)
                        return idx >= 0 ? idx : 0
                    }
                    enabled: !kcm.llmServerBusy && !kcm.npuActionBusy
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormComboBoxDelegate {
                    id: kvCacheCombo
                    text: i18n("KV Cache Quantization (-ctk / -ctv)")
                    textRole: "label"
                    valueRole: "val"
                    model: [
                        { val: "f16", label: i18n("FP16 (default)") },
                        { val: "q8_0", label: i18n("Q8_0 (smaller KV cache)") },
                        { val: "q4_0", label: i18n("Q4_0 (minimum RAM)") }
                    ]
                    currentIndex: {
                        const idx = model.findIndex(item => item.val === kcm.llmKvCache)
                        return idx >= 0 ? idx : 0
                    }
                    enabled: !kcm.llmServerBusy && !kcm.npuActionBusy
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormComboBoxDelegate {
                    id: parallelCombo
                    text: i18n("Parallel Slots (-np)")
                    textRole: "label"
                    valueRole: "val"
                    model: [
                        { val: 1, label: i18n("1 slot") },
                        { val: 2, label: i18n("2 slots") },
                        { val: 4, label: i18n("4 slots") }
                    ]
                    currentIndex: {
                        const idx = model.findIndex(item => item.val === kcm.llmParallel)
                        return idx >= 0 ? idx : 0
                    }
                    enabled: !kcm.llmServerBusy && !kcm.npuActionBusy
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormTextFieldDelegate {
                    id: portField
                    label: i18n("Port")
                    text: String(kcm.llmServerPort)
                    inputMethodHints: Qt.ImhDigitsOnly
                    enabled: !kcm.llmServerBusy && !kcm.npuActionBusy
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormSwitchDelegate {
                    id: lanSwitch
                    text: i18n("Allow LAN Access (0.0.0.0)")
                    description: i18n("Bind server to all interfaces instead of 127.0.0.1 only")
                    checked: kcm.llmLanAccess
                    enabled: !kcm.llmServerBusy && !kcm.npuActionBusy
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormSwitchDelegate {
                    id: webUiSwitch
                    text: i18n("Web Chat UI")
                    description: i18n("Serve built-in Llama Chat web interface (--webui / --no-webui)")
                    checked: kcm.llmWebUi
                    enabled: !kcm.llmServerBusy && !kcm.npuActionBusy
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormSwitchDelegate {
                    id: jinjaSwitch
                    text: i18n("Jinja Chat Templates")
                    description: i18n("Use Jinja template engine for chat formatting (--jinja / --no-jinja)")
                    checked: kcm.llmJinja
                    enabled: !kcm.llmServerBusy && !kcm.npuActionBusy
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormTextFieldDelegate {
                    id: extraArgsField
                    label: i18n("Extra CLI Flags")
                    placeholderText: i18n("e.g. --metrics --temp 0.7 --reasoning-budget 512")
                    text: kcm.llmExtraArgs
                    enabled: !kcm.llmServerBusy && !kcm.npuActionBusy
                }
            }

            FormCard.FormHeader {
                title: i18n("Benchmark & Diagnostics")
            }

            FormCard.FormCard {
                FormCard.FormButtonDelegate {
                    text: i18n("Run NPU Benchmark (pp128 / tg64)")
                    description: kcm.npuActionBusy
                        ? kcm.npuActionLabel
                        : (kcm.llmServerOn
                            ? i18n("Stop Local AI Server before running a standalone benchmark")
                            : i18n("Measure prompt and generation throughput on HTP0"))
                    icon.name: "chronometer"
                    enabled: !kcm.npuActionBusy && !kcm.llmServerOn && !kcm.llmServerBusy
                             && kcm.npuReady && kcm.npuModels.length > 0
                    onClicked: {
                        const modelPath = modelCombo.currentValue ? modelCombo.currentValue : kcm.llmServerModel
                        kcm.runNpuBench(modelPath)
                    }
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormButtonDelegate {
                    text: i18n("Refresh Status & Models")
                    icon.name: "view-refresh"
                    enabled: !kcm.npuActionBusy && !kcm.llmServerBusy
                    onClicked: kcm.refreshNpu()
                }
            }
        }
    }
}
