// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Controls.ScrollView {
    id: root

    property var settings
    property var controller

    property var backups: []
    property bool showPolkitPreview: false

    function reloadBackups() {
        if (controller) {
            backups = controller.listBackups()
        }
    }

    Component.onCompleted: reloadBackups()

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
                        id: mountBaseField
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
                                font.weight: Font.Medium
                                elide: Text.ElideRight
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                font.pixelSize: 12
                                color: Kirigami.Theme.disabledTextColor
                                text: i18np("%2 · 1 file recorded", "%2 · %1 files recorded",
                                            modelData.fileCount, modelData.displayTime || modelData.id)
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
}
