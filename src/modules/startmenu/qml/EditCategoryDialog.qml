// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Controls.Dialog {
    id: root

    property var controller
    property string categoryId: ""
    property string nameValue: ""
    property string iconValue: "folder-bookmark"
    property string commentValue: ""
    property bool isCustom: false
    property bool hasOverride: false

    readonly property var iconPresets: [
        "folder-bookmark", "package", "applications-games", "applications-development",
        "applications-graphics", "applications-internet", "applications-multimedia",
        "applications-office", "applications-science", "applications-system",
        "applications-utilities", "applications-education", "applications-other",
        "utilities-terminal", "preferences-system", "starred-symbolic",
        "bookmarks", "camera-video", "audio-headphones", "input-gaming",
        "network-server", "document-edit", "help-contents", "plasma"
    ]

    signal categoryUpdated(string catId, string newLabel, string newIcon, bool isCustom)
    signal categoryDeleted(string catId)

    title: isCustom ? i18n("Edit Custom Start Menu Category") : i18n("Customize Start Menu Category")
    modal: true
    anchors.centerIn: Controls.Overlay.overlay
    width: Math.min(Controls.Overlay.overlay ? Controls.Overlay.overlay.width - 48 : 540, 540)
    standardButtons: Controls.Dialog.NoButton

    function openForCategory(catId, label, iconName, comment, customFlag, overrideFlag) {
        categoryId = catId
        nameValue = label || ""
        iconValue = iconName || "folder-bookmark"
        commentValue = comment || ""
        isCustom = !!customFlag
        hasOverride = !!overrideFlag
        open()
        nameField.forceActiveFocus()
    }

    FileDialog {
        id: iconFileDialog
        title: i18n("Choose Category Icon Image")
        fileMode: FileDialog.OpenFile
        nameFilters: [i18n("Images (*.png *.svg *.svgz *.jpg *.jpeg *.webp *.ico)"), i18n("All files (*)")]
        onAccepted: {
            var p = selectedFile.toString()
            if (p.indexOf("file://") === 0) {
                p = decodeURIComponent(p.substring(7))
            }
            root.iconValue = p
        }
    }

    contentItem: ColumnLayout {
        spacing: 12

        // Live Kickoff sidebar row preview
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 54
            radius: 8
            color: Kirigami.Theme.alternateBackgroundColor
            border.width: 1
            border.color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                  Kirigami.Theme.highlightColor.g,
                                  Kirigami.Theme.highlightColor.b, 0.45)

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                spacing: 12

                Kirigami.Icon {
                    Layout.preferredWidth: 28
                    Layout.preferredHeight: 28
                    source: root.iconValue.length > 0 ? root.iconValue : "folder-bookmark"
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 1
                    Controls.Label {
                        text: root.nameValue.trim().length > 0 ? root.nameValue.trim() : i18n("Category Name")
                        textFormat: Text.PlainText
                        font.weight: Font.DemiBold
                        font.pixelSize: 14
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    Controls.Label {
                        font.pixelSize: 11
                        color: Kirigami.Theme.disabledTextColor
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                        text: root.commentValue.trim().length > 0
                            ? root.commentValue.trim()
                            : (root.isCustom
                                ? i18n("Custom folder in ~/.config/menus/applications-kmenuedit.menu")
                                : i18n("Safe user override in ~/.local/share/desktop-directories/ (does not touch /usr)"))
                        textFormat: Text.PlainText
                    }
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4
            Controls.Label { text: i18n("Display name"); font.weight: Font.Medium }
            Controls.TextField {
                id: nameField
                Layout.fillWidth: true
                placeholderText: i18n("e.g. Gaming Hub, Creative Tools, Dev")
                text: root.nameValue
                onTextEdited: root.nameValue = text
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4
            Controls.Label { text: i18n("Description (optional)"); font.weight: Font.Medium }
            Controls.TextField {
                Layout.fillWidth: true
                placeholderText: i18n("Tooltip description shown in menu editors")
                text: root.commentValue
                onTextEdited: root.commentValue = text
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6
            Controls.Label { text: i18n("Icon name or custom image path"); font.weight: Font.Medium }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Controls.TextField {
                    Layout.fillWidth: true
                    placeholderText: "e.g. applications-games or /path/to/icon.svg"
                    text: root.iconValue
                    onTextEdited: root.iconValue = text
                }
                Controls.Button {
                    text: i18n("Browse…")
                    icon.name: "document-open"
                    onClicked: iconFileDialog.open()
                }
            }

            Flow {
                Layout.fillWidth: true
                spacing: 6

                Repeater {
                    model: root.iconPresets
                    delegate: Controls.AbstractButton {
                        required property string modelData
                        readonly property bool chosen: root.iconValue === modelData
                        implicitWidth: 36
                        implicitHeight: 36
                        onClicked: root.iconValue = modelData
                        Controls.ToolTip.visible: hovered
                        Controls.ToolTip.text: modelData
                        background: Rectangle {
                            radius: 7
                            color: chosen
                                ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                          Kirigami.Theme.highlightColor.g,
                                          Kirigami.Theme.highlightColor.b, 0.22)
                                : Kirigami.Theme.alternateBackgroundColor
                            border.width: chosen ? 2 : 1
                            border.color: chosen
                                ? Kirigami.Theme.highlightColor
                                : Qt.rgba(Kirigami.Theme.textColor.r,
                                          Kirigami.Theme.textColor.g,
                                          Kirigami.Theme.textColor.b, 0.14)
                        }
                        contentItem: Kirigami.Icon {
                            anchors.centerIn: parent
                            width: 20
                            height: 20
                            source: modelData
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Controls.Button {
                visible: !root.isCustom && root.hasOverride
                text: i18n("Revert Default")
                icon.name: "edit-undo"
                onClicked: {
                    if (root.controller.revertCategoryOverride(root.categoryId)) {
                        root.categoryUpdated(root.categoryId, root.categoryId, "", false)
                        root.close()
                    }
                }
            }

            Controls.Button {
                visible: root.isCustom
                text: i18n("Delete Category")
                icon.name: "edit-delete"
                onClicked: {
                    var stable = root.categoryId.indexOf("custom:") === 0
                        ? root.categoryId.substring(7)
                        : root.nameValue
                    if (root.controller.deleteCustomCategory(stable)) {
                        root.categoryDeleted(root.categoryId)
                        root.close()
                    }
                }
            }

            Item { Layout.fillWidth: true }

            Controls.Button {
                text: i18n("Cancel")
                onClicked: root.close()
            }

            Controls.Button {
                text: i18n("Save Category")
                icon.name: "document-save"
                highlighted: true
                enabled: root.nameValue.trim().length > 0
                onClicked: {
                    var cleanName = root.nameValue.trim()
                    var cleanIcon = root.iconValue.trim()
                    if (root.controller.editCategory(root.categoryId, cleanName, cleanIcon, root.commentValue)) {
                        root.categoryUpdated(root.categoryId, cleanName, cleanIcon, root.isCustom)
                        root.close()
                    }
                }
            }
        }
    }
}
