// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.plasma.components as PlasmaComponents
import org.kde.plasma.extras as PlasmaExtras
import org.kde.plasma.plasma5support as Plasma5Support
import org.kde.plasma.plasmoid

PlasmoidItem {
    id: root

    property var shares: []
    property bool loading: false

    // Everything mounted here, then one line for each share
    readonly property string scanCommand: "cat /proc/self/mountinfo; echo ===; "
        + "for file in /etc/plasmaqol/shares.d/*.json; do [ -r \"$file\" ] && tr -d '\\n' < \"$file\" && echo; done"

    switchWidth: Kirigami.Units.gridUnit * 12
    switchHeight: Kirigami.Units.gridUnit * 10
    toolTipMainText: i18n("PlasmaQoL Network Shares")
    toolTipSubText: i18np("1 managed share", "%1 managed shares", shares.length)

    function refreshShares() {
        loading = true;
        execSource.connectSource(scanCommand);
    }

    function readScan(output) {
        const [mounts, files = ""] = output.split("\n===\n");
        const mounted = new Set();
        for (const line of mounts.split("\n")) {
            const fields = line.split(" ");
            // A share that connects on first use has an autofs entry until then.
            if (fields.length > 4 && fields[fields.indexOf("-") + 1] !== "autofs") {
                mounted.add(fields[4].replace(/\\(\d{3})/g, (match, code) => String.fromCharCode(parseInt(code, 8))));
            }
        }
        const found = [];
        for (const line of files.split("\n")) {
            try {
                const share = JSON.parse(line);
                found.push({
                    name: share.displayName || share.shareName,
                    mountPoint: share.mountPoint,
                    mounted: mounted.has(share.mountPoint)
                });
            } catch (error) {
                continue; // Not a share
            }
        }
        shares = found.sort((a, b) => a.name.localeCompare(b.name));
        loading = false;
    }

    Component.onCompleted: refreshShares()
    onExpandedChanged: expanded => {
        if (expanded) {
            refreshShares();
        }
    }

    Plasma5Support.DataSource {
        id: execSource
        engine: "executable"
        onNewData: (source, data) => {
            if (source === root.scanCommand) {
                root.readScan(data["stdout"] ?? "");
            }
            disconnectSource(source);
        }
    }

    fullRepresentation: ColumnLayout {
        Layout.preferredWidth: Kirigami.Units.gridUnit * 18
        Layout.preferredHeight: Kirigami.Units.gridUnit * 16
        spacing: Kirigami.Units.smallSpacing

        PlasmaExtras.PlasmoidHeading {
            Layout.fillWidth: true
            RowLayout {
                anchors.fill: parent
                PlasmaExtras.Heading {
                    level: 3
                    text: i18n("Network Shares")
                    Layout.fillWidth: true
                }
                PlasmaComponents.ToolButton {
                    icon.name: "view-refresh"
                    Accessible.name: i18n("Refresh")
                    onClicked: root.refreshShares()
                }
            }
        }

        ListView {
            id: list
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: root.shares
            spacing: Kirigami.Units.smallSpacing

            delegate: PlasmaComponents.ItemDelegate {
                required property var modelData
                width: list.width
                text: modelData.name
                icon.name: modelData.mounted ? "folder-remote" : "network-server-symbolic"
                onClicked: Qt.openUrlExternally("file://" + modelData.mountPoint.split("/").map(encodeURIComponent).join("/"))
            }

            PlasmaExtras.PlaceholderMessage {
                anchors.centerIn: parent
                width: parent.width - Kirigami.Units.largeSpacing * 2
                visible: root.shares.length === 0 && !root.loading
                text: i18n("No managed shares yet")
                iconName: "network-server-symbolic"
            }
        }

        PlasmaComponents.Button {
            Layout.fillWidth: true
            text: i18n("Open PlasmaQoL Shares")
            icon.name: "configure"
            onClicked: execSource.connectSource("plasmaqol --section shares")
        }
    }
}
