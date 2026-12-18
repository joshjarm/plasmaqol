// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

Controls.Dialog {
    id: root

    required property var controller
    required property var settings

    modal: true
    padding: 0
    width: Math.min(920, parent ? parent.width - 48 : 920)
    height: Math.min(680, parent ? parent.height - 48 : 680)
    anchors.centerIn: parent
    closePolicy: Controls.Popup.CloseOnEscape

    property int step: 0 // 0..4
    property bool editMode: false
    property string editingShareId: ""

    // Step 1: Server
    property string serverInput: ""
    property string serverHost: ""

    // Step 2: Sign in
    property string authKind: "password" // "guest" | "password"
    property string username: ""
    property string password: ""
    property string domain: ""
    property bool showPassword: false
    property bool updateCredentials: true

    // Step 3: Shares
    property string manualShareName: ""

    // Step 4: Options
    property string displayName: ""
    property string mountPoint: ""
    property bool addToPlaces: true
    property string mountMode: "automount" // "automount" | "boot" | "manual"
    property int idleTimeoutSec: 600
    property bool readOnly: false
    property bool advancedExpanded: false
    property string smbVersion: "auto"
    property bool encryptTraffic: false
    property string cacheMode: "strict"
    property bool disableFileLocking: false
    property bool noServerIno: false
    property bool mfSymlinks: false
    property string fileMode: ""
    property string dirMode: ""
    property int mountTimeoutSec: 30
    property string extraOptions: ""

    // Step 5: Review
    property var previewFiles: []
    property int selectedPreviewIndex: 0
    property string errorText: ""

    function openForNew() {
        editMode = false
        editingShareId = ""
        step = 0
        serverInput = ""
        serverHost = ""
        authKind = "password"
        username = ""
        password = ""
        domain = ""
        showPassword = false
        updateCredentials = true
        manualShareName = ""
        displayName = ""
        mountPoint = ""
        addToPlaces = true
        mountMode = "automount"
        idleTimeoutSec = 600
        readOnly = false
        advancedExpanded = false
        smbVersion = "auto"
        encryptTraffic = false
        cacheMode = "strict"
        disableFileLocking = false
        noServerIno = false
        mfSymlinks = false
        fileMode = ""
        dirMode = ""
        mountTimeoutSec = 30
        extraOptions = ""
        previewFiles = []
        selectedPreviewIndex = 0
        errorText = ""
        open()
    }

    function openForEdit(shareMap) {
        if (!shareMap || !shareMap.id) {
            return
        }
        editMode = true
        editingShareId = shareMap.id
        serverHost = shareMap.server || ""
        serverInput = serverHost
        authKind = shareMap.authKind || "guest"
        username = shareMap.username || ""
        password = ""
        domain = shareMap.domain || ""
        showPassword = false
        updateCredentials = false
        manualShareName = shareMap.shareName || ""
        displayName = shareMap.displayName || manualShareName
        mountPoint = shareMap.mountPoint || ""
        addToPlaces = shareMap.addToPlaces !== undefined ? shareMap.addToPlaces : true
        mountMode = shareMap.mode || "automount"
        idleTimeoutSec = shareMap.idleTimeoutSec !== undefined ? shareMap.idleTimeoutSec : 600
        readOnly = !!shareMap.readOnly
        advancedExpanded = false
        smbVersion = shareMap.vers || "auto"
        encryptTraffic = !!shareMap.seal
        cacheMode = shareMap.cache || "strict"
        disableFileLocking = !!shareMap.nobrl
        noServerIno = !!shareMap.noserverino
        mfSymlinks = !!shareMap.mfsymlinks
        fileMode = shareMap.fileMode || ""
        dirMode = shareMap.dirMode || ""
        mountTimeoutSec = shareMap.mountTimeoutSec || 30
        extraOptions = shareMap.extraOptions || ""
        previewFiles = []
        selectedPreviewIndex = 0
        errorText = ""
        step = 3
        open()
    }

    function buildDraftList() {
        return [{
            id: editMode ? editingShareId : "",
            displayName: displayName.trim().length > 0 ? displayName.trim() : manualShareName.trim(),
            server: serverHost.trim(),
            shareName: manualShareName.trim(),
            mountPoint: mountPoint.trim(),
            authKind: authKind,
            username: username.trim(),
            domain: domain.trim(),
            mode: mountMode,
            idleTimeoutSec: idleTimeoutSec,
            vers: smbVersion,
            seal: encryptTraffic,
            cache: cacheMode,
            readOnly: readOnly,
            nobrl: disableFileLocking,
            noserverino: noServerIno,
            mfsymlinks: mfSymlinks,
            fileMode: fileMode.trim(),
            dirMode: dirMode.trim(),
            uid: controller.currentUid,
            gid: controller.currentGid,
            mountTimeoutSec: mountTimeoutSec,
            extraOptions: extraOptions.trim(),
            addToPlaces: addToPlaces
        }]
    }

    function canAdvance() {
        if (step === 0) {
            return serverInput.trim().length > 0
        }
        if (step === 1) {
            if (authKind === "guest") {
                return true
            }
            return username.trim().length > 0 && (!updateCredentials || password.length > 0)
        }
        if (step === 2) {
            return manualShareName.trim().length > 0
        }
        if (step === 3) {
            return mountPoint.trim().length > 0
        }
        return true
    }

    function goNext() {
        errorText = ""
        if (step === 0) {
            var parsed = controller.parseServerInput(serverInput)
            if (!parsed.server || parsed.server.length === 0) {
                errorText = i18n("Enter a server hostname, IP address, or smb:// URL.")
                return
            }
            serverHost = parsed.server
            if (parsed.username && parsed.username.length > 0 && username.length === 0) {
                username = parsed.username
            }
            if (parsed.hasShare) {
                manualShareName = parsed.shareName
            }
            step = 1
            return
        }
        if (step === 1) {
            if (manualShareName.trim().length > 0) {
                // If user pasted smb://server/share on Step 1, initialize Step 4 defaults and skip ahead or let them review Step 3
                if (mountPoint.trim().length === 0) {
                    mountPoint = controller.suggestMountPoint(manualShareName)
                }
                if (displayName.trim().length === 0) {
                    displayName = manualShareName
                }
            }
            step = 2
            return
        }
        if (step === 2) {
            if (manualShareName.trim().length === 0) {
                errorText = i18n("Enter the name of the share on %1.", serverHost)
                return
            }
            if (mountPoint.trim().length === 0) {
                mountPoint = controller.suggestMountPoint(manualShareName)
            }
            if (displayName.trim().length === 0) {
                displayName = manualShareName
            }
            step = 3
            return
        }
        if (step === 3) {
            var drafts = buildDraftList()
            var validation = controller.validateDraftShare(drafts[0])
            if (!validation.valid) {
                errorText = validation.errors.join(" ")
                return
            }
            previewFiles = controller.buildReviewPreview(drafts, updateCredentials && authKind === "password")
            selectedPreviewIndex = 0
            step = 4
            return
        }
        if (step === 4) {
            var applyDrafts = buildDraftList()
            controller.applyDraftShares(applyDrafts, password, updateCredentials, editingShareId)
        }
    }

    function goBack() {
        errorText = ""
        if (editMode && step === 3) {
            close()
            return
        }
        if (step > 0) {
            step = step - 1
        }
    }

    Connections {
        target: root.controller
        function onApplyFinished(ok, errMsg) {
            if (!root.visible) {
                return
            }
            if (ok) {
                root.close()
            } else {
                root.errorText = errMsg
            }
        }
    }

    background: Rectangle {
        radius: 8
        color: Kirigami.Theme.backgroundColor
        border.width: 1
        border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                              Kirigami.Theme.textColor.g,
                              Kirigami.Theme.textColor.b, 0.2)
    }

    contentItem: ColumnLayout {
        spacing: 0

        // Top dialog titlebar + 5-step stepper (matching Mockups 2–6)
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 92
            color: Qt.darker(Kirigami.Theme.backgroundColor, 1.08)

            ColumnLayout {
                anchors.fill: parent
                spacing: 0

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 20
                    Layout.rightMargin: 12
                    Layout.topMargin: 10
                    Layout.bottomMargin: 8

                    Controls.Label {
                        Layout.fillWidth: true
                        text: root.editMode
                            ? i18n("Edit Share — %1", root.displayName)
                            : i18n("Add Network Share")
                        font.weight: Font.DemiBold
                        font.pixelSize: 14
                    }

                    Controls.ToolButton {
                        icon.name: "dialog-close"
                        onClicked: root.close()
                    }
                }

                // Stepper row
                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 24
                    Layout.rightMargin: 24
                    Layout.bottomMargin: 12
                    spacing: 0

                    Repeater {
                        model: [
                            i18n("Server"),
                            i18n("Sign in"),
                            i18n("Shares"),
                            i18n("Options"),
                            i18n("Review")
                        ]

                        delegate: RowLayout {
                            required property int index
                            required property string modelData
                            readonly property bool isDone: index < root.step
                            readonly property bool isCurrent: index === root.step

                            Layout.fillWidth: index < 4
                            spacing: 8

                            Rectangle {
                                width: 24
                                height: 24
                                radius: 12
                                color: isCurrent
                                    ? Kirigami.Theme.highlightColor
                                    : (isDone
                                        ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                  Kirigami.Theme.highlightColor.g,
                                                  Kirigami.Theme.highlightColor.b, 0.18)
                                        : "transparent")
                                border.width: 1.5
                                border.color: (isCurrent || isDone)
                                    ? Kirigami.Theme.highlightColor
                                    : Qt.rgba(Kirigami.Theme.textColor.r,
                                              Kirigami.Theme.textColor.g,
                                              Kirigami.Theme.textColor.b, 0.25)

                                Controls.Label {
                                    anchors.centerIn: parent
                                    text: isDone ? "✓" : String(index + 1)
                                    font.pixelSize: 12
                                    font.weight: Font.DemiBold
                                    color: isCurrent
                                        ? Kirigami.Theme.highlightedTextColor
                                        : (isDone ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor)
                                }
                            }

                            Controls.Label {
                                text: modelData
                                font.pixelSize: 12
                                font.weight: isCurrent ? Font.DemiBold : Font.Normal
                                color: isCurrent
                                    ? Kirigami.Theme.textColor
                                    : Kirigami.Theme.disabledTextColor
                            }

                            Rectangle {
                                visible: index < 4
                                Layout.fillWidth: true
                                Layout.leftMargin: 6
                                Layout.rightMargin: 10
                                height: 2
                                radius: 1
                                color: isDone
                                    ? Kirigami.Theme.highlightColor
                                    : Qt.rgba(Kirigami.Theme.textColor.r,
                                              Kirigami.Theme.textColor.g,
                                              Kirigami.Theme.textColor.b, 0.14)
                            }
                        }
                    }
                }
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: Qt.rgba(Kirigami.Theme.textColor.r,
                               Kirigami.Theme.textColor.g,
                               Kirigami.Theme.textColor.b, 0.12)
            }
        }

        // Inline validation / apply error message
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.leftMargin: 28
            Layout.rightMargin: 28
            Layout.topMargin: visible ? 12 : 0
            visible: root.errorText.length > 0
            text: root.errorText
            type: Kirigami.MessageType.Error
            showCloseButton: true
            onVisibleChanged: {
                if (!visible) {
                    root.errorText = ""
                }
            }
        }

        // Step content area
        Controls.ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true

            StackLayout {
                width: parent.width
                currentIndex: root.step

                // ===== STEP 1: SERVER =====
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 14

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.margins: 28
                        spacing: 14

                        ColumnLayout {
                            spacing: 2
                            Kirigami.Heading { text: i18n("Find the server"); level: 2; font.weight: Font.DemiBold }
                            Controls.Label {
                                text: i18n("Type a server hostname, IP address, or paste an smb:// URL.")
                                color: Kirigami.Theme.disabledTextColor
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Controls.Label { text: i18n("Server address"); font.weight: Font.Medium }

                            Controls.TextField {
                                Layout.fillWidth: true
                                placeholderText: i18n("nas.local, 192.168.1.20, or smb://server/share")
                                text: root.serverInput
                                onTextChanged: root.serverInput = text
                                onAccepted: {
                                    if (root.canAdvance()) {
                                        root.goNext()
                                    }
                                }
                            }

                            Controls.Label {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                font.pixelSize: 12
                                color: Kirigami.Theme.disabledTextColor
                                text: i18n("Tip: Pasting a full smb://server/share address pre-fills the share name automatically. Live mDNS and WS-Discovery server browsing arrives in Milestone M3.")
                            }
                        }
                    }
                }

                // ===== STEP 2: SIGN IN =====
                ColumnLayout {
                    Layout.fillWidth: true

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.margins: 28
                        spacing: 16

                        ColumnLayout {
                            spacing: 2
                            Kirigami.Heading {
                                text: i18n("Sign in to %1", root.serverHost)
                                level: 2
                                font.weight: Font.DemiBold
                            }
                            Controls.Label {
                                text: i18n("Use the account set up on the NAS or Windows PC for this share.")
                                color: Kirigami.Theme.disabledTextColor
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12

                            // Guest card
                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: guestRow.implicitHeight + 24
                                radius: 8
                                color: root.authKind === "guest"
                                    ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                              Kirigami.Theme.highlightColor.g,
                                              Kirigami.Theme.highlightColor.b, 0.14)
                                    : Kirigami.Theme.alternateBackgroundColor
                                border.width: 1
                                border.color: root.authKind === "guest"
                                    ? Kirigami.Theme.highlightColor
                                    : Qt.rgba(Kirigami.Theme.textColor.r,
                                              Kirigami.Theme.textColor.g,
                                              Kirigami.Theme.textColor.b, 0.14)

                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: root.authKind = "guest"
                                }

                                RowLayout {
                                    id: guestRow
                                    anchors.fill: parent
                                    anchors.margins: 12
                                    spacing: 10

                                    Controls.RadioButton {
                                        checked: root.authKind === "guest"
                                        onClicked: root.authKind = "guest"
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Controls.Label { text: i18n("Guest"); font.weight: Font.DemiBold }
                                        Controls.Label {
                                            Layout.fillWidth: true
                                            wrapMode: Text.WordWrap
                                            font.pixelSize: 12
                                            color: Kirigami.Theme.disabledTextColor
                                            text: i18n("No account. Only works if the share allows guests.")
                                        }
                                    }
                                }
                            }

                            // Account card
                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: acctRow.implicitHeight + 24
                                radius: 8
                                color: root.authKind === "password"
                                    ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                              Kirigami.Theme.highlightColor.g,
                                              Kirigami.Theme.highlightColor.b, 0.14)
                                    : Kirigami.Theme.alternateBackgroundColor
                                border.width: 1
                                border.color: root.authKind === "password"
                                    ? Kirigami.Theme.highlightColor
                                    : Qt.rgba(Kirigami.Theme.textColor.r,
                                              Kirigami.Theme.textColor.g,
                                              Kirigami.Theme.textColor.b, 0.14)

                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: root.authKind = "password"
                                }

                                RowLayout {
                                    id: acctRow
                                    anchors.fill: parent
                                    anchors.margins: 12
                                    spacing: 10

                                    Controls.RadioButton {
                                        checked: root.authKind === "password"
                                        onClicked: root.authKind = "password"
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        Controls.Label { text: i18n("Account"); font.weight: Font.DemiBold }
                                        Controls.Label {
                                            Layout.fillWidth: true
                                            wrapMode: Text.WordWrap
                                            font.pixelSize: 12
                                            color: Kirigami.Theme.disabledTextColor
                                            text: i18n("Username and password on the server.")
                                        }
                                    }
                                }
                            }
                        }

                        RowLayout {
                            visible: root.authKind === "password"
                            Layout.fillWidth: true
                            spacing: 14

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 5
                                Controls.Label { text: i18n("Username"); font.weight: Font.Medium }
                                Controls.TextField {
                                    Layout.fillWidth: true
                                    placeholderText: i18n("media-user")
                                    text: root.username
                                    onTextChanged: root.username = text
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 5
                                Controls.Label { text: i18n("Password"); font.weight: Font.Medium }
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 4
                                    Controls.TextField {
                                        Layout.fillWidth: true
                                        echoMode: root.showPassword ? TextInput.Normal : TextInput.Password
                                        placeholderText: i18n("Enter server password")
                                        text: root.password
                                        onTextChanged: {
                                            root.password = text
                                            root.updateCredentials = true
                                        }
                                    }
                                    Controls.ToolButton {
                                        icon.name: root.showPassword ? "view-hidden" : "view-visible"
                                        onClicked: root.showPassword = !root.showPassword
                                    }
                                }
                            }
                        }

                        ColumnLayout {
                            visible: root.authKind === "password"
                            Layout.preferredWidth: 360
                            spacing: 5
                            Controls.Label { text: i18n("Domain / workgroup (optional)"); font.weight: Font.Medium }
                            Controls.TextField {
                                Layout.fillWidth: true
                                placeholderText: "WORKGROUP"
                                text: root.domain
                                onTextChanged: root.domain = text
                            }
                            Controls.Label {
                                font.pixelSize: 12
                                color: Kirigami.Theme.disabledTextColor
                                text: i18n("Leave blank unless the server is part of a Windows domain.")
                            }
                        }

                        // Security explanation note (matching Mockup 3)
                        Rectangle {
                            visible: root.authKind === "password"
                            Layout.fillWidth: true
                            implicitHeight: lockNoteRow.implicitHeight + 20
                            radius: 7
                            color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                           Kirigami.Theme.highlightColor.g,
                                           Kirigami.Theme.highlightColor.b, 0.11)
                            border.width: 1
                            border.color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                  Kirigami.Theme.highlightColor.g,
                                                  Kirigami.Theme.highlightColor.b, 0.35)

                            RowLayout {
                                id: lockNoteRow
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 10

                                Kirigami.Icon {
                                    source: "object-locked"
                                    implicitWidth: 18
                                    implicitHeight: 18
                                    color: Kirigami.Theme.highlightColor
                                }

                                Controls.Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    font.pixelSize: 12
                                    text: i18n("The password is saved in /etc/plasmaqol/credentials/ (mode 0600, readable only by root). That lets shares mount at startup or on first open — before your desktop wallet is unlocked. PlasmaQoL never reads it back.")
                                }
                            }
                        }
                    }
                }

                // ===== STEP 3: SHARES =====
                ColumnLayout {
                    Layout.fillWidth: true

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.margins: 28
                        spacing: 14

                        ColumnLayout {
                            spacing: 2
                            Kirigami.Heading {
                                text: i18n("Choose share on %1", root.serverHost)
                                level: 2
                                font.weight: Font.DemiBold
                            }
                            Controls.Label {
                                text: i18n("Enter the exported SMB share name on the server.")
                                color: Kirigami.Theme.disabledTextColor
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Controls.Label { text: i18n("Share name"); font.weight: Font.Medium }
                            Controls.TextField {
                                Layout.fillWidth: true
                                placeholderText: i18n("e.g. media, photos, backups")
                                text: root.manualShareName
                                onTextChanged: root.manualShareName = text
                                onAccepted: {
                                    if (root.canAdvance()) {
                                        root.goNext()
                                    }
                                }
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                font.pixelSize: 12
                                color: Kirigami.Theme.disabledTextColor
                                text: i18n("Full UNC path will be: //%1/%2",
                                           root.serverHost,
                                           root.manualShareName.trim().length > 0 ? root.manualShareName.trim() : "<share>")
                            }
                        }
                    }
                }

                // ===== STEP 4: OPTIONS (matches Mockup 5) =====
                ColumnLayout {
                    Layout.fillWidth: true

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.margins: 28
                        spacing: 14

                        Kirigami.Heading {
                            text: i18n("Options for %1", root.manualShareName)
                            level: 2
                            font.weight: Font.DemiBold
                        }

                        // Group 1: Where it shows up
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: whereCol.implicitHeight + 28
                            radius: 8
                            color: Kirigami.Theme.alternateBackgroundColor
                            border.width: 1
                            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.12)

                            ColumnLayout {
                                id: whereCol
                                anchors.fill: parent
                                anchors.margins: 14
                                spacing: 12

                                Controls.Label {
                                    text: i18n("WHERE IT SHOWS UP")
                                    font.pixelSize: 11
                                    font.weight: Font.DemiBold
                                    font.letterSpacing: 0.7
                                    color: Kirigami.Theme.disabledTextColor
                                }

                                OptionHelpRow {
                                    Layout.fillWidth: true
                                    label: i18n("Display name")
                                    summary: i18n("Friendly label shown in PlasmaQoL and Dolphin Places.")
                                    Controls.TextField {
                                        Layout.preferredWidth: 250
                                        text: root.displayName
                                        onTextChanged: root.displayName = text
                                    }
                                }

                                Kirigami.Separator { Layout.fillWidth: true }

                                OptionHelpRow {
                                    Layout.fillWidth: true
                                    label: i18n("Mount point")
                                    summary: i18n("On Bazzite /mnt is a shortcut to /var/mnt, so the real path is used. The folder is created for you.")
                                    detailedHelp: i18n("systemd mount units require a real directory path without symlinks. Because /mnt is a symlink to /var/mnt on Fedora Atomic / Bazzite, PlasmaQoL automatically converts /mnt/... to /var/mnt/.... Default: /var/mnt/<share>.")
                                    Controls.TextField {
                                        Layout.preferredWidth: 250
                                        text: root.mountPoint
                                        onTextChanged: root.mountPoint = text
                                    }
                                }

                                Kirigami.InlineMessage {
                                    readonly property string warnMsg: root.controller.checkMountPointWarning(
                                                                          root.mountPoint, root.editingShareId)
                                    Layout.fillWidth: true
                                    visible: warnMsg.length > 0
                                    type: Kirigami.MessageType.Warning
                                    text: warnMsg
                                }

                                Kirigami.Separator { Layout.fillWidth: true }

                                OptionHelpRow {
                                    Layout.fillWidth: true
                                    label: i18n("Add to Dolphin's Places")
                                    summary: i18n("Puts a shortcut in Dolphin's sidebar under Places so you can open it in one click without remembering the path.")
                                    Controls.Switch {
                                        checked: root.addToPlaces
                                        onToggled: root.addToPlaces = checked
                                    }
                                }
                            }
                        }

                        // Group 2: When to mount
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: whenCol.implicitHeight + 28
                            radius: 8
                            color: Kirigami.Theme.alternateBackgroundColor
                            border.width: 1
                            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.12)

                            ColumnLayout {
                                id: whenCol
                                anchors.fill: parent
                                anchors.margins: 14
                                spacing: 10

                                Controls.Label {
                                    text: i18n("WHEN TO MOUNT")
                                    font.pixelSize: 11
                                    font.weight: Font.DemiBold
                                    font.letterSpacing: 0.7
                                    color: Kirigami.Theme.disabledTextColor
                                }

                                // Automount option
                                Rectangle {
                                    Layout.fillWidth: true
                                    implicitHeight: autoRow.implicitHeight + 20
                                    radius: 7
                                    color: root.mountMode === "automount"
                                        ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                  Kirigami.Theme.highlightColor.g,
                                                  Kirigami.Theme.highlightColor.b, 0.13)
                                        : "transparent"
                                    border.width: 1
                                    border.color: root.mountMode === "automount"
                                        ? Kirigami.Theme.highlightColor
                                        : Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.14)

                                    MouseArea { anchors.fill: parent; onClicked: root.mountMode = "automount" }

                                    RowLayout {
                                        id: autoRow
                                        anchors.fill: parent
                                        anchors.margins: 10
                                        spacing: 10

                                        Controls.RadioButton {
                                            Layout.alignment: Qt.AlignTop
                                            checked: root.mountMode === "automount"
                                            onClicked: root.mountMode = "automount"
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 4

                                            RowLayout {
                                                spacing: 8
                                                Controls.Label { text: i18n("When first opened"); font.weight: Font.DemiBold }
                                                Controls.Label {
                                                    text: i18n("Recommended")
                                                    font.pixelSize: 11
                                                    color: Kirigami.Theme.highlightColor
                                                }
                                                Controls.Label {
                                                    text: "systemd automount"
                                                    font.pixelSize: 11
                                                    color: Kirigami.Theme.disabledTextColor
                                                }
                                            }

                                            Controls.Label {
                                                Layout.fillWidth: true
                                                wrapMode: Text.WordWrap
                                                font.pixelSize: 12
                                                color: Kirigami.Theme.disabledTextColor
                                                text: i18n("Mounts the moment anything opens the folder. Doesn't slow down startup and doesn't wake a sleeping NAS until you need it.")
                                            }

                                            RowLayout {
                                                visible: root.mountMode === "automount"
                                                Layout.topMargin: 4
                                                spacing: 8

                                                Controls.Label { text: i18n("Unmount after"); font.pixelSize: 12 }
                                                Controls.ComboBox {
                                                    model: [
                                                        { label: i18n("5 minutes idle"), secs: 300 },
                                                        { label: i18n("10 minutes idle"), secs: 600 },
                                                        { label: i18n("30 minutes idle"), secs: 1800 },
                                                        { label: i18n("1 hour idle"), secs: 3600 },
                                                        { label: i18n("Never"), secs: 0 }
                                                    ]
                                                    textRole: "label"
                                                    currentIndex: {
                                                        for (var i = 0; i < model.length; ++i) {
                                                            if (model[i].secs === root.idleTimeoutSec) return i
                                                        }
                                                        return 1
                                                    }
                                                    onActivated: function(idx) { root.idleTimeoutSec = model[idx].secs }
                                                }
                                            }
                                        }
                                    }
                                }

                                // Boot option
                                Rectangle {
                                    Layout.fillWidth: true
                                    implicitHeight: bootRow.implicitHeight + 20
                                    radius: 7
                                    color: root.mountMode === "boot"
                                        ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                  Kirigami.Theme.highlightColor.g,
                                                  Kirigami.Theme.highlightColor.b, 0.13)
                                        : "transparent"
                                    border.width: 1
                                    border.color: root.mountMode === "boot"
                                        ? Kirigami.Theme.highlightColor
                                        : Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.14)

                                    MouseArea { anchors.fill: parent; onClicked: root.mountMode = "boot" }

                                    RowLayout {
                                        id: bootRow
                                        anchors.fill: parent
                                        anchors.margins: 10
                                        spacing: 10

                                        Controls.RadioButton {
                                            Layout.alignment: Qt.AlignTop
                                            checked: root.mountMode === "boot"
                                            onClicked: root.mountMode = "boot"
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 3
                                            RowLayout {
                                                spacing: 8
                                                Controls.Label { text: i18n("At startup"); font.weight: Font.DemiBold }
                                                Controls.Label {
                                                    text: "WantedBy=remote-fs.target · nofail"
                                                    font.pixelSize: 11
                                                    color: Kirigami.Theme.disabledTextColor
                                                }
                                            }
                                            Controls.Label {
                                                Layout.fillWidth: true
                                                wrapMode: Text.WordWrap
                                                font.pixelSize: 12
                                                color: Kirigami.Theme.disabledTextColor
                                                text: i18n("Always mounted after boot. Best for Steam libraries, media servers, or sync tools. Uses nofail so startup won't hang if the server is offline.")
                                            }
                                        }
                                    }
                                }

                                // Manual option
                                Rectangle {
                                    Layout.fillWidth: true
                                    implicitHeight: manualRow.implicitHeight + 20
                                    radius: 7
                                    color: root.mountMode === "manual"
                                        ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                  Kirigami.Theme.highlightColor.g,
                                                  Kirigami.Theme.highlightColor.b, 0.13)
                                        : "transparent"
                                    border.width: 1
                                    border.color: root.mountMode === "manual"
                                        ? Kirigami.Theme.highlightColor
                                        : Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.14)

                                    MouseArea { anchors.fill: parent; onClicked: root.mountMode = "manual" }

                                    RowLayout {
                                        id: manualRow
                                        anchors.fill: parent
                                        anchors.margins: 10
                                        spacing: 10

                                        Controls.RadioButton {
                                            Layout.alignment: Qt.AlignTop
                                            checked: root.mountMode === "manual"
                                            onClicked: root.mountMode = "manual"
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 3
                                            Controls.Label { text: i18n("Only when I click Mount"); font.weight: Font.DemiBold }
                                            Controls.Label {
                                                Layout.fillWidth: true
                                                wrapMode: Text.WordWrap
                                                font.pixelSize: 12
                                                color: Kirigami.Theme.disabledTextColor
                                                text: i18n("Never mounts automatically. Best for shares you rarely use or that only exist on certain networks.")
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Group 3: Access
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: accessCol.implicitHeight + 28
                            radius: 8
                            color: Kirigami.Theme.alternateBackgroundColor
                            border.width: 1
                            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.12)

                            ColumnLayout {
                                id: accessCol
                                anchors.fill: parent
                                anchors.margins: 14
                                spacing: 12

                                Controls.Label {
                                    text: i18n("ACCESS")
                                    font.pixelSize: 11
                                    font.weight: Font.DemiBold
                                    font.letterSpacing: 0.7
                                    color: Kirigami.Theme.disabledTextColor
                                }

                                OptionHelpRow {
                                    Layout.fillWidth: true
                                    label: i18n("Files owned by")
                                    summary: i18n("Everything on the share appears owned by you so you can edit without sudo. The server still enforces its own permissions.")
                                    technicalName: "uid=" + root.controller.currentUid + " gid=" + root.controller.currentGid
                                    detailedHelp: i18n("SMB doesn't map Linux UIDs directly unless POSIX extensions are negotiated. Setting uid=%1,gid=%2 makes mounted files locally writable by your account without needing root.", root.controller.currentUid, root.controller.currentGid)
                                    Controls.Label {
                                        text: i18n("You (uid %1)", root.controller.currentUid)
                                        font.weight: Font.Medium
                                    }
                                }

                                Kirigami.Separator { Layout.fillWidth: true }

                                OptionHelpRow {
                                    Layout.fillWidth: true
                                    label: i18n("Read-only")
                                    summary: i18n("Protects the share from accidental changes or deletes on this PC. Good for archives and backups.")
                                    technicalName: "ro"
                                    Controls.Switch {
                                        checked: root.readOnly
                                        onToggled: root.readOnly = checked
                                    }
                                }
                            }
                        }

                        // Group 4: Collapsible Advanced options (matches Mockup 5)
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: advCol.implicitHeight + 28
                            radius: 8
                            color: Kirigami.Theme.alternateBackgroundColor
                            border.width: 1
                            border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                  Kirigami.Theme.textColor.g,
                                                  Kirigami.Theme.textColor.b, 0.12)

                            ColumnLayout {
                                id: advCol
                                anchors.fill: parent
                                anchors.margins: 14
                                spacing: 12

                                Controls.AbstractButton {
                                    Layout.fillWidth: true
                                    implicitHeight: 24
                                    onClicked: root.advancedExpanded = !root.advancedExpanded

                                    contentItem: RowLayout {
                                        spacing: 8
                                        Kirigami.Icon {
                                            source: root.advancedExpanded ? "arrow-down" : "arrow-right"
                                            implicitWidth: 14
                                            implicitHeight: 14
                                            color: Kirigami.Theme.disabledTextColor
                                        }
                                        Controls.Label {
                                            text: i18n("ADVANCED")
                                            font.pixelSize: 11
                                            font.weight: Font.DemiBold
                                            font.letterSpacing: 0.7
                                            color: Kirigami.Theme.disabledTextColor
                                        }
                                        Item { Layout.fillWidth: true }
                                    }
                                }

                                ColumnLayout {
                                    visible: root.advancedExpanded
                                    Layout.fillWidth: true
                                    spacing: 12

                                    OptionHelpRow {
                                        Layout.fillWidth: true
                                        label: i18n("SMB version")
                                        summary: i18n("Auto negotiates the newest version both sides support (usually 3.1.1). Pick 3.0 / 2.1 only for older servers that fail with 'Host is down'.")
                                        technicalName: "vers="
                                        detailedHelp: i18n("SMB 3.1.1 offers the strongest security and performance. SMB 1.0 is legacy and insecure — use it only on very old NAS appliances that cannot be upgraded.")
                                        Controls.ComboBox {
                                            model: ["auto", "3.1.1", "3.0", "2.1", "1.0"]
                                            currentIndex: Math.max(0, model.indexOf(root.smbVersion))
                                            onActivated: function(idx) { root.smbVersion = model[idx] }
                                        }
                                    }

                                    Kirigami.Separator { Layout.fillWidth: true }

                                    OptionHelpRow {
                                        Layout.fillWidth: true
                                        label: i18n("Encrypt traffic")
                                        summary: i18n("Encrypts all SMB traffic on the wire. Worth it on untrusted/shared networks; costs some throughput on fast LANs. Requires SMB 3.")
                                        technicalName: "seal"
                                        Controls.Switch {
                                            checked: root.encryptTraffic
                                            onToggled: root.encryptTraffic = checked
                                        }
                                    }

                                    Kirigami.Separator { Layout.fillWidth: true }

                                    OptionHelpRow {
                                        Layout.fillWidth: true
                                        label: i18n("Cache mode")
                                        summary: i18n("Strict (default) is always safe. Loose is faster for read-heavy media libraries but can show stale files. None disables caching.")
                                        technicalName: "cache="
                                        Controls.ComboBox {
                                            model: ["strict", "loose", "none"]
                                            currentIndex: Math.max(0, model.indexOf(root.cacheMode))
                                            onActivated: function(idx) { root.cacheMode = model[idx] }
                                        }
                                    }

                                    Kirigami.Separator { Layout.fillWidth: true }

                                    OptionHelpRow {
                                        Layout.fillWidth: true
                                        label: i18n("Disable file locking")
                                        summary: i18n("Fixes Wine/Proton games and SQLite apps that fail with byte-range lock errors on network drives. Trade-off: two PCs can overwrite each other's edits.")
                                        technicalName: "nobrl"
                                        Controls.Switch {
                                            checked: root.disableFileLocking
                                            onToggled: root.disableFileLocking = checked
                                        }
                                    }

                                    Kirigami.Separator { Layout.fillWidth: true }

                                    OptionHelpRow {
                                        Layout.fillWidth: true
                                        label: i18n("Client-generated inode numbers")
                                        summary: i18n("Helps apps that fail with 64-bit server inode numbers or stale inode warnings.")
                                        technicalName: "noserverino"
                                        Controls.Switch {
                                            checked: root.noServerIno
                                            onToggled: root.noServerIno = checked
                                        }
                                    }

                                    Kirigami.Separator { Layout.fillWidth: true }

                                    OptionHelpRow {
                                        Layout.fillWidth: true
                                        label: i18n("Minshall+French symlinks")
                                        summary: i18n("Allows creating Linux symbolic links on shares hosted by Windows or servers without POSIX extensions.")
                                        technicalName: "mfsymlinks"
                                        Controls.Switch {
                                            checked: root.mfSymlinks
                                            onToggled: root.mfSymlinks = checked
                                        }
                                    }

                                    Kirigami.Separator { Layout.fillWidth: true }

                                    OptionHelpRow {
                                        Layout.fillWidth: true
                                        label: i18n("Extra mount options")
                                        summary: i18n("Comma-separated mount.cifs options checked against an allowlist before saving.")
                                        Controls.TextField {
                                            Layout.preferredWidth: 250
                                            placeholderText: "e.g. soft,actimeo=30"
                                            text: root.extraOptions
                                            onTextChanged: root.extraOptions = text
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // ===== STEP 5: REVIEW & APPLY (matches Mockup 6) =====
                ColumnLayout {
                    Layout.fillWidth: true

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.margins: 28
                        spacing: 14

                        ColumnLayout {
                            spacing: 2
                            Kirigami.Heading {
                                text: root.editMode
                                    ? i18n("Ready to update %1", root.displayName)
                                    : i18n("Ready to add %1", root.displayName)
                                level: 2
                                font.weight: Font.DemiBold
                            }
                            Controls.Label {
                                text: i18n("Here is everything that will be written to your system.")
                                color: Kirigami.Theme.disabledTextColor
                            }
                        }

                        // Summary bullets
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Controls.Label {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                text: i18n("✓  %1 → %2 · %3%4",
                                           root.displayName,
                                           root.mountPoint,
                                           root.mountMode === "automount"
                                               ? i18n("mounts when first opened")
                                               : (root.mountMode === "boot" ? i18n("mounts at startup (nofail)")
                                                                            : i18n("manual mount")),
                                           root.addToPlaces ? i18n(" · in Dolphin Places") : "")
                            }

                            Controls.Label {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                color: Kirigami.Theme.disabledTextColor
                                text: root.authKind === "guest"
                                    ? i18n("Guest sign-in (no credentials file needed)")
                                    : (root.updateCredentials
                                        ? i18n("Signed in as %1 · password saved root-only (0600)", root.username)
                                        : i18n("Keeping existing root-only credentials for %1", root.username))
                            }
                        }

                        // Split file list + generated unit preview
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 270
                            spacing: 12

                            Rectangle {
                                Layout.preferredWidth: 290
                                Layout.fillHeight: true
                                radius: 8
                                color: Kirigami.Theme.alternateBackgroundColor
                                border.width: 1
                                border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                      Kirigami.Theme.textColor.g,
                                                      Kirigami.Theme.textColor.b, 0.14)

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 8
                                    spacing: 4

                                    Controls.Label {
                                        text: i18n("FILES TO BE WRITTEN")
                                        font.pixelSize: 11
                                        font.weight: Font.DemiBold
                                        font.letterSpacing: 0.7
                                        color: Kirigami.Theme.disabledTextColor
                                        Layout.leftMargin: 6
                                        Layout.topMargin: 2
                                        Layout.bottomMargin: 4
                                    }

                                    ListView {
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        clip: true
                                        model: root.previewFiles
                                        spacing: 2

                                        delegate: Controls.AbstractButton {
                                            required property int index
                                            required property var modelData
                                            readonly property bool selected: root.selectedPreviewIndex === index

                                            width: ListView.view.width
                                            implicitHeight: 30
                                            onClicked: root.selectedPreviewIndex = index

                                            background: Rectangle {
                                                radius: 5
                                                color: selected
                                                    ? Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                              Kirigami.Theme.highlightColor.g,
                                                              Kirigami.Theme.highlightColor.b, 0.18)
                                                    : "transparent"
                                            }

                                            contentItem: RowLayout {
                                                anchors.fill: parent
                                                anchors.leftMargin: 8
                                                anchors.rightMargin: 8
                                                spacing: 6

                                                Controls.Label {
                                                    text: "+"
                                                    font.weight: Font.Bold
                                                    color: Kirigami.Theme.positiveTextColor
                                                }

                                                Controls.Label {
                                                    Layout.fillWidth: true
                                                    text: modelData.displayPath
                                                    font.family: "monospace"
                                                    font.pixelSize: 12
                                                    elide: Text.ElideMiddle
                                                }

                                                Kirigami.Icon {
                                                    visible: !!modelData.isSecret
                                                    source: "object-locked"
                                                    implicitWidth: 14
                                                    implicitHeight: 14
                                                    color: Kirigami.Theme.disabledTextColor
                                                }
                                            }
                                        }
                                    }
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                radius: 8
                                color: Qt.darker(Kirigami.Theme.backgroundColor, 1.25)
                                border.width: 1
                                border.color: Qt.rgba(Kirigami.Theme.textColor.r,
                                                      Kirigami.Theme.textColor.g,
                                                      Kirigami.Theme.textColor.b, 0.14)

                                Controls.ScrollView {
                                    anchors.fill: parent
                                    anchors.margins: 10
                                    clip: true

                                    Controls.TextArea {
                                        readOnly: true
                                        selectByMouse: true
                                        font.family: "monospace"
                                        font.pixelSize: 12
                                        background: null
                                        text: (root.previewFiles.length > root.selectedPreviewIndex)
                                            ? root.previewFiles[root.selectedPreviewIndex].content
                                            : ""
                                    }
                                }
                            }
                        }

                        RowLayout {
                            spacing: 10

                            Controls.Button {
                                flat: true
                                text: i18n("Copy as fstab line")
                                icon.name: "edit-copy"
                                onClicked: root.controller.copyToClipboard(
                                               root.controller.fstabLinesForDrafts(root.buildDraftList()))
                            }

                            Controls.Button {
                                flat: true
                                text: i18n("Copy all files")
                                icon.name: "edit-copy"
                                onClicked: root.controller.copyToClipboard(
                                               root.controller.allFilesTextForDrafts(
                                                   root.buildDraftList(),
                                                   root.updateCredentials && root.authKind === "password"))
                            }
                        }

                        // Safety note (matching Mockup 6)
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: safetyRow.implicitHeight + 18
                            radius: 7
                            color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                           Kirigami.Theme.highlightColor.g,
                                           Kirigami.Theme.highlightColor.b, 0.11)
                            border.width: 1
                            border.color: Qt.rgba(Kirigami.Theme.highlightColor.r,
                                                  Kirigami.Theme.highlightColor.g,
                                                  Kirigami.Theme.highlightColor.b, 0.35)

                            RowLayout {
                                id: safetyRow
                                anchors.fill: parent
                                anchors.margins: 9
                                spacing: 10

                                Kirigami.Icon {
                                    source: "documentinfo"
                                    implicitWidth: 16
                                    implicitHeight: 16
                                    color: Kirigami.Theme.highlightColor
                                }

                                Controls.Label {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    font.pixelSize: 12
                                    text: i18n("You'll be asked for your password once. Existing files are backed up first, and if any step fails everything is rolled back.")
                                }
                            }
                        }
                    }
                }
            }
        }

        // Bottom wizard footer
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 56
            color: Qt.darker(Kirigami.Theme.backgroundColor, 1.08)

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                height: 1
                color: Qt.rgba(Kirigami.Theme.textColor.r,
                               Kirigami.Theme.textColor.g,
                               Kirigami.Theme.textColor.b, 0.12)
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 20
                spacing: 8

                Controls.Button {
                    flat: true
                    text: i18n("Cancel")
                    enabled: !root.controller.busy
                    onClicked: root.close()
                }

                Item { Layout.fillWidth: true }

                Controls.Button {
                    text: i18n("Back")
                    enabled: !root.controller.busy && (root.step > 0 && !(root.editMode && root.step === 3))
                    onClicked: root.goBack()
                }

                Controls.AbstractButton {
                    id: nextApplyBtn
                    implicitHeight: 34
                    leftPadding: 16
                    rightPadding: 16
                    enabled: !root.controller.busy && root.canAdvance()
                    onClicked: root.goNext()

                    background: Rectangle {
                        radius: 6
                        opacity: nextApplyBtn.enabled ? 1.0 : 0.45
                        color: nextApplyBtn.down
                            ? Qt.darker(Kirigami.Theme.highlightColor, 1.15)
                            : (nextApplyBtn.hovered
                                ? Qt.lighter(Kirigami.Theme.highlightColor, 1.08)
                                : Kirigami.Theme.highlightColor)
                    }

                    contentItem: RowLayout {
                        spacing: 6

                        Kirigami.Icon {
                            visible: root.step === 4
                            source: "object-locked"
                            implicitWidth: 15
                            implicitHeight: 15
                            color: Kirigami.Theme.highlightedTextColor
                        }

                        Controls.Label {
                            text: root.step === 4
                                ? (root.controller.busy ? i18n("Applying…") : i18n("Apply"))
                                : i18n("Next")
                            font.weight: Font.DemiBold
                            color: Kirigami.Theme.highlightedTextColor
                        }
                    }
                }
            }
        }
    }
}
