// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Item {
    id: root

    property var controller
    readonly property bool importing: importDialog.visible

    function startExport() {
        exportFileDialog.open()
    }

    function startImport() {
        importFileDialog.open()
    }

    FileDialog {
        id: exportFileDialog
        title: i18n("Export Network Shares Profile")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "json"
        nameFilters: [i18n("PlasmaQoL profiles (*.json)"), i18n("All files (*)")]
        onAccepted: {
            var res = root.controller.exportManagedSharesToFile(selectedFile.toString())
            if (res.ok) {
                root.controller.statusBannerRequested(
                    i18np("Exported 1 share profile to %2 (passwords excluded).",
                          "Exported %1 share profiles to %2 (passwords excluded).",
                          res.count, res.path),
                    false)
            } else {
                root.controller.statusBannerRequested(res.error || i18n("Export failed."), true)
            }
        }
    }

    FileDialog {
        id: importFileDialog
        title: i18n("Import Network Shares Profile")
        fileMode: FileDialog.OpenFile
        nameFilters: [i18n("PlasmaQoL profiles (*.json)"), i18n("All files (*)")]
        onAccepted: {
            var res = root.controller.previewImportProfile(selectedFile.toString())
            if (!res.ok) {
                root.controller.statusBannerRequested(res.error || i18n("Could not read profile."), true)
                return
            }
            importDialog.sourcePath = res.path || ""
            importDialog.items = res.items || []
            importDialog.errorText = ""
            importDialog.open()
        }
    }

    Controls.Dialog {
        id: importDialog

        property string sourcePath: ""
        property var items: []
        property var passwordsByIndex: ({})
        property string errorText: ""

        title: i18n("Import Network Shares")
        modal: true
        anchors.centerIn: Controls.Overlay.overlay
        width: Math.min(Controls.Overlay.overlay ? Controls.Overlay.overlay.width - 48 : 640, 640)
        height: Math.min(Controls.Overlay.overlay ? Controls.Overlay.overlay.height - 48 : 540, 540)
        standardButtons: Controls.Dialog.NoButton

        onOpened: passwordsByIndex = ({})
        onClosed: passwordsByIndex = ({})

        function updateItemField(idx, field, val) {
            var copy = items.slice()
            var obj = Object.assign({}, copy[idx])
            obj[field] = val
            copy[idx] = obj
            items = copy
        }

        function selectedItems() {
            var chosen = []
            for (var i = 0; i < items.length; ++i) {
                if (items[i].selected) {
                    var itemCopy = Object.assign({}, items[i])
                    if (passwordsByIndex[i] !== undefined) {
                        itemCopy.password = passwordsByIndex[i]
                    }
                    chosen.push(itemCopy)
                }
            }
            return chosen
        }

        contentItem: ColumnLayout {
            spacing: 12

            Controls.Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Kirigami.Theme.disabledTextColor
                font.pixelSize: 12
                text: i18n("Imported from %1. Passwords are never exported, so enter credentials for any account-protected shares you want to import. All selected shares will be applied in one polkit transaction.", importDialog.sourcePath)
                textFormat: Text.PlainText
            }

            Kirigami.InlineMessage {
                Layout.fillWidth: true
                visible: importDialog.errorText.length > 0
                text: importDialog.errorText
                type: Kirigami.MessageType.Error
            }

            Controls.ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: availableWidth
                clip: true

                ColumnLayout {
                    width: parent.width
                    spacing: 8

                    Repeater {
                        model: importDialog.items

                        delegate: Rectangle {
                            required property int index
                            required property var modelData

                            Layout.fillWidth: true
                            implicitHeight: rowCol.implicitHeight + 22
                            radius: 8
                            color: Kirigami.Theme.alternateBackgroundColor
                            border.width: 1
                            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.14)

                            ColumnLayout {
                                id: rowCol
                                anchors.fill: parent
                                anchors.margins: 11
                                spacing: 6

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 10

                                    Controls.CheckBox {
                                        checked: !!modelData.selected
                                        onToggled: importDialog.updateItemField(index, "selected", checked)
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2

                                        RowLayout {
                                            spacing: 8
                                            Controls.Label {
                                                text: modelData.displayName
                                                textFormat: Text.PlainText
                                                font.weight: Font.DemiBold
                                            }
                                            Rectangle {
                                                visible: !!modelData.alreadyAdded
                                                radius: 10
                                                implicitHeight: 20
                                                implicitWidth: dupLbl.implicitWidth + 14
                                                color: Qt.rgba(Kirigami.Theme.neutralTextColor.r,
                                                               Kirigami.Theme.neutralTextColor.g,
                                                               Kirigami.Theme.neutralTextColor.b, 0.18)
                                                Controls.Label {
                                                    id: dupLbl
                                                    anchors.centerIn: parent
                                                    font.pixelSize: 11
                                                    color: Kirigami.Theme.neutralTextColor
                                                    text: i18n("Already added")
                                                }
                                            }
                                        }

                                        Controls.Label {
                                            Layout.fillWidth: true
                                            font.pixelSize: 12
                                            color: Kirigami.Theme.disabledTextColor
                                            elide: Text.ElideMiddle
                                            text: modelData.uncPath + "  →  " + modelData.mountPoint + "  ·  " + modelData.modeLabel
                                            textFormat: Text.PlainText
                                        }
                                    }
                                }

                                Controls.Label {
                                    visible: (modelData.warning || "").length > 0 && !!modelData.selected
                                    Layout.fillWidth: true
                                    Layout.leftMargin: 34
                                    wrapMode: Text.WordWrap
                                    font.pixelSize: 12
                                    color: Kirigami.Theme.neutralTextColor
                                    text: modelData.warning || ""
                                    textFormat: Text.PlainText
                                }

                                RowLayout {
                                    visible: !!modelData.selected && modelData.authKind === "password"
                                    Layout.fillWidth: true
                                    Layout.leftMargin: 34
                                    spacing: 8

                                    Controls.Label {
                                        font.pixelSize: 12
                                        color: Kirigami.Theme.disabledTextColor
                                        text: i18n("Password for %1:", modelData.username || i18n("account"))
                                        textFormat: Text.PlainText
                                    }

                                    Controls.TextField {
                                        Layout.fillWidth: true
                                        echoMode: TextInput.Password
                                        placeholderText: i18n("Enter password to save in root-only .cred file")
                                        text: importDialog.passwordsByIndex[index] !== undefined
                                              ? importDialog.passwordsByIndex[index]
                                              : (modelData.password || "")
                                        onTextEdited: importDialog.passwordsByIndex[index] = text
                                    }
                                }
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Item { Layout.fillWidth: true }

                Controls.Button {
                    text: i18n("Cancel")
                    onClicked: importDialog.close()
                }

                Controls.Button {
                    text: {
                        var count = importDialog.selectedItems().length
                        return i18np("Import 1 share", "Import %1 shares", count)
                    }
                    icon.name: "document-import"
                    enabled: importDialog.selectedItems().length > 0 && root.controller && !root.controller.busy
                    onClicked: {
                        var chosen = importDialog.selectedItems()
                        for (var i = 0; i < chosen.length; ++i) {
                            if (chosen[i].authKind === "password" && !(chosen[i].password || "").length) {
                                importDialog.errorText = i18n("Enter a password for \"%1\" before importing.", chosen[i].displayName)
                                return
                            }
                        }
                        importDialog.errorText = ""
                        root.controller.applyImportedShares(chosen)
                        importDialog.close()
                    }
                }
            }
        }
    }
}
