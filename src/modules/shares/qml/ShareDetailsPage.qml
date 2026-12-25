// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Item {
    id: root

    required property var controller
    required property string shareId

    property int activeTab: 0 // 0=Overview, 1=Options, 2=Logs
    property bool errorsOnlyLogs: false
    property var details: ({})
    property var decodedError: ({})
    property string fullLogs: ""
    property string probeBanner: ""
    property bool probeBannerError: false

    signal backRequested()
    signal editRequested(string shareId)
    signal removeRequested(string shareId, string displayName)

    function reload() {
        details = controller.shareDetails(shareId)
        decodedError = controller.diagnoseShare(shareId, fullLogs)
        controller.requestShareLogs(shareId)
    }

    onShareIdChanged: {
        activeTab = 0
        probeBanner = ""
        fullLogs = ""
        reload()
    }

    Component.onCompleted: reload()

    Connections {
        target: root.controller
        function onCountsChanged() {
            if (root.visible && root.shareId.length > 0) {
                root.reload()
            }
        }
        function onShareLogsReady(shareId, logs) {
            if (shareId === root.shareId) {
                root.fullLogs = logs
                root.decodedError = root.controller.diagnoseShare(shareId, logs)
            }
        }
        function onConnectionTestFinished(res) {
            if (!root.visible) return
            if (res.ok) {
                root.probeBannerError = false
                root.probeBanner = i18n("Connected to %1 (%2 · %3 shares visible).",
                                        root.details.server || "",
                                        res.dialect || "SMB",
                                        res.visibleShareCount || 0)
            } else {
                root.probeBannerError = true
                root.probeBanner = res.errorMessage || i18n("Connection test failed.")
            }
        }
    }

    readonly property color statusColor: {
        var st = details.status || "unmounted"
        if (st === "mounted") return Kirigami.Theme.positiveTextColor
        if (st === "ready" || st === "connecting") return Kirigami.Theme.highlightColor
        if (st === "unreachable") return Kirigami.Theme.neutralTextColor
        if (st === "failed") return Kirigami.Theme.negativeTextColor
        return Kirigami.Theme.disabledTextColor
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Breadcrumb + header (matches Mockup 7)
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.topMargin: 18
            Layout.bottomMargin: 12
            spacing: 12

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 3

                RowLayout {
                    spacing: 6
                    Controls.AbstractButton {
                        onClicked: root.backRequested()
                        contentItem: Controls.Label {
                            text: i18n("Network Shares")
                            font.pixelSize: 12
                            color: Kirigami.Theme.highlightColor
                        }
                    }
                    Controls.Label {
                        text: "›"
                        font.pixelSize: 12
                        color: Kirigami.Theme.disabledTextColor
                    }
                    Controls.Label {
                        text: root.details.displayName || ""
                        textFormat: Text.PlainText
                        font.pixelSize: 12
                        color: Kirigami.Theme.disabledTextColor
                    }
                }

                RowLayout {
                    spacing: 12

                    Kirigami.Heading {
                        text: root.details.displayName || ""
                        textFormat: Text.PlainText
                        level: 1
                        font.weight: Font.DemiBold
                    }

                    Rectangle {
                        radius: height / 2
                        implicitHeight: 24
                        implicitWidth: stRow.implicitWidth + 18
                        color: Qt.rgba(root.statusColor.r, root.statusColor.g, root.statusColor.b, 0.16)

                        RowLayout {
                            id: stRow
                            anchors.centerIn: parent
                            spacing: 6
                            Rectangle { implicitWidth: 7; implicitHeight: 7; radius: 4; color: root.statusColor }
                            Controls.Label {
                                text: root.details.statusLabel || ""
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                                color: root.statusColor
                            }
                        }
                    }
                }

                Controls.Label {
                    text: (root.details.uncPath || "") + "  →  " + (root.details.mountPoint || "")
                    textFormat: Text.PlainText
                    color: Kirigami.Theme.disabledTextColor
                }
            }

            Controls.Button {
                visible: (root.details.wolMac || "").length > 0 && !root.details.isMounted
                text: i18n("Wake & Mount")
                icon.name: "network-wired"
                onClicked: root.controller.wakeShare(root.shareId, true)
            }

            Controls.Button {
                text: root.details.isMounted ? i18n("Unmount") : (root.details.isProblem ? i18n("Retry") : i18n("Mount"))
                icon.name: root.details.isMounted ? "media-eject-symbolic" : "view-refresh"
                onClicked: root.controller.toggleMount(root.shareId, !!root.details.isMounted)
            }

            Controls.Button {
                text: i18n("Remove")
                icon.name: "edit-delete"
                onClicked: root.removeRequested(root.shareId, root.details.displayName || "")
            }
        }

        // Tabs row (Overview · Options · Logs)
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            spacing: 4

            Repeater {
                model: [i18n("Overview"), i18n("Options"), i18n("Logs")]

                delegate: Controls.AbstractButton {
                    required property int index
                    required property string modelData
                    readonly property bool selected: root.activeTab === index

                    implicitHeight: 36
                    leftPadding: 14
                    rightPadding: 14
                    onClicked: root.activeTab = index

                    contentItem: Controls.Label {
                        text: modelData
                        font.weight: selected ? Font.DemiBold : Font.Normal
                        color: selected ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                        verticalAlignment: Text.AlignVCenter
                    }

                    background: Item {
                        Rectangle {
                            visible: selected
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            height: 2
                            color: Kirigami.Theme.highlightColor
                        }
                    }
                }
            }

            Item { Layout.fillWidth: true }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: Qt.rgba(Kirigami.Theme.textColor.r,
                           Kirigami.Theme.textColor.g,
                           Kirigami.Theme.textColor.b, 0.12)
        }

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.leftMargin: 26
            Layout.rightMargin: 26
            Layout.topMargin: visible ? 12 : 0
            visible: root.probeBanner.length > 0
            text: root.probeBanner
            type: root.probeBannerError ? Kirigami.MessageType.Error : Kirigami.MessageType.Positive
            showCloseButton: true
            onVisibleChanged: {
                if (!visible) root.probeBanner = ""
            }
        }

        // Tab content
        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: root.activeTab

            // ===== TAB 0: OVERVIEW (matches Mockup 7) =====
            Controls.ScrollView {
                contentWidth: availableWidth
                clip: true

                RowLayout {
                    width: parent.width
                    spacing: 16

                    // Left main column: Problem card + Recent log
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: 26
                        Layout.topMargin: 18
                        Layout.bottomMargin: 20
                        Layout.alignment: Qt.AlignTop
                        spacing: 14

                        // Problem diagnostics card (shown when failed/unreachable)
                        Rectangle {
                            visible: !!root.details.isProblem
                            Layout.fillWidth: true
                            implicitHeight: probCol.implicitHeight + 32
                            radius: 8
                            color: Kirigami.Theme.alternateBackgroundColor
                            border.width: 1
                            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.14)

                            Rectangle {
                                anchors.left: parent.left
                                anchors.top: parent.top
                                anchors.bottom: parent.bottom
                                width: 4
                                radius: 2
                                color: Kirigami.Theme.negativeTextColor
                            }

                            ColumnLayout {
                                id: probCol
                                anchors.fill: parent
                                anchors.leftMargin: 20
                                anchors.rightMargin: 18
                                anchors.topMargin: 16
                                anchors.bottomMargin: 16
                                spacing: 10

                                RowLayout {
                                    spacing: 8
                                    Kirigami.Icon {
                                        source: "dialog-warning"
                                        implicitWidth: 18
                                        implicitHeight: 18
                                        color: Kirigami.Theme.negativeTextColor
                                    }
                                    Controls.Label {
                                        text: root.decodedError.title || i18n("Couldn't mount share")
                                        textFormat: Text.PlainText
                                        font.pixelSize: 15
                                        font.weight: Font.DemiBold
                                        color: Kirigami.Theme.negativeTextColor
                                    }
                                }

                                Controls.Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    text: root.decodedError.explanation || ""
                                    textFormat: Text.PlainText
                                }

                                Controls.Label {
                                    visible: (root.decodedError.technicalSummary || "").length > 0
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    font.family: "monospace"
                                    font.pixelSize: 11
                                    color: Kirigami.Theme.disabledTextColor
                                    text: root.decodedError.technicalSummary || ""
                                    textFormat: Text.PlainText
                                }

                                Flow {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    Repeater {
                                        model: root.decodedError.fixes || []
                                        delegate: Controls.Button {
                                            required property var modelData
                                            text: modelData.label
                                            highlighted: !!modelData.primary
                                            onClicked: {
                                                var act = modelData.actionId
                                                if (act === "update_password") {
                                                    passwordDialog.newPassword = ""
                                                    passwordDialog.open()
                                                } else if (act === "edit_options") {
                                                    root.editRequested(root.shareId)
                                                } else if (act === "retry") {
                                                    root.controller.toggleMount(root.shareId, false)
                                                } else if (act === "test_connection") {
                                                    if (root.details.authKind === "password") {
                                                        // Test using the stored root-only/encrypted credential file via systemd.
                                                        root.controller.toggleMount(root.shareId, false)
                                                    } else {
                                                        root.controller.testConnection(
                                                            root.details.server || "",
                                                            true,
                                                            "",
                                                            "",
                                                            "")
                                                    }
                                                } else {
                                                    root.controller.applyQuickFix(root.shareId, act)
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Healthy status summary card when NOT in error
                        Rectangle {
                            visible: !root.details.isProblem
                            Layout.fillWidth: true
                            implicitHeight: okCol.implicitHeight + 28
                            radius: 8
                            color: Kirigami.Theme.alternateBackgroundColor
                            border.width: 1
                            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.14)

                            ColumnLayout {
                                id: okCol
                                anchors.fill: parent
                                anchors.margins: 16
                                spacing: 8

                                Controls.Label {
                                    text: root.details.isMounted
                                        ? i18n("Mounted and ready at %1", root.details.mountPoint || "")
                                        : (root.details.status === "ready"
                                            ? i18n("Automount armed — opens automatically on demand")
                                            : i18n("Currently unmounted"))
                                    font.weight: Font.DemiBold
                                }

                                Controls.Label {
                                    visible: (root.details.usageText || "").length > 0
                                    color: Kirigami.Theme.disabledTextColor
                                    text: root.details.usageText || ""
                                }

                                RowLayout {
                                    spacing: 8
                                    Controls.Button {
                                        text: i18n("Open in Dolphin")
                                        icon.name: "folder-open-symbolic"
                                        onClicked: root.controller.openInDolphin(root.details.mountPoint || "")
                                    }
                                    Controls.Button {
                                        text: i18n("Edit options…")
                                        icon.name: "document-edit"
                                        onClicked: root.editRequested(root.shareId)
                                    }
                                }
                            }
                        }

                        // Recent log card (matches Mockup 7)
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: logCardCol.implicitHeight
                            radius: 8
                            color: Kirigami.Theme.alternateBackgroundColor
                            border.width: 1
                            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.14)
                            clip: true

                            ColumnLayout {
                                id: logCardCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                spacing: 0

                                RowLayout {
                                    Layout.fillWidth: true
                                    Layout.leftMargin: 14
                                    Layout.rightMargin: 10
                                    Layout.topMargin: 8
                                    Layout.bottomMargin: 8
                                    spacing: 8

                                    Kirigami.Icon {
                                        source: "utilities-terminal-symbolic"
                                        implicitWidth: 16
                                        implicitHeight: 16
                                    }
                                    Controls.Label {
                                        text: i18n("Recent log")
                                        font.weight: Font.DemiBold
                                    }
                                    Item { Layout.fillWidth: true }
                                    Controls.Button {
                                        flat: true
                                        text: i18n("Copy")
                                        icon.name: "edit-copy"
                                        onClicked: root.controller.copyToClipboard(root.fullLogs)
                                    }
                                    Controls.Button {
                                        flat: true
                                        text: i18n("Open Logs tab")
                                        onClicked: root.activeTab = 2
                                    }
                                }

                                Rectangle {
                                    Layout.fillWidth: true
                                    implicitHeight: 1
                                    color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                   Kirigami.Theme.textColor.g,
                                                   Kirigami.Theme.textColor.b, 0.12)
                                }

                                Rectangle {
                                    Layout.fillWidth: true
                                    implicitHeight: Math.max(120, Math.min(220, recentLogLbl.implicitHeight + 24))
                                    color: Qt.darker(Kirigami.Theme.backgroundColor, 1.25)

                                    Controls.Label {
                                        id: recentLogLbl
                                        anchors.fill: parent
                                        anchors.margins: 12
                                        font.family: "monospace"
                                        font.pixelSize: 11
                                        wrapMode: Text.WrapAnywhere
                                        elide: Text.ElideLeft
                                        text: {
                                            if (root.fullLogs.trim().length === 0) {
                                                return i18n("No journal entries recorded yet for %1.", root.details.mountUnitName || "")
                                            }
                                            var lines = root.fullLogs.split("\n")
                                            return lines.slice(-8).join("\n")
                                        }
                                        textFormat: Text.PlainText
                                    }
                                }
                            }
                        }
                    }

                    // Right details key-value card (matches Mockup 7)
                    Rectangle {
                        Layout.preferredWidth: 320
                        Layout.rightMargin: 26
                        Layout.topMargin: 18
                        Layout.alignment: Qt.AlignTop
                        implicitHeight: kvCol.implicitHeight
                        radius: 8
                        color: Kirigami.Theme.alternateBackgroundColor
                        border.width: 1
                        border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                              Kirigami.Theme.textColor.g,
                                              Kirigami.Theme.textColor.b, 0.14)

                        ColumnLayout {
                            id: kvCol
                            anchors.left: parent.left
                            anchors.right: parent.right
                            spacing: 0

                            RowLayout {
                                Layout.fillWidth: true
                                Layout.margins: 12
                                spacing: 8
                                Kirigami.Icon { source: "documentinfo"; implicitWidth: 16; implicitHeight: 16 }
                                Controls.Label { text: i18n("Details"); font.weight: Font.DemiBold }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: 1
                                color: Qt.rgba(Kirigami.Theme.textColor.r,
                                               Kirigami.Theme.textColor.g,
                                               Kirigami.Theme.textColor.b, 0.12)
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                Layout.margins: 14
                                columns: 2
                                columnSpacing: 16
                                rowSpacing: 8

                                Controls.Label { text: i18n("Server"); color: Kirigami.Theme.disabledTextColor; font.pixelSize: 12 }
                                Controls.Label {
                                    text: root.details.resolvedAddress
                                        ? (root.details.server + " · " + root.details.resolvedAddress)
                                        : (root.details.server || "")
                                    textFormat: Text.PlainText
                                    font.pixelSize: 12
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                }

                                Controls.Label { text: i18n("Reachable"); color: Kirigami.Theme.disabledTextColor; font.pixelSize: 12 }
                                Controls.Label {
                                    text: root.details.reachableLabel || i18n("Unknown")
                                    font.pixelSize: 12
                                    color: root.details.reachable === true
                                        ? Kirigami.Theme.positiveTextColor
                                        : (root.details.reachable === false ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor)
                                }

                                Controls.Label { text: i18n("Share"); color: Kirigami.Theme.disabledTextColor; font.pixelSize: 12 }
                                Controls.Label { text: root.details.shareName || ""; font.pixelSize: 12 }

                                Controls.Label { text: i18n("Mount point"); color: Kirigami.Theme.disabledTextColor; font.pixelSize: 12 }
                                Controls.Label { text: root.details.mountPoint || ""; font.family: "monospace"; font.pixelSize: 12; elide: Text.ElideMiddle; Layout.fillWidth: true }

                                Controls.Label { text: i18n("When"); color: Kirigami.Theme.disabledTextColor; font.pixelSize: 12 }
                                Controls.Label { text: root.details.modeLabel || ""; font.pixelSize: 12 }

                                Controls.Label { text: i18n("Signed in as"); color: Kirigami.Theme.disabledTextColor; font.pixelSize: 12 }
                                Controls.Label {
                                    text: root.details.authKind === "password" ? (root.details.username || "") : i18n("Guest")
                                    textFormat: Text.PlainText
                                    font.pixelSize: 12
                                }

                                Controls.Label { text: i18n("Credentials"); color: Kirigami.Theme.disabledTextColor; font.pixelSize: 12 }
                                Controls.Label {
                                    text: root.details.credentialStorageLabel || i18n("—")
                                    textFormat: Text.PlainText
                                    font.pixelSize: 12
                                    color: root.details.encryptCredentials ? Kirigami.Theme.positiveTextColor : Kirigami.Theme.textColor
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                }

                                Controls.Label { text: i18n("SMB version"); color: Kirigami.Theme.disabledTextColor; font.pixelSize: 12 }
                                Controls.Label { text: root.details.negotiatedDialect || root.details.vers || "Auto"; font.pixelSize: 12 }

                                Controls.Label { text: i18n("Unit"); color: Kirigami.Theme.disabledTextColor; font.pixelSize: 12 }
                                Controls.Label { text: root.details.mountUnitName || ""; font.family: "monospace"; font.pixelSize: 11; elide: Text.ElideMiddle; Layout.fillWidth: true }

                                Controls.Label { text: i18n("Last success"); color: Kirigami.Theme.disabledTextColor; font.pixelSize: 12 }
                                Controls.Label { text: root.details.lastSuccessLabel || i18n("—"); font.pixelSize: 12 }

                                Controls.Label { text: i18n("Last attempt"); color: Kirigami.Theme.disabledTextColor; font.pixelSize: 12 }
                                Controls.Label { text: root.details.lastAttemptLabel || i18n("—"); font.pixelSize: 12 }

                                Controls.Label { text: i18n("Wake-on-LAN"); color: Kirigami.Theme.disabledTextColor; font.pixelSize: 12 }
                                Controls.Label {
                                    text: (root.details.wolMac || "").length > 0
                                        ? (root.details.wolMac + " (" + (root.details.wolWaitSec || 30) + "s)")
                                        : i18n("Off")
                                    font.family: (root.details.wolMac || "").length > 0 ? "monospace" : ""
                                    font.pixelSize: 12
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                }

                                Controls.Label { text: i18n("Trusted networks"); color: Kirigami.Theme.disabledTextColor; font.pixelSize: 12 }
                                Controls.Label {
                                    text: root.details.allowedNetworksLabel || i18n("Any network")
                                    font.pixelSize: 12
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                }
                            }
                        }
                    }
                }
            }

            // ===== TAB 1: OPTIONS =====
            ColumnLayout {
                Layout.fillWidth: true
                Layout.margins: 26
                spacing: 14

                Rectangle {
                    Layout.fillWidth: true
                    Layout.leftMargin: 26
                    Layout.rightMargin: 26
                    Layout.topMargin: 18
                    implicitHeight: optSumCol.implicitHeight + 32
                    radius: 8
                    color: Kirigami.Theme.alternateBackgroundColor
                    border.width: 1
                    border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                          Kirigami.Theme.textColor.g,
                                          Kirigami.Theme.textColor.b, 0.14)

                    ColumnLayout {
                        id: optSumCol
                        anchors.fill: parent
                        anchors.margins: 16
                        spacing: 10

                        Controls.Label {
                            text: i18n("Current mount options")
                            font.weight: Font.DemiBold
                        }

                        Controls.Label {
                            Layout.fillWidth: true
                            wrapMode: Text.WrapAnywhere
                            font.family: "monospace"
                            font.pixelSize: 12
                            color: Kirigami.Theme.disabledTextColor
                            text: root.details.mountOptions || ""
                            textFormat: Text.PlainText
                        }

                        RowLayout {
                            spacing: 10
                            Controls.Button {
                                text: i18n("Edit options & Review…")
                                icon.name: "document-edit"
                                highlighted: true
                                onClicked: root.editRequested(root.shareId)
                            }
                            Controls.Button {
                                text: i18n("Update password…")
                                icon.name: "object-locked"
                                visible: root.details.authKind === "password"
                                onClicked: {
                                    passwordDialog.newPassword = ""
                                    passwordDialog.open()
                                }
                            }
                            Controls.Button {
                                text: i18n("Copy as fstab line")
                                icon.name: "edit-copy"
                                onClicked: root.controller.copyToClipboard(root.details.fstabLine || "")
                            }
                        }
                    }
                }

                Item { Layout.fillHeight: true }
            }

            // ===== TAB 2: FULL LOGS =====
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 26
                    Layout.rightMargin: 26
                    Layout.topMargin: 14
                    spacing: 10

                    Controls.Label {
                        text: i18n("Journal for %1 (+ correlated kernel CIFS logs)", root.details.mountUnitName || "")
                        textFormat: Text.PlainText
                        color: Kirigami.Theme.disabledTextColor
                    }

                    Item { Layout.fillWidth: true }

                    Controls.CheckBox {
                        text: i18n("Errors only")
                        checked: root.errorsOnlyLogs
                        onToggled: root.errorsOnlyLogs = checked
                    }

                    Controls.Button {
                        text: i18n("Refresh")
                        icon.name: "view-refresh"
                        onClicked: root.reload()
                    }

                    Controls.Button {
                        text: i18n("Copy all")
                        icon.name: "edit-copy"
                        onClicked: root.controller.copyToClipboard(root.fullLogs)
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.leftMargin: 26
                    Layout.rightMargin: 26
                    Layout.bottomMargin: 20
                    radius: 8
                    color: Qt.darker(Kirigami.Theme.backgroundColor, 1.25)
                    border.width: 1
                    border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                          Kirigami.Theme.textColor.g,
                                          Kirigami.Theme.textColor.b, 0.14)

                    Controls.ScrollView {
                        anchors.fill: parent
                        anchors.margins: 12
                        clip: true

                        Controls.TextArea {
                            readOnly: true
                            selectByMouse: true
                            font.family: "monospace"
                            font.pixelSize: 12
                            background: null
                            text: {
                                if (root.fullLogs.trim().length === 0) {
                                    return i18n("No systemd journal output recorded yet.")
                                }
                                if (!root.errorsOnlyLogs) {
                                    return root.fullLogs
                                }
                                var filtered = []
                                var lines = root.fullLogs.split("\n")
                                for (var i = 0; i < lines.length; ++i) {
                                    var l = lines[i]
                                    if (/error|fail|status_|denied|refused|timeout|invalid/i.test(l)) {
                                        filtered.push(l)
                                    }
                                }
                                return filtered.length > 0 ? filtered.join("\n") : i18n("No error lines matched.")
                            }
                        }
                    }
                }
            }
        }
    }

    // Update password dialog
    Controls.Dialog {
        id: passwordDialog
        property string newPassword: ""

        title: i18n("Update password for %1", root.details.displayName || "")
        modal: true
        anchors.centerIn: parent
        standardButtons: Controls.Dialog.Cancel | Controls.Dialog.Ok

        ColumnLayout {
            width: 380
            spacing: 10

            Controls.Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: i18n("Enter the new password for \"%1\" on %2. It will overwrite the root-only credentials file and retry mounting.",
                           root.details.username || "",
                           root.details.server || "")
                textFormat: Text.PlainText
            }

            Controls.TextField {
                Layout.fillWidth: true
                echoMode: TextInput.Password
                placeholderText: i18n("New password")
                text: passwordDialog.newPassword
                onTextChanged: passwordDialog.newPassword = text
            }
        }

        onAccepted: {
            if (newPassword.length > 0) {
                root.controller.updateSharePassword(root.shareId, newPassword)
            }
        }
    }
}
