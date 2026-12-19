// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Item {
    id: root

    property var controller
    property string bannerMessage: ""
    property bool bannerIsError: false
    property bool globalExpanded: true

    function choiceIndex(choices, currentId) {
        if (!choices) {
            return 0
        }
        for (var i = 0; i < choices.length; ++i) {
            if (choices[i].id === currentId) {
                return i
            }
        }
        return 0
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
        onActivated: editDialog.openNew("borderless")
    }

    Shortcut {
        sequences: [StandardKey.Refresh]
        onActivated: root.controller.refresh()
    }

    FileDialog {
        id: exportDialog
        title: i18n("Export Title Bar Rules & Settings")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "json"
        nameFilters: [i18n("PlasmaQoL Title Bars profiles (*.json)"), i18n("All files (*)")]
        onAccepted: {
            var res = root.controller.exportToFile(selectedFile.toString())
            if (res.ok) {
                root.bannerMessage = i18n("Exported Title Bars profile (%1 rules) to %2.", res.count, res.path)
                root.bannerIsError = false
            } else {
                root.bannerMessage = res.error || i18n("Export failed.")
                root.bannerIsError = true
            }
        }
    }

    FileDialog {
        id: importDialog
        title: i18n("Import Title Bar Rules & Settings")
        fileMode: FileDialog.OpenFile
        nameFilters: [i18n("PlasmaQoL Title Bars profiles (*.json)"), i18n("All files (*)")]
        onAccepted: {
            var res = root.controller.importFromFile(selectedFile.toString())
            if (res.ok) {
                root.bannerMessage = i18np("Imported 1 window rule and reloaded KWin.",
                                           "Imported %1 window rules and reloaded KWin.",
                                           res.applied)
                root.bannerIsError = false
            } else {
                root.bannerMessage = res.error || i18n("Import failed.")
                root.bannerIsError = true
            }
        }
    }

    EditTitleBarRuleDialog {
        id: editDialog
        controller: root.controller
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Page header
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
                    text: i18n("Title Bars & Decorations")
                    level: 1
                    font.weight: Font.DemiBold
                }

                Controls.Label {
                    text: i18n("Per-app title bar rules and Breeze decoration tweaks applied live via KWin")
                    color: Kirigami.Theme.disabledTextColor
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }

            Controls.Button {
                text: i18n("Add Rule")
                icon.name: "list-add"
                highlighted: true
                onClicked: editDialog.openNew("borderless")
            }

            Controls.ToolButton {
                id: ioBtn
                icon.name: "document-export"
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: i18n("Export or import Title Bars profile")
                onClicked: ioMenu.popup(ioBtn, 0, ioBtn.height)

                Controls.Menu {
                    id: ioMenu
                    Controls.MenuItem {
                        text: i18n("Export settings & rules to JSON…")
                        icon.name: "document-export"
                        onTriggered: exportDialog.open()
                    }
                    Controls.MenuItem {
                        text: i18n("Import settings & rules from JSON…")
                        icon.name: "document-import"
                        onTriggered: importDialog.open()
                    }
                }
            }

            Controls.ToolButton {
                icon.name: "view-refresh"
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: i18n("Reload KWin rules & settings (Ctrl+R)")
                onClicked: root.controller.refresh()
            }
        }

        // Global KWin & Breeze quick settings card
        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.bottomMargin: 12
            implicitHeight: globalCol.implicitHeight + 24
            radius: 10
            color: Kirigami.Theme.alternateBackgroundColor
            border.width: 1
            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                  Kirigami.Theme.textColor.g,
                                  Kirigami.Theme.textColor.b, 0.12)

            ColumnLayout {
                id: globalCol
                anchors.fill: parent
                anchors.margins: 12
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Kirigami.Icon {
                        Layout.preferredWidth: 18
                        Layout.preferredHeight: 18
                        source: "preferences-system-windows"
                    }

                    Controls.Label {
                        text: i18n("Global KWin & Breeze Title Bar Settings")
                        font.weight: Font.DemiBold
                        Layout.fillWidth: true
                    }

                    Controls.ToolButton {
                        icon.name: root.globalExpanded ? "arrow-up" : "arrow-down"
                        Controls.ToolTip.visible: hovered
                        Controls.ToolTip.text: root.globalExpanded ? i18n("Collapse global settings")
                                                                   : i18n("Expand global settings")
                        onClicked: root.globalExpanded = !root.globalExpanded
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.globalExpanded
                    spacing: 10

                    // Signature QoL toggle: BorderlessMaximizedWindows
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Controls.Label {
                                text: i18n("Hide title bars on maximized windows")
                                font.weight: Font.Medium
                            }
                            Controls.Label {
                                text: i18n("Sets BorderlessMaximizedWindows=true in kwinrc so maximized windows reclaim vertical space.")
                                font.pixelSize: 12
                                color: Kirigami.Theme.disabledTextColor
                                elide: Text.ElideRight
                                Layout.fillWidth: true
                            }
                        }

                        Controls.Switch {
                            checked: root.controller.borderlessMaximized
                            onToggled: root.controller.borderlessMaximized = checked
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 3
                            Controls.Label {
                                text: i18n("Window border size")
                                font.pixelSize: 12
                                color: Kirigami.Theme.disabledTextColor
                            }
                            Controls.ComboBox {
                                Layout.fillWidth: true
                                model: root.controller.borderSizeChoices
                                textRole: "label"
                                valueRole: "id"
                                currentIndex: root.choiceIndex(root.controller.borderSizeChoices,
                                                               root.controller.borderSize)
                                onActivated: function(idx) {
                                    var item = root.controller.borderSizeChoices[idx]
                                    if (item) {
                                        root.controller.borderSize = item.id
                                    }
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 3
                            Controls.Label {
                                text: i18n("Breeze title alignment")
                                font.pixelSize: 12
                                color: Kirigami.Theme.disabledTextColor
                            }
                            Controls.ComboBox {
                                Layout.fillWidth: true
                                model: root.controller.titleAlignmentChoices
                                textRole: "label"
                                valueRole: "id"
                                currentIndex: root.choiceIndex(root.controller.titleAlignmentChoices,
                                                               root.controller.titleAlignment)
                                onActivated: function(idx) {
                                    var item = root.controller.titleAlignmentChoices[idx]
                                    if (item) {
                                        root.controller.titleAlignment = item.id
                                    }
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 3
                            Controls.Label {
                                text: i18n("Breeze button size")
                                font.pixelSize: 12
                                color: Kirigami.Theme.disabledTextColor
                            }
                            Controls.ComboBox {
                                Layout.fillWidth: true
                                model: root.controller.buttonSizeChoices
                                textRole: "label"
                                valueRole: "id"
                                currentIndex: root.choiceIndex(root.controller.buttonSizeChoices,
                                                               root.controller.buttonSize)
                                onActivated: function(idx) {
                                    var item = root.controller.buttonSizeChoices[idx]
                                    if (item) {
                                        root.controller.buttonSize = item.id
                                    }
                                }
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 18

                        Controls.CheckBox {
                            text: i18n("Draw border on maximized windows")
                            checked: root.controller.drawBorderOnMaximized
                            onToggled: root.controller.drawBorderOnMaximized = checked
                        }

                        Controls.CheckBox {
                            text: i18n("Draw Breeze title bar gradient")
                            checked: root.controller.drawBackgroundGradient
                            onToggled: root.controller.drawBackgroundGradient = checked
                        }

                        Item { Layout.fillWidth: true }
                    }
                }
            }
        }

        // Filter chips + search bar
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.bottomMargin: 12
            spacing: 8

            Repeater {
                model: [
                    { id: "all", label: i18n("All Rules"), count: root.controller.totalCount },
                    { id: "titlebar", label: i18n("Title Bar Rules"), count: root.controller.titleBarCount },
                    { id: "borderless", label: i18n("Borderless"), count: root.controller.borderlessCount }
                ]

                delegate: Controls.AbstractButton {
                    id: chip
                    required property var modelData
                    readonly property bool selected: root.controller.filterMode === modelData.id

                    implicitHeight: 30
                    leftPadding: 12
                    rightPadding: 12
                    onClicked: root.controller.filterMode = modelData.id

                    background: Rectangle {
                        radius: 15
                        color: chip.selected
                            ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                      Kirigami.Theme.highlightColor.g,
                                      Kirigami.Theme.highlightColor.b, 0.18)
                            : (chip.hovered
                                ? Qt.rgba(Kirigami.Theme.textColor.r,
                                          Kirigami.Theme.textColor.g,
                                          Kirigami.Theme.textColor.b, 0.08)
                                : "transparent")
                        border.width: 1
                        border.color: chip.selected
                            ? Kirigami.Theme.highlightColor
                            : Qt.rgba(Kirigami.Theme.textColor.r,
                                      Kirigami.Theme.textColor.g,
                                      Kirigami.Theme.textColor.b, 0.16)
                    }

                    contentItem: RowLayout {
                        spacing: 6
                        Controls.Label {
                            text: chip.modelData.label
                            font.pixelSize: 12
                            font.weight: chip.selected ? Font.DemiBold : Font.Normal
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

            Kirigami.SearchField {
                Layout.preferredWidth: 250
                placeholderText: i18n("Search app class, rule, or theme")
                text: root.controller.searchQuery
                onTextChanged: root.controller.searchQuery = text
            }
        }

        // Inline banner
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.bottomMargin: visible ? 10 : 0
            visible: root.bannerMessage.length > 0
            text: root.bannerMessage
            type: root.bannerIsError ? Kirigami.MessageType.Error : Kirigami.MessageType.Information
            showCloseButton: true
            onVisibleChanged: {
                if (!visible) root.bannerMessage = ""
            }
        }

        // Virtualized list of per-app KWin rules
        ListView {
            id: listView
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            clip: true
            spacing: 8
            model: root.controller.model
            Controls.ScrollBar.vertical: Controls.ScrollBar {}

            delegate: Rectangle {
                id: card
                required property string ruleId
                required property string description
                required property string wmClass
                required property int wmClassMatch
                required property bool wmClassComplete
                required property string title
                required property int titleMatch
                required property int windowTypes
                required property int noBorderRule
                required property bool noBorder
                required property int decoColorRule
                required property string decoColor
                required property int aboveRule
                required property bool above
                required property int skipTaskbarRule
                required property bool skipTaskbar
                required property int opacityActiveRule
                required property int opacityActive
                required property int opacityInactiveRule
                required property int opacityInactive
                required property bool isBorderless
                required property bool forcesTitleBar
                required property string matchLabel
                required property string summaryLine

                width: listView.width - 10
                implicitHeight: Math.max(72, rowLayout.implicitHeight + 20)
                radius: 8
                color: Kirigami.Theme.alternateBackgroundColor
                border.width: 1
                border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                      Kirigami.Theme.textColor.g,
                                      Kirigami.Theme.textColor.b, 0.12)

                RowLayout {
                    id: rowLayout
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 12
                    anchors.topMargin: 10
                    anchors.bottomMargin: 10
                    spacing: 12

                    Rectangle {
                        Layout.preferredWidth: 36
                        Layout.preferredHeight: 36
                        radius: 8
                        color: card.isBorderless
                            ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                      Kirigami.Theme.highlightColor.g,
                                      Kirigami.Theme.highlightColor.b, 0.16)
                            : Qt.rgba(Kirigami.Theme.textColor.r,
                                      Kirigami.Theme.textColor.g,
                                      Kirigami.Theme.textColor.b, 0.08)

                        Kirigami.Icon {
                            anchors.centerIn: parent
                            width: 20
                            height: 20
                            source: card.isBorderless ? "view-fullscreen" : "window-symbolic"
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 3

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Controls.Label {
                                text: card.description
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                                Layout.maximumWidth: 280
                            }

                            Rectangle {
                                visible: card.isBorderless
                                radius: 10
                                implicitHeight: 20
                                implicitWidth: blLbl.implicitWidth + 12
                                color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                               Kirigami.Theme.highlightColor.g,
                                               Kirigami.Theme.highlightColor.b, 0.18)
                                Controls.Label {
                                    id: blLbl
                                    anchors.centerIn: parent
                                    text: i18n("Borderless")
                                    font.pixelSize: 11
                                    font.weight: Font.DemiBold
                                    color: Kirigami.Theme.highlightColor
                                }
                            }

                            Rectangle {
                                visible: card.forcesTitleBar
                                radius: 10
                                implicitHeight: 20
                                implicitWidth: ftLbl.implicitWidth + 12
                                color: Qt.rgba(Kirigami.Theme.positiveTextColor.r,
                                               Kirigami.Theme.positiveTextColor.g,
                                               Kirigami.Theme.positiveTextColor.b, 0.18)
                                Controls.Label {
                                    id: ftLbl
                                    anchors.centerIn: parent
                                    text: i18n("Force Titlebar")
                                    font.pixelSize: 11
                                    font.weight: Font.DemiBold
                                    color: Kirigami.Theme.positiveTextColor
                                }
                            }

                            Rectangle {
                                visible: card.decoColorRule > 0 && card.decoColor.length > 0
                                radius: 4
                                implicitHeight: 20
                                implicitWidth: themeLbl.implicitWidth + 12
                                color: Qt.rgba(Kirigami.Theme.textColor.r,
                                               Kirigami.Theme.textColor.g,
                                               Kirigami.Theme.textColor.b, 0.08)
                                Controls.Label {
                                    id: themeLbl
                                    anchors.centerIn: parent
                                    text: card.decoColor
                                    font.pixelSize: 11
                                    color: Kirigami.Theme.disabledTextColor
                                }
                            }

                            Item { Layout.fillWidth: true }
                        }

                        Controls.Label {
                            Layout.fillWidth: true
                            font.pixelSize: 12
                            font.family: "monospace"
                            color: Kirigami.Theme.disabledTextColor
                            elide: Text.ElideRight
                            text: card.matchLabel
                        }

                        Controls.Label {
                            Layout.fillWidth: true
                            font.pixelSize: 12
                            color: Kirigami.Theme.disabledTextColor
                            elide: Text.ElideRight
                            text: card.summaryLine
                        }
                    }

                    RowLayout {
                        spacing: 6

                        Controls.Button {
                            text: card.isBorderless ? i18n("Show Titlebar") : i18n("Hide Titlebar")
                            icon.name: card.isBorderless ? "view-restore" : "view-fullscreen"
                            onClicked: root.controller.toggleNoBorder(card.ruleId)
                        }

                        Controls.Button {
                            text: i18n("Edit")
                            icon.name: "document-edit"
                            onClicked: editDialog.openForRule({
                                ruleId: card.ruleId,
                                description: card.description,
                                wmClass: card.wmClass,
                                wmClassMatch: card.wmClassMatch,
                                wmClassComplete: card.wmClassComplete,
                                title: card.title,
                                titleMatch: card.titleMatch,
                                windowTypes: card.windowTypes,
                                noBorderRule: card.noBorderRule,
                                noBorder: card.noBorder,
                                decoColorRule: card.decoColorRule,
                                decoColor: card.decoColor,
                                aboveRule: card.aboveRule,
                                above: card.above,
                                skipTaskbarRule: card.skipTaskbarRule,
                                skipTaskbar: card.skipTaskbar,
                                opacityActiveRule: card.opacityActiveRule,
                                opacityActive: card.opacityActive,
                                opacityInactiveRule: card.opacityInactiveRule,
                                opacityInactive: card.opacityInactive
                            })
                        }

                        Controls.ToolButton {
                            id: moreBtn
                            icon.name: "overflow-menu"
                            Controls.ToolTip.visible: hovered
                            Controls.ToolTip.text: i18n("More rule actions")
                            onClicked: moreMenu.popup(moreBtn, 0, moreBtn.height)

                            Controls.Menu {
                                id: moreMenu
                                Controls.MenuItem {
                                    text: i18n("Duplicate rule")
                                    icon.name: "edit-copy"
                                    onTriggered: root.controller.duplicateRule(card.ruleId)
                                }
                                Controls.MenuItem {
                                    text: i18n("Delete rule")
                                    icon.name: "edit-delete"
                                    onTriggered: root.controller.deleteRule(card.ruleId)
                                }
                            }
                        }
                    }
                }
            }

            // Helpful empty state
            ColumnLayout {
                anchors.centerIn: parent
                visible: listView.count === 0
                spacing: 10

                Kirigami.Icon {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: 42
                    Layout.preferredHeight: 42
                    source: "window-symbolic"
                    color: Kirigami.Theme.disabledTextColor
                }

                Controls.Label {
                    Layout.alignment: Qt.AlignHCenter
                    font.weight: Font.DemiBold
                    text: root.controller.totalCount === 0
                        ? i18n("No per-app title bar rules yet")
                        : i18n("No rules match your current filter")
                }

                Controls.Label {
                    Layout.alignment: Qt.AlignHCenter
                    font.pixelSize: 12
                    color: Kirigami.Theme.disabledTextColor
                    text: root.controller.totalCount === 0
                        ? i18n("Create a quick rule to hide title bars, force Breeze decorations, or set per-app themes.")
                        : i18n("Try clearing your search or switching to All Rules.")
                }

                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    visible: root.controller.totalCount === 0
                    spacing: 8

                    Controls.Button {
                        text: i18n("Borderless App")
                        icon.name: "view-fullscreen"
                        onClicked: editDialog.openNew("borderless")
                    }

                    Controls.Button {
                        text: i18n("Force Native Titlebar")
                        icon.name: "window-symbolic"
                        onClicked: editDialog.openNew("force-titlebar")
                    }

                    Controls.Button {
                        text: i18n("Floating PiP")
                        icon.name: "window-pin"
                        onClicked: editDialog.openNew("pip")
                    }
                }
            }
        }

        // Bottom status strip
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
                    text: i18n("%1 rules · %2 title bar · %3 borderless",
                               root.controller.totalCount,
                               root.controller.titleBarCount,
                               root.controller.borderlessCount)
                }

                Item { Layout.fillWidth: true }

                Controls.Label {
                    font.pixelSize: 12
                    color: Kirigami.Theme.disabledTextColor
                    text: i18n("Saved in ~/.config/kwinrulesrc & breezerc · live KWin reload")
                }
            }
        }
    }
}
