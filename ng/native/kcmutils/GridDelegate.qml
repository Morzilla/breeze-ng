/*
    SPDX-FileCopyrightText: 2015 Marco Martin <mart@kde.org>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import "private" as Private

/*!
   \qmltype GridDelegate
   \inqmlmodule org.kde.kcmutils
   \inherits ItemDelegate
   \brief Base delegate for KControlmodules based on Grid views of thumbnails.

   Use the onClicked signal handler for managing the main action when
   the user clicks on the thumbnail.
 */
T.ItemDelegate {
    id: delegate

    /*!
       \brief String for a tooltip for the whole delegate.
     */
    property string toolTip

    /*!
       \brief Optional string for the text to show below the main label.
     */
    property string subtitle

    /*!
       \qmlproperty Item GridDelegate::thumbnail
       \brief The item actually implementing the thumbnail:
       the visualization is up to the implementation.
     */
    property alias thumbnail: thumbnailArea.data

    /*!
       \brief Set it to true when a thumbnail is actually available.

       When false, only an icon will be shown instead of the actual thumbnail
       ("edit-none" if pluginName is "None", otherwise it uses "view-preview").
     */
    property bool thumbnailAvailable: false

    /*!
       \qmlproperty list<Kirigami.Action> GridDelegate::actions
       \brief A list of extra actions for the thumbnails.

       They will be shown as icons on the bottom-right corner
       of the thumbnail on mouse hover.
     */
    property list<Kirigami.Action> actions

    width: GridView.view.cellWidth
    height: GridView.view.cellHeight
    hoverEnabled: !Kirigami.Settings.isMobile

    Accessible.description: {
        if (toolTip.length === 0) {
            return subtitle;
        } else if (subtitle.length === 0) {
            return toolTip;
        }
        return `${subtitle}; ${toolTip}`
    }

    Keys.onMenuPressed: event => thumbnail.trigger()

    Kirigami.ShadowedRectangle {
        id: thumbnail
        anchors {
           centerIn: parent
           verticalCenterOffset: Math.ceil(-labelLayout.height / 2)
        }
        width: Math.min(delegate.GridView.view.implicitCellWidth, delegate.width - Kirigami.Units.gridUnit)
        height: Math.min(delegate.GridView.view.implicitCellHeight - Kirigami.Units.gridUnit * 3,
                         delegate.height - Kirigami.Units.gridUnit)
        // Breeze NG: rounder, as the cards; the current item a veil of the accent inside an outline of it, its title in
        // the accent, the one under the pointer a fainter veil (KDE fills the current one with the accent: a solid
        // block, "abbastanza brutto", 2026-12-22)
        radius: 10
        Kirigami.Theme.inherit: false
        Kirigami.Theme.colorSet: Kirigami.Theme.View

        readonly property color ngAccent: delegate.enabled && delegate.GridView.view.neutralHighlight ? Kirigami.Theme.neutralTextColor : Kirigami.Theme.highlightColor

        // the same as ink for the title: a dark scheme's accent is the ground of a selection, dark blue on dark glass, and
        // a light one's is pale on light glass. Its hue, at a lightness that reads (dark or light told by the text: the
        // background is see-through here). A grey accent has no hue: the plain text then
        readonly property bool ngDark: Kirigami.Theme.textColor.hslLightness > 0.5
        readonly property color ngAccentInk: ngAccent.hslSaturation < 0.15 ? Kirigami.Theme.textColor
                                           : Qt.hsla(ngAccent.hslHue, ngDark ? 0.80 : 0.62, ngDark ? 0.80 : 0.31, 1)

        shadow.xOffset: 0
        shadow.yOffset: 2
        shadow.size: delegate.GridView.isCurrentItem ? 14 : 8
        shadow.color: delegate.GridView.isCurrentItem ? Qt.alpha(ngAccent, 0.30) : Qt.rgba(0, 0, 0, 0.16)

        border.width: delegate.GridView.isCurrentItem ? 2 : 1
        border.color: delegate.GridView.isCurrentItem ? ngAccent
                    : delegate.enabled && delegate.hovered ? Qt.alpha(ngAccent, 0.45)
                    : Qt.alpha(Kirigami.Theme.textColor, 0.10)

        color: {
            if (delegate.GridView.isCurrentItem) {
                return Qt.tint(Kirigami.Theme.backgroundColor, Qt.alpha(ngAccent, 0.16));
            }
            if (delegate.enabled && delegate.hovered) {
                return Qt.tint(Kirigami.Theme.backgroundColor, Qt.alpha(ngAccent, 0.07));
            }
            return Kirigami.Theme.backgroundColor;
        }

        // The menu is only used for keyboard navigation, so no need to always load
        // it. This speeds up the compilation of GridDelegate.
        property Private.GridDelegateMenu menu

        function trigger() {
            if (!menu) {
                const component = Qt.createComponent("private/GridDelegateMenu.qml");
                menu = component.createObject(delegate);
                component.destroy();
            }

            menu.trigger();
        }

        Rectangle {
            id: thumbnailArea

            radius: 6
            anchors {
                fill: parent
                margins: Kirigami.Units.smallSpacing
            }

            color: Kirigami.Theme.backgroundColor

            // "None/There's nothing here" indicator
            Kirigami.Icon {
                visible: !delegate.thumbnailAvailable
                anchors.centerIn: parent
                width: Kirigami.Units.iconSizes.large
                height: Kirigami.Units.iconSizes.large
                source: typeof pluginName === "string" && pluginName === "None" ? "edit-none" : "view-preview"
            }

            RowLayout {
                anchors {
                    right: parent.right
                    rightMargin: Kirigami.Units.smallSpacing
                    bottom: parent.bottom
                    bottomMargin: Kirigami.Units.smallSpacing
                }
                spacing: Kirigami.Units.smallSpacing

                // Always show above thumbnail content
                z: 9999

                visible: delegate.actions.length > 0 && (Kirigami.Settings.isMobile || delegate.hovered || delegate.GridView.isCurrentItem)

                Repeater {
                    model: delegate.actions
                    delegate: QQC2.Button {
                        required property Kirigami.Action modelData

                        icon.name: modelData.icon.name
                        text: modelData.text || modelData.tooltip
                        display: QQC2.AbstractButton.IconOnly

                        enabled: modelData.enabled
                        visible: modelData.visible

                        activeFocusOnTab: false

                        onClicked: modelData.trigger()

                        QQC2.ToolTip.visible: (Kirigami.Settings.tabletMode ? pressed : hovered) && (QQC2.ToolTip.text !== "")
                        QQC2.ToolTip.delay: Kirigami.Settings.tabletMode ? Qt.styleHints.mousePressAndHoldInterval : Kirigami.Units.toolTipDelay
                        QQC2.ToolTip.text: text
                    }
                }
            }
        }
    }

    ColumnLayout {
        id: labelLayout

        spacing: 0
        height: Kirigami.Units.gridUnit * 2
        anchors {
            left: thumbnail.left
            right: thumbnail.right
            top: thumbnail.bottom
            topMargin: Kirigami.Units.largeSpacing
        }

        QQC2.Label {
            id: title

            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignTop
            text: delegate.text
            color: !enabled ? Kirigami.Theme.disabledTextColor : delegate.GridView.isCurrentItem ? thumbnail.ngAccentInk : Kirigami.Theme.textColor
            maximumLineCount: 1
            elide: Text.ElideRight
            font.bold: delegate.GridView.isCurrentItem
            textFormat: Text.PlainText
        }
        QQC2.Label {
            id: caption

            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            visible: delegate.subtitle.length > 0
            opacity: 0.6
            text: delegate.subtitle
            font.pointSize: Kirigami.Theme.smallFont.pointSize
            font.bold: delegate.GridView.isCurrentItem
            maximumLineCount: 1
            elide: Text.ElideRight
            textFormat: Text.PlainText
        }

        Rectangle {
            Layout.preferredHeight: 1
            Layout.preferredWidth: Math.max(title.paintedWidth, caption.paintedWidth)
            Layout.maximumWidth: labelLayout.width // Otherwise labels can overflow
            Layout.alignment: Qt.AlignHCenter

            color: Kirigami.Theme.highlightColor

            opacity: delegate.visualFocus ? 1 : 0
        }

        Item { Layout.fillWidth: true; Layout.fillHeight: true; }
    }

    QQC2.ToolTip.visible: (Kirigami.Settings.tabletMode ? pressed : hovered) && (QQC2.ToolTip.text !== "")
    QQC2.ToolTip.delay: Kirigami.Settings.tabletMode ? Qt.styleHints.mousePressAndHoldInterval : Kirigami.Units.toolTipDelay
    QQC2.ToolTip.text: {
        const parts = [];
        if (delegate.toolTip.length > 0) {
            parts.push(delegate.toolTip);
        }
        if (title.truncated) {
            parts.push(title.text);
        }
        if (caption.truncated) {
            parts.push(caption.text);
        }
        return parts.join("\n");
    }
}
