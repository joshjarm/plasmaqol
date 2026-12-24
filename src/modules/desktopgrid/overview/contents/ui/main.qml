// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.kwin as KWinComponents

KWinComponents.SceneEffect {
    id: effect

    property bool activated: false
    // Counts the screens that KWin has created from the delegate, see activate()
    property int viewsCreated: 0
    property int attemptsLeft: 0
    readonly property int animationDuration: Kirigami.Units.longDuration

    // Kept in a property so that the component outlives each showing.
    property var screenView: Qt.createComponent("ScreenView.qml")
    delegate: screenView

    KWinComponents.ShortcutHandler {
        name: "PlasmaQoL Overview"
        text: i18nd("plasmaqol", "Toggle Desktop Overview (PlasmaQoL)")
        sequence: "Meta+W"
        onActivated: effect.toggle()
    }

    Instantiator {
        model: effect.configuration.BorderActivate

        KWinComponents.ScreenEdgeHandler {
            required property int modelData

            mode: KWinComponents.ScreenEdgeHandler.Pointer
            edge: modelData
            onActivated: effect.toggle()
        }
    }

    Timer {
        id: hideTimer
        interval: effect.animationDuration
        onTriggered: effect.visible = false
    }

    Timer {
        id: retryTimer
        interval: 50
        onTriggered: effect.activate()
    }

    function toggle() {
        if (activated || retryTimer.running) {
            retryTimer.stop();
            deactivate();
        } else {
            attemptsLeft = 40; // Two seconds; the desktop switch animation takes about one
            activate();
        }
    }

    function activate() {
        hideTimer.stop();
        const closing = visible;
        const before = viewsCreated;
        visible = true;
        if (closing || viewsCreated > before) {
            activated = true;
            return;
        }
        // KWin shows nothing while another effect fills the screen, such as the desktop switch animation, and does not
        // say so. Try again until that is over.
        visible = false;
        if (attemptsLeft > 0) {
            --attemptsLeft;
            retryTimer.start();
        }
    }

    function deactivate() {
        if (activated) {
            activated = false;
            hideTimer.start();
        }
    }
}
