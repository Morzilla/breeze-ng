/*
    SPDX-FileCopyrightText: 2017 Marco Martin <mart@kde.org>
    SPDX-FileCopyrightText: 2017 The Qt Company Ltd.

    SPDX-FileCopyrightText: 2026 Morzilla

    SPDX-License-Identifier: LGPL-3.0-only OR GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Templates as T
import org.kde.desktop as Desktop

// Breeze NG Aurora: qqc2-desktop-style's SwitchDelegate with the knob and pill of a slider (NgSwitchIndicator)
Desktop.SwitchDelegate {
    id: controlRoot

    indicator: NgSwitchIndicator {
        // (placed as qqc2-desktop-style places its own)
        x: !controlRoot.mirrored ? controlRoot.horizontalPadding : controlRoot.width - width - controlRoot.horizontalPadding
        y: controlRoot.topPadding + (controlRoot.display === T.AbstractButton.TextUnderIcon ? 0 : ((controlRoot.availableHeight - height) / 2))
        control: controlRoot
    }
}
