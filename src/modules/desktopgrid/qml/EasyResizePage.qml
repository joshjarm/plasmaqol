// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Item {
    id: root

    required property var controller

    property string bannerText: ""
    property bool bannerIsError: false

    // Selected preset for live visual preview (defaults to first)
    property int selectedIndex: 0

    readonly property var selectedPreset: {
        var list = root.controller ? root.controller.resizePresets : []
        if (!list || list.length === 0) {
            return null
        }
        return list[Math.min(selectedIndex, list.length - 1)]
    }

    /// The first of Meta+Alt+1 to Meta+Alt+9 that no other preset has
    function freeShortcut() {
        const used = controller.resizePresets.map(preset => preset.shortcut)
        return ["1", "2", "3", "4", "5", "6", "7", "8", "9"].map(key => "Meta+Alt+" + key).find(key => !used.includes(key)) ?? ""
    }

    Connections {
        target: root.controller
        function onStatusBannerRequested(message, isError) {
            root.bannerText = message
            root.bannerIsError = isError
        }
        function onWindowSizeCaptured(info) {
            if (!info || !info.width || !info.height) return
            if (!presetDialog.opened) {
                presetDialog.presetId = ""
                presetDialog.presetName = info.suggestedName || ""
                presetDialog.shortcutVal = root.freeShortcut()
                presetDialog.recordingKey = false
            } else if (presetDialog.presetName.trim().length === 0 && info.suggestedName) {
                presetDialog.presetName = info.suggestedName
            }
            presetDialog.isPercentage = false
            presetDialog.widthVal = Math.max(200, Math.min(7680, info.width))
            presetDialog.heightVal = Math.max(200, Math.min(4320, info.height))
            if (info.alignment) {
                presetDialog.positionVal = info.alignment
            }
            if (!presetDialog.opened) {
                presetDialog.open()
            }
        }
    }

    // Add / Edit Window Size Preset Dialog with Live Hotkey Recorder
    Controls.Dialog {
        id: presetDialog
        property string presetId: ""
        property string presetName: ""
        property int widthVal: 1280
        property int heightVal: 720
        property bool isPercentage: false
        property string positionVal: "center"
        property string shortcutVal: "Meta+Alt+1"
        property bool recordingKey: false

        readonly property var positionOptions: [
            { id: "center", label: i18n("Center on monitor") },
            { id: "left", label: i18n("Left edge (vertically centered)") },
            { id: "right", label: i18n("Right edge (vertically centered)") },
            { id: "top-left", label: i18n("Top-Left corner") },
            { id: "top-right", label: i18n("Top-Right corner") },
            { id: "bottom-left", label: i18n("Bottom-Left corner") },
            { id: "bottom-right", label: i18n("Bottom-Right corner") },
            { id: "keep", label: i18n("Keep current position (resize only)") }
        ]

        function positionIndex() {
            for (var i = 0; i < positionOptions.length; ++i) {
                if (positionOptions[i].id === positionVal) {
                    return i
                }
            }
            return 0
        }

        title: presetId.length > 0 ? i18n("Edit Window Size Preset") : i18n("New Window Size Preset")
        modal: true
        anchors.centerIn: Controls.Overlay.overlay
        width: 480
        standardButtons: Controls.Dialog.Cancel | Controls.Dialog.Ok
        onClosed: recordingKey = false

        contentItem: ColumnLayout {
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Controls.Label {
                    Layout.fillWidth: true
                    text: i18n("Preset name:")
                    font.weight: Font.Medium
                }
                Controls.Button {
                    text: root.controller && root.controller.capturingWindow
                        ? i18n("Click any window…")
                        : i18n("Capture From Window")
                    icon.name: "crosshairs"
                    enabled: root.controller && !root.controller.capturingWindow
                    onClicked: root.controller.captureWindowSize()
                }
            }
            Controls.TextField {
                Layout.fillWidth: true
                placeholderText: i18n("e.g. Stream 1080p, Coding 1440×900, Ultrawide Center")
                text: presetDialog.presetName
                onTextEdited: presetDialog.presetName = text
            }

            Controls.CheckBox {
                text: i18n("Use percentage of monitor work area (%) instead of exact pixels")
                checked: presetDialog.isPercentage
                onToggled: {
                    presetDialog.isPercentage = checked
                    if (checked && presetDialog.widthVal > 100) {
                        presetDialog.widthVal = 60
                        presetDialog.heightVal = 90
                    } else if (!checked && presetDialog.widthVal <= 100) {
                        presetDialog.widthVal = 1280
                        presetDialog.heightVal = 720
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.Label { text: i18n("Width:") }
                Controls.SpinBox {
                    from: presetDialog.isPercentage ? 10 : 200
                    to: presetDialog.isPercentage ? 100 : 7680
                    stepSize: presetDialog.isPercentage ? 5 : 40
                    editable: true
                    value: presetDialog.widthVal
                    onValueModified: presetDialog.widthVal = value
                }

                Controls.Label { text: i18n("Height:") }
                Controls.SpinBox {
                    from: presetDialog.isPercentage ? 10 : 200
                    to: presetDialog.isPercentage ? 100 : 4320
                    stepSize: presetDialog.isPercentage ? 5 : 40
                    editable: true
                    value: presetDialog.heightVal
                    onValueModified: presetDialog.heightVal = value
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Controls.Label { text: i18n("Screen alignment:") }
                Controls.ComboBox {
                    Layout.fillWidth: true
                    model: presetDialog.positionOptions
                    textRole: "label"
                    currentIndex: presetDialog.positionIndex()
                    onActivated: function(idx) {
                        presetDialog.positionVal = presetDialog.positionOptions[idx].id
                    }
                }
            }

            Controls.Label { text: i18n("Global hotkey (KWin 6 shortcut):"); font.weight: Font.Medium }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Rectangle {
                    id: recorderBox
                    Layout.fillWidth: true
                    implicitHeight: 38
                    radius: 6
                    focus: presetDialog.recordingKey
                    color: presetDialog.recordingKey
                        ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                  Kirigami.Theme.highlightColor.g,
                                  Kirigami.Theme.highlightColor.b, 0.16)
                        : Kirigami.Theme.backgroundColor
                    border.width: presetDialog.recordingKey ? 2 : 1
                    border.color: presetDialog.recordingKey
                        ? Kirigami.Theme.highlightColor
                        : Qt.rgba(Kirigami.Theme.textColor.r,
                                  Kirigami.Theme.textColor.g,
                                  Kirigami.Theme.textColor.b, 0.22)

                    Controls.Label {
                        anchors.centerIn: parent
                        font.family: presetDialog.recordingKey ? "" : "monospace"
                        font.weight: Font.Medium
                        text: presetDialog.recordingKey
                            ? i18n("Press your key combination now… (Esc to cancel)")
                            : (presetDialog.shortcutVal.length > 0 ? presetDialog.shortcutVal : i18n("None"))
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: {
                            presetDialog.recordingKey = true
                            recorderBox.forceActiveFocus()
                        }
                    }

                    Keys.onPressed: function(event) {
                        if (!presetDialog.recordingKey) {
                            return
                        }
                        if (event.key === Qt.Key_Escape) {
                            presetDialog.recordingKey = false
                            event.accepted = true
                            return
                        }
                        var seq = root.controller.formatKeyEvent(event.key, event.modifiers)
                        if (seq && seq.length > 0) {
                            presetDialog.shortcutVal = seq
                            presetDialog.recordingKey = false
                            event.accepted = true
                        }
                    }
                }

                Controls.Button {
                    text: presetDialog.recordingKey ? i18n("Cancel") : i18n("Record…")
                    icon.name: "input-keyboard-symbolic"
                    onClicked: {
                        presetDialog.recordingKey = !presetDialog.recordingKey
                        if (presetDialog.recordingKey) {
                            recorderBox.forceActiveFocus()
                        }
                    }
                }

                Controls.ToolButton {
                    icon.name: "edit-clear"
                    visible: presetDialog.shortcutVal.length > 0
                    Controls.ToolTip.visible: hovered
                    Controls.ToolTip.text: i18n("Clear hotkey")
                    onClicked: presetDialog.shortcutVal = ""
                }
            }
        }

        onAccepted: {
            root.controller.saveResizePreset({
                id: presetId,
                name: presetName,
                width: widthVal,
                height: heightVal,
                percentage: isPercentage,
                position: positionVal,
                shortcut: shortcutVal
            })
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Header
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.topMargin: 20
            Layout.bottomMargin: 12
            spacing: 12

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Kirigami.Heading {
                    text: i18n("Easy Window Resize")
                    level: 1
                    font.weight: Font.DemiBold
                }

                Controls.Label {
                    text: i18n("Configure multiple custom window sizes and bind each one to a global hotkey")
                    color: Kirigami.Theme.disabledTextColor
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }

            Controls.Button {
                text: root.controller && root.controller.capturingWindow
                    ? i18n("Click any open window…")
                    : i18n("Capture Window Size")
                icon.name: "crosshairs"
                enabled: root.controller && !root.controller.capturingWindow
                onClicked: root.controller.captureWindowSize()
            }

            Controls.Button {
                text: i18n("Add Size Preset")
                icon.name: "list-add"
                highlighted: true
                onClicked: {
                    presetDialog.presetId = ""
                    presetDialog.presetName = ""
                    presetDialog.widthVal = 1280
                    presetDialog.heightVal = 720
                    presetDialog.isPercentage = false
                    presetDialog.positionVal = "center"
                    presetDialog.shortcutVal = root.freeShortcut()
                    presetDialog.recordingKey = false
                    presetDialog.open()
                }
            }

            Controls.Button {
                text: i18n("Reload KWin Hotkeys")
                icon.name: "view-refresh"
                onClicked: root.controller.applyResizePresetsToKWin()
            }
        }

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.bottomMargin: visible ? 10 : 0
            visible: root.bannerText.length > 0
            text: root.bannerText
            type: root.bannerIsError ? Kirigami.MessageType.Error : Kirigami.MessageType.Positive
            showCloseButton: true
            onVisibleChanged: {
                if (!visible) {
                    root.bannerText = ""
                }
            }
        }

        Controls.ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true

            ColumnLayout {
                width: parent.width
                spacing: 16
                Layout.bottomMargin: 24

                // Live Monitor Footprint Preview (1920x1080 reference monitor)
                Rectangle {
                    visible: root.selectedPreset !== null
                    Layout.fillWidth: true
                    Layout.leftMargin: 26
                    Layout.rightMargin: 26
                    implicitHeight: prevCol.implicitHeight + 28
                    radius: 8
                    color: Kirigami.Theme.alternateBackgroundColor
                    border.width: 1
                    border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                          Kirigami.Theme.textColor.g,
                                          Kirigami.Theme.textColor.b, 0.12)

                    ColumnLayout {
                        id: prevCol
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 10

                        RowLayout {
                            Layout.fillWidth: true
                            Controls.Label {
                                font.weight: Font.DemiBold
                                text: root.selectedPreset
                                    ? i18n("Live Preview — %1 (%2)", root.selectedPreset.name, root.selectedPreset.dimensionLabel)
                                    : ""
                                textFormat: Text.PlainText
                            }
                            Item { Layout.fillWidth: true }
                            Controls.Label {
                                font.pixelSize: 12
                                color: Kirigami.Theme.disabledTextColor
                                text: i18n("Reference 16:9 monitor (2560×1440 / 1920×1080)")
                            }
                        }

                        Rectangle {
                            id: previewMonitor
                            Layout.alignment: Qt.AlignHCenter
                            implicitWidth: 440
                            implicitHeight: 248
                            radius: 8
                            color: Qt.darker(Kirigami.Theme.backgroundColor, 1.25)
                            border.width: 2
                            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.22)

                            Rectangle {
                                id: previewWin
                                readonly property var p: root.selectedPreset
                                readonly property real wRatio: p
                                    ? Math.min(1.0, p.percentage ? (p.width / 100.0) : (p.width / 2560.0))
                                    : 0.5
                                readonly property real hRatio: p
                                    ? Math.min(1.0, p.percentage ? (p.height / 100.0) : (p.height / 1440.0))
                                    : 0.5
                                readonly property real innerW: previewMonitor.width - 16
                                readonly property real innerH: previewMonitor.height - 16

                                width: Math.max(48, Math.round(innerW * wRatio))
                                height: Math.max(36, Math.round(innerH * hRatio))
                                x: {
                                    if (!p) return 8
                                    if (p.position === "left" || p.position === "top-left" || p.position === "bottom-left") return 8
                                    if (p.position === "right" || p.position === "top-right" || p.position === "bottom-right") return 8 + innerW - width
                                    return 8 + Math.round((innerW - width) / 2)
                                }
                                y: {
                                    if (!p) return 8
                                    if (p.position === "top-left" || p.position === "top-right") return 8
                                    if (p.position === "bottom-left" || p.position === "bottom-right") return 8 + innerH - height
                                    return 8 + Math.round((innerH - height) / 2)
                                }
                                radius: 6
                                color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                               Kirigami.Theme.highlightColor.g,
                                               Kirigami.Theme.highlightColor.b, 0.30)
                                border.width: 2
                                border.color: Kirigami.Theme.highlightColor

                                Behavior on x { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
                                Behavior on y { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
                                Behavior on width { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
                                Behavior on height { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

                                ColumnLayout {
                                    anchors.centerIn: parent
                                    spacing: 2
                                    Controls.Label {
                                        Layout.alignment: Qt.AlignHCenter
                                        font.weight: Font.DemiBold
                                        font.pixelSize: 12
                                        text: previewWin.p ? previewWin.p.dimensionLabel : ""
                                    }
                                    Controls.Label {
                                        Layout.alignment: Qt.AlignHCenter
                                        font.family: "monospace"
                                        font.pixelSize: 11
                                        color: Kirigami.Theme.highlightColor
                                        text: previewWin.p ? (previewWin.p.shortcut || i18n("No hotkey")) : ""
                                    }
                                }
                            }
                        }
                    }
                }

                // Presets List
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 26
                    Layout.rightMargin: 26
                    spacing: 10

                    Repeater {
                        model: root.controller.resizePresets
                        delegate: Rectangle {
                            required property var modelData
                            required property int index
                            readonly property bool isSel: index === root.selectedIndex

                            Layout.fillWidth: true
                            implicitHeight: rowLay.implicitHeight + 20
                            radius: 8
                            color: Kirigami.Theme.alternateBackgroundColor
                            border.width: isSel ? 2 : 1
                            border.color: isSel
                                ? Kirigami.Theme.highlightColor
                                : Qt.rgba(Kirigami.Theme.textColor.r,
                                          Kirigami.Theme.textColor.g,
                                          Kirigami.Theme.textColor.b, 0.12)

                            MouseArea {
                                anchors.fill: parent
                                onClicked: root.selectedIndex = index
                            }

                            RowLayout {
                                id: rowLay
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 12

                                Kirigami.Icon {
                                    source: "transform-scale"
                                    Layout.preferredWidth: 24
                                    Layout.preferredHeight: 24
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2

                                    Controls.Label {
                                        font.weight: Font.DemiBold
                                        text: modelData.name
                                        textFormat: Text.PlainText
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }

                                    Controls.Label {
                                        font.pixelSize: 12
                                        color: Kirigami.Theme.disabledTextColor
                                        text: i18n("%1 · Alignment: %2", modelData.dimensionLabel, modelData.position)
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                }

                                Rectangle {
                                    visible: (modelData.shortcut || "").length > 0
                                    radius: 4
                                    implicitHeight: 24
                                    implicitWidth: keyBadgeLbl.implicitWidth + 14
                                    color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                   Kirigami.Theme.highlightColor.g,
                                                   Kirigami.Theme.highlightColor.b, 0.16)
                                    border.width: 1
                                    border.color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                          Kirigami.Theme.highlightColor.g,
                                                          Kirigami.Theme.highlightColor.b, 0.4)

                                    Controls.Label {
                                        id: keyBadgeLbl
                                        anchors.centerIn: parent
                                        font.family: "monospace"
                                        font.pixelSize: 12
                                        text: modelData.shortcut
                                    }
                                }

                                Controls.Button {
                                    text: i18n("Edit")
                                    icon.name: "document-edit"
                                    onClicked: {
                                        root.selectedIndex = index
                                        presetDialog.presetId = modelData.id
                                        presetDialog.presetName = modelData.name
                                        presetDialog.widthVal = modelData.width
                                        presetDialog.heightVal = modelData.height
                                        presetDialog.isPercentage = !!modelData.percentage
                                        presetDialog.positionVal = modelData.position || "center"
                                        presetDialog.shortcutVal = modelData.shortcut || ""
                                        presetDialog.recordingKey = false
                                        presetDialog.open()
                                    }
                                }

                                Controls.ToolButton {
                                    icon.name: "edit-delete"
                                    Controls.ToolTip.visible: hovered
                                    Controls.ToolTip.text: i18n("Delete preset")
                                    onClicked: root.controller.deleteResizePreset(modelData.id)
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
