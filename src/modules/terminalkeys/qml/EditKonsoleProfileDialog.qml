// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Controls.Dialog {
    id: root

    property var controller
    property bool isEditing: false
    property string fileNameValue: ""
    property string nameValue: ""
    property string commandValue: ""
    property string directoryValue: ""
    property string colorSchemeValue: "Breeze"
    property string fontFamilyValue: "Monospace"
    property int fontSizeValue: 11
    property int cursorShapeValue: 0
    property bool blinkingCursorValue: false
    property int historyModeValue: 1
    property int historySizeValue: 10000
    property int terminalMarginValue: 1
    property bool setAsDefaultValue: false

    title: isEditing ? i18n("Edit Konsole Profile") : i18n("New Konsole Profile")
    modal: true
    anchors.centerIn: Controls.Overlay.overlay
    width: Math.min(Controls.Overlay.overlay ? Controls.Overlay.overlay.width - 48 : 540, 540)
    height: Math.min(Controls.Overlay.overlay ? Controls.Overlay.overlay.height - 48 : 620, 620)
    standardButtons: Controls.Dialog.NoButton

    function openNew() {
        isEditing = false
        fileNameValue = ""
        nameValue = ""
        commandValue = ""
        directoryValue = ""
        colorSchemeValue = "Breeze"
        fontFamilyValue = "Monospace"
        fontSizeValue = 11
        cursorShapeValue = 0
        blinkingCursorValue = false
        historyModeValue = 1
        historySizeValue = 10000
        terminalMarginValue = 2
        setAsDefaultValue = false
        open()
    }

    function openForProfile(data) {
        isEditing = true
        fileNameValue = data.fileName || ""
        nameValue = data.name || ""
        commandValue = data.command || ""
        directoryValue = data.directory || ""
        colorSchemeValue = data.colorScheme || "Breeze"
        fontFamilyValue = data.fontFamily || "Monospace"
        fontSizeValue = data.fontSize || 11
        cursorShapeValue = data.cursorShape !== undefined ? data.cursorShape : 0
        blinkingCursorValue = !!data.blinkingCursor
        historyModeValue = data.historyMode !== undefined ? data.historyMode : 1
        historySizeValue = data.historySize || 10000
        terminalMarginValue = data.terminalMargin !== undefined ? data.terminalMargin : 1
        setAsDefaultValue = !!data.isDefault
        open()
    }

    function schemeIndex() {
        if (!root.controller || !root.controller.colorSchemeChoices) {
            return 0
        }
        var list = root.controller.colorSchemeChoices
        for (var i = 0; i < list.length; ++i) {
            if (list[i] === root.colorSchemeValue) {
                return i
            }
        }
        return 0
    }

    contentItem: ColumnLayout {
        spacing: 12

        Controls.ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth

            ColumnLayout {
                width: parent.width
                spacing: 12

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Controls.Label { text: i18n("Profile name"); font.weight: Font.Medium }
                    Controls.TextField {
                        Layout.fillWidth: true
                        placeholderText: i18n("e.g. Dev Distrobox, Coding Dark, Server SSH")
                        text: root.nameValue
                        onTextEdited: root.nameValue = text
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Controls.Label { text: i18n("Command (optional)"); font.weight: Font.Medium }
                    Controls.TextField {
                        Layout.fillWidth: true
                        placeholderText: i18n("Leave blank for default login shell (e.g. distrobox enter dev)")
                        text: root.commandValue
                        onTextEdited: root.commandValue = text
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Controls.Label { text: i18n("Initial directory (optional)"); font.weight: Font.Medium }
                    Controls.TextField {
                        Layout.fillWidth: true
                        placeholderText: i18n("e.g. /home/user/Projects")
                        text: root.directoryValue
                        onTextEdited: root.directoryValue = text
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        Controls.Label { text: i18n("Color scheme"); font.weight: Font.Medium }
                        Controls.ComboBox {
                            Layout.fillWidth: true
                            model: root.controller ? root.controller.colorSchemeChoices : ["Breeze"]
                            currentIndex: root.schemeIndex()
                            onActivated: function(idx) {
                                var list = root.controller.colorSchemeChoices
                                if (list && list[idx]) {
                                    root.colorSchemeValue = list[idx]
                                }
                            }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        Controls.Label { text: i18n("Cursor shape"); font.weight: Font.Medium }
                        Controls.ComboBox {
                            Layout.fillWidth: true
                            model: [i18n("Block"), i18n("I-Beam"), i18n("Underline")]
                            currentIndex: root.cursorShapeValue
                            onActivated: function(idx) { root.cursorShapeValue = idx }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        Controls.Label { text: i18n("Font family"); font.weight: Font.Medium }
                        Controls.TextField {
                            Layout.fillWidth: true
                            placeholderText: "Monospace, JetBrains Mono, Hack"
                            text: root.fontFamilyValue
                            onTextEdited: root.fontFamilyValue = text
                        }
                    }

                    ColumnLayout {
                        Layout.preferredWidth: 110
                        spacing: 4
                        Controls.Label { text: i18n("Font size"); font.weight: Font.Medium }
                        Controls.SpinBox {
                            Layout.fillWidth: true
                            from: 6
                            to: 36
                            value: root.fontSizeValue
                            onValueModified: root.fontSizeValue = value
                        }
                    }

                    ColumnLayout {
                        Layout.preferredWidth: 110
                        spacing: 4
                        Controls.Label { text: i18n("Margin (px)"); font.weight: Font.Medium }
                        Controls.SpinBox {
                            Layout.fillWidth: true
                            from: 0
                            to: 24
                            value: root.terminalMarginValue
                            onValueModified: root.terminalMarginValue = value
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        Controls.Label { text: i18n("Scrollback history"); font.weight: Font.Medium }
                        Controls.ComboBox {
                            Layout.fillWidth: true
                            model: [i18n("None"), i18n("Fixed lines"), i18n("Unlimited")]
                            currentIndex: root.historyModeValue
                            onActivated: function(idx) { root.historyModeValue = idx }
                        }
                    }

                    ColumnLayout {
                        Layout.preferredWidth: 140
                        spacing: 4
                        Controls.Label { text: i18n("Line limit"); font.weight: Font.Medium }
                        Controls.SpinBox {
                            Layout.fillWidth: true
                            enabled: root.historyModeValue === 1
                            from: 100
                            to: 200000
                            stepSize: 1000
                            value: root.historySizeValue
                            onValueModified: root.historySizeValue = value
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 16

                    Controls.CheckBox {
                        text: i18n("Blinking cursor")
                        checked: root.blinkingCursorValue
                        onToggled: root.blinkingCursorValue = checked
                    }

                    Controls.CheckBox {
                        text: i18n("Set as default Konsole profile")
                        checked: root.setAsDefaultValue
                        onToggled: root.setAsDefaultValue = checked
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
                onClicked: root.close()
            }

            Controls.Button {
                text: i18n("Save Profile")
                icon.name: "document-save"
                enabled: root.nameValue.trim().length > 0
                onClicked: {
                    if (root.controller.saveProfile({
                        fileName: root.fileNameValue,
                        name: root.nameValue,
                        command: root.commandValue,
                        directory: root.directoryValue,
                        colorScheme: root.colorSchemeValue,
                        fontFamily: root.fontFamilyValue,
                        fontSize: root.fontSizeValue,
                        cursorShape: root.cursorShapeValue,
                        blinkingCursor: root.blinkingCursorValue,
                        historyMode: root.historyModeValue,
                        historySize: root.historySizeValue,
                        terminalMargin: root.terminalMarginValue,
                        setAsDefault: root.setAsDefaultValue
                    })) {
                        root.close()
                    }
                }
            }
        }
    }
}
