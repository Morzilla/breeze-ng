/*
    SPDX-FileCopyrightText: 2017 Marco Martin <mart@kde.org>
    SPDX-FileCopyrightText: 2017 The Qt Company Ltd.

    SPDX-FileCopyrightText: 2026 Morzilla

    SPDX-License-Identifier: LGPL-3.0-only OR GPL-2.0-or-later
*/

import QtQuick
import org.kde.desktop as Desktop

// Breeze NG Aurora: qqc2-desktop-style's Switch with the knob and pill of a slider (NgSwitchIndicator)
Desktop.Switch {
    id: control

    indicator: NgSwitchIndicator {
        // (placed as qqc2-desktop-style places its own)
        x: if (control.contentItem !== null && control.contentItem.width > 0) {
            return control.mirrored ? control.width - width - control.rightPadding : control.leftPadding
        } else {
            return control.leftPadding + (control.availableWidth - width) / 2
        }
        y: if (control.contentItem !== null
            && (control.contentItem instanceof Text || control.contentItem instanceof TextEdit)
            && control.contentItem.lineCount > 1) {
            return control.topPadding
        } else {
            return control.topPadding + Math.round((control.availableHeight - height) / 2)
        }
        control: control
    }
}
