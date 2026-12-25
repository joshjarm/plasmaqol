// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Controls.Dialog {
    id: root

    property var controller
    property bool isEditing: false
    property string ruleId: ""
    property string descriptionValue: ""
    property string wmClassValue: ""
    property int wmClassMatchValue: 1
    property bool wmClassCompleteValue: false
    property string titleValue: ""
    property int titleMatchValue: 0
    property int windowTypesValue: 1

    // KWin's numbers for how a rule applies
    readonly property int doNotAffect: 1
    readonly property int force: 2
    readonly property int applyInitially: 3

    // What the dialog showed when it opened
    property var loaded: ({})

    // 0=unchanged, 1=hide(force), 2=show(force), 3=hide(initial), 4=show(initial)
    property int titleBarChoice: 1
    property string decoColorValue: ""
    // 0=unchanged, 1=above(force), 2=normal(force)
    property int aboveChoice: 0
    // 0=unchanged, 1=skip(force), 2=show(force)
    property int skipTaskbarChoice: 0

    property bool overrideActiveOpacity: false
    property int activeOpacityValue: 100
    property bool overrideInactiveOpacity: false
    property int inactiveOpacityValue: 90

    // Expanded gaming & launch behavior rules
    property bool blockCompositingValue: false
    property bool launchFullscreenValue: false
    property bool launchMaximizedValue: false

    title: isEditing ? i18n("Edit Title Bar Rule") : i18n("Add Title Bar Rule")
    modal: true
    anchors.centerIn: Controls.Overlay.overlay
    width: Math.min(Controls.Overlay.overlay ? Controls.Overlay.overlay.width - 48 : 580, 580)
    height: Math.min(Controls.Overlay.overlay ? Controls.Overlay.overlay.height - 48 : 660, 660)
    standardButtons: Controls.Dialog.NoButton

    Connections {
        target: root.controller
        function onWindowPicked(info) {
            if (!root.visible) {
                return
            }
            if (info.wmClass && info.wmClass.length > 0) {
                root.wmClassValue = info.wmClass
                if (root.wmClassMatchValue === 0) {
                    root.wmClassMatchValue = 1
                }
            }
            if (root.descriptionValue.trim().length === 0 && info.description) {
                root.descriptionValue = info.description
            }
        }
    }

    function openNew(preset) {
        isEditing = false
        ruleId = ""
        descriptionValue = ""
        wmClassValue = ""
        wmClassMatchValue = 1
        wmClassCompleteValue = false
        titleValue = ""
        titleMatchValue = 0
        windowTypesValue = 1
        decoColorValue = ""
        aboveChoice = 0
        skipTaskbarChoice = 0
        overrideActiveOpacity = false
        activeOpacityValue = 100
        overrideInactiveOpacity = false
        inactiveOpacityValue = 90
        blockCompositingValue = false
        launchFullscreenValue = false
        launchMaximizedValue = false

        if (preset === "force-titlebar") {
            titleBarChoice = 2
        } else if (preset === "pip") {
            titleBarChoice = 1
            aboveChoice = 1
            skipTaskbarChoice = 1
        } else {
            titleBarChoice = 1
        }
        loaded = {}
        open()
    }

    function openForRule(data) {
        isEditing = true
        ruleId = data.id || ""
        descriptionValue = data.description || ""
        wmClassValue = data.wmClass || ""
        wmClassMatchValue = data.wmClassMatch !== undefined ? data.wmClassMatch : 1
        wmClassCompleteValue = !!data.wmClassComplete
        titleValue = data.title || ""
        titleMatchValue = data.titleMatch !== undefined ? data.titleMatch : 0
        windowTypesValue = data.windowTypes !== undefined ? data.windowTypes : 1

        if (data.noBorderRule <= doNotAffect) {
            titleBarChoice = 0
        } else if (data.noBorderRule === force) {
            titleBarChoice = data.noBorder ? 1 : 2
        } else {
            titleBarChoice = data.noBorder ? 3 : 4
        }

        decoColorValue = (data.decoColorRule > doNotAffect && data.decoColor) ? data.decoColor : ""
        aboveChoice = data.aboveRule > doNotAffect ? (data.above ? 1 : 2) : 0
        skipTaskbarChoice = data.skipTaskbarRule > doNotAffect ? (data.skipTaskbar ? 1 : 2) : 0
        overrideActiveOpacity = data.opacityActiveRule > doNotAffect
        activeOpacityValue = data.opacityActive || 100
        overrideInactiveOpacity = data.opacityInactiveRule > doNotAffect
        inactiveOpacityValue = data.opacityInactive || 90
        blockCompositingValue = data.blockCompositingRule > doNotAffect && !!data.blockCompositing
        launchFullscreenValue = data.fullscreenRule > doNotAffect && !!data.fullscreen
        launchMaximizedValue = data.maximizeRule > doNotAffect && !!data.maximize
        loaded = buildPayload()
        open()
    }

    function applyPreset(preset) {
        if (preset === "borderless") {
            titleBarChoice = 1
            aboveChoice = 0
            skipTaskbarChoice = 0
        } else if (preset === "force-titlebar") {
            titleBarChoice = 2
            aboveChoice = 0
            skipTaskbarChoice = 0
        } else if (preset === "pip") {
            titleBarChoice = 1
            aboveChoice = 1
            skipTaskbarChoice = 1
        }
    }

    function buildPayload() {
        var noBorderRule = 0
        var noBorder = false
        if (titleBarChoice === 1) {
            noBorderRule = force; noBorder = true
        } else if (titleBarChoice === 2) {
            noBorderRule = force; noBorder = false
        } else if (titleBarChoice === 3) {
            noBorderRule = applyInitially; noBorder = true
        } else if (titleBarChoice === 4) {
            noBorderRule = applyInitially; noBorder = false
        }

        return {
            description: descriptionValue.trim(),
            wmClass: wmClassValue.trim(),
            wmClassMatch: wmClassMatchValue,
            wmClassComplete: wmClassCompleteValue,
            title: titleValue.trim(),
            titleMatch: titleMatchValue,
            windowTypes: windowTypesValue,
            noBorderRule: noBorderRule,
            noBorder: noBorder,
            decoColorRule: decoColorValue.length > 0 ? force : 0,
            decoColor: decoColorValue,
            aboveRule: aboveChoice > 0 ? force : 0,
            above: aboveChoice === 1,
            skipTaskbarRule: skipTaskbarChoice > 0 ? force : 0,
            skipTaskbar: skipTaskbarChoice === 1,
            opacityActiveRule: overrideActiveOpacity ? force : 0,
            opacityActive: activeOpacityValue,
            opacityInactiveRule: overrideInactiveOpacity ? force : 0,
            opacityInactive: inactiveOpacityValue,
            blockCompositingRule: blockCompositingValue ? force : 0,
            blockCompositing: blockCompositingValue,
            fullscreenRule: launchFullscreenValue ? applyInitially : 0,
            fullscreen: launchFullscreenValue,
            maximizeRule: launchMaximizedValue ? applyInitially : 0,
            maximize: launchMaximizedValue
        }
    }

    // The dialog shows some settings in a simpler form, such as "Remember" as "Force". Those stay as they are until they
    // are changed here.
    function changes() {
        const shown = buildPayload()
        const result = { id: ruleId }
        for (const key in shown) {
            const mode = key + "Rule"
            if (shown[key] !== loaded[key] || (mode in shown && shown[mode] !== loaded[mode])) {
                result[key] = shown[key]
            }
        }
        return result
    }

    function colorSchemeIndex() {
        if (!root.controller || !root.controller.colorSchemeChoices) {
            return 0
        }
        var choices = root.controller.colorSchemeChoices
        for (var i = 0; i < choices.length; ++i) {
            if (choices[i].id === root.decoColorValue) {
                return i
            }
        }
        return 0
    }

    contentItem: ColumnLayout {
        spacing: 12

        // Quick preset strip + Pick Window button
        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Controls.Label {
                text: i18n("Preset:")
                font.pixelSize: 12
                color: Kirigami.Theme.disabledTextColor
            }

            Controls.Button {
                text: i18n("Borderless")
                flat: true
                onClicked: root.applyPreset("borderless")
            }

            Controls.Button {
                text: i18n("Force Titlebar")
                flat: true
                onClicked: root.applyPreset("force-titlebar")
            }

            Controls.Button {
                text: i18n("Floating PiP")
                flat: true
                onClicked: root.applyPreset("pip")
            }

            Item { Layout.fillWidth: true }

            Controls.Button {
                icon.name: "crosshairs"
                text: (root.controller && root.controller.pickingWindow)
                    ? i18n("Click any window…")
                    : i18n("Pick Window…")
                enabled: root.controller ? !root.controller.pickingWindow : false
                onClicked: root.controller.pickWindow()
            }
        }

        Controls.ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth

            ColumnLayout {
                width: parent.width
                spacing: 12

                // Description
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Controls.Label { text: i18n("Rule name"); font.weight: Font.Medium }
                    Controls.TextField {
                        Layout.fillWidth: true
                        placeholderText: i18n("e.g. Borderless Firefox or Breeze title bar for VS Code")
                        text: root.descriptionValue
                        onTextEdited: root.descriptionValue = text
                    }
                }

                // Target window class
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Controls.Label { text: i18n("Application window class (WM_CLASS)"); font.weight: Font.Medium }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Controls.ComboBox {
                            Layout.preferredWidth: 130
                            model: [i18n("Any"), i18n("Exact"), i18n("Contains"), i18n("Regex")]
                            currentIndex: root.wmClassMatchValue
                            onActivated: function(idx) { root.wmClassMatchValue = idx }
                        }

                        Controls.TextField {
                            Layout.fillWidth: true
                            enabled: root.wmClassMatchValue > 0
                            placeholderText: i18n("e.g. firefox, org.kde.konsole, code")
                            text: root.wmClassValue
                            onTextEdited: root.wmClassValue = text
                        }
                    }
                }

                // Optional window title filter
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Controls.Label { text: i18n("Window title filter (optional)"); font.weight: Font.Medium }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Controls.ComboBox {
                            Layout.preferredWidth: 130
                            model: [i18n("Any"), i18n("Exact"), i18n("Contains"), i18n("Regex")]
                            currentIndex: root.titleMatchValue
                            onActivated: function(idx) { root.titleMatchValue = idx }
                        }

                        Controls.TextField {
                            Layout.fillWidth: true
                            enabled: root.titleMatchValue > 0
                            placeholderText: i18n("e.g. Picture-in-Picture")
                            text: root.titleValue
                            onTextEdited: root.titleValue = text
                        }
                    }
                }

                Kirigami.Separator { Layout.fillWidth: true }

                // Title bar visibility
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Controls.Label { text: i18n("Title bar & window frame"); font.weight: Font.Medium }
                    Controls.ComboBox {
                        Layout.fillWidth: true
                        model: [
                            i18n("Leave unchanged"),
                            i18n("Hide title bar & frame (Force)"),
                            i18n("Force native title bar & frame (Force)"),
                            i18n("Hide title bar & frame (Apply initially)"),
                            i18n("Show native title bar & frame (Apply initially)")
                        ]
                        currentIndex: root.titleBarChoice
                        onActivated: function(idx) { root.titleBarChoice = idx }
                    }
                }

                // Title bar color scheme
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Controls.Label { text: i18n("Title bar color scheme"); font.weight: Font.Medium }
                    Controls.ComboBox {
                        Layout.fillWidth: true
                        model: root.controller ? root.controller.colorSchemeChoices : []
                        textRole: "label"
                        valueRole: "id"
                        currentIndex: root.colorSchemeIndex()
                        onActivated: function(idx) {
                            var choices = root.controller.colorSchemeChoices
                            if (choices && choices[idx]) {
                                root.decoColorValue = choices[idx].id
                            }
                        }
                    }
                }

                // Keep above + Skip taskbar side-by-side
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        Controls.Label { text: i18n("Window stacking"); font.weight: Font.Medium }
                        Controls.ComboBox {
                            Layout.fillWidth: true
                            model: [
                                i18n("Leave unchanged"),
                                i18n("Keep above others"),
                                i18n("Normal stacking")
                            ]
                            currentIndex: root.aboveChoice
                            onActivated: function(idx) { root.aboveChoice = idx }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        Controls.Label { text: i18n("Taskbar visibility"); font.weight: Font.Medium }
                        Controls.ComboBox {
                            Layout.fillWidth: true
                            model: [
                                i18n("Leave unchanged"),
                                i18n("Skip taskbar"),
                                i18n("Show in taskbar")
                            ]
                            currentIndex: root.skipTaskbarChoice
                            onActivated: function(idx) { root.skipTaskbarChoice = idx }
                        }
                    }
                }

                // Optional opacity controls
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    Controls.CheckBox {
                        text: i18n("Active opacity")
                        checked: root.overrideActiveOpacity
                        onToggled: root.overrideActiveOpacity = checked
                    }
                    Controls.Slider {
                        Layout.fillWidth: true
                        enabled: root.overrideActiveOpacity
                        from: 20
                        to: 100
                        stepSize: 5
                        value: root.activeOpacityValue
                        onMoved: root.activeOpacityValue = Math.round(value)
                    }
                    Controls.Label {
                        Layout.preferredWidth: 42
                        horizontalAlignment: Text.AlignRight
                        text: root.activeOpacityValue + "%"
                        color: root.overrideActiveOpacity ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    Controls.CheckBox {
                        text: i18n("Inactive opacity")
                        checked: root.overrideInactiveOpacity
                        onToggled: root.overrideInactiveOpacity = checked
                    }
                    Controls.Slider {
                        Layout.fillWidth: true
                        enabled: root.overrideInactiveOpacity
                        from: 20
                        to: 100
                        stepSize: 5
                        value: root.inactiveOpacityValue
                        onMoved: root.inactiveOpacityValue = Math.round(value)
                    }
                    Controls.Label {
                        Layout.preferredWidth: 42
                        horizontalAlignment: Text.AlignRight
                        text: root.inactiveOpacityValue + "%"
                        color: root.overrideInactiveOpacity ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                    }
                }

                Kirigami.Separator { Layout.fillWidth: true }

                Controls.Label {
                    text: i18n("Gaming & Launch Behavior (Bazzite / KWin)")
                    font.weight: Font.Medium
                }

                Controls.CheckBox {
                    text: i18n("Block compositing while running (low-latency / VRR)")
                    checked: root.blockCompositingValue
                    onToggled: root.blockCompositingValue = checked
                }

                Controls.CheckBox {
                    text: i18n("Launch in fullscreen")
                    checked: root.launchFullscreenValue
                    onToggled: root.launchFullscreenValue = checked
                }

                Controls.CheckBox {
                    text: i18n("Launch maximized")
                    checked: root.launchMaximizedValue
                    onToggled: root.launchMaximizedValue = checked
                }
            }
        }

        // Footer buttons
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Item { Layout.fillWidth: true }

            Controls.Button {
                text: i18n("Cancel")
                onClicked: root.close()
            }

            Controls.Button {
                text: i18n("Save & Apply")
                icon.name: "document-save"
                enabled: root.descriptionValue.trim().length > 0
                         && (root.wmClassMatchValue === 0 || root.wmClassValue.trim().length > 0)
                onClicked: {
                    if (root.controller.saveRule(root.changes())) {
                        root.close()
                    }
                }
            }
        }
    }
}
