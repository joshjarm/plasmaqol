// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Item {
    id: root

    property var controller
    property var settings

    property string bannerMessage: ""
    property bool bannerIsError: false
    readonly property AddShareWizard wizard: wizardLoader.item as AddShareWizard
    readonly property bool wizardOpen: wizard?.visible ?? false

    /// Opens the wizard for this share, or for a new one.
    function openWizard(share) {
        wizardLoader.active = true
        if (share) {
            wizard.openForEdit(share)
        } else {
            wizard.openForNew()
        }
    }

    Connections {
        target: root.controller
        function onStatusBannerRequested(message, isError) {
            root.bannerMessage = message
            root.bannerIsError = isError
        }
    }

    Shortcut {
        sequences: [StandardKey.New]
        onActivated: root.openWizard(null)
    }

    Shortcut {
        sequences: [StandardKey.Refresh]
        onActivated: root.controller.refresh()
    }

    Shortcut {
        sequences: [StandardKey.Delete]
        enabled: root.controller && root.controller.selectedShareId.length > 0
                 && root.controller.activeDetailsShareId.length === 0
                 && !root.wizardOpen && !removeDialog.visible && !takeOverDialog.visible && !importExport.importing
        onActivated: {
            var info = root.controller.shareForEdit(root.controller.selectedShareId)
            if (info && info.id) {
                removeDialog.targetShareId = info.id
                removeDialog.targetShareName = info.displayName || info.shareName
                removeDialog.open()
            }
        }
    }

    Shortcut {
        sequences: [Qt.Key_Return, Qt.Key_Enter]
        enabled: root.controller && root.controller.selectedShareId.length > 0
                 && root.controller.activeDetailsShareId.length === 0
                 && !root.wizardOpen && !removeDialog.visible && !takeOverDialog.visible && !importExport.importing
        onActivated: root.controller.openSelectedShare()
    }

    ColumnLayout {
        anchors.fill: parent
        visible: !root.controller || root.controller.activeDetailsShareId.length === 0
        spacing: 0

        // Page header (matches Mockup 1)
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.topMargin: 20
            Layout.bottomMargin: 14
            spacing: 12

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Kirigami.Heading {
                    text: i18n("Network Shares")
                    level: 1
                    font.weight: Font.DemiBold
                }

                Controls.Label {
                    text: i18n("SMB / Windows / NAS folders mounted on this PC")
                    color: Kirigami.Theme.disabledTextColor
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }

            Controls.ToolButton {
                id: profileMenuBtn
                icon.name: "document-export"
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: i18n("Export or import share profiles")
                onClicked: profileMenu.popup(profileMenuBtn, 0, profileMenuBtn.height)

                Controls.Menu {
                    id: profileMenu
                    Controls.MenuItem {
                        text: i18n("Export shares to JSON…")
                        icon.name: "document-export"
                        enabled: root.controller && root.controller.managedCount > 0
                        onTriggered: importExport.startExport()
                    }
                    Controls.MenuItem {
                        text: i18n("Import shares from JSON…")
                        icon.name: "document-import"
                        onTriggered: importExport.startImport()
                    }
                }
            }

            Controls.ToolButton {
                icon.name: "view-refresh"
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: i18n("Refresh share status (F5)")
                onClicked: {
                    root.controller.refreshNetworks()
                    root.controller.refresh()
                }
            }

            Controls.AbstractButton {
                id: addShareBtn
                implicitHeight: 34
                leftPadding: 14
                rightPadding: 14
                onClicked: root.openWizard(null)

                background: Rectangle {
                    radius: 6
                    color: addShareBtn.down
                        ? Qt.darker(Kirigami.Theme.highlightColor, 1.15)
                        : (addShareBtn.hovered
                            ? Qt.lighter(Kirigami.Theme.highlightColor, 1.08)
                            : Kirigami.Theme.highlightColor)
                }

                contentItem: RowLayout {
                    spacing: 6

                    Kirigami.Icon {
                        source: "list-add"
                        implicitWidth: 16
                        implicitHeight: 16
                        color: Kirigami.Theme.highlightedTextColor
                    }

                    Controls.Label {
                        text: i18n("Add Share")
                        font.weight: Font.DemiBold
                        color: Kirigami.Theme.highlightedTextColor
                    }
                }
            }
        }

        // Filter chips row
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.bottomMargin: 14
            spacing: 8

            Repeater {
                model: [
                    { key: "all", label: i18n("All"), count: root.controller.totalCount },
                    { key: "mounted", label: i18n("Mounted"), count: root.controller.mountedCount },
                    { key: "problems", label: i18n("Problems"), count: root.controller.problemCount }
                ]

                delegate: Controls.AbstractButton {
                    id: chip
                    required property var modelData
                    readonly property bool selected: root.settings.activeFilter === modelData.key

                    implicitHeight: 28
                    leftPadding: 12
                    rightPadding: 12
                    topPadding: 4
                    bottomPadding: 4
                    onClicked: root.settings.activeFilter = modelData.key

                    background: Rectangle {
                        radius: height / 2
                        color: chip.selected
                            ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                      Kirigami.Theme.highlightColor.g,
                                      Kirigami.Theme.highlightColor.b, 0.18)
                            : (chip.hovered ? Kirigami.Theme.alternateBackgroundColor : "transparent")
                        border.width: 1
                        border.color: chip.selected
                            ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                      Kirigami.Theme.highlightColor.g,
                                      Kirigami.Theme.highlightColor.b, 0.65)
                            : Qt.rgba(Kirigami.Theme.textColor.r,
                                      Kirigami.Theme.textColor.g,
                                      Kirigami.Theme.textColor.b, 0.18)
                    }

                    contentItem: RowLayout {
                        spacing: 6

                        Controls.Label {
                            text: chip.modelData.label
                            textFormat: Text.PlainText
                            font.pixelSize: 13
                            font.weight: chip.selected ? Font.Medium : Font.Normal
                            color: chip.selected ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                        }

                        Controls.Label {
                            text: String(chip.modelData.count)
                            font.pixelSize: 12
                            font.weight: chip.selected ? Font.DemiBold : Font.Normal
                            color: chip.selected ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor
                        }
                    }
                }
            }

            Item { Layout.fillWidth: true }
        }

        // Inline status banner
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.bottomMargin: visible ? 12 : 0
            visible: root.bannerMessage.length > 0
            text: root.bannerMessage
            type: root.bannerIsError ? Kirigami.MessageType.Error : Kirigami.MessageType.Information
            showCloseButton: true
            onVisibleChanged: {
                if (!visible) {
                    root.bannerMessage = ""
                }
            }
        }

        // Scrollable shares list
        Controls.ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true

            ColumnLayout {
                width: parent.width
                spacing: 10

                // Managed shares
                Repeater {
                    model: root.controller.managedModel

                    delegate: ShareCard {
                        Layout.fillWidth: true
                        Layout.leftMargin: 26
                        Layout.rightMargin: 26
                        selected: root.controller.selectedShareId === shareId
                        onClicked: root.controller.selectedShareId = shareId
                        onOpenRequested: function(mp) { root.controller.openInDolphin(mp) }
                        onCopyFstabRequested: function(line) { root.controller.copyToClipboard(line) }
                        onMountToggleRequested: function(id, mounted) {
                            root.controller.toggleMount(id, mounted, false)
                        }
                        onMountAnywayRequested: function(id) {
                            root.controller.toggleMount(id, false, true)
                        }
                        onWakeRequested: function(id, mountAfter) {
                            root.controller.wakeShare(id, mountAfter)
                        }
                        onFixRequested: function(id) {
                            root.controller.activeDetailsShareId = id
                        }
                        onDetailsRequested: function(id) {
                            root.controller.activeDetailsShareId = id
                        }
                        onEditRequested: function(id) {
                            root.openWizard(root.controller.shareForEdit(id))
                        }
                        onRemoveRequested: function(id) {
                            removeDialog.targetShareId = id
                            removeDialog.targetShareName = displayName
                            removeDialog.open()
                        }
                    }
                }

                // External section header (only when external shares match current filter)
                RowLayout {
                    visible: root.controller.externalModel.count > 0
                    Layout.fillWidth: true
                    Layout.leftMargin: 28
                    Layout.rightMargin: 26
                    Layout.topMargin: root.controller.managedModel.count > 0 ? 10 : 0
                    spacing: 10

                    Controls.Label {
                        text: i18n("FOUND ON THIS PC · NOT MANAGED BY PLASMAQOL")
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        font.letterSpacing: 0.7
                        color: Kirigami.Theme.disabledTextColor
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 1
                        color: Qt.rgba(Kirigami.Theme.textColor.r,
                                       Kirigami.Theme.textColor.g,
                                       Kirigami.Theme.textColor.b, 0.14)
                    }
                }

                // External shares (/etc/fstab & live mountinfo)
                Repeater {
                    model: root.controller.externalModel

                    delegate: ShareCard {
                        Layout.fillWidth: true
                        Layout.leftMargin: 26
                        Layout.rightMargin: 26
                        selected: root.controller.selectedShareId === shareId
                        onClicked: root.controller.selectedShareId = shareId
                        onOpenRequested: function(mp) { root.controller.openInDolphin(mp) }
                        onCopyFstabRequested: function(line) { root.controller.copyToClipboard(line) }
                        onTakeOverRequested: function(id) {
                            takeOverDialog.openForExternalShare(id)
                        }
                    }
                }

                // Empty state when nothing matches filter
                Rectangle {
                    visible: root.controller.managedModel.count === 0 && root.controller.externalModel.count === 0
                    Layout.fillWidth: true
                    Layout.leftMargin: 26
                    Layout.rightMargin: 26
                    implicitHeight: emptyCol.implicitHeight + 48
                    radius: 8
                    color: Kirigami.Theme.alternateBackgroundColor
                    border.width: 1
                    border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                          Kirigami.Theme.textColor.g,
                                          Kirigami.Theme.textColor.b, 0.12)

                    ColumnLayout {
                        id: emptyCol
                        anchors.centerIn: parent
                        width: Math.min(parent.width - 48, 520)
                        spacing: 10

                        Rectangle {
                            Layout.alignment: Qt.AlignHCenter
                            implicitWidth: 52
                            implicitHeight: 52
                            radius: 12
                            color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                           Kirigami.Theme.highlightColor.g,
                                           Kirigami.Theme.highlightColor.b, 0.16)

                            Kirigami.Icon {
                                anchors.centerIn: parent
                                source: "network-server-symbolic"
                                width: 26
                                height: 26
                                color: Kirigami.Theme.highlightColor
                            }
                        }

                        Kirigami.Heading {
                            Layout.alignment: Qt.AlignHCenter
                            text: root.controller.totalCount === 0
                                ? i18n("No SMB shares found on this PC")
                                : i18n("No shares match the current filter")
                            level: 3
                        }

                        Controls.Label {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.WordWrap
                            color: Kirigami.Theme.disabledTextColor
                            text: root.controller.totalCount === 0
                                ? i18n("Monitoring /etc/plasmaqol/shares.d, /etc/fstab, /proc/self/mountinfo, and systemd mount units. Click \"Add Share\" (Ctrl+N) to configure your first SMB share.")
                                : i18n("Switch back to \"All\" to see every configured or mounted network share.")
                        }
                    }
                }

                Item { Layout.preferredHeight: 16 }
            }
        }

        // Bottom status bar (matches Mockup 1)
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 32
            color: Qt.darker(Kirigami.Theme.backgroundColor, 1.08)

            Rectangle {
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: 1
                color: Qt.rgba(Kirigami.Theme.textColor.r,
                               Kirigami.Theme.textColor.g,
                               Kirigami.Theme.textColor.b, 0.1)
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 26
                anchors.rightMargin: 26
                spacing: 18

                Controls.Label {
                    font.pixelSize: 12
                    color: Kirigami.Theme.disabledTextColor
                    text: i18n("%1 managed · %2 external",
                               root.controller.managedCount,
                               root.controller.externalCount)
                }

                Controls.Label {
                    font.pixelSize: 12
                    color: Kirigami.Theme.disabledTextColor
                    text: root.controller.passwordlessEnabled
                        ? i18n("Mount without password: On")
                        : i18n("Mount without password: Off")
                }

                Controls.Label {
                    font.pixelSize: 12
                    color: Kirigami.Theme.disabledTextColor
                    text: i18n("Network: %1", root.controller.activeNetworkSummary)
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                }

                Item { Layout.fillWidth: true }

                Controls.Label {
                    font.pixelSize: 12
                    color: Kirigami.Theme.disabledTextColor
                    text: root.controller.lastCheckedLabel
                }
            }
        }
    }

    Loader {
        anchors.fill: parent
        active: root.controller && root.controller.activeDetailsShareId.length > 0
        visible: active
        sourceComponent: ShareDetailsPage {
            controller: root.controller
            shareId: root.controller.activeDetailsShareId
            onBackRequested: root.controller.activeDetailsShareId = ""
            onEditRequested: function(id) {
                root.openWizard(root.controller.shareForEdit(id))
            }
            onRemoveRequested: function(id, name) {
                removeDialog.targetShareId = id
                removeDialog.targetShareName = name
                removeDialog.open()
            }
        }
    }

    // The wizard is large, so it is only built when it is opened for the first time.
    Loader {
        id: wizardLoader
        active: false
        sourceComponent: AddShareWizard {
            parent: root
            controller: root.controller
            settings: root.settings
        }
    }

    TakeOverDialog {
        id: takeOverDialog
        controller: root.controller
    }

    ImportExportDialog {
        id: importExport
        controller: root.controller
    }

    Controls.Dialog {
        id: removeDialog

        property string targetShareId: ""
        property string targetShareName: ""

        title: i18n("Remove \"%1\"?", targetShareName)
        modal: true
        anchors.centerIn: parent
        standardButtons: Controls.Dialog.Cancel | Controls.Dialog.Yes

        Controls.Label {
            width: 380
            wrapMode: Text.WordWrap
            text: i18n("This stops and removes the PlasmaQoL systemd mount units, saved credentials, and Dolphin Places entry for \"%1\". Your files on the server are never touched. The local mount folder is only removed if empty.", removeDialog.targetShareName)
        }

        onAccepted: {
            if (root.controller.activeDetailsShareId === targetShareId) {
                root.controller.activeDetailsShareId = ""
            }
            root.controller.removeShare(targetShareId, true)
        }
    }
}
