// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

/// Settings around virtual desktops that are not part of the overview, folded away until they are needed.
Rectangle {
    id: root

    required property var controller
    property bool expanded: false
    readonly property var vp: controller.viewportSettings

    signal message(string text, bool isError)

    implicitHeight: column.implicitHeight + 32
    radius: 10
    color: Kirigami.Theme.alternateBackgroundColor
    border.width: 1
    border.color: Qt.alpha(Kirigami.Theme.textColor, 0.12)

    FileDialog {
        id: exportDialog
        title: i18n("Export Desktop Setups")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "json"
        nameFilters: [i18n("PlasmaQoL desktop setups (*.json)"), i18n("All files (*)")]
        onAccepted: {
            var res = root.controller.exportProfilesToFile(selectedFile.toString())
            if (res.ok) {
                root.message(i18n("Exported %1 desktop setups to %2.", res.count, res.path), false)
            } else {
                root.message(res.error || i18n("Export failed."), true)
            }
        }
    }

    FileDialog {
        id: importDialog
        title: i18n("Import Desktop Setups")
        fileMode: FileDialog.OpenFile
        nameFilters: [i18n("PlasmaQoL desktop setups (*.json)"), i18n("All files (*)")]
        onAccepted: {
            var res = root.controller.importProfilesFromFile(selectedFile.toString())
            if (res.ok) {
                root.message(i18np("Imported 1 desktop setup.",
                                           "Imported %1 desktop setups.",
                                           res.imported), false)
            } else {
                root.message(res.error || i18n("Import failed."), true)
            }
        }
    }

    // Save current setup as profile dialog
    Controls.Dialog {
        id: saveProfileDialog
        property string profileName: ""

        title: i18n("Save Desktop Setup")
        modal: true
        anchors.centerIn: Controls.Overlay.overlay
        width: Math.min(Controls.Overlay.overlay ? Controls.Overlay.overlay.width - 48 : 440, 440)
        standardButtons: Controls.Dialog.NoButton

        function openPrompt() {
            profileName = ""
            open()
            profileNameField.forceActiveFocus()
        }

        contentItem: ColumnLayout {
            spacing: 12
            Controls.Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                font.pixelSize: 12
                color: Kirigami.Theme.disabledTextColor
                text: i18n("Saves your current %1×%2 grid (%3 desktops), desktop names, wrap-around preference, and Plasma Quick Tiling layout.",
                           root.controller.rows, root.controller.columns, root.controller.desktopCount)
            }
            Controls.TextField {
                id: profileNameField
                Layout.fillWidth: true
                text: saveProfileDialog.profileName
                placeholderText: i18n("e.g. Ultrawide Coding, Work 2×2, Gaming")
                onTextEdited: saveProfileDialog.profileName = text
                onAccepted: {
                    if (saveProfileDialog.profileName.trim().length > 0) {
                        root.controller.saveCurrentAsProfile(saveProfileDialog.profileName)
                        saveProfileDialog.close()
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                Controls.Button {
                    text: i18n("Cancel")
                    onClicked: saveProfileDialog.close()
                }
                Controls.Button {
                    text: i18n("Save Profile")
                    icon.name: "document-save"
                    enabled: saveProfileDialog.profileName.trim().length > 0
                    onClicked: {
                        root.controller.saveCurrentAsProfile(saveProfileDialog.profileName)
                        saveProfileDialog.close()
                    }
                }
            }
        }
    }

    ColumnLayout {
        id: column
        anchors.fill: parent
        anchors.margins: 16
        spacing: 14

        Controls.ToolButton {
            Layout.fillWidth: true
            contentItem: RowLayout {
                Kirigami.Icon {
                    Layout.preferredWidth: Kirigami.Units.iconSizes.small
                    Layout.preferredHeight: Kirigami.Units.iconSizes.small
                    source: root.expanded ? "arrow-down" : "arrow-right"
                }
                Kirigami.Heading {
                    Layout.fillWidth: true
                    level: 3
                    text: i18n("More desktop options")
                }
            }
            Accessible.name: i18n("More desktop options")
            Accessible.checkable: true
            Accessible.checked: root.expanded
            onClicked: root.expanded = !root.expanded
        }

        GridLayout {
            visible: root.expanded
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 16
            rowSpacing: 8

            Controls.Label {
                text: i18n("Rows of desktops")
            }
            RowLayout {
                Controls.SpinBox {
                    from: 1
                    to: Math.max(1, Math.min(6, root.controller.desktopCount))
                    value: root.controller.rows
                    Accessible.name: i18n("Rows of desktops")
                    onValueModified: root.controller.setRows(value)
                }
                Controls.CheckBox {
                    text: i18n("Go from the last desktop to the first")
                    checked: root.controller.wrapAround
                    onToggled: root.controller.setWrapAround(checked)
                }
            }

            Controls.Label {
                text: i18n("Switching animation")
            }
            RowLayout {
                Controls.ComboBox {
                    textRole: "label"
                    valueRole: "id"
                    model: [
                        { id: "slide", label: i18n("Slide") },
                        { id: "fade", label: i18n("Fade") },
                        { id: "cube", label: i18n("Cube") },
                        { id: "none", label: i18n("None") }
                    ]
                    currentIndex: Math.max(0, model.findIndex(item => item.id === root.vp.switchAnimation))
                    Accessible.name: i18n("Switching animation")
                    onActivated: root.controller.updateViewportSettings({ switchAnimation: currentValue })
                }
                Controls.CheckBox {
                    visible: root.vp.switchAnimation === "slide"
                    text: i18n("Move the wallpaper too")
                    checked: !!root.vp.slideBackground
                    onToggled: root.controller.updateViewportSettings({ slideBackground: checked })
                }
            }

            Controls.Label {
                visible: root.vp.switchAnimation === "slide"
                text: i18n("Gap while sliding")
            }
            Controls.SpinBox {
                visible: root.vp.switchAnimation === "slide"
                from: 0
                to: 100
                stepSize: 5
                value: root.vp.slideHorizontalGap ?? 45
                Accessible.name: i18n("Gap while sliding")
                onValueModified: root.controller.updateViewportSettings({
                    slideHorizontalGap: value,
                    slideVerticalGap: value
                })
            }

            Controls.Label {
                text: i18n("Popup when switching")
            }
            RowLayout {
                Controls.CheckBox {
                    text: i18n("Show")
                    checked: !!root.vp.osdEnabled
                    onToggled: root.controller.updateViewportSettings({ osdEnabled: checked })
                }
                Controls.CheckBox {
                    enabled: !!root.vp.osdEnabled
                    text: i18n("Name only")
                    checked: !!root.vp.osdTextOnly
                    onToggled: root.controller.updateViewportSettings({ osdTextOnly: checked })
                }
                Controls.SpinBox {
                    enabled: !!root.vp.osdEnabled
                    from: 250
                    to: 4000
                    stepSize: 250
                    value: root.vp.osdDurationMs ?? 1000
                    textFromValue: value => i18n("%1 ms", value)
                    valueFromText: text => parseInt(text)
                    Accessible.name: i18n("How long the popup stays")
                    onValueModified: root.controller.updateViewportSettings({ osdDurationMs: value })
                }
            }

            Controls.Label {
                text: i18n("Edge for the desktop strip widget")
            }
            Controls.ComboBox {
                textRole: "label"
                valueRole: "id"
                model: [
                    { id: "top", label: i18n("Top") },
                    { id: "bottom", label: i18n("Bottom") },
                    { id: "left", label: i18n("Left") },
                    { id: "right", label: i18n("Right") }
                ]
                currentIndex: Math.max(0, model.findIndex(item => item.id === root.vp.desktopBarEdge))
                Accessible.name: i18n("Edge for the desktop strip widget")
                onActivated: root.controller.updateViewportSettings({ desktopBarEdge: currentValue })
            }
        }

        RowLayout {
            visible: root.expanded
            Layout.fillWidth: true

            Controls.Label {
                Layout.fillWidth: true
                font.bold: true
                text: i18n("Saved setups")
            }
            Controls.Button {
                text: i18n("Save Current Setup")
                icon.name: "document-save"
                onClicked: saveProfileDialog.openPrompt()
            }
            Controls.ToolButton {
                icon.name: "document-import"
                text: i18n("Import setups")
                display: Controls.AbstractButton.IconOnly
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: text
                onClicked: importDialog.open()
            }
            Controls.ToolButton {
                icon.name: "document-export"
                text: i18n("Export setups")
                display: Controls.AbstractButton.IconOnly
                enabled: root.controller.profileCount > 0
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: text
                onClicked: exportDialog.open()
            }
        }

        Controls.Label {
            visible: root.expanded && root.controller.profileCount === 0
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: Kirigami.Theme.disabledTextColor
            text: i18n("A setup keeps your desktops, their names and their snap layouts, so you can switch between them.")
        }

        Repeater {
            model: root.expanded ? root.controller.profiles : []

            RowLayout {
                id: setup
                required property var modelData

                Layout.fillWidth: true

                Controls.Label {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    text: i18np("%2 (1 desktop)", "%2 (%1 desktops)", setup.modelData.desktopCount, setup.modelData.name)
                    textFormat: Text.PlainText
                }
                Controls.Button {
                    text: i18n("Switch To")
                    onClicked: root.controller.applyProfile(setup.modelData.id)
                }
                Controls.ToolButton {
                    icon.name: "edit-delete"
                    text: i18n("Delete setup")
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: hovered
                    Controls.ToolTip.text: text
                    onClicked: root.controller.deleteProfile(setup.modelData.id)
                }
            }
        }
    }
}
