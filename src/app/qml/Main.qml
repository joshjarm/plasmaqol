// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.joshjarm.plasmaqol.shares as Shares
import io.github.joshjarm.plasmaqol.desktopgrid as DesktopGrid
import io.github.joshjarm.plasmaqol.shortcuts as Shortcuts
import io.github.joshjarm.plasmaqol.startmenu as StartMenu
import io.github.joshjarm.plasmaqol.titlebars as TitleBars
import io.github.joshjarm.plasmaqol.terminalkeys as TerminalKeys
import io.github.joshjarm.plasmaqol.widgets as Widgets
import io.github.joshjarm.plasmaqol.remotedesktop as RemoteDesktop
import io.github.joshjarm.plasmaqol.activities as Activities

Kirigami.ApplicationWindow {
    id: root

    width: settingsStore.windowWidth
    height: settingsStore.windowHeight
    minimumWidth: 680
    minimumHeight: 500
    visible: !startMinimized

    /// Nothing is drawn while PlasmaQoL only waits in the tray, so the page is built when the window first opens.
    property bool wasShown: !startMinimized
    onVisibleChanged: {
        if (visible) {
            wasShown = true
        }
    }

    property string currentSection: initialSection || "shares"

    // Collapse navigation before the wide toolbars need horizontal scrolling.
    readonly property bool compactSidebar: width < 1100
    readonly property var currentModuleData: moduleRegistry.moduleById(currentSection)

    title: {
        if (currentSection === "settings") {
            return i18n("Settings — PlasmaQoL")
        }
        if (currentSection === "about") {
            return i18n("About — PlasmaQoL")
        }
        if (currentModuleData && currentModuleData.name) {
            return i18n("%1 — PlasmaQoL", currentModuleData.name)
        }
        return i18n("PlasmaQoL")
    }

    onClosing: function(close) {
        // Not the size of a maximized window, which would open that large without being maximized
        if (visibility === Window.Windowed) {
            settingsStore.windowWidth = Math.round(width)
            settingsStore.windowHeight = Math.round(height)
        }
        if (!screenshotMode && settingsStore.trayEnabled) {
            close.accepted = false
            root.hide()
        }
    }

    Shortcut {
        sequences: [StandardKey.Quit]
        onActivated: Qt.quit()
    }

    Shortcut {
        sequence: "Ctrl+K"
        onActivated: commandPalette.openPalette()
    }

    CommandPaletteDialog {
        id: commandPalette
        onNavigateRequested: function(sectionId) {
            root.currentSection = sectionId
        }
    }

    // Use a clean single custom shell layout matching the suite mockups
    pageStack.initialPage: Kirigami.Page {
        padding: 0
        leftPadding: 0
        rightPadding: 0
        topPadding: 0
        bottomPadding: 0
        titleDelegate: Item {}
        globalToolBarStyle: Kirigami.ApplicationHeaderStyle.None

        RowLayout {
            anchors.fill: parent
            spacing: 0

            Sidebar {
                Layout.fillHeight: true
                Layout.preferredWidth: root.compactSidebar ? 64 : 236
                compact: root.compactSidebar
                currentSection: root.currentSection
                registryModel: moduleRegistry
                onSectionSelected: function(sectionId) {
                    root.currentSection = sectionId
                }

                Behavior on Layout.preferredWidth {
                    NumberAnimation { duration: 140; easing.type: Easing.OutCubic }
                }
            }

            Rectangle {
                Layout.fillHeight: true
                implicitWidth: 1
                color: Qt.rgba(Kirigami.Theme.textColor.r,
                               Kirigami.Theme.textColor.g,
                               Kirigami.Theme.textColor.b, 0.1)
            }

            Flickable {
                id: pageViewport
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                flickableDirection: Flickable.HorizontalFlick
                interactive: contentWidth > width
                contentHeight: height
                // Keep multi-column editors accessible below their toolbar widths.
                contentWidth: Math.max(width, minimumPageWidth)
                readonly property int minimumPageWidth: {
                    switch (root.currentSection) {
                    case "desktop-grid":
                    case "alt-tab":
                    case "quick-tiling":
                    case "easy-resize":
                    case "shortcuts":
                    case "start-menu":
                        return 960
                    case "terminal-keys":
                    case "widgets":
                        return 800
                    default:
                        return 0
                    }
                }

                Controls.ScrollBar.horizontal: Controls.ScrollBar {
                    id: horizontalBar
                    policy: pageViewport.interactive ? Controls.ScrollBar.AlwaysOn : Controls.ScrollBar.AlwaysOff
                }

                Loader {
                    active: root.wasShown
                    width: pageViewport.contentWidth
                    height: pageViewport.height - (pageViewport.interactive ? horizontalBar.height : 0)
                    onLoaded: pageViewport.contentX = 0

                    sourceComponent: {
                        if (root.currentSection === "desktop-grid") {
                            return desktopOverviewPageComponent
                        }
                        if (root.currentSection === "activities") {
                            return activitiesPageComponent
                        }
                        if (root.currentSection === "alt-tab") {
                            return altTabPageComponent
                        }
                        if (root.currentSection === "quick-tiling") {
                            return quickTilingPageComponent
                        }
                        if (root.currentSection === "easy-resize") {
                            return easyResizePageComponent
                        }
                        if (root.currentSection === "shortcuts") {
                            return shortcutsPageComponent
                        }
                        if (root.currentSection === "start-menu") {
                            return startMenuPageComponent
                        }
                        if (root.currentSection === "title-bars") {
                            return titleBarsPageComponent
                        }
                        if (root.currentSection === "terminal-keys") {
                            return terminalKeysPageComponent
                        }
                        if (root.currentSection === "widgets") {
                            return widgetsPageComponent
                        }
                        if (root.currentSection === "remote-desktop") {
                            return remoteDesktopPageComponent
                        }
                        if (root.currentSection === "settings") {
                            return settingsPageComponent
                        }
                        if (root.currentSection === "about") {
                            return aboutPageComponent
                        }
                        return sharesPageComponent
                    }
                }
            }
        }
    }

    Component {
        id: sharesPageComponent
        Shares.SharesOverviewPage {
            controller: sharesModule
            settings: settingsStore
        }
    }

    Component {
        id: desktopOverviewPageComponent
        DesktopGrid.DesktopOverviewPage {
            controller: desktopGridModule
            shortcutsController: shortcutsModule
        }
    }

    Component {
        id: altTabPageComponent
        DesktopGrid.AltTabPage {
            controller: desktopGridModule
        }
    }

    Component {
        id: quickTilingPageComponent
        DesktopGrid.QuickTilingPage {
            controller: desktopGridModule
            shortcutsController: shortcutsModule
        }
    }

    Component {
        id: easyResizePageComponent
        DesktopGrid.EasyResizePage {
            controller: desktopGridModule
        }
    }

    Component {
        id: shortcutsPageComponent
        Shortcuts.ShortcutsPage {
            controller: shortcutsModule
        }
    }

    Component {
        id: startMenuPageComponent
        StartMenu.StartMenuPage {
            controller: startMenuModule
        }
    }

    Component {
        id: titleBarsPageComponent
        TitleBars.TitleBarsPage {
            controller: titleBarsModule
        }
    }

    Component {
        id: terminalKeysPageComponent
        TerminalKeys.TerminalKeysPage {
            controller: terminalKeysModule
        }
    }

    Component {
        id: widgetsPageComponent
        Widgets.WidgetsPage {
            controller: widgetsModule
        }
    }

    Component {
        id: remoteDesktopPageComponent
        RemoteDesktop.RemoteDesktopPage {
            controller: remoteDesktopModule
        }
    }

    Component {
        id: activitiesPageComponent
        Activities.ActivitiesPage {
            controller: activitiesModule
        }
    }

    Component {
        id: settingsPageComponent
        SettingsPage {
            settings: settingsStore
            controller: sharesModule
            bundleManager: suiteBundleManager
            doctor: readinessDoctor
        }
    }

    Component {
        id: aboutPageComponent
        AboutPage {
            info: aboutInfo
        }
    }
}
