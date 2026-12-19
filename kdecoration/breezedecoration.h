/*
 * SPDX-FileCopyrightText: 2014 Martin Gräßlin <mgraesslin@kde.org>
 * SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#pragma once

#include "breeze.h"
#include "breezesettings.h"

#include <QElapsedTimer>
#include <KDecoration3/DecoratedWindow>
#include <KDecoration3/Decoration>
#include <KDecoration3/DecorationSettings>

#include <QImage>
#include <QPalette>
#include <QVariant>
#include <QVariantAnimation>

namespace KDecoration3
{
class DecorationButton;
class DecorationButtonGroup;
}

namespace Breeze
{
class Decoration : public KDecoration3::Decoration
{
    Q_OBJECT

public:
    explicit Decoration(QObject *parent = nullptr, const QVariantList &args = QVariantList());
    ~Decoration() override;

    void paint(QPainter *painter, const QRectF &repaintRegion) override;

    //* internal settings
    InternalSettingsPtr internalSettings() const
    {
        return m_internalSettings;
    }

    qreal animationsDuration() const
    {
        return m_animation->duration();
    }

    //* caption height
    qreal captionHeight() const;

    //* button size
    int buttonSize() const;

    //*@name active state change animation
    //@{
    void setOpacity(qreal);

    qreal opacity() const
    {
        return m_opacity;
    }

    //@}

    //*@name colors
    //@{
    QColor titleBarColor() const;
    QColor fontColor() const;
    //@}

    //*@name maximization modes
    //@{
    inline bool isMaximized() const;
    inline bool isMaximizedHorizontally() const;
    inline bool isMaximizedVertically() const;

    inline bool isLeftEdge() const;
    inline bool isRightEdge() const;
    inline bool isTopEdge() const;
    inline bool isBottomEdge() const;

    inline bool hideTitleBar() const;
    //@}

    //* Breeze NG: the colour the window's icon takes, invalid for the icon's own (see ngReadIconInk)
    QColor ngIconInk() const
    {
        return m_ngIconInk;
    }

public Q_SLOTS:
    bool init() override;

private Q_SLOTS:
    void ngColoursChanged(int type, int arg);
    void ngReadHighlight();
    void ngReadIconInk();
    void reconfigure();
    void recalculateBorders();
    void updateButtonsGeometry();
    void updateButtonsGeometryDelayed();
    void updateTitleBar();
    void updateAnimationState();
    void updateScale();

private:
    bool ngGlass() const; // Breeze NG
    bool m_ngGlass = false;
    bool m_ngAurora = false; // Aurora is Glass pushed further: m_ngGlass is true as well
    int m_ngAuroraBody = -1; // the windows' opacity; -1: the preset of the scheme
    // (as Helper::auroraBodyOpacity in the widget style: 60 on a dark scheme, 40 on a light one)
    int ngBody(bool dark) const
    {
        return m_ngAuroraBody < 0 ? (dark ? 60 : 40) : qBound(10, m_ngAuroraBody, 100);
    }
    qreal m_ngAccentStrength = 1.0, m_ngSecondStrength = 1.0; // AuroraAccentStrength, AuroraSecondStrength
    QColor m_ngHighlight; // the accent as kdeglobals has it now (see ngReadHighlight); invalid: the window's palette
    QColor ngHighlight() const;
    bool m_ngAuroraLight = false;
    qreal m_ngAuroraLights = 1.0;
    int m_ngAuroraGrain = 30;
    int m_ngAuroraThickness = 0; // (AuroraThickness: the thickness of the glass, see ng/auroralights.h)
    QColor m_ngIconInk;
    bool m_ngAuroraDim = true;
    //* Breeze NG Aurora with "dim windows in the background" off: the frame looks the same in front and behind.
    //* Also a window that asks for it with the dynamic property "ngShowActive": NG Launch's pre-screen, which never has
    //* the focus (a window of the compositor's own) and stands for a window that will; dimmed, its title bar was a
    //* different glass from its body.
    /// Breeze NG: active as the title bar shows it, a moment after the window became so (see the constructor's note)
    bool ngActive() const
    {
        return m_ngActive;
    }
    bool ngSteady() const
    {
        return (m_ngAurora && !m_ngAuroraDim) || property("ngShowActive").toBool();
    }
    QColor m_ngAuroraSecond;
    bool m_ngAuroraCornerLights = true; // the coloured lights in the corners (off: the sheet, the wash and the grain only)
    // NG Title Tone (the KWin effect, in the kwin-ng repository): the colours of the top of the window's content, one row as
    // wide as the window, set by the effect as the dynamic property "ngTopTone". With it the title bar continues the
    // window: that row drawn down the bar, the caption and the buttons light or dark as they need. Null: the theme's bar.
    QImage m_ngTopTone;
    QColor m_ngToneMean; // one colour for what must agree with the whole bar: the caption's and the buttons' contrast
    // a change of the tone is a fade, not a cut: from the theme's bar to the window's colours when they are first
    // read (a moment after the window opened), from one row to the next when the window changes, back to the theme
    QImage m_ngToneFrom; // what the bar showed before the change (null: the theme's bar)
    qreal m_ngToneShown = 1.0; // 0..1, how far the change has come
    QVariantAnimation *m_ngToneAnimation = nullptr;
    QColor m_ngFontFrom;
    bool ngToneFading() const;
    QColor ngFontTarget() const;
    bool m_ngTitleTone = true; // breezengrc [Common] TitleTone
    bool ngToned() const
    {
        return m_ngTitleTone && m_ngTopTone.width() >= 2;
    }
    QColor ngToneColor() const;
    QColor ngToneColorUnder(const QRectF &part) const;
    QColor ngThemeBarColor() const;
    bool m_ngAuroraAccentRight = false; // the accent's light from the top right, the second light from the top left
    QString m_ngBlurMode = QStringLiteral("frame");
    bool ngAurora() const;
    qreal ngSheetAlpha(const QColor &sheet) const;
    void ngApplyBlurRegion();
    //* return the rect in which caption will be drawn
    QPair<QRectF, Qt::Alignment> captionRect() const;

    void createButtons();
    void paintTitleBar(QPainter *painter, const QRectF &repaintRegion);
    bool event(QEvent *event) override;
    // Breeze NG Aurora: the wash, the lights and the grain of the window over an area of the decoration, centred as
    // the widget style centres them on the window's contents (body: the contents' rectangle; bottom: the third light)
    void ngPaintAuroraLights(QPainter *painter, const QRectF &area, const QRectF &body, bool bottom, const QColor &under = QColor()) const;
    // Breeze NG: the colour of the window's shadow: the accent, deep (the user's own colour if one was chosen)
    QColor ngShadowColor() const;
    bool ngShadowTucked() const;
    Q_INVOKABLE void updateShadow(); // (asked by name by NG Launch, once its pre-screen is marked "ngShowActive")
    std::shared_ptr<KDecoration3::DecorationShadow> createShadowObject(const float strengthScale);
    void setScaledCornerRadius();

    //*@name border size
    //@{
    qreal borderSize(bool bottom, qreal scale) const;
    inline bool hasBorders() const;
    inline bool hasNoBorders() const;
    inline bool hasNoSideBorders() const;
    QMarginsF bordersFor(qreal scale) const;
    //@}

    inline bool outlinesEnabled() const;

    InternalSettingsPtr m_internalSettings;
    KDecoration3::DecorationButtonGroup *m_leftButtons = nullptr;
    KDecoration3::DecorationButtonGroup *m_rightButtons = nullptr;

    //* active state change animation
    QVariantAnimation *m_animation;
    QVariantAnimation *m_shadowAnimation;

    //* active state change opacity
    qreal m_opacity = 0;
    qreal m_shadowOpacity = 0;

    //*frame corner radius, scaled according to DPI
    qreal m_scaledCornerRadius = 3;
    bool m_ngActive = true;
    bool m_ngWasActive = false; // the window has had the focus at least once
    QElapsedTimer m_ngBorn; // since the decoration was made
    void ngFollowActive();
    qreal m_ngLevel = 1.0; // 1: the look of the active window, 0: of one in the background, between: on its way
};

bool Decoration::hasBorders() const
{
    if (m_internalSettings && m_internalSettings->mask() & BorderSize) {
        return m_internalSettings->borderSize() > InternalSettings::BorderNoSides;
    } else {
        return settings()->borderSize() > KDecoration3::BorderSize::NoSides;
    }
}

bool Decoration::hasNoBorders() const
{
    if (m_internalSettings && m_internalSettings->mask() & BorderSize) {
        return m_internalSettings->borderSize() == InternalSettings::BorderNone;
    } else {
        return settings()->borderSize() == KDecoration3::BorderSize::None;
    }
}

bool Decoration::hasNoSideBorders() const
{
    if (m_internalSettings && m_internalSettings->mask() & BorderSize) {
        return m_internalSettings->borderSize() == InternalSettings::BorderNoSides;
    } else {
        return settings()->borderSize() == KDecoration3::BorderSize::NoSides;
    }
}

bool Decoration::isMaximized() const
{
    return window()->isMaximized() && !m_internalSettings->drawBorderOnMaximizedWindows();
}

bool Decoration::isMaximizedHorizontally() const
{
    return window()->isMaximizedHorizontally() && !m_internalSettings->drawBorderOnMaximizedWindows();
}

bool Decoration::isMaximizedVertically() const
{
    return window()->isMaximizedVertically() && !m_internalSettings->drawBorderOnMaximizedWindows();
}

bool Decoration::isLeftEdge() const
{
    return (window()->isMaximizedHorizontally() || window()->adjacentScreenEdges().testFlag(Qt::LeftEdge))
        && !m_internalSettings->drawBorderOnMaximizedWindows();
}

bool Decoration::isRightEdge() const
{
    return (window()->isMaximizedHorizontally() || window()->adjacentScreenEdges().testFlag(Qt::RightEdge))
        && !m_internalSettings->drawBorderOnMaximizedWindows();
}

bool Decoration::isTopEdge() const
{
    return (window()->isMaximizedVertically() || window()->adjacentScreenEdges().testFlag(Qt::TopEdge)) && !m_internalSettings->drawBorderOnMaximizedWindows();
}

bool Decoration::isBottomEdge() const
{
    return (window()->isMaximizedVertically() || window()->adjacentScreenEdges().testFlag(Qt::BottomEdge))
        && !m_internalSettings->drawBorderOnMaximizedWindows();
}

bool Decoration::hideTitleBar() const
{
    return m_internalSettings->hideTitleBar() && !window()->isShaded();
}

bool Decoration::outlinesEnabled() const
{
    return m_internalSettings->outlineEnabled();
}
}
