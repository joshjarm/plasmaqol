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

    Connections {
        target: root.controller
        function onStatusBannerRequested(message, isError) {
            root.bannerMessage = message
            root.bannerIsError = isError
        }
    }

    Shortcut {
        sequences: [StandardKey.Refresh]
        onActivated: root.controller.refresh()
    }

    FileDialog {
        id: exportDialog
        title: i18n("Export PlasmaQoL Companion Widgets Selection")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "json"
        nameFilters: [i18n("PlasmaQoL Widgets profiles (*.json)"), i18n("All files (*)")]
        onAccepted: {
            var res = root.controller.exportToFile(selectedFile.toString())
            if (res.ok) {
                root.bannerMessage = i18n("Exported %1 installed companion widget selections to %2.", res.count, res.path)
                root.bannerIsError = false
            } else {
                root.bannerMessage = res.error || i18n("Export failed.")
                root.bannerIsError = true
            }
        }
    }

    FileDialog {
        id: importDialog
        title: i18n("Import PlasmaQoL Companion Widgets Selection")
        fileMode: FileDialog.OpenFile
        nameFilters: [i18n("PlasmaQoL Widgets profiles (*.json)"), i18n("All files (*)")]
        onAccepted: {
            var res = root.controller.importFromFile(selectedFile.toString())
            if (res.ok) {
                root.bannerMessage = i18np("Installed 1 companion widget from profile.",
                                           "Installed %1 companion widgets from profile.",
                                           res.installed)
                root.bannerIsError = false
            } else {
                root.bannerMessage = res.error || i18n("Import failed.")
                root.bannerIsError = true
            }
        }
    }

    // Source inspection dialog so users can audit every widget file before installing
    Controls.Dialog {
        id: inspectDialog
        property string widgetName: ""
        property string widgetId: ""
        property string metadataText: ""
        property string qmlText: ""
        property int activeTab: 0

        title: i18n("Inspect Plasmoid — %1", widgetName)
        modal: true
        anchors.centerIn: Controls.Overlay.overlay
        width: Math.min(Controls.Overlay.overlay ? Controls.Overlay.overlay.width - 48 : 660, 660)
        height: Math.min(Controls.Overlay.overlay ? Controls.Overlay.overlay.height - 48 : 560, 560)
        standardButtons: Controls.Dialog.Close

        function openFor(widgetData) {
            widgetName = widgetData.name || ""
            widgetId = widgetData.id || ""
            metadataText = widgetData.metadataJson || ""
            qmlText = widgetData.mainQml || ""
            activeTab = 0
            open()
        }

        contentItem: ColumnLayout {
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Controls.Button {
                    text: "metadata.json"
                    checkable: true
                    checked: inspectDialog.activeTab === 0
                    onClicked: inspectDialog.activeTab = 0
                }
                Controls.Button {
                    text: "contents/ui/main.qml"
                    checkable: true
                    checked: inspectDialog.activeTab === 1
                    onClicked: inspectDialog.activeTab = 1
                }
                Item { Layout.fillWidth: true }
                Controls.Label {
                    text: inspectDialog.widgetId
                    textFormat: Text.PlainText
                    font.family: "monospace"
                    font.pixelSize: 11
                    color: Kirigami.Theme.disabledTextColor
                }
            }

            Controls.ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true

                Controls.TextArea {
                    readOnly: true
                    font.family: "monospace"
                    font.pixelSize: 12
                    text: inspectDialog.activeTab === 0 ? inspectDialog.metadataText : inspectDialog.qmlText
                    wrapMode: TextEdit.NoWrap
                }
            }
        }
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
            spacing: 10

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Kirigami.Heading {
                    text: i18n("Companion Plasma Widgets")
                    level: 1
                    font.weight: Font.DemiBold
                }

                Controls.Label {
                    text: i18n("Install and manage optional Plasma 6 panel and desktop widgets for PlasmaQoL")
                    color: Kirigami.Theme.disabledTextColor
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }

            Controls.Button {
                text: i18n("Install All")
                icon.name: "list-add"
                highlighted: root.controller.installedCompanionCount < root.controller.companionCount
                enabled: root.controller.installedCompanionCount < root.controller.companionCount
                onClicked: root.controller.installAllCompanions()
            }

            Controls.ToolButton {
                id: ioBtn
                icon.name: "document-export"
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: i18n("Export or import companion widget selection")
                onClicked: ioMenu.popup(ioBtn, 0, ioBtn.height)

                Controls.Menu {
                    id: ioMenu
                    Controls.MenuItem {
                        text: i18n("Export installed widgets to JSON…")
                        icon.name: "document-export"
                        onTriggered: exportDialog.open()
                    }
                    Controls.MenuItem {
                        text: i18n("Import & install widgets from JSON…")
                        icon.name: "document-import"
                        onTriggered: importDialog.open()
                    }
                    Controls.MenuSeparator {}
                    Controls.MenuItem {
                        text: i18n("Uninstall all PlasmaQoL widgets")
                        icon.name: "edit-delete"
                        enabled: root.controller.installedCompanionCount > 0
                        onTriggered: root.controller.uninstallAllCompanions()
                    }
                }
            }

            Controls.ToolButton {
                icon.name: "view-refresh"
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: i18n("Rescan user plasmoids (F5)")
                onClicked: root.controller.refresh()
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

        Controls.ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth

            ColumnLayout {
                width: parent.width
                spacing: 14

                // Quick tip card
                Rectangle {
                    Layout.fillWidth: true
                    Layout.leftMargin: 26
                    Layout.rightMargin: 26
                    implicitHeight: tipRow.implicitHeight + 20
                    radius: 10
                    color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                   Kirigami.Theme.highlightColor.g,
                                   Kirigami.Theme.highlightColor.b, 0.1)
                    border.width: 1
                    border.color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                          Kirigami.Theme.highlightColor.g,
                                          Kirigami.Theme.highlightColor.b, 0.25)

                    RowLayout {
                        id: tipRow
                        anchors.fill: parent
                        anchors.leftMargin: 14
                        anchors.rightMargin: 14
                        anchors.topMargin: 10
                        anchors.bottomMargin: 10
                        spacing: 12

                        Kirigami.Icon {
                            Layout.preferredWidth: 22
                            Layout.preferredHeight: 22
                            source: "dialog-information"
                        }

                        Controls.Label {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            font.pixelSize: 12
                            text: i18n("After installing a widget below, right-click any Plasma panel or desktop → Enter Edit Mode → Add Widgets… and search \"PlasmaQoL\".")
                        }

                        Controls.Button {
                            text: i18n("Open Folder")
                            icon.name: "folder-open"
                            flat: true
                            onClicked: root.controller.openPlasmoidsFolder()
                        }
                    }
                }

                // 1) Bundled Companion Plasmoids Catalog
                Rectangle {
                    Layout.fillWidth: true
                    Layout.leftMargin: 26
                    Layout.rightMargin: 26
                    implicitHeight: catCol.implicitHeight + 28
                    radius: 10
                    color: Kirigami.Theme.alternateBackgroundColor
                    border.width: 1
                    border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                          Kirigami.Theme.textColor.g,
                                          Kirigami.Theme.textColor.b, 0.12)

                    ColumnLayout {
                        id: catCol
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 10

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Kirigami.Icon {
                                Layout.preferredWidth: 18
                                Layout.preferredHeight: 18
                                source: "plasma-symbolic"
                            }

                            Controls.Label {
                                text: i18n("PlasmaQoL Companion Plasmoids (%1 / %2 installed)",
                                           root.controller.installedCompanionCount,
                                           root.controller.companionCount)
                                font.weight: Font.DemiBold
                                Layout.fillWidth: true
                            }
                        }

                        Repeater {
                            model: root.controller.companionWidgets

                            delegate: Rectangle {
                                id: wCard
                                required property var modelData

                                Layout.fillWidth: true
                                implicitHeight: Math.max(82, wRow.implicitHeight + 20)
                                radius: 8
                                color: Kirigami.Theme.backgroundColor
                                border.width: modelData.installed ? 2 : 1
                                border.color: modelData.installed
                                    ? Kirigami.Theme.positiveTextColor
                                    : Qt.rgba(Kirigami.Theme.textColor.r,
                                              Kirigami.Theme.textColor.g,
                                              Kirigami.Theme.textColor.b, 0.12)

                                RowLayout {
                                    id: wRow
                                    anchors.fill: parent
                                    anchors.leftMargin: 14
                                    anchors.rightMargin: 12
                                    anchors.topMargin: 10
                                    anchors.bottomMargin: 10
                                    spacing: 12

                                    Rectangle {
                                        Layout.preferredWidth: 40
                                        Layout.preferredHeight: 40
                                        radius: 8
                                        color: wCard.modelData.installed
                                            ? Qt.rgba(Kirigami.Theme.positiveTextColor.r,
                                                      Kirigami.Theme.positiveTextColor.g,
                                                      Kirigami.Theme.positiveTextColor.b, 0.16)
                                            : Qt.rgba(Kirigami.Theme.textColor.r,
                                                      Kirigami.Theme.textColor.g,
                                                      Kirigami.Theme.textColor.b, 0.08)

                                        Kirigami.Icon {
                                            anchors.centerIn: parent
                                            width: 22
                                            height: 22
                                            source: wCard.modelData.iconName
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 3

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 6

                                            Controls.Label {
                                                text: wCard.modelData.name
                                                textFormat: Text.PlainText
                                                font.weight: Font.DemiBold
                                                elide: Text.ElideRight
                                            }

                                            Rectangle {
                                                radius: 10
                                                implicitHeight: 20
                                                implicitWidth: stLbl.implicitWidth + 12
                                                color: wCard.modelData.installed
                                                    ? Qt.rgba(Kirigami.Theme.positiveTextColor.r,
                                                              Kirigami.Theme.positiveTextColor.g,
                                                              Kirigami.Theme.positiveTextColor.b, 0.18)
                                                    : Qt.rgba(Kirigami.Theme.textColor.r,
                                                              Kirigami.Theme.textColor.g,
                                                              Kirigami.Theme.textColor.b, 0.08)
                                                Controls.Label {
                                                    id: stLbl
                                                    anchors.centerIn: parent
                                                    text: wCard.modelData.installed
                                                        ? (wCard.modelData.updateAvailable ? i18n("Update Available") : i18n("Installed"))
                                                        : i18n("Available")
                                                    font.pixelSize: 11
                                                    font.weight: Font.DemiBold
                                                    color: wCard.modelData.installed ? Kirigami.Theme.positiveTextColor
                                                                                     : Kirigami.Theme.disabledTextColor
                                                }
                                            }

                                            Rectangle {
                                                radius: 4
                                                implicitHeight: 20
                                                implicitWidth: verLbl.implicitWidth + 10
                                                color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                               Kirigami.Theme.textColor.g,
                                                               Kirigami.Theme.textColor.b, 0.06)
                                                Controls.Label {
                                                    id: verLbl
                                                    anchors.centerIn: parent
                                                    text: "v" + wCard.modelData.version
                                                    font.pixelSize: 11
                                                    color: Kirigami.Theme.disabledTextColor
                                                }
                                            }

                                            Item { Layout.fillWidth: true }
                                        }

                                        Controls.Label {
                                            Layout.fillWidth: true
                                            font.pixelSize: 12
                                            color: Kirigami.Theme.disabledTextColor
                                            wrapMode: Text.WordWrap
                                            text: wCard.modelData.description
                                            textFormat: Text.PlainText
                                        }

                                        Controls.Label {
                                            Layout.fillWidth: true
                                            font.family: "monospace"
                                            font.pixelSize: 11
                                            color: Kirigami.Theme.disabledTextColor
                                            elide: Text.ElideRight
                                            text: wCard.modelData.id
                                            textFormat: Text.PlainText
                                        }
                                    }

                                    RowLayout {
                                        spacing: 6

                                        Controls.ToolButton {
                                            icon.name: "code-context"
                                            Controls.ToolTip.visible: hovered
                                            Controls.ToolTip.text: i18n("Inspect widget metadata.json & QML source")
                                            onClicked: inspectDialog.openFor(wCard.modelData)
                                        }

                                        Controls.Button {
                                            text: wCard.modelData.installed
                                                ? (wCard.modelData.updateAvailable ? i18n("Update") : i18n("Reinstall"))
                                                : i18n("Install")
                                            icon.name: wCard.modelData.installed ? "view-refresh" : "download"
                                            highlighted: !wCard.modelData.installed || !!wCard.modelData.updateAvailable
                                            onClicked: root.controller.installWidget(wCard.modelData.id)
                                        }

                                        Controls.Button {
                                            visible: !!wCard.modelData.installed
                                            text: i18n("Uninstall")
                                            icon.name: "edit-delete"
                                            onClicked: root.controller.uninstallWidget(wCard.modelData.id)
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // 2) User-Installed Plasmoids Inventory
                Rectangle {
                    Layout.fillWidth: true
                    Layout.leftMargin: 26
                    Layout.rightMargin: 26
                    Layout.bottomMargin: 16
                    implicitHeight: invCol.implicitHeight + 28
                    radius: 10
                    color: Kirigami.Theme.alternateBackgroundColor
                    border.width: 1
                    border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                          Kirigami.Theme.textColor.g,
                                          Kirigami.Theme.textColor.b, 0.12)

                    ColumnLayout {
                        id: invCol
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 10

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Kirigami.Icon {
                                Layout.preferredWidth: 18
                                Layout.preferredHeight: 18
                                source: "folder-favorites"
                            }

                            Controls.Label {
                                text: i18n("Installed User Plasmoids (%1)", root.controller.totalUserPlasmoidCount)
                                font.weight: Font.DemiBold
                                Layout.fillWidth: true
                            }
                        }

                        Controls.Label {
                            visible: root.controller.totalUserPlasmoidCount === 0
                            font.pixelSize: 12
                            color: Kirigami.Theme.disabledTextColor
                            text: i18n("No user-installed widgets in ~/.local/share/plasma/plasmoids/ yet.")
                        }

                        Repeater {
                            model: root.controller.installedPlasmoids

                            delegate: Rectangle {
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: 54
                                radius: 8
                                color: Kirigami.Theme.backgroundColor
                                border.width: 1
                                border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                      Kirigami.Theme.textColor.g,
                                                      Kirigami.Theme.textColor.b, 0.1)

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 10
                                    spacing: 10

                                    Kirigami.Icon {
                                        Layout.preferredWidth: 22
                                        Layout.preferredHeight: 22
                                        source: modelData.iconName
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 1
                                        RowLayout {
                                            spacing: 6
                                            Controls.Label {
                                                text: modelData.name
                                                textFormat: Text.PlainText
                                                font.weight: Font.Medium
                                            }
                                            Rectangle {
                                                visible: !!modelData.isCompanion
                                                radius: 8
                                                implicitHeight: 18
                                                implicitWidth: pqLbl.implicitWidth + 10
                                                color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                               Kirigami.Theme.highlightColor.g,
                                                               Kirigami.Theme.highlightColor.b, 0.16)
                                                Controls.Label {
                                                    id: pqLbl
                                                    anchors.centerIn: parent
                                                    text: "PlasmaQoL"
                                                    font.pixelSize: 10
                                                    font.weight: Font.DemiBold
                                                    color: Kirigami.Theme.highlightColor
                                                }
                                            }
                                        }
                                        Controls.Label {
                                            font.family: "monospace"
                                            font.pixelSize: 11
                                            color: Kirigami.Theme.disabledTextColor
                                            text: modelData.id + " · v" + modelData.version
                                            textFormat: Text.PlainText
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                    }

                                    Controls.ToolButton {
                                        icon.name: "edit-delete"
                                        Controls.ToolTip.visible: hovered
                                        Controls.ToolTip.text: i18n("Remove user widget")
                                        onClicked: root.controller.uninstallWidget(modelData.id)
                                    }
                                }
                            }
                        }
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
                    text: i18n("%1 / %2 companion widgets installed · %3 total user plasmoids",
                               root.controller.installedCompanionCount,
                               root.controller.companionCount,
                               root.controller.totalUserPlasmoidCount)
                }

                Item { Layout.fillWidth: true }

                Controls.Label {
                    font.pixelSize: 12
                    color: Kirigami.Theme.disabledTextColor
                    text: i18n("Installed safely in ~/.local/share/plasma/plasmoids (no root required)")
                }
            }
        }
    }
}
