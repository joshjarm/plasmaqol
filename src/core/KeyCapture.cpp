// SPDX-License-Identifier: GPL-3.0-or-later

#include "KeyCapture.h"

#include <QChar>
#include <QKeySequence>

namespace PlasmaQoL {

QString portableKeySequence(int key, int modifiers) {
    switch (key) {
    case Qt::Key_Control:
    case Qt::Key_Shift:
    case Qt::Key_Alt:
    case Qt::Key_Meta:
    case Qt::Key_Super_L:
    case Qt::Key_Super_R:
    case Qt::Key_AltGr:
    case Qt::Key_unknown:
    case 0:
        return {};
    default:
        break;
    }

    Qt::KeyboardModifiers mods = static_cast<Qt::KeyboardModifiers>(modifiers) &
                                 (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);

    if (key == Qt::Key_Backtab) {
        key = Qt::Key_Tab;
        mods |= Qt::ShiftModifier;
    }

    // Shift is already spent on producing symbols such as "!" or "%", so KWin reports the key without it.
    // Letters, Space and non-printing keys keep Shift as a real modifier.
    const bool printable = key < Qt::Key_Escape;
    if (printable && key != Qt::Key_Space && !QChar::isLetter(static_cast<char32_t>(key))) {
        mods &= ~Qt::KeyboardModifiers(Qt::ShiftModifier);
    }

    return QKeySequence(QKeyCombination(mods, static_cast<Qt::Key>(key))).toString(QKeySequence::PortableText);
}

} // namespace PlasmaQoL
