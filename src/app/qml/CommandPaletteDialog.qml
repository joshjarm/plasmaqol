// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Controls.Dialog {
    id: root

    property string query: ""
    property var allCommands: []
    property var filteredCommands: []
    property int selectedIndex: 0

    signal navigateRequested(string sectionId)

    modal: true
    padding: 0
    anchors.centerIn: Controls.Overlay.overlay
    width: Math.min(Controls.Overlay.overlay ? Controls.Overlay.overlay.width - 64 : 580, 580)
    height: Math.min(Controls.Overlay.overlay ? Controls.Overlay.overlay.height - 96 : 440, 440)
    header: Item {}
    footer: Item {}

    function openPalette() {
        query = ""
        rebuildCommands()
        filterCommands()
        open()
        searchField.forceActiveFocus()
    }

    function rebuildCommands() {
        var list = [
            { title: i18n("Go to Network Shares"), category: i18n("Navigate"), icon: "network-server-symbolic",
              run: function() { root.navigateRequested("shares") } },
            { title: i18n("Go to Desktop Overview"), category: i18n("Navigate"), icon: "preferences-desktop-virtual",
              run: function() { root.navigateRequested("desktop-grid") } },
            { title: i18n("Go to Activities"), category: i18n("Navigate"), icon: "preferences-desktop-activities",
              run: function() { root.navigateRequested("activities") } },
            { title: i18n("Go to Alt+Tab"), category: i18n("Navigate"), icon: "preferences-system-tabbox",
              run: function() { root.navigateRequested("alt-tab") } },
            { title: i18n("Go to Quick Tiling & Snap Zones"), category: i18n("Navigate"), icon: "view-split-left-right",
              run: function() { root.navigateRequested("quick-tiling") } },
            { title: i18n("Go to Easy Window Resize"), category: i18n("Navigate"), icon: "transform-scale",
              run: function() { root.navigateRequested("easy-resize") } },
            { title: i18n("Go to Shortcuts Hub"), category: i18n("Navigate"), icon: "configure-shortcuts",
              run: function() { root.navigateRequested("shortcuts") } },
            { title: i18n("Go to Start Menu Organizer"), category: i18n("Navigate"), icon: "start-here-kde-symbolic",
              run: function() { root.navigateRequested("start-menu") } },
            { title: i18n("Go to Title Bars & Decorations"), category: i18n("Navigate"), icon: "preferences-system-windows",
              run: function() { root.navigateRequested("title-bars") } },
            { title: i18n("Go to Terminal & Keys"), category: i18n("Navigate"), icon: "utilities-terminal",
              run: function() { root.navigateRequested("terminal-keys") } },
            { title: i18n("Go to Companion Plasma Widgets"), category: i18n("Navigate"), icon: "plasma",
              run: function() { root.navigateRequested("widgets") } },
            { title: i18n("Go to Remote Desktop"), category: i18n("Navigate"), icon: "krfb",
              run: function() { root.navigateRequested("remote-desktop") } },
            { title: i18n("Go to Settings & Full PC Snapshot"), category: i18n("Navigate"), icon: "configure",
              run: function() { root.navigateRequested("settings") } },
            { title: i18n("Go to About PlasmaQoL"), category: i18n("Navigate"), icon: "help-about",
              run: function() { root.navigateRequested("about") } }
        ]

        // Network Shares actions
        if (typeof sharesModule !== "undefined" && sharesModule) {
            list.push({
                title: i18n("Mount All Network Shares"),
                category: i18n("Network Shares"),
                icon: "media-playback-start-symbolic",
                run: function() { sharesModule.mountAll() }
            })
            list.push({
                title: i18n("Refresh Network Shares"),
                category: i18n("Network Shares"),
                icon: "view-refresh",
                run: function() { sharesModule.refresh() }
            })
            var shares = sharesModule.managedSummaryList()
            for (var i = 0; i < shares.length; ++i) {
                (function(item) {
                    list.push({
                        title: item.isMounted
                            ? i18n("Unmount Share: %1", item.displayName)
                            : i18n("Mount Share: %1", item.displayName),
                        category: i18n("Network Shares"),
                        icon: item.isMounted ? "media-eject-symbolic" : "media-playback-start-symbolic",
                        run: function() { sharesModule.toggleMount(item.shareId, item.isMounted) }
                    })
                    list.push({
                        title: i18n("Open Share in Dolphin: %1", item.displayName),
                        category: i18n("Network Shares"),
                        icon: "folder-open-symbolic",
                        run: function() { sharesModule.openInDolphin(item.mountPoint) }
                    })
                })(shares[i])
            }
        }

        // Saved desktop setups
        if (typeof desktopGridModule !== "undefined" && desktopGridModule && desktopGridModule.profiles) {
            var profiles = desktopGridModule.profiles
            for (var j = 0; j < profiles.length; ++j) {
                (function(p) {
                    list.push({
                        title: i18n("Switch to Desktop Setup: %1", p.name),
                        category: i18n("Desktop Overview"),
                        icon: "preferences-desktop-virtual",
                        run: function() { desktopGridModule.applyProfile(p.id) }
                    })
                })(profiles[j])
            }
        }

        // Title Bars quick toggles
        if (typeof titleBarsModule !== "undefined" && titleBarsModule) {
            list.push({
                title: titleBarsModule.borderlessMaximized
                    ? i18n("Disable Borderless Maximized Windows")
                    : i18n("Enable Borderless Maximized Windows"),
                category: i18n("Title Bars"),
                icon: "preferences-system-windows",
                run: function() { titleBarsModule.borderlessMaximized = !titleBarsModule.borderlessMaximized }
            })
        }

        // Konsole profiles
        if (typeof terminalKeysModule !== "undefined" && terminalKeysModule && terminalKeysModule.profiles) {
            var kProfiles = terminalKeysModule.profiles
            for (var k = 0; k < kProfiles.length; ++k) {
                (function(kp) {
                    list.push({
                        title: i18n("Launch Konsole Profile: %1", kp.name),
                        category: i18n("Terminal & Keys"),
                        icon: "utilities-terminal",
                        run: function() { terminalKeysModule.launchProfile(kp.name) }
                    })
                })(kProfiles[k])
            }
        }

        // Companion Widgets
        if (typeof widgetsModule !== "undefined" && widgetsModule) {
            list.push({
                title: i18n("Open Plasma Widget Explorer"),
                category: i18n("Widgets"),
                icon: "plasma",
                run: function() { widgetsModule.openWidgetExplorer() }
            })
        }

        allCommands = list
    }

    function filterCommands() {
        var q = query.trim().toLowerCase()
        if (q.length === 0) {
            filteredCommands = allCommands
        } else {
            var tokens = q.split(/\s+/)
            var out = []
            for (var i = 0; i < allCommands.length; ++i) {
                var hay = (allCommands[i].title + " " + allCommands[i].category).toLowerCase()
                var matched = true
                for (var t = 0; t < tokens.length; ++t) {
                    if (hay.indexOf(tokens[t]) < 0) {
                        matched = false
                        break
                    }
                }
                if (matched) {
                    out.push(allCommands[i])
                }
            }
            filteredCommands = out
        }
        selectedIndex = 0
    }

    function executeSelected() {
        if (selectedIndex >= 0 && selectedIndex < filteredCommands.length) {
            var cmd = filteredCommands[selectedIndex]
            close()
            if (cmd && cmd.run) {
                cmd.run()
            }
        }
    }

    contentItem: ColumnLayout {
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 12
            spacing: 8

            Kirigami.Icon {
                source: "search"
                Layout.preferredWidth: 18
                Layout.preferredHeight: 18
            }

            Controls.TextField {
                id: searchField
                Layout.fillWidth: true
                placeholderText: i18n("Type a command, share, profile, or module… (Ctrl+K)")
                text: root.query
                onTextEdited: {
                    root.query = text
                    root.filterCommands()
                }
                Keys.onDownPressed: {
                    if (root.selectedIndex + 1 < root.filteredCommands.length) {
                        root.selectedIndex += 1
                        resultsView.positionViewAtIndex(root.selectedIndex, ListView.Contain)
                    }
                }
                Keys.onUpPressed: {
                    if (root.selectedIndex > 0) {
                        root.selectedIndex -= 1
                        resultsView.positionViewAtIndex(root.selectedIndex, ListView.Contain)
                    }
                }
                Keys.onReturnPressed: root.executeSelected()
                Keys.onEnterPressed: root.executeSelected()
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: Qt.rgba(Kirigami.Theme.textColor.r, Kirigami.Theme.textColor.g, Kirigami.Theme.textColor.b, 0.12)
        }

        ListView {
            id: resultsView
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: root.filteredCommands

            delegate: Controls.ItemDelegate {
                required property var modelData
                required property int index

                width: resultsView.width
                highlighted: index === root.selectedIndex
                onClicked: {
                    root.selectedIndex = index
                    root.executeSelected()
                }

                contentItem: RowLayout {
                    spacing: 10

                    Kirigami.Icon {
                        source: modelData.icon || "system-run"
                        Layout.preferredWidth: 18
                        Layout.preferredHeight: 18
                    }

                    Controls.Label {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        text: modelData.title
                    }

                    Controls.Label {
                        font.pixelSize: 11
                        color: Kirigami.Theme.disabledTextColor
                        text: modelData.category
                    }
                }
            }

            Kirigami.PlaceholderMessage {
                anchors.centerIn: parent
                width: parent.width - 32
                visible: root.filteredCommands.length === 0
                text: i18n("No matching commands")
            }
        }
    }
}
