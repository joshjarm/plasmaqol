// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.plasma.components as PlasmaComponents
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.extras as PlasmaExtras
import org.kde.plasma.plasma5support as Plasma5Support
import org.kde.plasma.plasmoid

PlasmoidItem {
    id: root

    property string dockEdge: "top"
    property var desktops: []
    readonly property bool isVertical: dockEdge === "left" || dockEdge === "right"
        || Plasmoid.formFactor === PlasmaCore.Types.Vertical

    // busctl belongs to systemd, so its name is the same everywhere. That is not the case for qdbus.
    readonly property string desktopManager: "org.kde.KWin /VirtualDesktopManager org.kde.KWin.VirtualDesktopManager"
    readonly property string edgeCommand: "cat \"${XDG_CONFIG_HOME:-$HOME/.config}/plasmaqol/desktop-bar.json\""
    readonly property string desktopsCommand: "busctl --user --json=short get-property " + desktopManager + " desktops"
    readonly property string runAction: "busctl --user call org.kde.kglobalaccel /component/kwin "
        + "org.kde.kglobalaccel.Component invokeShortcut s "

    switchWidth: Kirigami.Units.gridUnit * 10
    switchHeight: Kirigami.Units.gridUnit * 8
    toolTipMainText: i18n("PlasmaQoL Virtual Desktop Strip")
    toolTipSubText: i18n("Virtual desktops, overview, quick tiling and resize")

    function refreshDesktops() {
        execSource.connectSource(edgeCommand);
        execSource.connectSource(desktopsCommand);
    }

    Component.onCompleted: refreshDesktops()
    onExpandedChanged: expanded => {
        if (expanded) {
            refreshDesktops();
        }
    }

    Plasma5Support.DataSource {
        id: execSource
        engine: "executable"
        onNewData: (source, data) => {
            try {
                if (source === root.edgeCommand) {
                    root.dockEdge = JSON.parse(data["stdout"]).edge ?? "top";
                } else if (source === root.desktopsCommand) {
                    root.desktops = JSON.parse(data["stdout"]).data.map(([position, id, name]) => ({ id, name }));
                }
            } catch (error) {
                // No such file, or KWin is not running
            }
            disconnectSource(source);
        }
    }

    fullRepresentation: ColumnLayout {
        Layout.preferredWidth: root.isVertical ? Kirigami.Units.gridUnit * 12 : Kirigami.Units.gridUnit * 22
        Layout.preferredHeight: root.isVertical ? Kirigami.Units.gridUnit * 18 : Kirigami.Units.gridUnit * 12
        spacing: Kirigami.Units.smallSpacing

        PlasmaExtras.PlasmoidHeading {
            Layout.fillWidth: true
            RowLayout {
                anchors.fill: parent
                PlasmaExtras.Heading {
                    Layout.fillWidth: true
                    level: 3
                    text: i18n("Virtual Desktops (%1)", root.dockEdge)
                }
                PlasmaComponents.ToolButton {
                    icon.name: "view-refresh"
                    Accessible.name: i18n("Refresh")
                    onClicked: root.refreshDesktops()
                }
            }
        }

        GridLayout {
            Layout.fillWidth: true
            columns: root.isVertical ? 1 : Math.max(1, root.desktops.length)
            columnSpacing: 4
            rowSpacing: 4

            Repeater {
                model: root.desktops
                delegate: PlasmaComponents.Button {
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true
                    text: (index + 1) + ". " + modelData.name
                    onClicked: execSource.connectSource(
                        "busctl --user set-property " + root.desktopManager + " current s " + modelData.id)
                }
            }
        }

        PlasmaComponents.Button {
            Layout.fillWidth: true
            text: i18n("Open Overview")
            icon.name: "view-grid-symbolic"
            // The PlasmaQoL overview if it is in use, otherwise Plasma's
            onClicked: execSource.connectSource(
                "case $(busctl --user call org.kde.KWin /Effects org.kde.kwin.Effects isEffectLoaded s plasmaqol-overview) in "
                + "*true) action='PlasmaQoL Overview';; *) action=Overview;; esac; " + root.runAction + "\"$action\"")
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            Repeater {
                model: [
                    { section: "desktop-grid", label: i18n("Customize") },
                    { section: "quick-tiling", label: i18n("Snap Zones") },
                    { section: "easy-resize", label: i18n("Easy Resize") }
                ]
                delegate: PlasmaComponents.Button {
                    required property var modelData
                    Layout.fillWidth: true
                    text: modelData.label
                    onClicked: execSource.connectSource("plasmaqol --section " + modelData.section)
                }
            }
        }

        Item { Layout.fillHeight: true }
    }
}
