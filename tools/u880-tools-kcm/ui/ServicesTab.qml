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
            if (currentIndex === 0) kcm.refreshNpu()
            else if (currentIndex === 2) kcm.refreshCompat()
            else kcm.refreshServices()
        }
        QQC2.TabButton { text: i18n("Hexagon NPU") }
        QQC2.TabButton { text: i18n("Droidloom") }
        QQC2.TabButton { text: i18n("Gaming & Compat") }
        QQC2.TabButton { text: i18n("All Services") }
    }

    StackLayout {
        Layout.fillWidth: true
        currentIndex: root.subTab
        readonly property Item activeItem: currentIndex >= 0 && currentIndex < children.length ? children[currentIndex] : null
        implicitHeight: activeItem ? activeItem.implicitHeight : 0

        // Sub-tab 0: Hexagon NPU (llama.cpp)
        NpuSubTab {
            kcm: root.kcm
        }

        // Sub-tab 1: Droidloom Android Runtime + Waydroid Quick Tile Proxy
        ColumnLayout {
            spacing: 0

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                type: Kirigami.MessageType.Error
                text: kcm.servicesError
                visible: kcm.servicesError.length > 0
            }

            FormCard.FormHeader { title: i18n("Droidloom Android Runtime") }
            FormCard.FormCard {
                FormCard.FormSwitchDelegate {
                    text: i18n("Droidloom Session")
                    description: kcm.droidloomBusy
                        ? i18n("Starting / stopping Droidloom…")
                        : (kcm.droidloomOn ? i18n("Running (synced with Waydroid Quick Tile)") : i18n("Stopped"))
                    checked: kcm.droidloomOn
                    enabled: !kcm.droidloomBusy
                    onToggled: kcm.setDroidloom(checked)
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormTextDelegate {
                    text: i18n("Runtime & Proxy Status")
                    description: kcm.droidloomStatusText
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormButtonDelegate {
                    text: i18n("Restart Droidloom")
                    icon.name: "view-refresh"
                    trailingLogo.visible: false
                    enabled: !kcm.droidloomBusy
                    onClicked: kcm.restartDroidloom()
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormButtonDelegate {
                    text: i18n("Refresh Status")
                    icon.name: "view-refresh"
                    trailingLogo.visible: false
                    enabled: !kcm.droidloomBusy
                    onClicked: kcm.refreshServices()
                }
            }

            FormCard.FormHeader { title: i18n("Install & Repo Setup (Arch ARM)") }
            FormCard.FormCard {
                FormCard.FormTextDelegate {
                    text: i18n("Droidloom Repository Instructions")
                    description: kcm.droidloomInstallText
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormButtonDelegate {
                    text: i18n("Copy Install Commands to Clipboard")
                    description: i18n("Copies repo setup + pacman install commands (paste into Konsole)")
                    icon.name: "edit-copy"
                    trailingLogo.visible: false
                    onClicked: kcm.copyDroidloomInstallCmd()
                }
            }
        }

        // Sub-tab 2: Gaming & Compatibility Setup (Steam ARM64, Proton ARM64, FEX, DXVK, VKD3D)
        ColumnLayout {
            spacing: 0

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                type: Kirigami.MessageType.Error
                text: kcm.compatError
                visible: kcm.compatError.length > 0
            }

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                type: Kirigami.MessageType.Positive
                text: kcm.compatResultText
                visible: kcm.compatResultText.length > 0
            }

            FormCard.FormHeader { title: i18n("Steam & ARM64 Proton Layers") }
            FormCard.FormCard {
                FormCard.FormTextDelegate {
                    text: i18n("Steam (Native ARM64)")
                    description: kcm.compatStatus.steam || i18n("Checking…")
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormButtonDelegate {
                    text: i18n("Install / Update Steam (ARM64)")
                    description: kcm.compatBusy
                        ? kcm.compatActionLabel
                        : i18n("Downloads Valve's native Linux ARM64 Steam client into ~/steam-arm/root")
                    icon.name: "download"
                    trailingLogo.visible: false
                    enabled: !kcm.compatBusy
                    onClicked: kcm.runCompatAction("install-steam", i18n("Downloading Valve ARM64 Steam client…"))
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormTextDelegate {
                    text: i18n("Installed ARM64 Proton Layers")
                    description: kcm.compatStatus.protons || i18n("None")
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormButtonDelegate {
                    text: i18n("Download Latest GE-Proton (ARM64)")
                    description: kcm.compatBusy
                        ? kcm.compatActionLabel
                        : i18n("Fetches latest GloriousEggroll/proton-ge-custom aarch64 release into Steam")
                    icon.name: "download"
                    trailingLogo.visible: false
                    enabled: !kcm.compatBusy
                    onClicked: kcm.runCompatAction("download-ge-proton", i18n("Downloading latest GE-Proton (ARM64)…"))
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormButtonDelegate {
                    text: i18n("Download Latest DroidDeck-Proton (ARM64)")
                    description: kcm.compatBusy
                        ? kcm.compatActionLabel
                        : i18n("Fetches latest Droid-Deck/DroidDeck-Proton aarch64 release into Steam")
                    icon.name: "download"
                    trailingLogo.visible: false
                    enabled: !kcm.compatBusy
                    onClicked: kcm.runCompatAction("download-droiddeck-proton", i18n("Downloading latest DroidDeck-Proton (ARM64)…"))
                }
            }

            FormCard.FormHeader { title: i18n("FEX-Emu, DXVK & VKD3D-Proton") }
            FormCard.FormCard {
                FormCard.FormTextDelegate {
                    text: i18n("FEX-Emu")
                    description: kcm.compatStatus.fex || i18n("Checking…")
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormButtonDelegate {
                    text: i18n("Download FEX-Emu / Fetch RootFS")
                    description: kcm.compatBusy
                        ? kcm.compatActionLabel
                        : i18n("Runs FEXRootFSFetcher if installed, or clones FEX-Emu/FEX source")
                    icon.name: "download"
                    trailingLogo.visible: false
                    enabled: !kcm.compatBusy
                    onClicked: kcm.runCompatAction("download-fex", i18n("Fetching FEX-Emu / RootFS…"))
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormTextDelegate {
                    text: i18n("DXVK (D3D8/9/10/11 → Vulkan)")
                    description: kcm.compatStatus.dxvk || i18n("Not downloaded")
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormButtonDelegate {
                    text: i18n("Download Latest DXVK")
                    description: kcm.compatBusy
                        ? kcm.compatActionLabel
                        : i18n("Fetches latest doitsujin/dxvk release to ~/.local/share/u880-compat/dxvk")
                    icon.name: "download"
                    trailingLogo.visible: false
                    enabled: !kcm.compatBusy
                    onClicked: kcm.runCompatAction("download-dxvk", i18n("Downloading latest DXVK…"))
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormTextDelegate {
                    text: i18n("VKD3D-Proton (D3D12 → Vulkan)")
                    description: kcm.compatStatus.vkd3d || i18n("Not downloaded")
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormButtonDelegate {
                    text: i18n("Download Latest VKD3D-Proton")
                    description: kcm.compatBusy
                        ? kcm.compatActionLabel
                        : i18n("Fetches latest HansKristian-Work/vkd3d-proton to ~/.local/share/u880-compat/vkd3d-proton")
                    icon.name: "download"
                    trailingLogo.visible: false
                    enabled: !kcm.compatBusy
                    onClicked: kcm.runCompatAction("download-vkd3d", i18n("Downloading latest VKD3D-Proton…"))
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormButtonDelegate {
                    text: i18n("Refresh Gaming & Compat Status")
                    icon.name: "view-refresh"
                    trailingLogo.visible: false
                    enabled: !kcm.compatBusy
                    onClicked: kcm.refreshCompat()
                }
            }
        }

        // Sub-tab 3: All Managed U880 Services (extensible for future services)
        ColumnLayout {
            spacing: 0

            FormCard.FormHeader { title: i18n("Managed U880 Services") }
            FormCard.FormCard {
                Repeater {
                    model: kcm.managedServices
                    delegate: ColumnLayout {
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        spacing: 0

                        FormCard.FormDelegateSeparator { visible: index > 0 }

                        FormCard.FormSwitchDelegate {
                            text: modelData.title
                            description: modelData.desc + " (" + modelData.unit + ": " + modelData.state + ")"
                            checked: !!modelData.active
                            onToggled: kcm.toggleManagedService(modelData.unit, !!modelData.isUser, checked)
                        }
                    }
                }

                FormCard.FormDelegateSeparator {}

                FormCard.FormButtonDelegate {
                    text: i18n("Refresh Services")
                    icon.name: "view-refresh"
                    trailingLogo.visible: false
                    onClicked: kcm.refreshServices()
                }
            }
        }
    }
}
