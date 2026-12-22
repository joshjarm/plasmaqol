// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

namespace PlasmaQoL {

/// Turn a recorded key press into the portable sequence KWin will match (e.g. "Meta+Alt+1").
/// Returns an empty string while only modifier keys are held.
QString portableKeySequence(int key, int modifiers);

} // namespace PlasmaQoL
