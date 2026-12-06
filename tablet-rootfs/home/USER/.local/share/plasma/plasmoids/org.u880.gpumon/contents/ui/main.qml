import QtQuick
import QtQuick.Layouts
import org.kde.plasma.plasmoid
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.components as PlasmaComponents
import org.kde.plasma.plasma5support as P5Support
import org.kde.kirigami as Kirigami

PlasmoidItem {
    id: root

    property int cpuPct: 0
    property int cpuTemp: 0
    property int gpuPct: 0
    property int gpuMhz: 0
    property int gpuTemp: 0
    property bool gpuHot: false
    property int memPct: 0
    property double memUsedGib: 0.0
    property double memTotalGib: 0.0
    property bool hasData: false

    Plasmoid.backgroundHints: PlasmaCore.Types.DefaultBackground | PlasmaCore.Types.ConfigurableBackground
    preferredRepresentation: fullRepresentation

    function barColor(pct, hot) {
        if (hot || pct >= 90) {
            return Kirigami.Theme.negativeTextColor
        }
        if (pct >= 75) {
            return Kirigami.Theme.neutralTextColor
        }
        return Kirigami.Theme.highlightColor
    }

    P5Support.DataSource {
        engine: "executable"
        connectedSources: root.visible ? ["cat /run/u880-sysmon.json"] : []
        interval: 2000
        onNewData: (source, data) => {
            const raw = (data["stdout"] || "").trim()
            if (!raw.length) {
                root.hasData = false
                return
            }
            try {
                const obj = JSON.parse(raw)
                root.cpuPct = Math.max(0, Math.min(100, Number(obj.cpu_pct) || 0))
                root.cpuTemp = Number(obj.cpu_temp) || 0
                root.gpuPct = Math.max(0, Math.min(100, Number(obj.gpu_pct) || 0))
                root.gpuMhz = Number(obj.gpu_mhz) || 0
                root.gpuTemp = Number(obj.gpu_temp) || 0
                root.gpuHot = Boolean(obj.gpu_hot)
                root.memPct = Math.max(0, Math.min(100, Number(obj.mem_pct) || 0))
                root.memUsedGib = Number(obj.mem_used_gib) || 0.0
                root.memTotalGib = Number(obj.mem_total_gib) || 0.0
                root.hasData = true
            } catch (e) {
                root.hasData = false
            }
        }
    }

    P5Support.DataSource {
        id: launcher
        engine: "executable"
        onNewData: (source, data) => disconnectSource(source)
        function openSystemMonitor() {
            connectSource("sh -c 'plasma-systemmonitor >/dev/null 2>&1 &'")
        }
    }

    component MetricRow: RowLayout {
        id: metricRow

        required property string iconName
        required property string title
        required property int pct
        required property string detailText
        property bool isHot: false
        property bool showIcon: true
        property bool showDetail: true

        spacing: Kirigami.Units.smallSpacing
        Layout.fillWidth: true

        Kirigami.Icon {
            source: metricRow.iconName
            Layout.preferredWidth: Kirigami.Units.iconSizes.small
            Layout.preferredHeight: Kirigami.Units.iconSizes.small
            visible: metricRow.showIcon
        }

        PlasmaComponents.Label {
            text: metricRow.title
            font.weight: Font.Medium
            fontSizeMode: Text.Fit
            color: Kirigami.Theme.textColor
            Layout.preferredWidth: Math.round(Kirigami.Units.gridUnit * 2.2)
        }

        Item {
            Layout.fillWidth: true
            Layout.minimumWidth: Kirigami.Units.gridUnit * 2
            implicitHeight: Math.max(6, Math.round(Kirigami.Units.smallSpacing * 1.5))

            Rectangle {
                anchors.fill: parent
                radius: height / 2
                color: Kirigami.Theme.textColor
                opacity: 0.16
            }

            Rectangle {
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: Math.max(pct > 0 ? height : 0, Math.round(parent.width * Math.max(0, Math.min(100, metricRow.pct)) / 100.0))
                radius: height / 2
                color: root.barColor(metricRow.pct, metricRow.isHot)

                Behavior on width {
                    NumberAnimation {
                        duration: Kirigami.Units.shortDuration
                        easing.type: Easing.OutCubic
                    }
                }
            }
        }

        PlasmaComponents.Label {
            text: metricRow.showDetail && metricRow.detailText.length > 0
                ? (metricRow.pct + "% · " + metricRow.detailText)
                : (metricRow.pct + "%")
            color: metricRow.isHot ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.disabledTextColor
            horizontalAlignment: Text.AlignRight
            elide: Text.ElideRight
            Layout.preferredWidth: metricRow.showDetail ? Math.round(Kirigami.Units.gridUnit * 5.8) : Math.round(Kirigami.Units.gridUnit * 2.4)
        }
    }

    fullRepresentation: Item {
        id: card

        Layout.minimumWidth: Kirigami.Units.gridUnit * 6
        Layout.minimumHeight: Kirigami.Units.gridUnit * 4
        Layout.preferredWidth: Kirigami.Units.gridUnit * 14
        Layout.preferredHeight: Kirigami.Units.gridUnit * 5.5

        readonly property bool showIcons: width >= Kirigami.Units.gridUnit * 11
        readonly property bool showDetails: width >= Kirigami.Units.gridUnit * 14

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: launcher.openSystemMonitor()
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: Kirigami.Units.smallSpacing
            spacing: Kirigami.Units.smallSpacing

            PlasmaComponents.Label {
                visible: !root.hasData
                text: "Waiting for u880-gpu-sample…"
                color: Kirigami.Theme.disabledTextColor
                elide: Text.ElideRight
                Layout.fillWidth: true
            }

            MetricRow {
                visible: root.hasData
                iconName: "cpu"
                title: "CPU"
                pct: root.cpuPct
                detailText: root.cpuTemp > 0 ? (root.cpuTemp + "°C") : ""
                showIcon: card.showIcons
                showDetail: card.showDetails
            }

            MetricRow {
                visible: root.hasData
                iconName: "preferences-system-performance"
                title: "GPU"
                pct: root.gpuPct
                detailText: (root.gpuMhz > 0 ? (root.gpuMhz + " MHz") : "") + (root.gpuHot ? " HOT" : "")
                isHot: root.gpuHot
                showIcon: card.showIcons
                showDetail: card.showDetails
            }

            MetricRow {
                visible: root.hasData
                iconName: "memory"
                title: "MEM"
                pct: root.memPct
                detailText: root.memTotalGib > 0
                    ? (root.memUsedGib.toFixed(1) + "/" + root.memTotalGib.toFixed(0) + "G")
                    : ""
                showIcon: card.showIcons
                showDetail: card.showDetails
            }
        }
    }
}
