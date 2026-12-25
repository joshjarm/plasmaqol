// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Controls.Dialog {
    id: root

    property var controller
    property string desktopId: ""
    property string nameValue: ""
    property string commentValue: ""
    property string iconValue: ""
    property var selectedCategories: []
    property bool hiddenValue: false
    property bool hasOverride: false
    property bool isUserOnly: false

    title: i18n("Edit Start Menu Entry")
    modal: true
    anchors.centerIn: Controls.Overlay.overlay
    width: Math.min(Controls.Overlay.overlay ? Controls.Overlay.overlay.width - 48 : 540, 540)
    standardButtons: Controls.Dialog.NoButton

    function openForEntry(id, name, comment, iconName, categories, hidden, overrideFlag, userOnlyFlag) {
        desktopId = id
        nameValue = name || ""
        commentValue = comment || ""
        iconValue = iconName || ""
        selectedCategories = categories ? categories.slice() : []
        hiddenValue = !!hidden
        hasOverride = !!overrideFlag
        isUserOnly = !!userOnlyFlag
        open()
    }

    function toggleCategory(token, checked) {
        var copy = selectedCategories.slice()
        var idx = copy.indexOf(token)
        if (checked && idx === -1) {
            copy.push(token)
        } else if (!checked && idx !== -1) {
            copy.splice(idx, 1)
        }
        selectedCategories = copy
    }

    contentItem: ColumnLayout {
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Rectangle {
                Layout.preferredWidth: 44
                Layout.preferredHeight: 44
                radius: 8
                color: Kirigami.Theme.alternateBackgroundColor
                border.width: 1
                border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                      Kirigami.Theme.textColor.g,
                                      Kirigami.Theme.textColor.b, 0.14)

                Kirigami.Icon {
                    anchors.centerIn: parent
                    width: 28
                    height: 28
                    source: root.iconValue.length > 0 ? root.iconValue : "application-x-executable"
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Controls.Label {
                    text: root.desktopId
                    textFormat: Text.PlainText
                    font.family: "monospace"
                    font.pixelSize: 12
                    color: Kirigami.Theme.disabledTextColor
                    elide: Text.ElideMiddle
                    Layout.fillWidth: true
                }

                Controls.Label {
                    font.pixelSize: 12
                    color: Kirigami.Theme.disabledTextColor
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                    text: root.isUserOnly
                        ? i18n("User-installed entry in ~/.local/share/applications/")
                        : i18n("Saved as a safe per-user override in ~/.local/share/applications/ without modifying /usr.")
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4
            Controls.Label { text: i18n("Display name"); font.weight: Font.Medium }
            Controls.TextField {
                Layout.fillWidth: true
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
                placeholderText: i18n("Short subtitle shown in Kickoff and KRunner")
                text: root.commentValue
                onTextEdited: root.commentValue = text
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4
            Controls.Label { text: i18n("Icon name or path"); font.weight: Font.Medium }
            Controls.TextField {
                Layout.fillWidth: true
                placeholderText: "e.g. utilities-terminal or /path/to/icon.png"
                text: root.iconValue
                onTextEdited: root.iconValue = text
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6
            Controls.Label { text: i18n("Menu categories"); font.weight: Font.Medium }

            Flow {
                Layout.fillWidth: true
                spacing: 6

                Repeater {
                    model: root.controller ? root.controller.editableCategories : []

                    delegate: Controls.CheckBox {
                        required property var modelData
                        text: modelData.label
                        checked: root.selectedCategories.indexOf(modelData.token) !== -1
                        onToggled: root.toggleCategory(modelData.token, checked)
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Controls.Label { text: i18n("Hide from Start Menu"); font.weight: Font.Medium }
                Controls.Label {
                    font.pixelSize: 12
                    color: Kirigami.Theme.disabledTextColor
                    text: i18n("Sets NoDisplay=true so the app stays installed without cluttering Kickoff.")
                }
            }

            Controls.Switch {
                checked: root.hiddenValue
                onToggled: root.hiddenValue = checked
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Controls.Button {
                visible: root.hasOverride && !root.isUserOnly
                text: i18n("Revert default")
                icon.name: "edit-undo"
                onClicked: {
                    root.controller.revertOverride(root.desktopId)
                    root.close()
                }
            }

            Item { Layout.fillWidth: true }

            Controls.Button {
                text: i18n("Cancel")
                onClicked: root.close()
            }

            Controls.Button {
                text: i18n("Save")
                icon.name: "document-save"
                enabled: root.nameValue.trim().length > 0
                onClicked: {
                    root.controller.saveEntryEdit(
                        root.desktopId,
                        root.nameValue,
                        root.commentValue,
                        root.iconValue,
                        root.selectedCategories,
                        root.hiddenValue)
                    root.close()
                }
            }
        }
    }
}
