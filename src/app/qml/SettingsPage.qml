// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Controls.ScrollView {
    id: root

    property var settings
    property var controller
    property var bundleManager
    property var doctor

    property var backups: []
    property bool showPolkitPreview: false
    property string snapshotMessage: ""
    property bool snapshotIsError: false

    function reloadBackups() {
        if (controller) {
            backups = controller.listBackups()
        }
    }

    Component.onCompleted: {
        reloadBackups()
        if (doctor) {
            doctor.runChecks()
        }
    }

    Connections {
        target: root.controller
        function onBackupsChanged() { root.reloadBackups() }
    }

    contentWidth: availableWidth
    clip: true

    ColumnLayout {
        width: root.availableWidth
        spacing: 16

        ColumnLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.topMargin: 20
            spacing: 2

            Kirigami.Heading {
                text: i18n("Settings")
                level: 1
                font.weight: Font.DemiBold
            }

            Controls.Label {
                text: i18n("Preferences saved in ~/.config/plasmaqolrc")
                color: Kirigami.Theme.disabledTextColor
            }
        }

        // General group card
        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            implicitHeight: generalCol.implicitHeight + 32
            radius: 8
            color: Kirigami.Theme.alternateBackgroundColor
            border.width: 1
            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                  Kirigami.Theme.textColor.g,
                                  Kirigami.Theme.textColor.b, 0.12)

            ColumnLayout {
                id: generalCol
                anchors.fill: parent
                anchors.margins: 16
                spacing: 12

                Controls.Label {
                    text: i18n("GENERAL")
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.8
                    color: Kirigami.Theme.disabledTextColor
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 16

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Controls.Label {
                            text: i18n("Keep running in system tray")
                            font.weight: Font.Medium
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            font.pixelSize: 12
                            color: Kirigami.Theme.disabledTextColor
                            text: i18n("Show a Plasma system tray entry for quick mount/unmount actions and keep monitoring for share alerts when the window is closed.")
                        }
                    }

                    Controls.Switch {
                        checked: root.settings.trayEnabled
                        onToggled: root.settings.trayEnabled = checked
                    }
                }

                Kirigami.Separator { Layout.fillWidth: true }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 16

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Controls.Label {
                            text: i18n("Start at login")
                            font.weight: Font.Medium
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            font.pixelSize: 12
                            color: Kirigami.Theme.disabledTextColor
                            text: i18n("Launch PlasmaQoL minimized to the tray when you sign in to Plasma so mount alerts stay active.")
                        }
                    }

                    Controls.Switch {
                        checked: root.settings.startAtLogin
                        onToggled: root.settings.startAtLogin = checked
                    }
                }
            }
        }

        // Network Shares group card
        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            implicitHeight: sharesCol.implicitHeight + 32
            radius: 8
            color: Kirigami.Theme.alternateBackgroundColor
            border.width: 1
            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                  Kirigami.Theme.textColor.g,
                                  Kirigami.Theme.textColor.b, 0.12)

            ColumnLayout {
                id: sharesCol
                anchors.fill: parent
                anchors.margins: 16
                spacing: 12

                Controls.Label {
                    text: i18n("NETWORK SHARES")
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.8
                    color: Kirigami.Theme.disabledTextColor
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 16

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Controls.Label {
                            text: i18n("Default mount folder")
                            font.weight: Font.Medium
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            font.pixelSize: 12
                            color: Kirigami.Theme.disabledTextColor
                            text: i18n("Parent directory suggested for new shares. On Bazzite, /mnt is a symlink to /var/mnt, so /mnt paths are automatically converted to /var/mnt.")
                        }
                    }

                    Controls.TextField {
                        Layout.preferredWidth: 220
                        text: root.settings.defaultMountBase
                        onEditingFinished: root.settings.defaultMountBase = text
                    }
                }

                Kirigami.Separator { Layout.fillWidth: true }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 16

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Controls.Label {
                            text: i18n("Mount and unmount without password")
                            font.weight: Font.Medium
                        }

                        Controls.Label {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            font.pixelSize: 12
                            color: Kirigami.Theme.disabledTextColor
                            text: i18n("Opt-in polkit rule (/etc/polkit-1/rules.d/50-plasmaqol.rules) allowing your active local wheel session to start/stop only PlasmaQoL-managed mount units without prompting for a password.")
                        }

                        Controls.Button {
                            flat: true
                            text: root.showPolkitPreview ? i18n("Hide generated polkit rule") : i18n("Inspect generated polkit rule")
                            onClicked: root.showPolkitPreview = !root.showPolkitPreview
                        }
                    }

                    Controls.Switch {
                        enabled: root.controller && !root.controller.busy
                        checked: root.controller ? !!root.controller.passwordlessEnabled : false
                        onToggled: {
                            if (root.controller) {
                                var desired = checked
                                checked = Qt.binding(function() {
                                    return root.controller ? !!root.controller.passwordlessEnabled : false
                                })
                                root.controller.setPasswordlessMountEnabled(desired)
                            }
                        }
                    }
                }

                Rectangle {
                    visible: root.showPolkitPreview && root.controller
                    Layout.fillWidth: true
                    implicitHeight: polkitLbl.implicitHeight + 20
                    radius: 6
                    color: Qt.darker(Kirigami.Theme.backgroundColor, 1.25)
                    border.width: 1
                    border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                          Kirigami.Theme.textColor.g,
                                          Kirigami.Theme.textColor.b, 0.14)

                    Controls.Label {
                        id: polkitLbl
                        anchors.fill: parent
                        anchors.margins: 10
                        font.family: "monospace"
                        font.pixelSize: 11
                        wrapMode: Text.WrapAnywhere
                        text: root.controller ? root.controller.previewPolkitRule() : ""
                        textFormat: Text.PlainText
                    }
                }
            }
        }

        // Backups & Restore card (M5)
        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            implicitHeight: backupCol.implicitHeight + 32
            radius: 8
            color: Kirigami.Theme.alternateBackgroundColor
            border.width: 1
            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                  Kirigami.Theme.textColor.g,
                                  Kirigami.Theme.textColor.b, 0.12)

            ColumnLayout {
                id: backupCol
                anchors.fill: parent
                anchors.margins: 16
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    Controls.Label {
                        text: i18n("BACKUPS & RESTORE")
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        font.letterSpacing: 0.8
                        color: Kirigami.Theme.disabledTextColor
                    }
                    Item { Layout.fillWidth: true }
                    Controls.ToolButton {
                        icon.name: "view-refresh"
                        Controls.ToolTip.visible: hovered
                        Controls.ToolTip.text: i18n("Refresh backup list")
                        onClicked: root.reloadBackups()
                    }
                }

                Controls.Label {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    font.pixelSize: 12
                    color: Kirigami.Theme.disabledTextColor
                    text: i18n("Every PlasmaQoL transaction backs up modified files under /etc/plasmaqol/backups/ before writing. Restoring a backup rolls system files back to their previous state.")
                }

                Repeater {
                    model: root.backups
                    delegate: RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 12

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Controls.Label {
                                Layout.fillWidth: true
                                text: modelData.description
                                textFormat: Text.PlainText
                                font.weight: Font.Medium
                                elide: Text.ElideRight
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                font.pixelSize: 12
                                color: Kirigami.Theme.disabledTextColor
                                text: i18np("%2 · 1 file recorded", "%2 · %1 files recorded",
                                            modelData.fileCount, modelData.displayTime || modelData.id)
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                            }
                        }

                        Controls.Button {
                            text: i18n("Restore…")
                            icon.name: "edit-undo"
                            enabled: root.controller && !root.controller.busy
                            onClicked: {
                                restoreDialog.targetBackupId = modelData.id
                                restoreDialog.targetDescription = modelData.description
                                restoreDialog.open()
                            }
                        }
                    }
                }

                Controls.Label {
                    visible: root.backups.length === 0
                    font.pixelSize: 12
                    color: Kirigami.Theme.disabledTextColor
                    text: i18n("No backups recorded yet.")
                }
            }
        }

        // Full PC Snapshot (Suite Backup & Restore) card
        Rectangle {
            visible: !!root.bundleManager
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            implicitHeight: snapshotCol.implicitHeight + 32
            radius: 8
            color: Kirigami.Theme.alternateBackgroundColor
            border.width: 1
            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                  Kirigami.Theme.textColor.g,
                                  Kirigami.Theme.textColor.b, 0.12)

            ColumnLayout {
                id: snapshotCol
                anchors.fill: parent
                anchors.margins: 16
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Controls.Label {
                            text: i18n("Full PC Snapshot")
                            font.weight: Font.DemiBold
                        }

                        Controls.Label {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            font.pixelSize: 12
                            color: Kirigami.Theme.disabledTextColor
                            text: i18n("Export or restore your overview design, desktop setups, snap layouts & resize presets, Shortcuts & custom commands, Start Menu edits, favorites & categories, Title Bar rules, Konsole profiles & shell helpers, Companion Widgets, and Share configs in a single portable .plasmaqol.json file. Share passwords are never included, but custom commands are saved exactly as you wrote them. Also available via CLI: --export-bundle / --import-bundle.")
                        }
                    }

                    Controls.Button {
                        text: i18n("Export Snapshot…")
                        icon.name: "document-export"
                        onClicked: exportBundleDialog.open()
                    }

                    Controls.Button {
                        text: i18n("Restore Snapshot…")
                        icon.name: "document-import"
                        onClicked: importBundleDialog.open()
                    }
                }

                Kirigami.InlineMessage {
                    Layout.fillWidth: true
                    visible: root.snapshotMessage.length > 0
                    type: root.snapshotIsError ? Kirigami.MessageType.Error : Kirigami.MessageType.Positive
                    text: root.snapshotMessage
                    showCloseButton: true
                    onVisibleChanged: {
                        if (!visible) {
                            root.snapshotMessage = ""
                        }
                    }
                }
            }
        }

        // System Health & Bazzite Readiness Doctor card
        Rectangle {
            visible: !!root.doctor
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            implicitHeight: doctorCol.implicitHeight + 32
            radius: 8
            color: Kirigami.Theme.alternateBackgroundColor
            border.width: 1
            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                  Kirigami.Theme.textColor.g,
                                  Kirigami.Theme.textColor.b, 0.12)

            ColumnLayout {
                id: doctorCol
                anchors.fill: parent
                anchors.margins: 16
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Controls.Label {
                            text: root.doctor && root.doctor.isAtomicOs
                                ? i18n("Bazzite / Atomic Readiness Doctor")
                                : i18n("System Health & Readiness Doctor")
                            font.weight: Font.DemiBold
                        }

                        Controls.Label {
                            font.pixelSize: 12
                            color: Kirigami.Theme.disabledTextColor
                            text: root.doctor
                                ? i18n("%1 ready · %2 optional warning(s) · %3 required missing",
                                       root.doctor.okCount, root.doctor.warningCount, root.doctor.errorCount)
                                : ""
                        }
                    }

                    Controls.Button {
                        text: i18n("Re-check")
                        icon.name: "view-refresh"
                        onClicked: {
                            if (root.doctor) {
                                root.doctor.runChecks()
                            }
                        }
                    }
                }

                Repeater {
                    model: root.doctor ? root.doctor.checks : []
                    delegate: RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 10

                        Kirigami.Icon {
                            Layout.preferredWidth: 18
                            Layout.preferredHeight: 18
                            source: modelData.status === "ok"
                                ? "data-success"
                                : (modelData.status === "warn" ? "data-warning" : "data-error")
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1

                            Controls.Label {
                                font.weight: Font.Medium
                                text: modelData.title
                                textFormat: Text.PlainText
                            }

                            Controls.Label {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                font.pixelSize: 12
                                color: Kirigami.Theme.disabledTextColor
                                text: modelData.detail
                            }
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.bottomMargin: 24

            Item { Layout.fillWidth: true }

            Controls.Button {
                text: i18n("Reset preferences")
                icon.name: "edit-reset"
                onClicked: root.settings.resetToDefaults()
            }
        }
    }

    Controls.Dialog {
        id: restoreDialog
        property string targetBackupId: ""
        property string targetDescription: ""

        title: i18n("Restore backup %1?", targetBackupId)
        modal: true
        anchors.centerIn: parent
        standardButtons: Controls.Dialog.Cancel | Controls.Dialog.Yes

        Controls.Label {
            width: 380
            wrapMode: Text.WordWrap
            text: i18n("This restores all system files recorded before \"%1\" and reloads systemd. Current files will be backed up first.",
                       restoreDialog.targetDescription)
        }

        onAccepted: {
            if (root.controller) {
                root.controller.restoreBackup(targetBackupId)
            }
        }
    }

    FileDialog {
        id: exportBundleDialog
        title: i18n("Export Full PlasmaQoL Snapshot")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "plasmaqol.json"
        nameFilters: [i18n("PlasmaQoL Snapshot (*.plasmaqol.json *.json)")]
        onAccepted: {
            if (!root.bundleManager) {
                return
            }
            var res = root.bundleManager.exportBundleToFile(selectedFile.toString())
            if (res.ok) {
                root.snapshotIsError = false
                root.snapshotMessage = i18n("Exported %1 modules to %2.", res.moduleCount, res.path)
            } else {
                root.snapshotIsError = true
                root.snapshotMessage = res.error || i18n("Snapshot export failed.")
            }
        }
    }

    FileDialog {
        id: importBundleDialog
        title: i18n("Select PlasmaQoL Snapshot to Restore")
        fileMode: FileDialog.OpenFile
        nameFilters: [i18n("PlasmaQoL Snapshot (*.plasmaqol.json *.json)")]
        onAccepted: {
            if (!root.bundleManager) {
                return
            }
            var prev = root.bundleManager.previewBundleFile(selectedFile.toString())
            if (!prev.ok) {
                root.snapshotIsError = true
                root.snapshotMessage = prev.error || i18n("Could not open snapshot file.")
                return
            }
            bundlePreviewDialog.sourcePath = prev.path || selectedFile.toString()
            bundlePreviewDialog.exportedAtUtc = prev.exportedAtUtc || ""
            bundlePreviewDialog.hostname = prev.hostname || ""
            var items = prev.modules || []
            var selected = {}
            for (var i = 0; i < items.length; ++i) {
                selected[items[i].id] = !!items[i].selected
            }
            // The checkboxes read the map once, when the items create them.
            bundlePreviewDialog.selectedMap = selected
            bundlePreviewDialog.moduleItems = items
            bundlePreviewDialog.open()
        }
    }

    Controls.Dialog {
        id: bundlePreviewDialog
        property string sourcePath: ""
        property string exportedAtUtc: ""
        property string hostname: ""
        property var moduleItems: []
        property var selectedMap: ({})
        readonly property int commandCount: moduleItems.reduce((sum, item) => sum + (item.commandCount || 0), 0)

        title: i18n("Restore Full PC Snapshot")
        modal: true
        anchors.centerIn: parent
        width: 480
        standardButtons: Controls.Dialog.Cancel | Controls.Dialog.Ok

        contentItem: ColumnLayout {
            spacing: 10

            Controls.Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                font.pixelSize: 12
                color: Kirigami.Theme.disabledTextColor
                text: i18n("Snapshot from %1 (%2). Select modules to restore:",
                           bundlePreviewDialog.hostname || i18n("unknown host"),
                           bundlePreviewDialog.exportedAtUtc || i18n("unknown time"))
            }

            Repeater {
                model: bundlePreviewDialog.moduleItems
                delegate: Controls.CheckBox {
                    required property var modelData
                    enabled: !modelData.requiresPrivilege
                    checked: !modelData.requiresPrivilege && !!bundlePreviewDialog.selectedMap[modelData.id]
                    text: modelData.requiresPrivilege
                          ? i18n("%1 (%2 item(s) — import via Network Shares for password entry)", modelData.name, modelData.itemCount)
                          : i18n("%1 (%2 item(s))", modelData.name, modelData.itemCount)
                    onToggled: bundlePreviewDialog.selectedMap[modelData.id] = checked
                }
            }

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                visible: bundlePreviewDialog.commandCount > 0
                type: Kirigami.MessageType.Warning
                text: i18np("This snapshot contains 1 custom command that runs when you press its key. Only restore shortcuts from a snapshot you trust.",
                            "This snapshot contains %1 custom commands that run when you press their keys. Only restore shortcuts from a snapshot you trust.",
                            bundlePreviewDialog.commandCount)
            }
        }

        onAccepted: {
            if (!root.bundleManager) {
                return
            }
            var chosen = []
            for (var i = 0; i < moduleItems.length; ++i) {
                var id = moduleItems[i].id
                if (!moduleItems[i].requiresPrivilege && !!selectedMap[id]) {
                    chosen.push(id)
                }
            }
            if (chosen.length === 0) {
                return // An empty list would mean everything
            }
            var res = root.bundleManager.importBundleFromFile(sourcePath, chosen)
            if (res.ok) {
                root.snapshotIsError = false
                root.snapshotMessage = i18n("Restored %1 module(s): %2.",
                                            res.restoredModules,
                                            (res.restoredNames || []).join(", "))
                if (res.skipped > 0) {
                    root.snapshotMessage += " " + i18np("1 item was skipped, for example because its application is not installed.",
                                                        "%1 items were skipped, for example because their applications are not installed.",
                                                        res.skipped)
                }
            } else {
                root.snapshotIsError = true
                root.snapshotMessage = (res.errors || []).join(" · ") || i18n("Snapshot restore failed.")
            }
        }
    }
}
