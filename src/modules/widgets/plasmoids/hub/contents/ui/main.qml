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

    // The pages of the program, in the order of its sidebar
    readonly property var pages: [
        { id: "shares", label: i18n("Network Shares"), icon: "network-server-symbolic" },
        { id: "desktop-grid", label: i18n("Desktop Overview"), icon: "view-grid-symbolic" },
        { id: "activities", label: i18n("Activities"), icon: "preferences-desktop-activities" },
        { id: "alt-tab", label: i18n("Alt+Tab"), icon: "preferences-system-tabbox" },
        { id: "quick-tiling", label: i18n("Quick Tiling & Snap Zones"), icon: "view-split-left-right" },
        { id: "easy-resize", label: i18n("Easy Window Resize"), icon: "transform-scale" },
        { id: "start-menu", label: i18n("Start Menu"), icon: "view-list-details-symbolic" },
        { id: "shortcuts", label: i18n("Shortcuts"), icon: "input-keyboard-symbolic" },
        { id: "title-bars", label: i18n("Title Bars"), icon: "window-symbolic" },
        { id: "terminal-keys", label: i18n("Terminal & Keys"), icon: "utilities-terminal-symbolic" },
        { id: "widgets", label: i18n("Widgets"), icon: "plasma-symbolic" },
        { id: "remote-desktop", label: i18n("Remote Desktop"), icon: "krfb-symbolic" }
    ]

    switchWidth: Kirigami.Units.gridUnit * 11
    switchHeight: Kirigami.Units.gridUnit * 10
    toolTipMainText: i18n("PlasmaQoL Quick Launcher")
    toolTipSubText: i18n("Jump straight to any PlasmaQoL module")

    Plasma5Support.DataSource {
        id: execSource
        engine: "executable"
        onNewData: source => disconnectSource(source)
    }

    fullRepresentation: ColumnLayout {
        Layout.preferredWidth: Kirigami.Units.gridUnit * 16
        Layout.preferredHeight: implicitHeight
        spacing: 0

        PlasmaExtras.PlasmoidHeading {
            Layout.fillWidth: true
            PlasmaExtras.Heading {
                level: 3
                text: i18n("PlasmaQoL Suite")
            }
        }

        Repeater {
            model: root.pages
            delegate: PlasmaComponents.ItemDelegate {
                required property var modelData
                Layout.fillWidth: true
                text: modelData.label
                icon.name: modelData.icon
                onClicked: execSource.connectSource("plasmaqol --section " + modelData.id)
            }
        }

        Item { Layout.fillHeight: true }
    }
}
