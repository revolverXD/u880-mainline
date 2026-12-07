// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard

ColumnLayout {
    id: npuPage
    required property var kcm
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
            trailingLogo.visible: false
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
            trailingLogo.visible: false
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

        FormCard.FormDelegateSeparator {}

        FormCard.FormTextDelegate {
            text: i18n("Finding Compatible Models on Hugging Face")
            description: i18n(
                "• Standard GGUFs work directly — no special Hexagon/QNN conversion needed (llama.cpp repacks tensors for HTP0 on load).\n" +
                "• Search: \"<model> GGUF\" (filter Library → GGUF) and pick an Instruct/Chat text LLM .gguf (not mmproj-*.gguf, embedding/audio/image GGUFs, .safetensors, .onnx, or .tflite).\n" +
                "• Best quants for HTP0: Q4_0 (safest/fastest), Q4_K_M, Q8_0, IQ4_NL, MXFP4. Also NPU-accelerated: Q4_1, Q5_0/1, Q5_K, Q6_K, Q3_K, Q2_K, IQ2_XXS, F16/BF16.\n" +
                "• Avoid (CPU fallback): IQ4_XS, IQ3_*, IQ2_XS/S, IQ1_*, TQ1_0/TQ2_0 (and mixed/dynamic UD-* quants that use them).\n" +
                "• Size for U880 (11 GiB RAM): 1B–4B Q4 (~0.8–3.5 GiB) fit in a single HTP0 session with no remapping (e.g. Gemma 4 E2B Q4_0, Llama 3.2 3B Q4_0, Qwen3 4B Q4_0); 7B–8B Q4 (~4–5.5 GiB) also run with dynamic mapping.\n" +
                "• Install: drop the .gguf into Models Directory and tap Refresh, or pass -hf user/repo:Q4_0 in Extra CLI Flags (set HF_TOKEN above for gated models)."
            )
        }

        FormCard.FormDelegateSeparator {}

        FormCard.FormLinkDelegate {
            text: i18n("Browse GGUF Models on Hugging Face")
            description: i18n("Open huggingface.co/models filtered to Library: GGUF")
            icon.name: "internet-web-browser"
            url: "https://huggingface.co/models?library=gguf&sort=trending"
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
        title: i18n("Setup & Downloads")
    }

    FormCard.FormCard {
        FormCard.FormButtonDelegate {
            text: i18n("Clone & Compile llama.cpp (HTP)")
            description: kcm.npuActionBusy
                ? kcm.npuActionLabel
                : i18n("Clone/update ggml-org/llama.cpp, build ARM64 + Hexagon binaries into /opt/llama-hexagon")
            icon.name: "run-build"
            trailingLogo.visible: false
            enabled: !kcm.npuActionBusy && !kcm.llmServerBusy
            onClicked: kcm.buildLlamaCpp()
        }

        FormCard.FormDelegateSeparator {}

        FormCard.FormButtonDelegate {
            text: i18n("Download Gemma 4 E2B (Q4_0 GGUF)")
            description: kcm.npuActionBusy
                ? kcm.npuActionLabel
                : i18n("Download gemma-4-E2B_q4_0-it.gguf (~3.1 GiB) into %1", modelsDirField.text)
            icon.name: "download"
            trailingLogo.visible: false
            enabled: !kcm.npuActionBusy
            onClicked: kcm.downloadGemma4(modelsDirField.text)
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
            trailingLogo.visible: false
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
            trailingLogo.visible: false
            enabled: !kcm.npuActionBusy && !kcm.llmServerBusy
            onClicked: kcm.refreshNpu()
        }
    }
}
