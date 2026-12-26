/*
    SPDX-FileCopyrightText: 2017 Marco Martin <mart@kde.org>
    SPDX-FileCopyrightText: 2017 The Qt Company Ltd.
    SPDX-FileCopyrightText: 2026 Morzilla

    SPDX-License-Identifier: LGPL-3.0-only OR GPL-2.0-or-later
*/


import QtQuick
import QtQuick.Window
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.desktop.private as Private
import org.kde.qqc2desktopstyle.private as StylePrivate
import org.kde.desktop as Desktop

// Breeze NG Aurora: the select of qqc2-desktop-style (org.kde.desktop, from which this style takes everything else),
// with its list joined to it, as a menu and its button in Dolphin NG. The list's place is set here, not left to the
// popup: right under the select, or right above it when there is room only there, as wide as the select at least;
// with room on neither side, where there is more, as tall as that room. The widget style draws the select as the top
// (or the foot) of the one shape when ngJoined says so (Style::drawComboBoxComplexControl), the list here as the rest:
// square where the two meet, no edge, no shadow, a pixel in from each side (the select's sides are drawn there).

T.ComboBox {
    id: controlRoot

    // where the open list lies: "bottom" under the select, "top" above it, "" when it is closed
    readonly property string ngJoined: popup.visible ? (popup.ngUp ? "top" : "bottom") : ""

    Kirigami.Theme.colorSet: editable ? Kirigami.Theme.View : Kirigami.Theme.Button
    Kirigami.Theme.inherit: false

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding,
                             implicitIndicatorHeight + topPadding + bottomPadding)

    baselineOffset: contentItem.y + contentItem.baselineOffset

    hoverEnabled: true
    wheelEnabled: true

    padding: 5
    leftPadding: editable && mirrored ? 24 : padding
    rightPadding: editable && !mirrored ? 24 : padding

    delegate: MenuItem {
        required property var model
        required property int index
        text: model[controlRoot.textRole]
        highlighted: controlRoot.highlightedIndex === index
    }

    indicator: Item {}

    // Ensure that the combobox and its popup have enough width for all of its items
    onCountChanged: {
        let maxWidth = 75
        for (let i = 0; i < count; ++i) {
            maxWidth = Math.max(maxWidth, fontMetrics.boundingRect(controlRoot.textAt(i)).width)
        }
        styleitem.contentWidth = maxWidth
    }

    FontMetrics {
        id: fontMetrics
    }

    contentItem: T.TextField {
        padding: 0
        text: controlRoot.editable ? controlRoot.editText : controlRoot.displayText

        enabled: controlRoot.editable
        autoScroll: controlRoot.editable
        readOnly: controlRoot.down
        focus: true

        visible: controlRoot.editable
        inputMethodHints: controlRoot.inputMethodHints
        validator: controlRoot.validator

        // Work around Qt bug where NativeRendering breaks for non-integer scale factors
        // https://bugreports.qt.io/browse/QTBUG-67007
        renderType: Screen.devicePixelRatio % 1 !== 0 ? Text.QtRendering : Text.NativeRendering
        color: controlRoot.enabled ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
        selectionColor: Kirigami.Theme.highlightColor
        selectedTextColor: Kirigami.Theme.highlightedTextColor

        selectByMouse: !Kirigami.Settings.tabletMode
        cursorDelegate: Kirigami.Settings.tabletMode ? mobileCursor : null

        font: controlRoot.font
        horizontalAlignment: Text.AlignLeft
        verticalAlignment: Text.AlignVCenter
        opacity: controlRoot.enabled ? 1 : 0.3

        onFocusChanged: {
            if (focus) {
                Private.MobileTextActionsToolBar.controlRoot = this;
            }
        }

        onTextChanged: Private.MobileTextActionsToolBar.shouldBeVisible = false;
        onPressed: Private.MobileTextActionsToolBar.shouldBeVisible = true;

        onPressAndHold: {
            if (!Kirigami.Settings.tabletMode) {
                return;
            }
            forceActiveFocus();
            cursorPosition = positionAt(event.x, event.y);
            selectWord();
        }
    }

    Component {
        id: mobileCursor
        Private.MobileCursor {
            target: controlRoot.contentItem
        }
    }

    Private.MobileCursor {
        target: controlRoot.contentItem
        selectionStartHandle: true
        readonly property rect rect: target.positionToRectangle(target.selectionStart)
        x: rect.x + 5
        y: rect.y + 6
    }

    background: StylePrivate.StyleItem {
        id: styleitem
        control: controlRoot
        elementType: "combobox"
        flat: controlRoot.flat
        anchors.fill: parent
        hover: controlRoot.hovered
        on: controlRoot.down && !controlRoot.popup.exit.running
        hasFocus: controlRoot.activeFocus
        enabled: controlRoot.enabled
        // contentHeight as in QComboBox magic numbers taken from QQC1 style
        contentHeight: Math.max(Math.ceil(textHeight("")), 14) + 2
        text: controlRoot.displayText
        properties: {
            "editable": controlRoot.editable,
            "currentIcon": controlRoot.Kirigami.StyleHints.iconName || controlRoot.Kirigami.StyleHints.iconSource,
            "iconColor": controlRoot.Kirigami.Theme.textColor,
            "ngJoined": controlRoot.ngJoined // (a change repaints the select)
        }
    }

    popup: Menu {
        id: list
        property bool ngUp: false
        property bool ngRight: false // a list wider than its select, with no room at its right: it runs past the select's left side
        // how far the list runs past each side of the select, from where it really is: an application may place it
        // itself (System Settings' Sound page sets its port's list flush with the select's right side, popup.x)
        readonly property real ngPastLeft: Math.max(0, -x)
        readonly property real ngPastRight: Math.max(0, x + width - controlRoot.width)

        x: ngRight ? controlRoot.width - width : 0
        y: ngUp ? -height : controlRoot.height
        implicitWidth: {
            let max = 0;
            for (let i = 0; i < count; i++) {
                max = Math.max(max, itemAt(i).implicitWidth);
            }
            return max + leftPadding + rightPadding;
        }
        leftInset: 1
        rightInset: 1

        function ngPlace() {
            const overlay = controlRoot.T.Overlay.overlay;
            const wanted = implicitHeight;
            // (as wide as its entries, never narrower than the select; past the select's right side when there is room
            // there, past its left side when there is not, never wider than the window: placed here, the list never
            // leaves it, and the popup's own placement, which pushed it a little to the left with nothing else changed,
            // has nothing left to correct: the port's list in System Settings' Sound page, 2026-12-04)
            let w = Math.max(implicitWidth, controlRoot.width);
            if (!overlay) {
                ngUp = false;
                ngRight = false;
                width = w;
                height = wanted;
                return;
            }
            const at = controlRoot.mapToItem(overlay, 0, 0);
            w = Math.min(w, overlay.width);
            ngRight = at.x + w > overlay.width && at.x + controlRoot.width - w >= 0;
            width = w;
            const top = at.y;
            const below = overlay.height - top - controlRoot.height;
            ngUp = wanted > below && top > below;
            height = Math.max(0, Math.min(wanted, ngUp ? top : below));
        }
        onAboutToShow: ngPlace()

        background: Kirigami.ShadowedRectangle {
            implicitWidth: Kirigami.Units.gridUnit * 8
            color: Kirigami.Theme.backgroundColor
            radius: 12
            // (square where the list meets the select; on a side where it runs past the select, as round as the step)
            corners.topLeftRadius: list.ngUp ? -1 : Math.min(12, list.ngPastLeft)
            corners.topRightRadius: list.ngUp ? -1 : Math.min(12, list.ngPastRight)
            corners.bottomLeftRadius: list.ngUp ? Math.min(12, list.ngPastLeft) : -1
            corners.bottomRightRadius: list.ngUp ? Math.min(12, list.ngPastRight) : -1
            border.width: 0
            shadow.size: 0
        }

        Repeater {
            id: repeater
            model: controlRoot.delegateModel
        }
    }
}
