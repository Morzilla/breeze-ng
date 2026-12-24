/*
 * SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "breezehelper.h"
#include "../ng/auroralights.h"
#include <QScrollArea>
#include <QScopeGuard>
#include <QDateTime>
#include <QHash>
#include <QElapsedTimer>
#include <QTimer>
#include <QSet>
#include "breezestyleconfigdata.h"

#include "breeze.h"
#include "breezepropertynames.h"

#include <KColorScheme>
#include <KColorUtils>
#include <KIconLoader>
#include <KWindowEffects>
#include <KWindowSystem>
#include <qobject.h>
#if __has_include(<KX11Extras>)
#include <KX11Extras>
#endif

#include <QCache>
#include <QApplication>
#include <QGroupBox>
#include <QCursor>
#include <cmath>
#include <QDockWidget>
#include <QFileInfo>
#include <QMainWindow>
#include <QMdiArea>
#include <QMenuBar>
#include <QAbstractScrollArea>
#include <QListView>
#include <QPainter>
#include <QTabBar>
#include <QTabWidget>
#include <QStyleOption>
#include <QTreeView>
#include <QWindow>

#include <QDialog>
#include <algorithm>

namespace Breeze
{
//* contrast for arrow and treeline rendering
static const qreal arrowShade = 0.15;

static const qreal highlightBackgroundAlpha = Metrics::Blend_Value;

static const auto radioCheckSunkenDarkeningFactor = 110;

PaletteChangedEventFilter::PaletteChangedEventFilter(Helper *helper)
    : QObject(helper)
    , _helper(helper)
{
}

bool PaletteChangedEventFilter::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() != QEvent::ApplicationPaletteChange || watched != qApp) {
        return QObject::eventFilter(watched, event);
    }
    if (!qApp->property("KDE_COLOR_SCHEME_PATH").isValid()) {
        return QObject::eventFilter(watched, event);
    }
    const auto path = qApp->property("KDE_COLOR_SCHEME_PATH").toString();
    if (!path.isEmpty()) {
        KConfig config(path, KConfig::SimpleConfig);
        KConfigGroup group(config.group(QStringLiteral("WM")));
        const QPalette palette(QApplication::palette());
        _helper->_activeTitleBarColor = group.readEntry("activeBackground", palette.color(QPalette::Active, QPalette::Highlight));
        _helper->_activeTitleBarTextColor = group.readEntry("activeForeground", palette.color(QPalette::Active, QPalette::HighlightedText));
        _helper->_inactiveTitleBarColor = group.readEntry("inactiveBackground", palette.color(QPalette::Disabled, QPalette::Highlight));
        _helper->_inactiveTitleBarTextColor = group.readEntry("inactiveForeground", palette.color(QPalette::Disabled, QPalette::HighlightedText));
    }
    return QObject::eventFilter(watched, event);
}

//____________________________________________________________________
Helper::Helper(KSharedConfig::Ptr config)
    : QObject()
    , _config(std::move(config))
    , _kwinConfig(KSharedConfig::openConfig("kwinrc"))
    , _eventFilter(new PaletteChangedEventFilter(this))
{
}

//____________________________________________________________________
KSharedConfig::Ptr Helper::config() const
{
    return _config;
}

//____________________________________________________________________
void Helper::loadConfig()
{
    _viewFocusBrush = KStatefulBrush(KColorScheme::View, KColorScheme::FocusColor);
    _viewHoverBrush = KStatefulBrush(KColorScheme::View, KColorScheme::HoverColor);
    _viewNegativeTextBrush = KStatefulBrush(KColorScheme::View, KColorScheme::NegativeText);
    _viewNeutralTextBrush = KStatefulBrush(KColorScheme::View, KColorScheme::NeutralText);

    const QPalette palette(QApplication::palette());
    _config->reparseConfiguration();
    _kwinConfig->reparseConfiguration();
    _cachedAutoValid = false;

    // Breeze NG: which look
    {
        const QString theme = _kwinConfig->group(QStringLiteral("org.kde.kdecoration2")).readEntry("theme", QString());
        _aurora = false;
        _auroraLight = false;
        if (theme.startsWith(QLatin1String("Breeze NG Aurora"), Qt::CaseInsensitive)) {
            // "Breeze NG Aurora": dark tones; "Breeze NG Aurora Light": the same effects on a lighter, airier glass
            _glass = true;
            _aurora = true;
            _auroraLight = theme.endsWith(QLatin1String("Light"), Qt::CaseInsensitive);
        } else if (theme.compare(QLatin1String("Breeze NG Glass"), Qt::CaseInsensitive) == 0) {
            _glass = true;
        } else if (theme.compare(QLatin1String("Breeze NG Soft"), Qt::CaseInsensitive) == 0) {
            _glass = false;
        } else {
            StyleConfigData::self()->load();
            _aurora = StyleConfigData::variant() == StyleConfigData::Aurora;
            _glass = _aurora || StyleConfigData::variant() == StyleConfigData::Glass;
            // (the theme is another decoration's and says nothing: Aurora Airy is in the settings too)
            _auroraLight = _aurora && StyleConfigData::auroraAiry();
        }
    }

    KConfigGroup globalGroup(_config->group(QStringLiteral("WM")));
    _activeTitleBarColor = globalGroup.readEntry("activeBackground", palette.color(QPalette::Active, QPalette::Highlight));
    _activeTitleBarTextColor = globalGroup.readEntry("activeForeground", palette.color(QPalette::Active, QPalette::HighlightedText));
    _inactiveTitleBarColor = globalGroup.readEntry("inactiveBackground", palette.color(QPalette::Disabled, QPalette::Highlight));
    _inactiveTitleBarTextColor = globalGroup.readEntry("inactiveForeground", palette.color(QPalette::Disabled, QPalette::HighlightedText));
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    _contrastBias = KColorScheme::frameContrast();
#else
    _contrastBias = 0.2;
#endif

    if (const QString colorSchemePath = qApp->property("KDE_COLOR_SCHEME_PATH").toString(); !colorSchemePath.isEmpty()) {
        KConfig config(colorSchemePath, KConfig::SimpleConfig);
        KConfigGroup appGroup(config.group(QStringLiteral("WM")));
        _activeTitleBarColor = appGroup.readEntry("activeBackground", _activeTitleBarColor);
        _activeTitleBarTextColor = appGroup.readEntry("activeForeground", _activeTitleBarTextColor);
        _inactiveTitleBarColor = appGroup.readEntry("inactiveBackground", _inactiveTitleBarColor);
        _inactiveTitleBarTextColor = appGroup.readEntry("inactiveForeground", _inactiveTitleBarTextColor);
    }
}

void Helper::installEventFilter(QApplication *app) const
{
    if (app) {
        app->installEventFilter(_eventFilter);
    }
}

void Helper::removeEventFilter(QApplication *app) const
{
    if (app) {
        app->removeEventFilter(_eventFilter);
    }
}

QColor transparentize(const QColor &color, qreal amount)
{
    auto clone = color;
    clone.setAlphaF(amount);
    return clone;
}

//____________________________________________________________________

bool Helper::isDark(const QPalette &palette)
{
    // (a see-through window colour is a veil, not a ground: a Qt Quick control on a veil gets the veil as its
    // window colour, white on a dark scheme. The text tells then)
    // (nor is a strongly coloured one: KMessageWidget's red, orange or blue band keeps the window's text, and its
    // buttons have to be drawn as on the window, not as on a light ground)
    const QColor window = palette.color(QPalette::Window);
    if (window.alpha() < 200 || window.hsvSaturationF() > 0.45) {
        return palette.color(QPalette::Active, QPalette::WindowText).lightnessF() >= 0.5;
    }
    return window.lightnessF() < 0.5;
}

QColor Helper::ink(const QPalette &palette)
{
    // (light schemes: a deep slate, not black: edges, separators and shades of ink stay in the tone of the text)
    return isDark(palette) ? QColor(255, 255, 255) : QColor(30, 42, 66);
}

// The windows' opacity in Aurora (10-100): the setting, or the preset of the scheme when the setting is "automatic",
// which it is until the user moves the slider. Presets asked for on 2026-12-03: window 60 and sidebar 50 on a dark
// scheme, 40 and 40 on a light one (menus 75 on both)
int Helper::auroraBodyOpacity(bool dark)
{
    const int set = StyleConfigData::auroraBodyOpacity();
    return set < 0 ? (dark ? 60 : 40) : qBound(10, set, 100);
}

QColor Helper::menuSheet(const QPalette &palette, bool alpha, QColor *outline, bool joined) const
{
    QColor background = frameBackgroundColor(palette);
    if (_aurora) {
        // Aurora: a menu is glass like the window it opens on, a tone lifted from the window's colour (the darker
        // frame colour at 78 % was a dark block on the glass)
        // (light schemes: frost. A tone towards the ink was a grey slab on the light glass: the sheet goes towards
        // white there, and holds more of it)
        // (2026-12-03, asked for in so many words: grey and the accent on a dark scheme, white and the accent on a
        // light one. Dark: the window's colour a tenth towards white, a neutral grey a step above the window. Light:
        // white itself; it was the window's colour most of the way to white, which kept a cast of the scheme's own)
        // (the same evening, measured on a screenshot of a dark desktop: window 37, cards 45, side panel 50, a pill
        // at rest 55/62/71, and the menu 73/83/96, the lightest and bluest thing in the window, some 35 levels above
        // it. The sheet a little less lifted, 8 %, and tinged with the accent itself, not with the luminous version
        // of it the windows' lights use, which is a light colour and lifted the sheet again: with the scheme's blue
        // the menu comes out 54/62/73, a pill's tone)
        background = isDark(palette) ? KColorUtils::mix(palette.color(QPalette::Window), ink(palette), 0.08) : QColor(255, 255, 255);
        // (as much of the accent as the settings say, AuroraMenuAccent. On white half of that: the same share of a
        // colour shows twice as much on white as on a dark grey)
        const qreal accentShare = qBound(0, StyleConfigData::auroraMenuAccent(), 60) / 100.0;
        background = KColorUtils::mix(background, QApplication::palette().color(QPalette::Active, QPalette::Highlight), isDark(palette) ? accentShare : accentShare / 2);
    }
    // a menu joined to a button is opaque: only then can the button be painted in exactly its colour (Aurora: the
    // menu stays see-through and blurred, and the button is laid from nothing in the same sheet: joinedFill)
    // (38 %: behind a menu lies its own window, already glass: a thin sheet over its blur reads as the same glass)
    // (joined to its button, the sheet is denser: the button lies on the window's own glass, the menu on the blur of
    // whatever is under it, and a thin sheet let that difference through: two tones in one shape)
    // (joined: opaque. Behind the menu lies the blur of its own window, behind the button the blur of the desktop:
    // whatever a see-through sheet let through, the open button came out a tone apart from its menu; at 74 % a
    // quarter of the difference, at 90 % still two or three levels)
    // (2026-11-25, asked for: a menu joined to its button is see-through as every other menu, at the menus' opacity;
    // the button takes the same sheet, and the small difference of tone between the two is accepted)
    // (2026-12-02, asked for: 80 on dark and light schemes alike, beside windows at 40 %; they were 38 and 72)
    // (2026-12-03, asked for: windows 60, sidebars 50, menus 75 by default; they were 40, as the window, and 80)
    const int glassOpacity = _aurora ? 75 : 78;
    int menuOpacity = (joined && !_aurora) ? 100 : ((isGlass() && StyleConfigData::menuOpacity() >= 100) ? glassOpacity : StyleConfigData::menuOpacity());
    // (joined to its button: never thinner than 70 %. The button lies on the window's glass, the menu on the blur of
    // that window: through a thin sheet the two came out some five levels apart, at 70 % about two)
    // (2026-12-01: 90 %. At 70 % the two were still a clear tone apart over a coloured desktop, the button lighter and
    // tinged by the wallpaper: seen on a fresh setup, where the menus' opacity is the default. At 90 % two levels)
    // (later that day: solid. At 90 %, a menu over a black terminal and its button on a blue bar were still four to
    // seven levels apart, and seen. Only a solid sheet is one tone on whatever lies under the two; the menus that
    // join nothing stay glass)
    if (joined) {
        menuOpacity = 100;
    }
    QColor edge = isGlass() ? alphaColor(ink(palette), 0.16) : frameOutlineColor(palette);
    if (menuOpacity < 100 && alpha) {
        background.setAlphaF(menuOpacity / 100.0);
        edge = alphaColor(ink(palette), isGlass() ? 0.16 : 0.12);
        if (_aurora && !isDark(palette)) {
            // frost has a bright hairline edge; a menu joined to its button takes the button's edge of ink (see
            // Style::eventFilterNgMenu): its white hairline under the button's dark one read as a white side
            edge = joined ? alphaColor(ink(palette), 0.34) : QColor(255, 255, 255, 190);
        }
        if (_aurora && !joined) {
            // (2026-12-18, his screenshot of the desktop's menu: the edge was a see-through line of light, the wallpaper
            // lit up round the menu, "bordo trasparente + ombra". As the Plasma popups' edge: nearly solid, the sheet's
            // own colour a step lighter on a dark scheme, a little deeper on a light one)
            QColor solid = background;
            solid.setAlphaF(1.0);
            edge = isDark(palette) ? KColorUtils::mix(solid, ink(palette), 0.14) : KColorUtils::mix(solid, ink(palette), 0.10);
            edge.setAlphaF(0.92);
        }
    } else if (isSoft()) {
        edge = alphaColor(ink(palette), 0.10);
    }
    if (joined && isDark(palette)) {
        // (2026-12-01, asked for: on a dark scheme the edge of a menu joined to its button, and of the button, is
        // half as light. At 16 % of white it was a bright line where the menu's top lies on the bar)
        edge = alphaColor(ink(palette), 0.08);
    }
    if (outline) {
        *outline = edge;
    }
    return background;
}

void Helper::renderNgGlow(QPainter *painter, const QRectF &rect, const QColor &color, qreal strength, qreal radius) const
{
    if (strength <= 0.0 || !color.isValid()) {
        return;
    }
    if (radius < 0) {
        radius = frameRadius(PenWidth::Frame);
    }
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setBrush(Qt::NoBrush);
    if (!StyleConfigData::focusGlow()) {
        // the glow switched off in the settings: a thin outline in the same colour says it instead
        QColor ring = color;
        ring.setAlphaF(qBound(0.0, 0.9 * strength, 1.0));
        painter->setPen(QPen(ring, 1.5));
        painter->drawRoundedRect(rect.adjusted(0.75, 0.75, -0.75, -0.75), qMax(0.0, radius - 0.5), qMax(0.0, radius - 0.5));
        painter->restore();
        return;
    }
    // four rings, from the edge inwards, each fainter: the light bleeds into the field
    const qreal alphas[4] = {0.95, 0.45, 0.22, 0.10};
    for (int i = 0; i < 4; ++i) {
        QColor ring = color;
        ring.setAlphaF(qBound(0.0, alphas[i] * strength, 1.0));
        painter->setPen(QPen(ring, 1));
        const qreal inset = 0.5 + i;
        painter->drawRoundedRect(rect.adjusted(inset, inset, -inset, -inset), qMax(0.0, radius - i), qMax(0.0, radius - i));
    }
    painter->restore();
}

qreal Helper::windowSheetAlpha() const
{
    // no blur behind: a solid sheet, not the page behind the window read through it. (The application's property too:
    // the check runs once per process, and an application may hold more than one instance of the style, as Dolphin NG
    // does with a proxy on its window)
    if (_bareGlass || qApp->property("_breeze_ng_bare_glass").toBool()) {
        return 1.0;
    }
    const int opacity = qBound(20, StyleConfigData::windowOpacity(), 100);
    // Aurora: more see-through; less so under a light scheme, where a dark desktop behind would turn the window grey
    if (_aurora) {
        const int body = auroraBodyOpacity(isDark(QApplication::palette()));
        // the setting is the window's real opacity (it used to get 18-22 added out of sight: 74 % was 96 %, an
        // opaque window); Aurora Light, the airier glass, takes 22 off it on a dark scheme
        return qBound(10, body - ((isDark(QApplication::palette()) && _auroraLight) ? 22 : 0), 100) / 100.0;
    }
    return opacity / 100.0;
}

bool Helper::windowActive(const QWidget *widget) const
{
    const QWidget *window = widget ? widget->window() : nullptr;
    if (!window) {
        return true;
    }
    if (window->isActiveWindow()) {
        if (!window->property("_breeze_ng_was_active").toBool()) {
            const_cast<QWidget *>(window)->setProperty("_breeze_ng_was_active", true);
        }
        return true;
    }
    // A window that has just opened counts as the active one until it is known not to be. It is told that it has the
    // focus some time after its first pictures (a Qt Quick window: first frame at 0.52 s, active at 1.35 s, measured
    // 2026-12-15), and until then its lights were the dimmed ones of a window in the background, under a title bar
    // that had the full ones already. For two and a half seconds from its first paint; then it is painted again as
    // what it is. (As AuroraBackdrop in the Kirigami plugin does for Qt Quick windows.)
    if (!window->property("_breeze_ng_was_active").toBool() && window->isWindow()) {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        const qint64 first = window->property("_breeze_ng_first_paint").toLongLong();
        if (first == 0) {
            QWidget *shown = const_cast<QWidget *>(window);
            shown->setProperty("_breeze_ng_first_paint", now);
            QTimer::singleShot(2600, shown, [shown] {
                if (!shown->isActiveWindow()) {
                    shown->update();
                }
            });
            return true;
        }
        if (now - first < 2500) {
            return true;
        }
    }
    // (the open popup's owner, through a chain of submenus)
    const QWidget *owner = QApplication::activePopupWidget();
    for (int depth = 0; owner && owner->windowType() == Qt::Popup && depth < 8; ++depth) {
        owner = owner->parentWidget() ? owner->parentWidget()->window() : nullptr;
    }
    return owner && owner == window;
}

QColor Helper::plainHighlight(const QPalette &palette)
{
    const QColor highlight = palette.color(QPalette::Active, QPalette::Highlight);
    return highlight.alpha() > 0 && highlight.alpha() < 255 ? QApplication::palette().color(QPalette::Active, QPalette::Highlight) : highlight;
}

qreal Helper::auroraVeil(const QPalette &palette, bool button) const
{
    const int percent = qBound(0, button ? StyleConfigData::auroraButtonVeil() : StyleConfigData::auroraPanelVeil(), 40);
    return percent / 100.0 * (isDark(palette) ? 1.0 : 0.75); // black ink weighs more than white
}

QColor Helper::auroraSheet(const QPalette &palette, qreal inkAlpha) const
{
    if (isDark(palette)) {
        return alphaColor(ink(palette), qMin(inkAlpha, 0.4));
    }
    return QColor::fromRgbF(1.0, 1.0, 1.0, qMin(inkAlpha * 15.0, 0.94)); // (7 % gives 0.79: a button or a field is white on the frost)
}

// the frost of the controls on a light glass (buttons, fields, selects): white with a tenth of the accent, a little
// see-through, so that they belong to the glass under them and do not stand out of it as white blocks
QColor Helper::auroraControlFrost(const QPalette &palette, qreal alpha) const
{
    const QColor accent = auroraFill(palette);
    const qreal t = (accent.hslSaturationF() < 0.15 || !StyleConfigData::accentTint()) ? 0.0 : 0.10;
    return QColor::fromRgbF(1.0 - t + t * accent.redF(), 1.0 - t + t * accent.greenF(), 1.0 - t + t * accent.blueF(), qBound(0.0, alpha, 1.0));
}

QColor Helper::auroraVeilColor(const QPalette &palette, bool button, qreal factor, qreal more) const
{
    if (isDark(palette)) {
        return alphaColor(ink(palette), qMin(auroraVeil(palette, button) * factor + more, 1.0));
    }
    // (auroraVeil() is 3/4 of the setting on light schemes: 7 % gives 0.46 for panels, 0.55 for buttons and fields)
    // (frost: white with a tinge of the accent, 12 % for panels and 15 % for fields and buttons, so that fields, buttons and panels take its colour; a grey
    // accent leaves it white. As ngAuroraFrost in Dolphin NG)
    const QColor accent = plainHighlight(palette);
    const qreal t = (accent.hslSaturationF() < 0.15 || !StyleConfigData::accentTint()) ? 0.0 : (button ? 0.15 : 0.12); // (fields and buttons: more of it, the panels have the glass darkening them)
    return QColor::fromRgbF(1.0 - t + t * accent.redF(), 1.0 - t + t * accent.greenF(), 1.0 - t + t * accent.blueF(),
                            qMin((auroraVeil(palette, button) * (button ? 11.0 : 8.8) * factor) + more * 3.0, 0.94));
    // (buttons 11 times the veil, 0.58 at 7 %: 15 times, 0.79, they read as solid white blocks on the glass; "gli
    // input/elementi, li puoi fare leggermente trasparenti come nel mockup?", 2026-12-21)
}

QColor Helper::auroraCardColorAt(const QPalette &palette, qreal t) const
{
    // (the card's own colour in the middle; lighter and a little denser at the top, more see-through at the bottom:
    // a sheet lit from above, variant B of the 2026-11-24 panels mockup)
    t = qBound(0.0, t, 1.0);
    const QColor base = auroraCardColor(palette);
    if (isDark(palette)) {
        const QColor top = QColor::fromRgbF(30 / 255.0, 34 / 255.0, 52 / 255.0, qMin(1.0, base.alphaF() * 1.25));
        const QColor bottom = QColor::fromRgbF(4 / 255.0, 5 / 255.0, 12 / 255.0, qMin(1.0, base.alphaF() * 1.4));
        return KColorUtils::mix(top, bottom, t);
    }
    QColor top = base, bottom = base;
    top.setAlphaF(qMin(1.0, base.alphaF() * 1.18));
    bottom.setAlphaF(base.alphaF() * 0.70);
    return KColorUtils::mix(top, bottom, t);
}

void Helper::renderAuroraCard(QPainter *painter, const QRectF &rect, const QPalette &palette, qreal radius) const
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    QLinearGradient fill(rect.topLeft(), rect.bottomLeft());
    for (qreal t : {0.0, 0.5, 1.0}) {
        fill.setColorAt(t, auroraCardColorAt(palette, t));
    }
    // (one hairline all round, as the mockup: a brighter top edge read as a white line on the dark cards)
    QColor edge = auroraCardEdge(palette);
    if (isDark(palette)) {
        edge = QColor(255, 255, 255, 22);
    }
    painter->setBrush(fill);
    painter->setPen(QPen(edge, 1));
    painter->drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
    painter->restore();
}

// (the grain of the lights and the menus, defined further down)
static const QPixmap &ngGrainTile(int grain);
static int ngMenuGrain(int grain);

void Helper::renderAuroraPageCardShadow(QPainter *painter, const QRectF &rect, const QPalette &palette) const
{
    // (none: the cards of Plasma's popups, the model, stand on the glass without one, 2026-12-21)
    Q_UNUSED(painter)
    Q_UNUSED(rect)
    Q_UNUSED(palette)
}

QColor Helper::auroraPageCardColorAt(const QPalette &palette, qreal t) const
{
    QColor top(255, 255, 255, 115), bottom(255, 255, 255, 56);
    if (isDark(palette)) {
        top = palette.color(QPalette::Active, QPalette::Window).darker(125);
        bottom = top.darker(150);
        top.setAlpha(120);
        bottom.setAlpha(100);
    }
    return KColorUtils::mix(top, bottom, qBound(0.0, t, 1.0));
}

void Helper::renderAuroraPageCard(QPainter *painter, const QRectF &rect, const QPalette &palette, bool shadow, qreal radius, bool light) const
{
    // The card of Plasma's popups (the Kirigami plugin's PlasmaCard: the networks' list, his model of 2026-12-21): a
    // veil lighter and denser at the top, a hairline all round, no shadow; the menus' grain over it, so that its
    // few levels of alpha over a tall card do not show as bands
    Q_UNUSED(shadow)
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    const QRectF card = rect.adjusted(0.5, 0.5, -0.5, -0.5);
    QLinearGradient fill(card.topLeft(), card.bottomLeft());
    QColor edge;
    if (isDark(palette) && light) {
        // (a list inside a page: a step lighter than the glass, as the cards of Settings NG's own pages. The dark veil
        // over a tall list was nearly black, "la lista delle reti che è nera", 2026-12-23)
        fill.setColorAt(0.0, QColor(255, 255, 255, 18));
        fill.setColorAt(1.0, QColor(255, 255, 255, 18));
        edge = QColor(255, 255, 255, 34);
    } else if (isDark(palette)) {
        fill.setColorAt(0.0, auroraPageCardColorAt(palette, 0.0));
        fill.setColorAt(1.0, auroraPageCardColorAt(palette, 1.0));
        edge = QColor(255, 255, 255, 22);
    } else {
        // (2026-12-21, each container a step less see-through than what holds it: the window's glass, then the card,
        // then the controls on it. The card a third of the way, 45 % at the top to 22 %; it was 33 % to 10 %, hardly
        // a step above the glass under it, with the controls at 94 % far above both)
        fill.setColorAt(0.0, auroraPageCardColorAt(palette, 0.0));
        fill.setColorAt(1.0, auroraPageCardColorAt(palette, 1.0));
        edge = QColor(255, 255, 255, 150);
    }
    const qreal round = qMin(radius, 10.0);
    QPainterPath shape;
    shape.addRoundedRect(card, round, round);
    painter->setPen(Qt::NoPen);
    painter->setBrush(fill);
    painter->drawPath(shape);
    if (const int grain = qBound(0, StyleConfigData::auroraGrain(), 100); _aurora && grain > 0) {
        painter->save();
        painter->setClipPath(shape, Qt::IntersectClip);
        painter->setOpacity(0.35); // (a third of the menus' grain: enough to break the steps, the card stays smooth as Plasma's)
        const QRect area = card.toAlignedRect();
        painter->drawTiledPixmap(area, ngGrainTile(ngMenuGrain(grain)), area.topLeft());
        painter->restore();
    }
    // the hairline feathered over three pixels, as the mockup's edge: a lighter line on the edge with a faint glow on
    // each side of it ("il bordino bianco intorno alle card è troppo affilato, potresti sfumarlo leggermente", 2026-12-21)
    painter->setBrush(Qt::NoBrush);
    QColor glow = edge;
    glow.setAlphaF(edge.alphaF() * 0.28);
    QColor line = edge;
    line.setAlphaF(edge.alphaF() * 0.62);
    for (const auto &[grow, colour] : {std::pair<qreal, QColor>{0.9, glow}, std::pair<qreal, QColor>{-0.9, glow}}) {
        QPainterPath ring;
        ring.addRoundedRect(card.adjusted(-grow, -grow, grow, grow), qMax(0.0, round + grow), qMax(0.0, round + grow));
        painter->setPen(QPen(colour, 1));
        painter->drawPath(ring);
    }
    painter->setPen(QPen(line, 1));
    painter->drawPath(shape);
    painter->restore();
}

Qt::Edges Helper::sideCardEdges(const QWidget *host, const QRectF &rect) const
{
    Qt::Edges edges;
    const QWidget *window = host ? host->window() : nullptr;
    if (!sidebarFlush() || !window) {
        return edges;
    }
    // (the top is never one: a sidebar ends under a title bar or a tool bar, and keeps its rounded corners there)
    const QRectF in(host->mapTo(window, rect.topLeft().toPoint()), rect.size());
    if (in.left() <= 8) {
        edges |= Qt::LeftEdge;
    }
    if (in.right() >= window->width() - 8) {
        edges |= Qt::RightEdge;
    }
    if (in.bottom() >= window->height() - 8) {
        edges |= Qt::BottomEdge;
    }
    return edges;
}

void Helper::renderAuroraSideCard(QPainter *painter, const QRectF &rect, const QPalette &palette, Qt::Edges flush, qreal inset) const
{
    // a sidebar's card, the same as every other card of the glass (group boxes): one look for all the panels, its
    // density the setting "Sidebar, cards, lists"
    // (2026-12-02, asked for: as Dolphin NG's own sidebar, which is the standard for every sidebar: the veil of the
    // glass, no edge (DolphinDockWidget::paintEvent, ngAuroraVeil): a faint veil of ink on a dark scheme, frost with a
    // tinge of the accent on a light one. The cards' own sheet made the sidebars of System Settings and Discover dark
    // slabs on a dark scheme and, on a light one, opaque white beside Dolphin NG's tinted glass)
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);
    const qreal radius = frameRadius(PenWidth::Frame);
    // (SidebarFlush: on the sides that lie on the window's edges the card runs past them, its corners out of sight,
    // as Dolphin NG's panels with PANELS_EDGE=flush)
    painter->setClipRect(rect, Qt::IntersectClip);
    const int look = _aurora ? panelLook() : 0;
    const QRectF card = rect.adjusted((flush & Qt::LeftEdge) ? -radius : inset, (flush & Qt::TopEdge) ? -radius : inset, (flush & Qt::RightEdge) ? radius : -inset,
                                      (flush & Qt::BottomEdge) ? radius : -inset);
    if (look && inset > 1) {
        renderPanelShadow(painter, card, radius, isDark(palette));
    }
    // The sidebars' own opacity (AuroraSidebarOpacity; -1: the scheme's preset, 50 on a dark one and 40 on a light
    // one), as Dolphin NG's panel has it (DolphinDockWidget::paintEvent): the window's glass under the card is
    // thinned to it, or thickened with the window's colour, before the veil. Only Dolphin NG followed the setting:
    // beside it the sidebar of System Settings was the window's glass, another tone and another opacity (2026-12-15).
    // (Where the card is not painted on the window's own sheet, a Qt Quick window's, thinning takes nothing away:
    // there the card can only be thicker than the window.)
    if (_aurora) {
        const bool dark = isDark(palette);
        const int set = StyleConfigData::auroraSidebarOpacity();
        const qreal wanted = (set < 0 ? (dark ? 50 : 40) : qBound(0, set, 100)) / 100.0;
        const qreal window = qBound(10, auroraBodyOpacity(dark) - ((_auroraLight && dark) ? 22 : 0), 100) / 100.0;
        if (wanted < window - 0.005) {
            painter->save();
            painter->setCompositionMode(QPainter::CompositionMode_DestinationOut);
            painter->setBrush(QColor::fromRgbF(0, 0, 0, 1.0 - wanted / window));
            painter->drawRoundedRect(card, radius, radius);
            painter->restore();
        } else if (wanted > window + 0.005) {
            QColor thicker = palette.color(QPalette::Window);
            thicker.setAlphaF((wanted - window) / (1.0 - window + 1e-6));
            painter->setBrush(thicker);
            painter->drawRoundedRect(card, radius, radius);
        }
    }
    painter->setBrush(auroraVeilColor(palette, false));
    painter->drawRoundedRect(card, radius, radius);
    if (look) {
        // (the sheet's gradient over what is seen of the card: a flush one runs past the window's foot)
        renderPanelRelief(painter, card, radius, isDark(palette), look, card.intersected(rect));
    }
    painter->restore();
}

int Helper::panelLook() const
{
    const QString look = StyleConfigData::panelLook();
    return look == QLatin1String("raised") ? 1 : look == QLatin1String("tinted") ? 2 : 0;
}

QColor Helper::panelReliefTop(const QColor &sheet, bool bottom) const
{
    const int look = panelLook();
    if (!_aurora || look == 0 || !sheet.isValid()) {
        return sheet;
    }
    // what renderMenuFrame lays over the sheet at the menu's top (a white veil: 6 % on a dark menu, 45 % on a light
    // one) or, for a menu that opens upwards, at its foot (raised: 1.5 % / 20 % of white; tinted: the second colour)
    const bool dark = sheet.lightnessF() < 0.5;
    QColor veil = QColor::fromRgbF(1, 1, 1, dark ? 0.06 : 0.45);
    if (bottom) {
        if (look == 2) {
            const QPalette app = QApplication::palette();
            veil = auroraSecondOf(auroraAccent(app, 1.0), app);
            veil.setAlphaF(dark ? 0.15 : 0.12);
        } else {
            veil = QColor::fromRgbF(1, 1, 1, dark ? 0.015 : 0.20);
        }
    }
    const qreal w = veil.alphaF(), a = sheet.alphaF(), out = w + a * (1.0 - w);
    return QColor::fromRgbF((veil.redF() * w + sheet.redF() * a * (1.0 - w)) / out, (veil.greenF() * w + sheet.greenF() * a * (1.0 - w)) / out,
                            (veil.blueF() * w + sheet.blueF() * a * (1.0 - w)) / out, out);
}

bool Helper::sidebarFlush() const
{
    // (2026-12-20: flush and in relief together, "unire l'effetto pannelli velati con l'unione in basso alla finestra": the
    // card in relief runs past the window's side and foot as a flush one, its shadow on the open side only)
    return StyleConfigData::sidebarFlush();
}

// The panels in relief (PanelLook, 2026-12-19: "per dare più tridimensionalità alla finestra, possiamo fare i pannelli
// come quelli dell'immagine?", Windows 11's Photos; "pannelli intendo le sidebar e i contenitori dei menu"; mock-ups A
// and C of https://claude.ai/artifact/Foi7akqjN5GdAd2QuGihdh). A soft shadow round the card, more below it, drawn only
// outside it and inside the few pixels the card stands in from its panel's edges.
void Helper::renderPanelShadow(QPainter *painter, const QRectF &card, qreal radius, bool dark) const
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);
    QPainterPath outside;
    outside.addRect(card.adjusted(-12, -12, 12, 12));
    QPainterPath inside;
    inside.addRoundedRect(card, radius, radius);
    painter->setClipPath(outside.subtracted(inside), Qt::IntersectClip);
    // (2026-12-20, "un'ombra soft per dare un effetto più morbido": many faint rings falling off smoothly, a little lower
    // than the card, in the few pixels the card stands in from its panel's edges; it was five rings, a hard edge)
    const qreal strength = dark ? 1.0 : 0.55;
    const int reach = 9;
    for (int i = reach; i >= 1; --i) {
        const qreal k = 1.0 - qreal(i) / (reach + 1);
        painter->setBrush(QColor::fromRgbF(0, 0, 0, strength * 0.034 * k * k));
        const qreal side = 0.66 * i;
        painter->drawRoundedRect(card.adjusted(-side, -0.5 * side + 1, side, side + 1.5), radius + side, radius + side);
    }
    painter->restore();
}

// over the card: its sheet a little lighter at the top ("tinted": Aurora's second colour towards the foot), a hairline
// round it, and a faint line along its top edge, fading at the ends (no white sheen: "troppo glossy")
void Helper::renderPanelRelief(QPainter *painter, const QRectF &card, qreal radius, bool dark, int look, const QRectF &seen) const
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setCompositionMode(QPainter::CompositionMode_SourceOver);
    const QRectF span = seen.isValid() ? seen : card;
    QLinearGradient sheet(span.topLeft(), span.bottomLeft());
    sheet.setColorAt(0.0, dark ? QColor::fromRgbF(1, 1, 1, 0.065) : QColor::fromRgbF(1, 1, 1, 0.50));
    if (look == 2) {
        const QPalette app = QApplication::palette();
        QColor second = auroraSecondOf(auroraAccent(app, 1.0), app);
        second.setAlphaF(dark ? 0.16 : 0.13);
        sheet.setColorAt(0.35, dark ? QColor::fromRgbF(1, 1, 1, 0.05) : QColor::fromRgbF(1, 1, 1, 0.42));
        sheet.setColorAt(1.0, second);
    } else {
        sheet.setColorAt(1.0, dark ? QColor::fromRgbF(1, 1, 1, 0.035) : QColor::fromRgbF(1, 1, 1, 0.30));
    }
    painter->setPen(Qt::NoPen);
    painter->setBrush(sheet);
    painter->drawRoundedRect(card, radius, radius);
    painter->setBrush(Qt::NoBrush);
    painter->setPen(QPen(dark ? QColor(255, 255, 255, 20) : QColor(0, 0, 0, 18), 1));
    painter->drawRoundedRect(card.adjusted(0.5, 0.5, -0.5, -0.5), qMax(0.0, radius - 0.5), qMax(0.0, radius - 0.5));
    QLinearGradient top(card.topLeft(), card.topRight());
    const QColor line = dark ? QColor(255, 255, 255, 18) : QColor(255, 255, 255, 190);
    QColor clear = line;
    clear.setAlpha(0);
    top.setColorAt(0.0, clear);
    top.setColorAt(0.2, line);
    top.setColorAt(0.8, line);
    top.setColorAt(1.0, clear);
    painter->setPen(QPen(QBrush(top), 1));
    painter->drawLine(QPointF(card.left() + radius, card.top() + 1.5), QPointF(card.right() - radius, card.top() + 1.5));
    painter->restore();
}

bool Helper::auroraFullSelection() const
{
    return StyleConfigData::auroraFullSelection();
}

QColor Helper::auroraSelection(const QPalette &palette, qreal more) const
{
    const bool dark = isDark(palette);
    if (auroraFullSelection()) {
        QColor accent = auroraAccent(palette, 1.0);
        float h, s, l;
        accent.getHslF(&h, &s, &l);
        return QColor::fromHslF(h, s, qBound(0.0, (dark ? 0.54 : 0.52) + more * 0.5, 1.0)); // deep enough for white text
    }
    if (dark) {
        return auroraAccent(palette, qMin(1.0, 0.34 + more));
    }
    // light schemes: a light sheet of the accent on frost, as one colour (on the bare glass the accent alone was a
    // dark patch): white at 0.55 with the accent at 0.22 over it
    const QColor accent = auroraAccent(palette, 1.0);
    const qreal a = qMin(0.5, 0.22 + more), w = 0.55 * (1.0 - a), alpha = w + a;
    return QColor::fromRgbF((w + accent.redF() * a) / alpha, (w + accent.greenF() * a) / alpha, (w + accent.blueF() * a) / alpha, alpha);
}

QColor Helper::auroraInk(const QPalette &palette) const
{
    // the accent deep enough to write with on a light sheet (as auroraSelectionText, whatever the selections are set to)
    const QColor accent = auroraAccent(palette, 1.0);
    return QColor::fromHslF(accent.hslHueF(), accent.hslSaturationF(), 0.36);
}

// (the application's accent hue, as auroraAccent takes it)
static qreal ngAccentHueOf(const QPalette &palette)
{
    Q_UNUSED(palette)
    const qreal hue = QApplication::palette().color(QPalette::Active, QPalette::Highlight).hslHueF();
    return hue < 0 ? 0.58 : hue;
}

QColor Helper::auroraFill(const QPalette &palette) const
{
    const QColor accent = auroraAccent(QApplication::palette(), 1.0);
    return QColor::fromHslF(accent.hslHueF(), accent.hslSaturationF(), isDark(palette) ? 0.60 : 0.52);
}

qreal Helper::auroraSecondHue(const QPalette &palette) const
{
    const qreal hue = ngAccentHueOf(palette);
    if (const QColor chosen(StyleConfigData::auroraSecondAccent()); !StyleConfigData::auroraSecondAccent().isEmpty() && chosen.isValid() && chosen.hslHueF() >= 0) {
        const qreal apart = std::abs(chosen.hslHueF() - hue);
        if (std::min(apart, 1.0 - apart) > 0.05) {
            return chosen.hslHueF();
        }
    }
    return std::fmod(hue + 0.17, 1.0);
}

QColor Helper::auroraSecondOf(const QColor &first, const QPalette &palette) const
{
    QColor second = QColor::fromHslF(auroraSecondHue(palette), first.hslSaturationF(), first.lightnessF());
    second.setAlphaF(first.alphaF());
    return second;
}

QBrush Helper::auroraFillBrush(const QColor &first, const QPointF &from, const QPointF &to, const QPalette &palette) const
{
    QLinearGradient gradient(from, to);
    gradient.setColorAt(0.0, first);
    gradient.setColorAt(1.0, auroraSecondOf(first, palette));
    return QBrush(gradient);
}

int Helper::accentText(const QPalette &palette) const
{
    const QColor accent = plainHighlight(palette);
    if (accent.hslSaturationF() < 0.15 || qEnvironmentVariable("BREEZE_NG_TINTED_TEXT") == QLatin1String("0")) {
        return 0;
    }
    return qBound(0, StyleConfigData::accentText(), 3);
}

// (the tones of the mockup "Testi verso l'accento", variants C and D, 2026-11-25)
static qreal ngAccentHue(const QPalette &palette)
{
    const qreal hue = Helper::plainHighlight(palette).hslHueF();
    return hue < 0 ? 0.58 : hue;
}

QColor Helper::accentTitleColor(const QPalette &palette) const
{
    const qreal hue = ngAccentHue(palette);
    // (dark schemes: nearly white with a light touch of the accent; a luminous accent read as a blue block of text)
    // (the gradient's first light: the colour of Aurora's lights, lifted to read on the glass; nearly white it did not show)
    if (accentText(palette) >= 2) {
        return isDark(palette) ? QColor::fromHslF(hue, 0.90, 0.78) : QColor::fromHslF(hue, 0.70, 0.38);
    }
    return isDark(palette) ? QColor::fromHslF(hue, 0.80, 0.90) : QColor::fromHslF(hue, 0.62, 0.31);
}

QBrush Helper::accentTitleBrush(const QPalette &palette) const
{
    const QColor first = accentTitleColor(palette);
    if (accentText(palette) < 2) {
        return first;
    }
    // the second light of Aurora: the user's colour, or the hue next to the accent's
    qreal hue = std::fmod(ngAccentHue(palette) + 0.17, 1.0);
    if (const QColor chosen(StyleConfigData::auroraSecondAccent()); chosen.isValid() && !StyleConfigData::auroraSecondAccent().isEmpty() && chosen.hslHueF() >= 0) {
        hue = chosen.hslHueF();
    }
    const QColor second = isDark(palette) ? QColor::fromHslF(hue, 0.85, 0.80) : QColor::fromHslF(hue, 0.62, 0.45);
    // across the text itself (object bounding mode: the painter takes the text's own box)
    QLinearGradient gradient(0, 0, 1, 0);
    gradient.setCoordinateMode(QGradient::ObjectBoundingMode);
    gradient.setColorAt(0.0, first);
    gradient.setColorAt(1.0, second);
    return QBrush(gradient);
}

QColor Helper::auroraSelectionText(const QPalette &palette) const
{
    if (auroraFullSelection()) {
        return QColor(255, 255, 255);
    }
    if (!isDark(palette)) {
        // on a light sheet of the accent: the accent itself, deep enough to read
        float h, s, l;
        auroraAccent(palette, 1.0).getHslF(&h, &s, &l);
        return QColor::fromHslF(h, s, 0.38);
    }
    return palette.color(QPalette::Active, QPalette::Text);
}

static qreal ngContrast(const QColor &a, const QColor &b)
{
    auto luminance = [](const QColor &c) {
        auto linear = [](qreal v) {
            return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
        };
        return 0.2126 * linear(c.redF()) + 0.7152 * linear(c.greenF()) + 0.0722 * linear(c.blueF());
    };
    const qreal first = luminance(a), second = luminance(b);
    return (qMax(first, second) + 0.05) / (qMin(first, second) + 0.05);
}

// \a colour made darker (or lighter) by small steps until it is told from \a other by 4.5:1
static QColor ngReadable(QColor colour, const QColor &other, bool darker)
{
    float h, s, l;
    colour.getHslF(&h, &s, &l);
    while (ngContrast(colour, other) < 4.6 && l > 0.0f && l < 1.0f) {
        l = qBound(0.0f, l + (darker ? -0.01f : 0.01f), 1.0f);
        colour = QColor::fromHslF(h, s, l);
    }
    return colour;
}

Helper::TextSelection Helper::textSelection() const
{
    const QPalette palette = QApplication::palette();
    const QColor highlight = palette.color(QPalette::Active, QPalette::Highlight);
    if (!isGlass()) {
        // Soft: its selections are the scheme's highlight; a little deeper where the scheme's own text did not read
        // on it (white on the light scheme's blue: 4.1)
        const QColor text = palette.color(QPalette::Active, QPalette::HighlightedText);
        const QColor fill = ngReadable(highlight, text, text.lightnessF() > 0.5);
        return {fill, ngReadable(text, fill, text.lightnessF() <= 0.5)};
    }
    if (auroraFullSelection()) {
        const QColor white(255, 255, 255);
        return {ngReadable(auroraSelection(palette), white, true), white};
    }
    // Glass and Aurora: the accent of their selections, only a little see-through: how a row's name reads depends on what
    // is behind the window, a word in a field has to read always. Reckoned for the worst ground there may be (a
    // white window behind a dark glass, a black one behind a light: a third of the scheme's colour is left, or half)
    auto over = [](const QColor &top, const QColor &under, qreal alpha) {
        return QColor::fromRgbF(top.redF() * alpha + under.redF() * (1 - alpha), top.greenF() * alpha + under.greenF() * (1 - alpha), top.blueF() * alpha + under.blueF() * (1 - alpha));
    };
    const bool dark = isDark(palette);
    const QColor ground = palette.color(QPalette::Active, QPalette::Base);
    const QColor worst = over(ground, dark ? QColor(255, 255, 255) : QColor(0, 0, 0), dark ? 0.35 : 0.5);
    QColor fill, text = auroraSelectionText(palette);
    if (dark) {
        // (the luminous accent, brought down until the theme's light text reads on it)
        fill = auroraAccent(palette, 1.0);
        float h, s, l;
        fill.getHslF(&h, &s, &l);
        while (l > 0.2f && ngContrast(text, over(fill, worst, 0.88)) < 4.6) {
            l -= 0.01f;
            fill = QColor::fromHslF(h, s, l);
        }
    } else {
        // (the frosted sheet of a selected row with twice its accent, laid on the scheme's ground: a row is a large
        // surface, a word is not, and with the row's own sheet it hardly showed on a white field)
        const QColor sheet = auroraSelection(palette, 0.24);
        fill = over(sheet, ground, sheet.alphaF());
    }
    text = ngReadable(text, over(fill, worst, 0.88), !dark);
    fill.setAlphaF(0.88);
    return {fill, text};
}

QColor Helper::auroraAccent(const QPalette &palette, qreal alpha) const
{
    const QColor highlight = plainHighlight(palette);
    const qreal hue = highlight.hslHueF() < 0 ? 0.58 : highlight.hslHueF();
    const qreal saturation = (highlight.hslSaturationF() < 0.15 ? highlight.hslSaturationF() : qBound(0.55, highlight.hslSaturationF() * 1.3, 0.90));
    QColor accent = QColor::fromHslF(hue, saturation, isDark(palette) ? 0.66 : 0.52);
    accent.setAlphaF(alpha);
    return accent;
}

// Breeze NG Aurora: a fine grain for the lights. Their gradients are faint (a few levels of alpha over hundreds of
// pixels) and showed bands, as if the screen had 16 bits; a noise of two or three levels breaks the bands up.
static const QPixmap &ngGrainTile(int grain)
{
    // grain 0-100: the noise spans from 2 to 12 levels of alpha either way (a 6 bit panel needs about 4 levels of the
    // picture to hide its steps)
    // (one tile a strength: the windows' and the menus', see ngMenuGrain, are asked for in turns)
    static QHash<int, QPixmap> tiles;
    QPixmap &tile = tiles[grain];
    if (tile.isNull()) {
        const int reach = 2 + grain / 10;
        QImage image(128, 128, QImage::Format_ARGB32_Premultiplied);
        quint32 seed = 0x9e3779b9u;
        for (int y = 0; y < image.height(); ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < image.width(); ++x) {
                seed ^= seed << 13;
                seed ^= seed >> 17;
                seed ^= seed << 5;
                const int value = int(seed % quint32(2 * reach + 1)) - reach; // white above zero, black below, as alpha
                line[x] = value >= 0 ? qPremultiply(qRgba(255, 255, 255, value)) : qPremultiply(qRgba(0, 0, 0, -value));
            }
        }
        tile = QPixmap::fromImage(image);
    }
    return tile;
}

// The grain of a menu. A window's grain is seen together with the noise of KWin's blur, through a sheet that lets
// half of it through; a menu's sheet is nearly solid and has the tile alone, which is faint by itself (measured on a
// screenshot, 2026-12-03, grain at 10: a window's body varied by 2.8 levels, the menu on it by 0.6, and read as
// smooth plastic on a grained window). So the menus' tile is a little stronger.
// (the same evening: 50 + twice the setting was far too much, a menu at 4 levels on a window at 2 to 3 with the
// grain at 30. Two steps of the tile's reach more than the windows': about 1.5 levels at 10, 2.2 at 30)
static int ngMenuGrain(int grain)
{
    return grain > 0 ? grain + 20 : 0;
}

void Helper::joinedGrain(QPainter *painter, const QPainterPath &shape) const
{
    const int grain = qBound(0, StyleConfigData::auroraGrain(), 100);
    if (!_aurora || grain <= 0) {
        return;
    }
    painter->save();
    painter->setClipPath(shape, Qt::IntersectClip);
    painter->setCompositionMode(QPainter::CompositionMode_SourceOver); // (over the sheet, never in its place: see renderMenuFrame)
    const QRect rect = shape.boundingRect().toAlignedRect();
    painter->drawTiledPixmap(rect, ngGrainTile(ngMenuGrain(grain)), rect.topLeft());
    painter->restore();
}

// the helpers that asked for a picture of the lights to be made later, and are still there (see ~Helper)
static QSet<const Helper *> s_auroraHelpers;

void Helper::auroraHelperGone(const Helper *helper)
{
    s_auroraHelpers.remove(helper);
}

// What a kept picture of the lights depends on: its size, the colours and every setting that renderAuroraLightsNow reads
static QString ngLightsKey(const QSize &pixels, qreal dpr, const QPalette &palette, bool dark, bool active, const QColor &under)
{
    const bool dimmed = !active && StyleConfigData::auroraDimInactive();
    // (the body's opacity too: on a light scheme the breath of white under the lights follows it since 2026-12-02.
    // Left out of the key, a new opacity kept the picture made for the old one: the window's body came out lighter
    // or darker than its title bar, which draws its lights anew every time)
    return QStringLiteral("%1x%2@%3 %4 %5 %6 %7 %8 %9 %10 %11 %12 %13 %14 %15")
        .arg(pixels.width())
        .arg(pixels.height())
        .arg(dpr)
        .arg(Helper::plainHighlight(palette).rgba(), 0, 16)
        .arg(dark ? 1 : 0)
        .arg(dimmed ? 1 : 0)
        .arg(StyleConfigData::auroraLights())
        .arg(StyleConfigData::auroraSecondAccent())
        .arg(StyleConfigData::auroraAccentRight() ? 1 : 0)
        .arg(StyleConfigData::auroraCornerLights() ? 1 : 0)
        .arg(StyleConfigData::auroraGrain())
        .arg(Helper::auroraBodyOpacity(dark))
        .arg(StyleConfigData::auroraAccentStrength())
        .arg(StyleConfigData::auroraSecondStrength())
        .arg(under.isValid() ? under.rgba() : 0u, 0, 16); // (the picture is made for the sheet it is laid on)
}

void Helper::renderAuroraLights(QPainter *painter, const QRectF &windowRect, const QPalette &palette, bool active, const QColor &under) const
{
    // the thickness of the glass over the lights, whichever way they were drawn (not kept in their picture: it is a
    // few gradients). Under the decoration's title bar the body has no top edge: the title bar draws that one
    const auto thickness = qScopeGuard([&] {
        if (StyleConfigData::auroraThickness() <= 0) {
            return;
        }
        const QWidget *shown = painter->device() && painter->device()->devType() == QInternal::Widget ? static_cast<const QWidget *>(painter->device())->window() : nullptr;
        const bool frameless = shown && (shown->windowFlags() & Qt::FramelessWindowHint);
        BreezeNg::paintAuroraThickness(painter, windowRect, Qt::LeftEdge | Qt::RightEdge | Qt::BottomEdge | (frameless ? Qt::TopEdge : Qt::Edges()), frameless ? 40 : 0,
                                       StyleConfigData::auroraThickness(), isDark(palette), 1.0, plainHighlight(palette),
                                       QColor(StyleConfigData::auroraSecondAccent()), shown && shown->isMaximized() ? 0 : 14);
    });
    // The lights are three radial gradients, a wash and a grain over the whole window: computed pixel by pixel, the
    // slowest thing the raster engine does, and asked for at every repaint of anything that lets the window show
    // through (a scrolling glass view repaints its whole viewport: two processor cores went into this alone). They
    // only depend on the window's size, the colours and the settings: drawn once into a picture and kept, a repaint
    // copies the part it needs.
    const qreal dpr = painter->device() ? painter->device()->devicePixelRatioF() : qApp->devicePixelRatio();
    const QSize pixels = (windowRect.size() * dpr).toSize();
    if (pixels.isEmpty() || pixels.width() > 16384 || pixels.height() > 16384) {
        if (!pixels.isEmpty()) {
            renderAuroraLightsNow(painter, windowRect, palette, active);
        }
        return;
    }
    const QString key = ngLightsKey(pixels, dpr, palette, isDark(palette), active, under);
    // (a few windows' worth: the cost is in KiB, 96 MiB at most; a window being resized fills it with sizes that are
    // dropped again, the oldest first)
    static QCache<QString, QPixmap> cache(96 * 1024);
    if (StyleConfigData::auroraLights() <= 0) {
        return; // (no lights: nothing to draw, nothing to keep)
    }
    if (QPixmap *kept = cache.object(key)) {
        painter->drawPixmap(windowRect.topLeft(), *kept);
        return;
    }
    // Not kept yet: drawn straight to the painter now, and the picture is made a moment later, outside the paint
    // event (a window-sized picture is not to be allocated in a drawing callback), once the size has settled: a
    // window being resized asks for a new size at every step, and only the last one is worth keeping. A picture
    // larger than the whole cache is never made
    // (the quick way without the grain when the picture follows: laid over the whole window at every paint, as a
    // tile blended pixel by pixel, the grain was a third of the time of a resize step in a window of many parts,
    // Dolphin NG's, measured 2026-12-11; a few levels of alpha, it is not missed while the window moves, and the
    // picture brings it. A window too large for any picture to be kept has it, as before)
    const int cost = qMax(1, int(qint64(pixels.width()) * pixels.height() * 4 / 1024));
    renderAuroraLightsNow(painter, windowRect, palette, active, QColor(), false, cost > cache.maxCost());
    if (cost > cache.maxCost()) {
        return;
    }
    struct Wanted {
        const Helper *helper = nullptr;
        QString key;
        QSize pixels;
        QSizeF size;
        qreal dpr = 1;
        QPalette palette;
        bool active = false;
        int cost = 0;
        QColor under;
        qint64 due = 0; // (when its picture is to be made: each window waits its own time, see below)
    };
    // (one picture awaited for each window: with one for all, a second window asking before the first one's picture
    // was made took its place, and the first stayed as the quick way had painted it, rings and no grain, until
    // something else repainted it; a review's finding. A window asking again in another size, being resized, takes
    // the place of its own request only)
    static QHash<quintptr, Wanted> awaited;
    static QTimer *settle = nullptr;
    if (!settle) {
        settle = new QTimer(qApp);
        settle->setSingleShot(true);
        settle->setInterval(120);
        QObject::connect(settle, &QTimer::timeout, qApp, [] {
            // (those whose time has come: a window still being resized keeps waiting while another one's picture
            // is made, a review's finding)
            const qint64 now = QDateTime::currentMSecsSinceEpoch();
            QList<Wanted> all;
            qint64 next = -1;
            for (auto it = awaited.begin(); it != awaited.end();) {
                if (it->due <= now) {
                    all.append(*it);
                    it = awaited.erase(it);
                } else {
                    next = next < 0 ? it->due : qMin(next, it->due);
                    ++it;
                }
            }
            if (next >= 0) {
                settle->start(int(qMax<qint64>(1, next - now)));
            }
            for (const Wanted &wanted : std::as_const(all)) {
                if (!wanted.helper || !s_auroraHelpers.contains(wanted.helper) || cache.contains(wanted.key)) {
                    continue; // (the style was replaced meanwhile, or the picture is there)
                }
                // (the settings may have changed while this waited: the picture would be made with the new ones and
                // kept under the key of the old, and come back, wrong, when they are set again. The next paint asks
                // anew)
                if (ngLightsKey(wanted.pixels, wanted.dpr, wanted.palette, wanted.helper->isDark(wanted.palette), wanted.active, wanted.under) != wanted.key
                    || StyleConfigData::auroraLights() <= 0) {
                    continue;
                }
                auto *picture = new QPixmap(wanted.pixels);
                picture->setDevicePixelRatio(wanted.dpr);
                picture->fill(Qt::transparent);
                {
                    QPainter own(picture);
                    // (the kept picture is the fine one, computed pixel by pixel and dithered: see ng/auroralights.h)
                    wanted.helper->renderAuroraLightsNow(&own, QRectF(QPointF(0, 0), wanted.size), wanted.palette, wanted.active, wanted.under, true);
                }
                cache.insert(wanted.key, picture, wanted.cost);
                // the windows painted meanwhile were painted the quick way, with its rings: once more, from the
                // picture (2026-12-03: nothing asked, and a window just opened kept the rings until something else
                // repainted it, a second or two later)
                const auto windows = QApplication::topLevelWidgets();
                for (QWidget *window : windows) {
                    // (only the windows this picture is for, by their size: a repaint of every glass window made one
                    // whose picture had just been dropped from the cache ask for it again, whose arrival dropped
                    // this one: two windows too large for the cache together would have gone on repainting each
                    // other)
                    if (window->isVisible() && window->property("_breeze_ng_glass").toBool() && (QSizeF(window->size()) * wanted.dpr).toSize() == wanted.pixels) {
                        window->update();
                    }
                }
            }
        });
    }
    s_auroraHelpers.insert(this);
    // (a window being resized asks for another size within moments: wait for it to settle. A window just opened, or
    // one that turned active, asks for one picture, as many times as it has parts to paint: that one at once, after
    // this paint)
    static QElapsedTimer sinceAsked;
    const QWidget *window = painter->device() && painter->device()->devType() == QInternal::Widget ? static_cast<const QWidget *>(painter->device())->window() : nullptr;
    const auto before = awaited.constFind(quintptr(window)); // (the address as a name only: never followed)
    const bool same = before != awaited.constEnd() && before->helper == this && before->key == key;
    const bool busy = !same && sinceAsked.isValid() && sinceAsked.elapsed() < 300;
    sinceAsked.start();
    // (the first step of a resize is not a window just opened: the same window as the last time, in another size.
    // Its picture was made at once, between the first step and the second: the fine picture of a large window takes
    // a tenth of a second and more, measured, and every resize began with that halt, and had another whenever the
    // pointer rested for a moment, 2026-12-10. It waits for the size to stay, a third of a second)
    static QPointer<const QWidget> lastWindow;
    static QSize lastPixels;
    const bool resized = window && window == lastWindow && pixels != lastPixels;
    if (!same) {
        lastWindow = window;
        lastPixels = pixels;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    // (asked again for the same picture, by another part of the window: its time stays)
    const qint64 due = same ? before->due : now + (resized ? 330 : busy ? 120 : 0);
    awaited.insert(quintptr(window), Wanted{this, key, pixels, windowRect.size(), dpr, palette, active, cost, under, due});
    qint64 first = due;
    for (const Wanted &other : std::as_const(awaited)) {
        first = qMin(first, other.due);
    }
    if (!settle->isActive() || now + settle->remainingTime() > first || !same) {
        settle->start(int(qMax<qint64>(0, first - now)));
    }
}

void Helper::renderAuroraLightsNow(QPainter *painter, const QRectF &windowRect, const QPalette &palette, bool active, const QColor &under, bool fine, bool withGrain) const
{
    // three soft lights: the accent from the top left corner, a neighbouring hue from the top right, the accent again
    // from the bottom right. The window decoration draws the same two top ones in the title bar, from the same
    // centres (the top corners of the window's contents), so they run on without a seam.
    // (light schemes: pastel lights. At the lightness of the dark schemes they are darker than the light sheet and
    // dimmed the window to grey instead of tinting it)
    // lights, not paint: the hue of the accent, but always luminous (a scheme's highlight may be a dark blue, which
    // would dim the window instead of lighting it)
    const QColor highlight = plainHighlight(palette);
    const qreal hue = highlight.hslHueF() < 0 ? 0.58 : highlight.hslHueF();
    const qreal saturation = (highlight.hslSaturationF() < 0.15 ? highlight.hslSaturationF() : qBound(0.60, highlight.hslSaturationF() * 1.4, 0.95));
    // (light schemes: 0.76, coloured enough to tint the corners of a light sheet; at 0.90 they were nearly white and the
    // corners of the light look stayed plain, where the dark one glowed)
    const QColor accent = QColor::fromHslF(hue, saturation, (isDark(palette)) ? 0.62 : 0.76);
    // the second light: the user's own colour (its hue, made luminous like the accent's), or a hue next to the accent's
    QColor second = QColor::fromHslF(std::fmod(hue + 0.17, 1.0), saturation, (isDark(palette)) ? 0.64 : 0.78);
    if (const QColor chosen(StyleConfigData::auroraSecondAccent()); chosen.isValid() && !StyleConfigData::auroraSecondAccent().isEmpty()) {
        second = QColor::fromHslF(chosen.hslHueF() < 0 ? hue : chosen.hslHueF(), (chosen.hslSaturationF() < 0.15 ? chosen.hslSaturationF() : qBound(0.60, chosen.hslSaturationF() * 1.4, 0.95)), (isDark(palette)) ? 0.64 : 0.78);
    }
    const qreal strength = (isDark(palette) ? 1.0 : 0.95) * ((active || !StyleConfigData::auroraDimInactive()) ? 1.0 : 0.6) * qBound(0, StyleConfigData::auroraLights(), 180) / 100.0;
    if (strength <= 0.0) {
        return;
    }
    const qreal radius = qBound(260.0, windowRect.width() * 0.55, 620.0);
    if (fine) {
        // The picture that is kept: every pixel computed and dithered over the sheet it will lie on. Filled as
        // gradients, as below, the lights show rings of different hues (see ng/auroralights.h); that way stays for
        // the paints that cannot wait, a window being resized, until the picture is there a moment later.
        QList<QColor> washes;
        if (!isDark(palette)) {
            washes.append(QColor(255, 255, 255, qMin(120, 2 * auroraBodyOpacity(isDark(palette)))));
            QColor wash = accent;
            wash.setAlphaF(qMin(1.0, 0.10 * strength));
            washes.append(wash);
        }
        QList<BreezeNg::AuroraLight> lights;
        if (StyleConfigData::auroraCornerLights()) {
            const bool right = StyleConfigData::auroraAccentRight();
            const qreal ofAccent = strength * qBound(0, StyleConfigData::auroraAccentStrength(), 200) / 100.0, ofSecond = strength * qBound(0, StyleConfigData::auroraSecondStrength(), 200) / 100.0;
            lights.append({right ? windowRect.topRight() : windowRect.topLeft(), radius, accent, 0.52 * ofAccent});
            lights.append({right ? windowRect.topLeft() : windowRect.topRight(), radius * 0.8, second, 0.36 * ofSecond});
            lights.append({right ? windowRect.bottomLeft() : windowRect.bottomRight(), radius * 0.9, accent, 0.32 * ofAccent});
        }
        // (the sheet under it as the painter holds it: when the picture is laid over anything else, an invalid colour)
        BreezeNg::paintAuroraLights(painter, windowRect, under, washes, lights, qBound(0, StyleConfigData::auroraGrain(), 100));
        return;
    }
    // The quick way, for the paints that cannot wait (a window being resized has another size at every step, and no
    // kept picture fits it): each light copied into its corner from a small picture of its own, see
    // BreezeNg::paintAuroraLightQuick. Computed anew as a gradient over the whole window at every step, the three
    // lights took three quarters of the time of a resize: a large window followed the pointer at a dozen frames a
    // second (2026-12-10)
    auto light = [&](const QPointF &centre, qreal r, const QColor &colour, qreal alpha) {
        BreezeNg::paintAuroraLightQuick(painter, windowRect, centre, r, colour, alpha * strength);
    };
    // light schemes: a wash of the accent over the whole sheet, barely there, under the lights (the sheet itself is
    // denser there too: what lies behind the window greyed it)
    if (!isDark(palette)) {
        // a breath of white first: light whatever is behind the glass
        // (2026-12-02: with the body's opacity, 120 at 60 % and above. Fixed, it made a light window nearly solid
        // whatever the setting said: at 25 % the window was still more than half white)
        painter->fillRect(windowRect, QColor(255, 255, 255, qMin(120, 2 * auroraBodyOpacity(isDark(palette)))));
        QColor wash = accent;
        wash.setAlphaF(qMin(1.0, 0.10 * strength)); // (lighter than it was: the lights in the corners carry the colour now)
        painter->fillRect(windowRect, wash);
    }
    // (AuroraAccentRight: the whole picture mirrored, the accent from the top right, the second light from the top
    // left, the bloom at the bottom on the left)
    const bool accentRight = StyleConfigData::auroraAccentRight();
    if (!StyleConfigData::auroraCornerLights()) { // (the corners' lights off: the sheet and its grain only)
        if (const int grain = qBound(0, StyleConfigData::auroraGrain(), 100); grain > 0 && withGrain) {
            painter->drawTiledPixmap(windowRect, ngGrainTile(grain), windowRect.topLeft());
        }
        return;
    }
    // (each colour's own strength, AuroraAccentStrength and AuroraSecondStrength, over the strength of all the lights)
    const qreal ofAccent = qBound(0, StyleConfigData::auroraAccentStrength(), 200) / 100.0;
    const qreal ofSecond = qBound(0, StyleConfigData::auroraSecondStrength(), 200) / 100.0;
    light(accentRight ? windowRect.topRight() : windowRect.topLeft(), radius, accent, 0.52 * ofAccent);
    light(accentRight ? windowRect.topLeft() : windowRect.topRight(), radius * 0.8, second, 0.36 * ofSecond);
    light(accentRight ? windowRect.bottomLeft() : windowRect.bottomRight(), radius * 0.9, accent, 0.32 * ofAccent);
    if (const int grain = qBound(0, StyleConfigData::auroraGrain(), 100); grain > 0 && withGrain) {
        painter->drawTiledPixmap(windowRect, ngGrainTile(grain), windowRect.topLeft());
    } // (the same grain at the same place at every repaint)
}

QColor Helper::messageTint(const QWidget *message) const
{
    // Breeze NG Aurora: the tint of an inline message (KMessageWidget) over the window's glass, by its kind
    QColor tint;
    switch (message ? message->property("messageType").toInt() : 1) {
    case 0: // positive
        tint = QColor(39, 174, 96);
        break;
    case 2: // warning
        tint = neutralText(QApplication::palette());
        break;
    case 3: // error
        tint = negativeText(QApplication::palette());
        break;
    default: // information
        tint = auroraAccent(QApplication::palette(), 1.0);
        break;
    }
    tint.setAlphaF(isDark(QApplication::palette()) ? 0.30 : 0.24);
    return tint;
}

bool Helper::glassLayers(const QPainter *painter, QColor *base, QList<QColor> *panels, const QWidget **widgetOut, const QWidget **windowOut, const QRectF &cleared) const
{
    if (!painter || !painter->device() || painter->device()->devType() != QInternal::Widget) {
        return false;
    }
    const QWidget *widget = static_cast<const QWidget *>(painter->device());
    const QWidget *window = widget->window();
    if (!window || !window->property("_breeze_ng_glass").toBool() || widget->autoFillBackground()) {
        return false;
    }
    *base = alphaColor(window->palette().color(QPalette::Window), windowSheetAlpha());
    const QPoint centre = (cleared.isValid() ? painter->transform().mapRect(cleared) : QRectF(widget->rect())).center().toPoint();
    // a control inside a tab page or a group box sits on that panel, not on the bare window: what lies under it is the
    // window sheet with the panel's fill over it (clearing to the bare sheet would punch a hole in the panel)
    const QWidget *child = widget;
    for (const QWidget *parent = widget->parentWidget(); parent && parent != window; child = parent, parent = parent->parentWidget()) {
        if (const auto scrollArea = qobject_cast<const QAbstractScrollArea *>(parent)) {
            // a view the style made see-through (its viewport no longer fills itself): what lies under its entries is
            // the window's glass, with the view's veil when it has one. Not cleared there, the translucent selection
            // that slides from entry to entry piled up at every frame into a solid block over the text.
            if (scrollArea->viewport() && scrollArea->viewport()->property("_breeze_ng_unfilled").toBool() && !scrollArea->autoFillBackground()) {
                if (scrollArea->property("_breeze_ng_veil").toBool()) {
                    // (the frame of a list, a tree or a table is the page card, Style::drawFramePrimitive; one that fills
                    // its window has no frame and stands on the glass)
                    const auto view = qobject_cast<const QAbstractItemView *>(scrollArea);
                    if (_aurora && view && !view->property(PropertyNames::sidePanelView).toBool() && !view->property(PropertyNames::bordersSides).isValid()) {
                        if (view->frameWidth() <= 0) {
                            continue;
                        }
                        panels->prepend(auroraPageCardColorAt(scrollArea->palette(), widget->mapTo(scrollArea, centre).y() / qreal(qMax(1, scrollArea->height()))));
                    } else {
                        panels->prepend(auroraVeilColor(scrollArea->palette(), false));
                    }
                }
                continue;
            }
            // (one that never filled itself and has no frame: the scroll area System Settings lays every page of widgets
            // in. Taken for opaque, nothing under the page's card was cleared, and its veil piled up at every repaint:
            // the list of Advanced connections was nearly black, "sempre la lista delle reti che è nera", 2026-12-23)
            if (qobject_cast<const QScrollArea *>(scrollArea) && scrollArea->viewport() && !scrollArea->viewport()->autoFillBackground() && !scrollArea->autoFillBackground()
                && scrollArea->frameShape() == QFrame::NoFrame && scrollArea->styleSheet().isEmpty() && scrollArea->viewport()->styleSheet().isEmpty()
                && !scrollArea->property("_breeze_ng_veil").toBool()) {
                continue;
            }
            return false; // an opaque surface of its own
        }
        if (parent->autoFillBackground()) {
            return false; // an opaque surface of its own
        }
        if (parent->inherits("KMessageWidget")) {
            // a button of an inline message stands on the message's band: Aurora tints it (see Style::eventFilter), the
            // other looks let the message paint itself. Cleared to the bare window, the corners around the rounded
            // button showed the glass through the band: a dark outline
            if (!_aurora) {
                return false;
            }
            panels->prepend(messageTint(parent));
            continue;
        }
        if (parent->inherits("KUrlNavigator")) {
            // the location bar paints a field under its buttons (PE_FrameLineEdit): a button of the path stands on it.
            // Cleared to the bare window, the corners around its hover showed the glass through the field: dark corners
            // (Aurora: the path's own ground, the pill of renderAuroraPillField at rest. The colours it had before the
            // fields became pills, the dark slot and a whiter sheet, made a square patch round the hover's pill: a
            // button with a dark edge on a dark scheme, 2026-12-18)
            const QPalette &own = parent->palette();
            panels->prepend(!_aurora ? inputBackground(own) : isDark(own) ? alphaColor(ink(own), 0.09) : auroraControlFrost(own, NgControlFrost));
            continue;
        }
        if (_aurora && parent->inherits("QDockWidget") && !static_cast<const QDockWidget *>(parent)->isFloating()) {
            // the card a docked panel lays under its content (Style::eventFilterDockWidget)
            const qreal y = widget->mapTo(parent, QPoint(0, widget->height() / 2)).y();
            const qreal t = parent->height() > 0 ? y / qreal(parent->height()) : 0.5;
            panels->prepend(auroraCardColorAt(parent->palette(), t));
            // (in relief, the card's lighter sheet over it: a control repainting its own place laid the flat card there,
            // a patch without the relief, CodeRabbit on PR #30)
            if (const int look = panelLook()) {
                const bool dark = isDark(parent->palette());
                QColor relief;
                if (look == 2 && t > 0.35) {
                    const QPalette app = QApplication::palette();
                    QColor second = auroraSecondOf(auroraAccent(app, 1.0), app);
                    const qreal k = (t - 0.35) / 0.65;
                    const qreal from = dark ? 0.05 : 0.42, to = dark ? 0.16 : 0.13;
                    relief = KColorUtils::mix(QColor(Qt::white), second, k);
                    relief.setAlphaF(from + (to - from) * k);
                } else if (look == 2) {
                    relief = QColor::fromRgbF(1, 1, 1, dark ? 0.065 - 0.015 * t / 0.35 : 0.50 - 0.08 * t / 0.35);
                } else {
                    relief = QColor::fromRgbF(1, 1, 1, dark ? 0.065 - 0.03 * t : 0.50 - 0.20 * t);
                }
                panels->insert(1, relief);
            }
            continue;
        }
        if (_aurora && parent->property("_breeze_ng_form_host").toBool()) {
            // a page of widgets with its forms on cards (Style::ngFormCards): the card the control stands on, if any
            const QPoint at = widget->mapTo(parent, centre);
            const auto cards = parent->property("_breeze_ng_form_cards").value<QList<QRect>>();
            for (const QRect &card : cards) {
                if (card.contains(at)) {
                    panels->prepend(auroraPageCardColorAt(parent->palette(), (at.y() - card.top()) / qreal(card.height())));
                    break;
                }
            }
        }
        if (parent->inherits("QTabWidget") && child->inherits("QTabBar")) {
            continue; // the tab bar is beside the panel of its tab widget, not on it
        }
        if (const auto tabWidget = qobject_cast<const QTabWidget *>(parent)) {
            // only where the tab widget paints its panel: not in document mode (Qt then draws no panel; Gwenview's
            // sidebar is one, and its buttons stood on squares of a panel that was not there), nor without its tab bar
            if (!tabWidget->documentMode() && tabWidget->tabBar() && tabWidget->tabBar()->isVisible()) {
                panels->prepend(tabPanelColor(parent->palette()));
            }
        } else if (parent->inherits("QGroupBox")) {
            // (Aurora: the card's veil, as Style::drawFrameGroupBoxPrimitive lays it; a flat group box lays none)
            const auto groupBox = qobject_cast<const QGroupBox *>(parent);
            if (groupBox && groupBox->isFlat()) {
                continue;
            }
            if (_aurora) {
                // (the card's gradient at the height of what is cleared on it)
                const qreal y = widget->mapTo(parent, QPoint(0, widget->height() / 2)).y();
                panels->prepend(auroraCardColorAt(parent->palette(), parent->height() > 0 ? y / qreal(parent->height()) : 0.5));
            } else {
                panels->prepend(frameBackgroundColor(parent->palette()));
            }
        }
    }
    if (widgetOut) {
        *widgetOut = widget;
    }
    if (windowOut) {
        *windowOut = window;
    }
    return true;
}

QColor Helper::glassSheet(const QPainter *painter) const
{
    QColor sheet;
    QList<QColor> panels;
    if (!glassLayers(painter, &sheet, &panels, nullptr, nullptr)) {
        return QColor();
    }
    auto over = [](const QColor &top, const QColor &bottom) {
        const qreal ta = top.alphaF(), ba = bottom.alphaF();
        const qreal a = ta + ba * (1.0 - ta);
        if (a <= 0.0) {
            return QColor(0, 0, 0, 0);
        }
        QColor result;
        result.setRgbF((top.redF() * ta + bottom.redF() * ba * (1.0 - ta)) / a,
                       (top.greenF() * ta + bottom.greenF() * ba * (1.0 - ta)) / a,
                       (top.blueF() * ta + bottom.blueF() * ba * (1.0 - ta)) / a,
                       a);
        return result;
    };
    for (const QColor &panel : std::as_const(panels)) {
        sheet = over(panel, sheet);
    }
    return sheet;
}

void Helper::clearUnder(QPainter *painter, const QRectF &rect) const
{
    if (_aurora) {
        // Aurora: under a control lie the window's sheet, the lights and then the panels it sits on: lay them again in
        // that order, or the control would stand on a flat patch without the lights around it
        QColor base;
        QList<QColor> panels;
        const QWidget *widget = nullptr;
        const QWidget *window = nullptr;
        if (!glassLayers(painter, &base, &panels, &widget, &window, rect)) {
            return;
        }
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, false);
        painter->setClipRect(rect, Qt::IntersectClip);
        painter->setCompositionMode(QPainter::CompositionMode_Source);
        painter->fillRect(rect, base);
        painter->setCompositionMode(QPainter::CompositionMode_SourceOver);
        renderAuroraLights(painter, QRectF(widget->mapFrom(window, QPoint(0, 0)), window->size()), window->palette(), windowActive(window), base);
        for (const QColor &panel : std::as_const(panels)) {
            painter->fillRect(rect, panel);
        }
        painter->restore();
        cutCorners(painter, widget);
        return;
    }
    const QColor sheet = glassSheet(painter);
    if (!sheet.isValid()) {
        return;
    }
    painter->save();
    painter->setCompositionMode(QPainter::CompositionMode_Source);
    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->fillRect(rect, sheet);
    painter->restore();
}

void Helper::cutCorners(QPainter *painter, const QWidget *widget) const
{
    const QWidget *window = widget ? widget->window() : nullptr;
    const int radius = window ? window->property("_breeze_ng_radius").toInt() : 0;
    if (radius <= 0) {
        return;
    }
    const QRectF frame(widget->mapFrom(window, QPoint(0, 0)), QSizeF(window->size()));
    QPainterPath outside;
    outside.addRect(frame);
    QPainterPath shape;
    shape.addRoundedRect(frame, radius, radius);
    outside = outside.subtracted(shape);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setCompositionMode(QPainter::CompositionMode_DestinationOut);
    painter->setPen(Qt::NoPen);
    painter->setBrush(Qt::black);
    painter->drawPath(outside);
    // where the corners were cut away, the shade of the window's shadow (KWin lays none under the window's rectangle)
    painter->setCompositionMode(QPainter::CompositionMode_SourceOver);
    paintCornerShade(painter, frame, radius, window->property("_breeze_ng_corner_shade").toList());
    painter->restore();
}

void Helper::paintCornerShade(QPainter *painter, const QRectF &frame, int radius, const QVariantList &shade)
{
    // shade: [colour, alpha at 0.5 px from the window's side, at 1.5 px, ...] (ShadowHelper). Each corner's cut-away
    // part gets the shadow as it would be at that distance from the rounded corner
    if (shade.size() < 3 || radius <= 0) {
        return;
    }
    const QColor colour = shade.constFirst().value<QColor>();
    const int count = shade.size() - 1;
    const qreal reach = radius + count;
    const QPointF centres[4] = {frame.topLeft() + QPointF(radius, radius), frame.topRight() + QPointF(-radius, radius),
                                frame.bottomLeft() + QPointF(radius, -radius), frame.bottomRight() + QPointF(-radius, -radius)};
    const QRectF squares[4] = {QRectF(frame.topLeft(), QSizeF(radius, radius)), QRectF(frame.right() - radius, frame.top(), radius, radius),
                               QRectF(frame.left(), frame.bottom() - radius, radius, radius), QRectF(frame.right() - radius, frame.bottom() - radius, radius, radius)};
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);
    for (int i = 0; i < 4; ++i) {
        QPainterPath wedge;
        wedge.addRect(squares[i]);
        QPainterPath disc;
        disc.addEllipse(centres[i], radius, radius);
        wedge = wedge.subtracted(disc);
        QRadialGradient gradient(centres[i], reach);
        QColor at = colour;
        at.setAlphaF(shade.at(1).toReal());
        gradient.setColorAt(radius / reach, at);
        for (int k = 0; k < count; ++k) {
            at.setAlphaF(shade.at(k + 1).toReal());
            gradient.setColorAt(qMin(1.0, (radius + k + 0.5) / reach), at);
        }
        painter->fillPath(wedge, gradient);
    }
    painter->restore();
}

void Helper::joinedFill(QPainter *painter, const QPainterPath &path, const QColor &sheet, const QPen &pen) const
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    // (the sheet goes over the window's glass, not in its place: the menu shows its sheet over the blurred window,
    // the button its sheet over the window itself. Taking the glass away under the button left it lighter.)
    painter->setPen(pen);
    painter->setBrush(sheet);
    painter->drawPath(path);
    painter->restore();
}

QColor Helper::inputBackground(const QPalette &palette) const
{
    const QColor base = palette.color(QPalette::Base);
    // Aurora: the same veil as the buttons, so that every surface has one intensity; on a light scheme a field is
    // nearly white, without the accent's tinge (tinged and at the buttons' density it read grey, as if disabled)
    if (_aurora) {
        if (isDark(palette)) {
            // (variant B of the 2026-11-24 dark contrast mockup: a field is a dark slot in the glass, set apart from the
            // light keys: where one types, not what one presses). The buttons' veil setting scales it: 7 %, the
            // default, gives the mockup's 97)
            const qreal scale = qBound(0, StyleConfigData::auroraButtonVeil(), 40) / 7.0;
            return QColor(8, 10, 20, qBound(0, qRound(97 * scale), 230));
        }
        // (variant A of 2026-11-24 was white with 2 % of the accent at 97 %; 2026-12-21: the frost of the buttons)
        return auroraControlFrost(palette, NgControlFrost);
    }
    if (isGlass()) {
        // Glass: on a dark scheme the field colour at the glass' strength; on a light one a grey veil of ink, as the
        // cards and the buttons around it (a white field on the frosted window hardly stood out)
        return isDark(palette) ? alphaColor(base, 0.62) : alphaColor(ink(palette), 0.07);
    }
    // on a light window whose scheme gives fields the window's own colour (Breeze NG Grey and Light: the file area
    // and the window are one ground), a field is white, raised from the ground (it could not be seen at all)
    const QColor window = palette.color(QPalette::Window);
    if (qAbs(base.lightnessF() - window.lightnessF()) < 0.045 && window.lightnessF() > 0.5) {
        return window.lightnessF() < 0.95 ? KColorUtils::mix(window, QColor(255, 255, 255), 0.8) : QColor(255, 255, 255);
    }
    // Breeze NG: on a pure-black scheme where fields and window share the same ground, lift the field slightly so
    // it stays visible without rims in Soft
    if (qAbs(base.lightnessF() - window.lightnessF()) < 0.01 && window.lightnessF() < 0.05) {
        return KColorUtils::mix(window, ink(palette), 0.07);
    }
    return base;
}

QColor Helper::frameOutlineColor(const QPalette &palette, bool mouseOver, bool hasFocus, qreal opacity, AnimationMode mode) const
{
    // Breeze NG: Soft has no outline at rest; Glass has a faint edge of the ink colour
    QColor outline = hasRims() ? alphaColor(ink(palette), 0.13) : QColor(0, 0, 0, 0);

    // focus takes precedence over hover
    if (mode == AnimationFocus) {
        const QColor focus(focusColor(palette));
        const QColor hover(hoverColor(palette));

        if (mouseOver) {
            outline = KColorUtils::mix(hover, focus, opacity);
        } else {
            outline = KColorUtils::mix(outline, focus, opacity);
        }

    } else if (hasFocus) {
        outline = focusColor(palette);

    } else if (mode == AnimationHover) {
        const QColor hover(hoverColor(palette));
        outline = KColorUtils::mix(outline, hover, opacity);

    } else if (mouseOver) {
        outline = hoverColor(palette);
    }

    return outline;
}

//____________________________________________________________________
QColor Helper::focusOutlineColor(const QPalette &palette) const
{
    return KColorUtils::mix(focusColor(palette), palette.color(QPalette::WindowText), 0.15);
}

//____________________________________________________________________
QColor Helper::hoverOutlineColor(const QPalette &palette) const
{
    return KColorUtils::mix(hoverColor(palette), palette.color(QPalette::WindowText), 0.15);
}

//____________________________________________________________________
QColor Helper::sidePanelOutlineColor(const QPalette &palette, bool hasFocus, qreal opacity, AnimationMode mode) const
{
    // Breeze NG: side panels have no outline
    Q_UNUSED(hasFocus)
    Q_UNUSED(opacity)
    Q_UNUSED(mode)
    Q_UNUSED(palette)
    return QColor(0, 0, 0, 0);

    QColor outline(palette.color(QPalette::Inactive, QPalette::Highlight));
    const QColor &focus = palette.color(QPalette::Active, QPalette::Highlight);

    if (mode == AnimationFocus) {
        outline = KColorUtils::mix(outline, focus, opacity);

    } else if (hasFocus) {
        outline = focus;
    }

    return outline;
}

//____________________________________________________________________
QColor Helper::frameBackgroundColor(const QPalette &palette, QPalette::ColorGroup group) const
{
    return KColorUtils::mix(palette.color(group, QPalette::Window), palette.color(group, QPalette::Base), Metrics::Blend_Value);
}

//____________________________________________________________________
QColor Helper::arrowColor(const QPalette &palette, QPalette::ColorGroup group, QPalette::ColorRole role) const
{
    switch (role) {
    case QPalette::Text:
        return KColorUtils::mix(palette.color(group, QPalette::Text), palette.color(group, QPalette::Base), arrowShade);
    case QPalette::WindowText:
        return KColorUtils::mix(palette.color(group, QPalette::WindowText), palette.color(group, QPalette::Window), arrowShade);
    case QPalette::ButtonText:
        return KColorUtils::mix(palette.color(group, QPalette::ButtonText), palette.color(group, QPalette::Button), arrowShade);
    default:
        return palette.color(group, role);
    }
}

//____________________________________________________________________
QColor Helper::arrowColor(const QPalette &palette, bool mouseOver, bool hasFocus, qreal opacity, AnimationMode mode) const
{
    QColor outline(arrowColor(palette, QPalette::WindowText));
    if (mode == AnimationHover) {
        const QColor focus(focusColor(palette));
        const QColor hover(hoverColor(palette));
        if (hasFocus) {
            outline = KColorUtils::mix(focus, hover, opacity);
        } else {
            outline = KColorUtils::mix(outline, hover, opacity);
        }

    } else if (mouseOver) {
        outline = hoverColor(palette);

    } else if (mode == AnimationFocus) {
        const QColor focus(focusColor(palette));
        outline = KColorUtils::mix(outline, focus, opacity);

    } else if (hasFocus) {
        outline = focusColor(palette);
    }

    return outline;
}

//____________________________________________________________________
QColor Helper::sliderOutlineColor(const QPalette &palette, bool mouseOver, bool hasFocus, qreal opacity, AnimationMode mode) const
{
    QColor outline(KColorUtils::mix(palette.color(QPalette::Button), palette.color(QPalette::ButtonText), frameIntensityBias()));

    // hover takes precedence over focus
    if (mode == AnimationHover) {
        const QColor hover(hoverColor(palette));
        const QColor focus(focusColor(palette));
        if (hasFocus) {
            outline = KColorUtils::mix(focus, hover, opacity);
        } else {
            outline = KColorUtils::mix(outline, hover, opacity);
        }

    } else if (mouseOver) {
        outline = hoverColor(palette);

    } else if (mode == AnimationFocus) {
        const QColor focus(focusColor(palette));
        outline = KColorUtils::mix(outline, focus, opacity);

    } else if (hasFocus) {
        outline = focusColor(palette);
    }

    return outline;
}

//____________________________________________________________________
QColor Helper::scrollBarHandleColor(const QPalette &palette, bool mouseOver, bool hasFocus, qreal opacity, AnimationMode mode) const
{
    QColor color(alphaColor(palette.color(QPalette::WindowText), 0.5));

    // hover takes precedence over focus
    if (mode == AnimationHover) {
        const QColor hover(hoverColor(palette));
        const QColor focus(focusColor(palette));
        if (hasFocus) {
            color = KColorUtils::mix(focus, hover, opacity);
        } else {
            color = KColorUtils::mix(color, hover, opacity);
        }

    } else if (mouseOver) {
        color = hoverColor(palette);

    } else if (mode == AnimationFocus) {
        const QColor focus(focusColor(palette));
        color = KColorUtils::mix(color, focus, opacity);

    } else if (hasFocus) {
        color = focusColor(palette);
    }

    return color;
}

//______________________________________________________________________________
QColor Helper::checkBoxIndicatorColor(const QPalette &palette, bool mouseOver, bool active, qreal opacity, AnimationMode mode) const
{
    QColor color(KColorUtils::mix(palette.color(QPalette::Window), palette.color(QPalette::WindowText), 0.6));
    if (mode == AnimationHover) {
        const QColor focus(focusColor(palette));
        const QColor hover(hoverColor(palette));
        if (active) {
            color = KColorUtils::mix(focus, hover, opacity);
        } else {
            color = KColorUtils::mix(color, hover, opacity);
        }

    } else if (mouseOver) {
        color = hoverColor(palette);

    } else if (active) {
        color = focusColor(palette);
    }

    return color;
}

//______________________________________________________________________________
QColor Helper::separatorColor(const QPalette &palette) const
{
    // Breeze NG: no separator lines at all; surfaces are told apart by tone
    Q_UNUSED(palette)
    return QColor(0, 0, 0, 0);

    return KColorUtils::mix(palette.color(QPalette::Window), palette.color(QPalette::WindowText), frameIntensityBias());
}

//______________________________________________________________________________
QPalette Helper::disabledPalette(const QPalette &source, qreal ratio) const
{
    QPalette copy(source);

    const QList<QPalette::ColorRole> roles =
        {QPalette::Window, QPalette::Highlight, QPalette::WindowText, QPalette::ButtonText, QPalette::Text, QPalette::Button};
    for (const QPalette::ColorRole &role : roles) {
        copy.setColor(role, KColorUtils::mix(source.color(QPalette::Active, role), source.color(QPalette::Disabled, role), 1.0 - ratio));
    }

    return copy;
}

//____________________________________________________________________
QColor Helper::alphaColor(QColor color, qreal alpha) const
{
    if (alpha >= 0 && alpha < 1.0) {
        color.setAlphaF(alpha * color.alphaF());
    }
    return color;
}

//______________________________________________________________________________
void Helper::renderDebugFrame(QPainter *painter, const QRectF &rect) const
{
    painter->save();
    painter->setRenderHints(QPainter::Antialiasing);
    painter->setBrush(Qt::NoBrush);
    painter->setPen(Qt::red);
    painter->drawRect(strokedRect(rect));
    painter->restore();
}

//______________________________________________________________________________
void Helper::renderFocusRect(QPainter *painter, const QRectF &rect, const QBrush &brush, const QColor &outline, Sides sides) const
{
    painter->save();
    painter->setRenderHints(QPainter::Antialiasing);
    painter->setBrush(brush);

    if (!(outline.isValid() && sides)) {
        painter->setPen(Qt::NoPen);
        painter->drawRect(rect);

    } else {
        // (within the clip that is there already, not in place of it: the sliding selection of a list is drawn by
        // every row, each clipped to its own rectangle; with that clip thrown away every row laid the whole pill,
        // nine see-through layers in a list of nine rows, an opaque patch over the names it crossed, 2026-12-15)
        painter->setClipRect(rect, Qt::IntersectClip);

        QRectF copy(strokedRect(rect));

        const qreal radius(frameRadius(PenWidth::Frame));
        if (!(sides & SideTop)) {
            copy.adjust(0, -radius, 0, 0);
        }
        if (!(sides & SideBottom)) {
            copy.adjust(0, 0, 0, radius);
        }
        if (!(sides & SideLeft)) {
            copy.adjust(-radius, 0, 0, 0);
        }
        if (!(sides & SideRight)) {
            copy.adjust(0, 0, radius, 0);
        }

        painter->setPen(outline);
        // painter->setBrush( Qt::NoBrush );
        painter->drawRoundedRect(copy, radius, radius);
    }

    painter->restore();
}

//______________________________________________________________________________
void Helper::renderFocusLine(QPainter *painter, const QRectF &rect, const QColor &color) const
{
    if (!color.isValid()) {
        return;
    }

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->setBrush(Qt::NoBrush);
    painter->setPen(color);

    painter->translate(0, 2);
    painter->drawLine(rect.bottomLeft(), rect.bottomRight());
    painter->restore();
}

//______________________________________________________________________________
void Helper::renderFrameWithSides(QPainter *painter, const QRectF &rect, const QColor &color, Qt::Edges edges, const QColor &outline) const
{
    painter->save();

    painter->setRenderHint(QPainter::Antialiasing);

    QRectF frameRect(rect);

    // set brush
    painter->setBrush(color);
    painter->setPen(Qt::NoPen);

    // render
    painter->drawRect(frameRect);

    // set brush again
    painter->setBrush(Qt::NoBrush);
    painter->setPen(outline);

    // manually apply the effects of StrokedRect here but only to the edges with a frame
    if (edges & Qt::LeftEdge) {
        frameRect.adjust(0.5, 0.0, 0.0, 0.0);
    }
    if (edges & Qt::RightEdge) {
        frameRect.adjust(0.0, 0, -0.5, 0.0);
    }
    if (edges & Qt::TopEdge) {
        frameRect.adjust(0.0, 0.5, 0.0, 0.0);
    }
    if (edges & Qt::BottomEdge) {
        frameRect.adjust(0.0, 0.0, 0.0, -0.5);
    }

    // draw lines
    if (edges & Qt::LeftEdge) {
        painter->drawLine(QLineF(frameRect.topLeft(), frameRect.bottomLeft()));
    }
    if (edges & Qt::RightEdge) {
        painter->drawLine(QLineF(frameRect.topRight(), frameRect.bottomRight()));
    }
    if (edges & Qt::TopEdge) {
        painter->drawLine(QLineF(frameRect.topLeft(), frameRect.topRight()));
    }
    if (edges & Qt::BottomEdge) {
        painter->drawLine(QLineF(frameRect.bottomLeft(), frameRect.bottomRight()));
    }

    painter->restore();
}

//______________________________________________________________________________
// Breeze NG Aurora, the fields of 2026-12-03 (asked for after a mock-up, "B: pills"). A text field was a dark slot, a
// select a grey slab, a number a slot with two small arrows one over the other: three kinds of thing in one form, none
// of them like the pills of the bars. Now one material for the three: a pill of veil (dark: a breath of white; light:
// frost with a hairline), a ring of the accent when it has the focus.
void Helper::renderAuroraPillField(QPainter *painter, const QRectF &rect, const QPalette &palette, bool enabled, bool hovered, bool focus, const QColor &ring) const
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    const bool dark = isDark(palette);
    const qreal radius = rect.height() / 2.0;
    // (light: frost a little see-through, the glass's colour shows through it, as the mockup's fields: 55 %, 72 % under
    // the pointer; it was 70 % and 88 %, white blocks on the glass)
    // (2026-12-21: as the buttons, the frost of the theme: 10 % of the accent, 62 %, 74 % under the pointer)
    QColor ground = dark ? alphaColor(ink(palette), hovered ? 0.14 : 0.09) : auroraControlFrost(palette, hovered ? NgControlFrost + 0.12 : NgControlFrost);
    if (!enabled) {
        ground.setAlphaF(ground.alphaF() * 0.45);
    }
    painter->setPen(Qt::NoPen);
    painter->setBrush(ground);
    painter->drawRoundedRect(rect, radius, radius);
    painter->setBrush(Qt::NoBrush);
    if (!dark) { // (frost on a light glass has no edge of its own: a hairline says where the field ends, in the accent's ink)
        painter->setPen(QPen(alphaColor(auroraInk(palette), enabled ? 0.16 : 0.08), 1.0));
        painter->drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), radius - 0.5, radius - 0.5);
    }
    if (enabled && (focus || ring.isValid())) {
        painter->setPen(QPen(ring.isValid() ? ring : auroraAccent(palette, 1.0), 2.0));
        painter->drawRoundedRect(rect.adjusted(1.0, 1.0, -1.0, -1.0), radius - 1.0, radius - 1.0);
    }
    painter->restore();
}

QColor Helper::renderAuroraPillButton(QPainter *painter, const QRectF &rect, const QPalette &palette, bool enabled, bool filled) const
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    const bool dark = isDark(palette);
    QColor ground = filled && enabled ? auroraAccent(palette, 1.0) : alphaColor(ink(palette), enabled ? 0.10 : 0.05);
    painter->setPen(Qt::NoPen);
    painter->setBrush(ground);
    painter->drawEllipse(rect);
    painter->restore();
    if (filled && enabled) { // (the accent is a light colour on a dark scheme, a deep one on a light scheme)
        return dark ? QColor(16, 20, 28) : QColor(255, 255, 255);
    }
    return alphaColor(ink(palette), enabled ? 0.85 : 0.35);
}

void Helper::renderFrame(QPainter *painter, const QRectF &rect, const QColor &color, const QColor &outline) const
{
    painter->setRenderHint(QPainter::Antialiasing);

    QRectF frameRect(rect);
    qreal radius(frameRadius(PenWidth::NoPen));

    // set pen
    if (outline.isValid()) {
        painter->setPen(outline);
        frameRect = strokedRect(frameRect);
        radius = frameRadiusForNewPenWidth(radius, PenWidth::Frame);

    } else {
        painter->setPen(Qt::NoPen);
    }

    // set brush
    if (color.isValid()) {
        painter->setBrush(color);
    } else {
        painter->setBrush(Qt::NoBrush);
    }

    // render
    painter->drawRoundedRect(frameRect, radius, radius);
}

//______________________________________________________________________________
void Helper::renderSidePanelFrame(QPainter *painter, const QRectF &rect, const QColor &outline, Side side) const
{
    // check color
    if (!outline.isValid()) {
        return;
    }

    // adjust rect
    QRectF frameRect(strokedRect(rect));

    // setup painter
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(outline);

    // render
    switch (side) {
    default:
    case SideLeft:
        painter->drawLine(frameRect.topRight(), frameRect.bottomRight());
        break;

    case SideTop:
        painter->drawLine(frameRect.topLeft(), frameRect.topRight());
        break;

    case SideRight:
        painter->drawLine(frameRect.topLeft(), frameRect.bottomLeft());
        break;

    case SideBottom:
        painter->drawLine(frameRect.bottomLeft(), frameRect.bottomRight());
        break;

    case AllSides: {
        const qreal radius(frameRadius(PenWidth::Frame));
        painter->drawRoundedRect(frameRect, radius, radius);
        break;
    }
    }
}

//______________________________________________________________________________
void Helper::renderMenuFrame(QPainter *painter, const QRectF &rect, const QColor &color, const QColor &outline, bool roundCorners, Qt::Edges seamlessEdges,
                             bool edgeOnSheet, const QRectF &reliefSpan) const
{
    painter->save();

    // set brush
    if (color.isValid()) {
        painter->setBrush(color);
    } else {
        painter->setBrush(Qt::NoBrush);
    }

    // We simulate being able to independently adjust corner radii by
    // setting a clip region and then extending the rectangle beyond it.
    if (seamlessEdges != Qt::Edges()) {
        painter->setClipRect(rect);
    }

    if (roundCorners) {
        painter->setRenderHint(QPainter::Antialiasing);
        QRectF frameRect(rect);

        qreal radius(Metrics::Menu_Radius); // Breeze NG

        frameRect.adjust( //
            seamlessEdges.testFlag(Qt::LeftEdge) ? -radius : 0,
            seamlessEdges.testFlag(Qt::TopEdge) ? -radius : 0,
            seamlessEdges.testFlag(Qt::RightEdge) ? radius : 0,
            seamlessEdges.testFlag(Qt::BottomEdge) ? radius : 0);

        // set pen
        if (outline.isValid()) {
            if (edgeOnSheet && color.isValid()) {
                // A menu joined to its button (2026-12-03, measured on a screenshot: the button's edge 88, the menu's
                // 67, around bodies of 73 and 75). Both edges are the same faint ink, but the button's lies on the
                // button's sheet, and the menu's, stroked along the outline of the fill, had half a pixel of sheet
                // under it and the shadow behind the menu under the rest: a darker line under a lighter one. The
                // sheet first, out to the edge's outer side, then the edge over it.
                painter->setPen(Qt::NoPen);
                painter->drawRoundedRect(frameRect, radius, radius);
                painter->setBrush(Qt::NoBrush);
                painter->setCompositionMode(QPainter::CompositionMode_SourceOver); // (over the sheet, never in its place)
            }
            painter->setPen(outline);
            frameRect = strokedRect(frameRect);
            radius = frameRadiusForNewPenWidth(radius, PenWidth::Frame);

        } else {
            painter->setPen(Qt::NoPen);
        }

        // render
        painter->drawRoundedRect(frameRect, radius, radius);
        if (edgeOnSheet && color.isValid()) {
            painter->setBrush(color); // (for the grain's test below, which only reads it)
        }
        // Breeze NG Aurora, panels in relief (PanelLook): the menu is of the same family as the sidebars' cards, its
        // sheet lighter at the top, a faint line along its top edge
        if (_aurora && color.isValid()) {
            if (const int look = panelLook()) {
                painter->save();
                QPainterPath shape;
                shape.addRoundedRect(frameRect, radius, radius);
                painter->setClipPath(shape, Qt::IntersectClip);
                painter->setCompositionMode(QPainter::CompositionMode_SourceOver);
                const bool darkMenu = color.lightnessF() < 0.5;
                // (over the whole menu: a corner drawn again on its own, the square one under a joined button, took the
                // whole gradient within its few pixels and came out a darker patch, 2026-12-19)
                const QRectF span = reliefSpan.isValid() ? reliefSpan : frameRect;
                QLinearGradient sheet(span.topLeft(), span.bottomLeft());
                sheet.setColorAt(0.0, darkMenu ? QColor::fromRgbF(1, 1, 1, 0.06) : QColor::fromRgbF(1, 1, 1, 0.45));
                if (look == 2) {
                    const QPalette app = QApplication::palette();
                    QColor second = auroraSecondOf(auroraAccent(app, 1.0), app);
                    second.setAlphaF(darkMenu ? 0.15 : 0.12);
                    sheet.setColorAt(0.4, darkMenu ? QColor::fromRgbF(1, 1, 1, 0.04) : QColor::fromRgbF(1, 1, 1, 0.36));
                    sheet.setColorAt(1.0, second);
                } else {
                    sheet.setColorAt(1.0, darkMenu ? QColor::fromRgbF(1, 1, 1, 0.015) : QColor::fromRgbF(1, 1, 1, 0.20));
                }
                painter->setPen(Qt::NoPen);
                painter->setBrush(sheet);
                painter->drawRect(frameRect.adjusted(-1, -1, 1, 1));
                QLinearGradient top(frameRect.topLeft(), frameRect.topRight());
                const QColor line = darkMenu ? QColor(255, 255, 255, 20) : QColor(255, 255, 255, 190);
                QColor clear = line;
                clear.setAlpha(0);
                top.setColorAt(0.0, clear);
                top.setColorAt(0.2, line);
                top.setColorAt(0.8, line);
                top.setColorAt(1.0, clear);
                painter->setPen(QPen(QBrush(top), 1));
                painter->drawLine(QPointF(frameRect.left() + radius, frameRect.top() + 1.5), QPointF(frameRect.right() - radius, frameRect.top() + 1.5));
                painter->restore();
            }
        }
        // Breeze NG Aurora: the menu has the windows' grain too (the same tile, so that both look of one material)
        if (_aurora && color.isValid()) {
            if (const int grain = qBound(0, StyleConfigData::auroraGrain(), 100); grain > 0) {
                QPainterPath shape;
                shape.addRoundedRect(frameRect, radius, radius);
                painter->setClipPath(shape, Qt::IntersectClip);
                // over the sheet, never in its place: a see-through menu is painted in Source mode, and the grain
                // (nearly clear) replaced the sheet: the menu lost its glass and its opacity setting
                painter->setCompositionMode(QPainter::CompositionMode_SourceOver);
                // (tiled from the widget's origin: a corner drawn again on its own keeps the same grain)
                painter->drawTiledPixmap(frameRect, ngGrainTile(ngMenuGrain(grain)), frameRect.topLeft());
            }
        }

    } else {
        painter->setRenderHint(QPainter::Antialiasing, false);
        QRectF frameRect(rect);

        frameRect.adjust( //
            seamlessEdges.testFlag(Qt::LeftEdge) ? 1 : 0,
            seamlessEdges.testFlag(Qt::TopEdge) ? 1 : 0,
            seamlessEdges.testFlag(Qt::RightEdge) ? -1 : 0,
            seamlessEdges.testFlag(Qt::BottomEdge) ? -1 : 0);

        if (outline.isValid()) {
            painter->setPen(outline);
            frameRect.adjust(0, 0, -1, -1);

        } else {
            painter->setPen(Qt::NoPen);
        }

        painter->drawRect(frameRect);
    }

    painter->restore();
}

QRegion Helper::menuFrameRegion(const QWidget *widget)
{
    if (!widget) {
        return {};
    }

    const bool hasAlpha(hasAlphaChannel(widget));
    const auto seamlessEdges = menuSeamlessEdges(widget);
    const auto roundCorners = hasAlpha;

    if (roundCorners) {
        QRectF frameRect(widget->rect());

        qreal radius(Metrics::Menu_Radius); // Breeze NG

        frameRect.adjust( //
            seamlessEdges.testFlag(Qt::LeftEdge) ? -radius : 0,
            seamlessEdges.testFlag(Qt::TopEdge) ? -radius : 0,
            seamlessEdges.testFlag(Qt::RightEdge) ? radius : 0,
            seamlessEdges.testFlag(Qt::BottomEdge) ? radius : 0);

        // outline is always valid/drawn
        frameRect = strokedRect(frameRect);
        radius = frameRadiusForNewPenWidth(radius, PenWidth::Frame);

        QPainterPath path;
        path.addRoundedRect(frameRect, radius, radius);
        QRegion region = QRegion(path.toFillPolygon().toPolygon());
        // Breeze NG: a corner under the button the menu is joined to is square (Style::ngRenderPopupPanel): it is
        // part of the sheet, and blurred with it (left out, that corner showed the window sharp: a patch of another tone)
        const QRect joinSpan = widget->property("_breeze_ng_join_span").toRect();
        if (joinSpan.isValid()) {
            const QRect rect = widget->rect();
            const int corner = Metrics::Menu_Radius + 2;
            const int cornerTop = joinSpan.y() <= 0 ? rect.top() : rect.bottom() - corner;
            if (joinSpan.left() <= rect.left() + corner) {
                region += QRect(rect.left(), cornerTop, corner, corner + 1);
            }
            if (joinSpan.right() >= rect.right() - corner) {
                region += QRect(rect.right() - corner, cornerTop, corner + 1, corner + 1);
            }
        }
        return region.intersected(widget->rect());
    }

    return QRegion(widget->rect());
}

//______________________________________________________________________________
void Helper::renderButtonFrame(QPainter *painter,
                               const QRectF &rect,
                               const QPalette &palette,
                               const QHash<QByteArray, bool> &stateProperties,
                               qreal bgAnimation,
                               qreal penAnimation) const
{
    bool enabled = stateProperties.value("enabled", true);
    bool visualFocus = stateProperties.value("visualFocus");
    bool hovered = stateProperties.value("hovered");
    bool down = stateProperties.value("down");
    bool checked = stateProperties.value("checked");
    bool flat = stateProperties.value("flat");
    bool defaultButton = stateProperties.value("defaultButton");
    bool hasNeutralHighlight = stateProperties.value("hasNeutralHighlight");
    bool isActiveWindow = stateProperties.value("isActiveWindow");
    const bool roundButton = stateProperties.value("roundButton");

    // don't render background if flat and not hovered, down, checked, or given visual focus
    if (flat && !(hovered || down || checked || visualFocus) && bgAnimation == AnimationData::OpacityInvalid && penAnimation == AnimationData::OpacityInvalid) {
        clearUnder(painter, rect); // Breeze NG Glass: wipe the veil of the last hover
        return;
    }

    renderNgButtonFrame(painter, rect, palette, stateProperties, bgAnimation, penAnimation); // Breeze NG
    if (true) {
        return;
    }

    QRectF shadowedRect = this->shadowedRect(rect);
    QRectF frameRect = strokedRect(shadowedRect);
    // setting color group to work around KColorScheme feature
    const QColor &highlightColor = palette.color(!enabled ? QPalette::Disabled : QPalette::Active, QPalette::Highlight);
    QBrush bgBrush;
    QBrush penBrush;

    // Colors
    if (flat) {
        if (down && enabled) {
            bgBrush = alphaColor(highlightColor, highlightBackgroundAlpha);
        } else if (checked) {
            bgBrush = hasNeutralHighlight ? alphaColor(neutralText(palette), highlightBackgroundAlpha) : alphaColor(palette.buttonText().color(), 0.125);
            penBrush =
                hasNeutralHighlight ? neutralText(palette) : KColorUtils::mix(palette.button().color(), palette.buttonText().color(), frameIntensityBias());
        } else if (isActiveWindow && defaultButton) {
            bgBrush = alphaColor(highlightColor, 0.125);
            penBrush = KColorUtils::mix(highlightColor, KColorUtils::mix(palette.button().color(), palette.buttonText().color(), frameIntensityBias()), 0.5);
        } else {
            bgBrush = alphaColor(highlightColor, 0);
            penBrush = hasNeutralHighlight ? neutralText(palette) : bgBrush;
        }
    } else {
        if (down && enabled) {
            bgBrush = KColorUtils::mix(palette.button().color(), highlightColor, Metrics::Blend_Value);
        } else if (checked) {
            bgBrush = hasNeutralHighlight ? KColorUtils::mix(palette.button().color(), neutralText(palette), Metrics::Blend_Value)
                                          : KColorUtils::mix(palette.button().color(), palette.buttonText().color(), 0.125);
            penBrush =
                hasNeutralHighlight ? neutralText(palette) : KColorUtils::mix(palette.button().color(), palette.buttonText().color(), frameIntensityBias());
        } else if (isActiveWindow && defaultButton) {
            bgBrush = KColorUtils::mix(palette.button().color(), highlightColor, 0.2);
            penBrush = KColorUtils::mix(highlightColor, KColorUtils::mix(palette.button().color(), palette.buttonText().color(), frameIntensityBias()), 0.5);
        } else {
            bgBrush = palette.button().color();
            penBrush =
                hasNeutralHighlight ? neutralText(palette) : KColorUtils::mix(palette.button().color(), palette.buttonText().color(), frameIntensityBias());
        }
    }

    if ((hovered || visualFocus || down) && enabled) {
        penBrush = highlightColor;
    }

    // Animations
    if (bgAnimation != AnimationData::OpacityInvalid && enabled) {
        QColor color1 = bgBrush.color();
        QColor color2 =
            flat ? alphaColor(highlightColor, highlightBackgroundAlpha) : KColorUtils::mix(palette.button().color(), highlightColor, Metrics::Blend_Value);
        bgBrush = KColorUtils::mix(color1, color2, bgAnimation);
    }
    if (penAnimation != AnimationData::OpacityInvalid && enabled) {
        QColor color1 = penBrush.color();
        QColor color2 = highlightColor;
        penBrush = KColorUtils::mix(color1, color2, penAnimation);
    }

    const qreal roundRadius = std::max(rect.width(), rect.height()) / 2;
    // Shadow
    if (isActiveWindow && !(flat || down || checked) && enabled) {
        const qreal shadowRadius = roundButton ? roundRadius : Metrics::Frame_FrameRadius - PenWidth::Shadow / 2;
        renderRoundedRectShadow(painter, shadowedRect, shadowColor(palette), shadowRadius);
    }

    // Render button
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setBrush(bgBrush);
    painter->setPen(QPen(penBrush, PenWidth::Frame));
    const qreal radius = roundButton ? roundRadius : frameRadius(PenWidth::Frame);
    painter->drawRoundedRect(frameRect, radius, radius);
}

//______________________________________________________________________________
void Helper::renderNgButtonFrame(QPainter *painter,
                                 const QRectF &rect,
                                 const QPalette &palette,
                                 const QHash<QByteArray, bool> &stateProperties,
                                 qreal bgAnimation,
                                 qreal penAnimation) const
{
    // a menu closing: KWin fades it out (OutQuart), the button lets go of it at the same pace. The button as it is
    // without the menu, then its joined shape over it at the menu's opacity (Style::eventFilterNgMenu sets it)
    if (!_ngInJoinFade && painter->device() && painter->device()->devType() == QInternal::Widget) {
        const QWidget *device = static_cast<const QWidget *>(painter->device());
        const QVariant fade = device->property("_breeze_ng_joined_fade");
        if (fade.isValid() && device->property("_breeze_ng_joined").isValid()) {
            _ngInJoinFade = true;
            _ngIgnoreJoined = true;
            renderNgButtonFrame(painter, rect, palette, stateProperties, bgAnimation, penAnimation);
            _ngIgnoreJoined = false;
            painter->save();
            painter->setOpacity(painter->opacity() * qBound(0.0, fade.toReal(), 1.0));
            renderNgButtonFrame(painter, rect, palette, stateProperties, bgAnimation, penAnimation);
            painter->restore();
            _ngInJoinFade = false;
            return;
        }
    }

    const bool enabled = stateProperties.value("enabled", true);
    const bool visualFocus = stateProperties.value("visualFocus");
    const bool hovered = stateProperties.value("hovered") && enabled;
    const bool down = stateProperties.value("down") && enabled;
    const bool checked = stateProperties.value("checked");
    const bool flat = stateProperties.value("flat");
    const bool defaultButton = stateProperties.value("defaultButton") && stateProperties.value("isActiveWindow");
    const bool hasNeutralHighlight = stateProperties.value("hasNeutralHighlight");
    const bool roundButton = stateProperties.value("roundButton");
    const bool glass = isGlass();
    const bool dark = isDark(palette);
    const QColor inkColor = ink(palette);
    const QColor highlight = palette.color(enabled ? QPalette::Active : QPalette::Disabled, QPalette::Highlight);

    // how much ink the sheet holds
    qreal fill = flat ? 0.0 : _aurora ? auroraVeil(palette, true) : (glass ? (dark ? 0.09 : 0.06) : (dark ? 0.08 : 0.07));
    if (checked) {
        fill = glass ? 0.18 : 0.16;
    }
    // hover and press fade in and out with the animation engine
    if (penAnimation != AnimationData::OpacityInvalid) {
        fill += 0.06 * penAnimation;
    } else if (hovered) {
        fill += 0.06;
    }
    if (bgAnimation != AnimationData::OpacityInvalid) {
        fill += 0.08 * bgAnimation;
    } else if (down) {
        fill += 0.08;
    }
    QColor bg = _aurora ? auroraSheet(palette, fill) : alphaColor(inkColor, qMin(fill, 0.4));
    if (_aurora && checked) {
        // Aurora: what is on wears the accent
        bg = auroraSelection(palette, fill - 0.18);
    }
    // Aurora, the controls of 2026-11-24: a button is a raised key, a little more opaque than the glass, with a hairline,
    // a light along its top and a soft shadow below (see the end of this function); the primary action is the full
    // accent with a white label (Style::drawPushButtonLabelControl)
    const bool key = _aurora && !flat && !checked && !hasNeutralHighlight;
    if (_aurora && defaultButton && !checked && !enabled) {
        // the primary action that cannot be used yet (a file dialog's Open with nothing chosen): a key with a tinge of
        // the accent, its label in the accent (Style::drawPushButtonLabelControl). The full accent at half its strength
        // had a grey label on a middling blue: it was hardly read (2026-12-16)
        const QColor accent = auroraAccent(palette, 1.0);
        bg = dark ? alphaColor(QColor::fromHslF(accent.hslHueF(), accent.hslSaturationF(), 0.60), 0.45) : KColorUtils::mix(QColor(255, 255, 255), accent, 0.24);
    } else if (_aurora && defaultButton && !checked) {
        QColor accent = auroraAccent(palette, 1.0);
        if (dark) {
            // (the dark scheme's accent is a light one, made for lights and text: under a white label, the deeper one)
            accent = QColor::fromHslF(accent.hslHueF(), accent.hslSaturationF(), 0.60);
        }
        const qreal lift = (penAnimation != AnimationData::OpacityInvalid ? penAnimation : hovered ? 1.0 : 0.0);
        const qreal press = (bgAnimation != AnimationData::OpacityInvalid ? bgAnimation : down ? 1.0 : 0.0);
        accent = QColor::fromHslF(accent.hslHueF(), accent.hslSaturationF(), qBound(0.0, accent.lightnessF() + 0.04 * lift - 0.06 * press, 1.0));
        bg = accent;
    } else if (key) {
        const qreal lift = (penAnimation != AnimationData::OpacityInvalid ? penAnimation : hovered ? 1.0 : 0.0);
        const qreal press = (bgAnimation != AnimationData::OpacityInvalid ? bgAnimation : down ? 1.0 : 0.0);
        if (dark) {
            // (variant B of the 2026-11-24 dark contrast mockup: a clearly lighter key on the dark glass)
            // (scaled by the buttons' veil setting: 0.22 at its default of 7 %)
            // (2026-12-03, the pills: 0.13, a veil a little denser than a field's 0.09, and no edge; it was a key at
            // 0.22 with a bright edge, a light along its top and a shadow under it)
            const qreal rest = 0.13 * qBound(0, StyleConfigData::auroraButtonVeil(), 40) / 7.0;
            bg = QColor::fromRgbF(1, 1, 1, qMin(0.9, rest + 0.05 * lift + 0.08 * press));
        } else {
            // (light scheme, variant A of 2026-11-24: nearly white with 4 % of the accent)
            const QColor accent = auroraFill(palette);
            // (2026-12-21: 10 % of the accent and see-through, 62 %: nearly white at 94 % the keys stood out of the
            // glass as white blocks; "i pulsanti non li fare così bianchi... in linea con il tema", "un livello leggero
            // di trasparenza")
            const qreal t = 0.10 + 0.03 * press;
            // (hover does not change the sheet: the light under the pointer says it. A sheet that whitened with the hover
            // and faded back after the light had gone flashed white for an instant on the way in and out)
            Q_UNUSED(lift)
            bg = QColor::fromRgbF(1.0 - t + t * accent.redF(), 1.0 - t + t * accent.greenF(), 1.0 - t + t * accent.blueF(),
                                  qBound(0.0, NgControlFrost + 0.08 * press, 1.0));
        }
    } else if (defaultButton && !checked) {
        // the primary action: tinted with the highlight, still readable with the normal button text
        bg = glass ? KColorUtils::mix(alphaColor(inkColor, 0.16), highlight, 0.25) : (hovered ? highlight.lighter(112) : highlight);
    } else if (hasNeutralHighlight) {
        bg = alphaColor(neutralText(palette), 0.25);
    }
    // Aurora: a button whose action destroys (a property the program sets, _breeze_ng_destructive: Dolphin NG's "Delete
    // for good"): full red with a white label, as the primary action is the full accent. ("bisognerebbe fare il tasto
    // rosso, non il testo", 2026-12-20: the red label on a pill that took a reddish tinge read badly)
    const QWidget *ownWidget = (painter->device() && painter->device()->devType() == QInternal::Widget) ? static_cast<const QWidget *>(painter->device()) : nullptr;
    const bool destructive = _aurora && enabled && !checked && !flat && ownWidget && ownWidget->property("_breeze_ng_destructive").toBool();
    if (destructive) {
        const QColor red = negativeText(palette);
        const qreal lift = (penAnimation != AnimationData::OpacityInvalid ? penAnimation : hovered ? 1.0 : 0.0);
        const qreal press = (bgAnimation != AnimationData::OpacityInvalid ? bgAnimation : down ? 1.0 : 0.0);
        const qreal hue = red.hslHueF() < 0 ? 0.99 : red.hslHueF();
        bg = QColor::fromHslF(hue, qBound(0.55, red.hslSaturationF(), 0.80), qBound(0.0, (dark ? 0.50 : 0.47) + 0.04 * lift - 0.06 * press, 1.0));
    }

    QColor edge(0, 0, 0, 0);
    const bool rims = hasRims(); // Aurora: the fills of Glass, without its rims
    if (rims && (!flat || checked || hovered || down)) {
        edge = alphaColor(inkColor, checked ? 0.26 : (hovered ? 0.22 : 0.14));
    }
    if (key && !defaultButton) {
        edge = dark ? QColor(0, 0, 0, 0) : alphaColor(inkColor, 0.12); // (dark: none, the veil is the pill; light: a hairline round the frost)
    }
    if (key && !enabled && !defaultButton) {
        // a key that cannot be pressed: faded as a whole, as in the mockup (only its label was)
        bg = alphaColor(bg, 0.42);
        edge = alphaColor(edge, 0.42);
    }
    if (visualFocus) {
        // the glow below says it
    } else if (penAnimation != AnimationData::OpacityInvalid && rims) {
        edge = KColorUtils::mix(edge, alphaColor(inkColor, 0.22), penAnimation);
    }

    if (!(_ngInJoinFade && !_ngIgnoreJoined)) { // (not over the first of the two paints of a fading join)
        clearUnder(painter, rect); // Breeze NG Glass: a clean sheet first (even when nothing follows: the old veil goes)
    }
    if (bg.alpha() == 0 && edge.alpha() == 0) {
        if (visualFocus) {
            renderNgGlow(painter, rect, focusColor(palette), 1.0, roundButton ? std::max(rect.width(), rect.height()) / 2 : _aurora ? qMin(rect.height() / 2.0, 17.0) : frameRadius(PenWidth::Frame));
        }
        return;
    }

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    // Aurora, the buttons of 2026-12-03 (asked for after a mock-up, "A: pills"): the fields' own shape and material, see
    // renderAuroraPillField. A pill up to the height of an ordinary button; a taller one (an icon over its label, a
    // large tile) keeps that radius and does not turn into an oval
    const qreal radius = roundButton ? std::max(rect.width(), rect.height()) / 2 : _aurora ? qMin(rect.height() / 2.0, 17.0) : frameRadius(PenWidth::Frame);
    QRectF frameRect = strokedRect(rect);
    QPainterPath path;
    // joined to an open menu (see Style::eventFilterNgMenu): one shape with it
    QString joined;
    QColor joinedBg;
    QColor joinedEdge;
    QRectF widgetRect;
    QPainterPath joinOutline; // while the join opens or closes: the outline without the joined side
    if (painter->device() && painter->device()->devType() == QInternal::Widget) {
        const QWidget *device = static_cast<const QWidget *>(painter->device());
        joined = _ngIgnoreJoined ? QString() : device->property("_breeze_ng_joined").toString();
        joinedBg = device->property("_breeze_ng_joined_bg").value<QColor>();
        joinedEdge = device->property("_breeze_ng_joined_edge").value<QColor>();
        widgetRect = device->rect();
    }
    if (joined == QLatin1String("bottom") || joined == QLatin1String("top")) {
        // the menu's own sheet and outline. The shape covers the whole widget, whatever sub-rect the style was
        // handed, because the menu sits against the widget's edge; it runs past the joined side, which the widget clips.
        frameRect = strokedRect(widgetRect.isValid() ? widgetRect : QRectF(rect));
        // the corners on the joined side round off as the menu comes and goes (0: square, joined; 1: round), as the
        // buttons of Dolphin NG's bar do (Style::eventFilterNgMenu animates it)
        qreal corner = 0.0;
        if (painter->device() && painter->device()->devType() == QInternal::Widget) {
            corner = qBound(0.0, static_cast<const QWidget *>(painter->device())->property("_breeze_ng_join_corner").toReal(), 1.0);
        }
        if (corner > 0.0) {
            const qreal near = radius * corner; // the radius of the joined side's corners
            const bool bottom = joined == QLatin1String("bottom");
            const QRectF r = frameRect;
            const qreal tl = bottom ? radius : near, tr = tl, bl = bottom ? near : radius, br = bl;
            path.moveTo(r.left() + tl, r.top());
            path.lineTo(r.right() - tr, r.top());
            path.arcTo(QRectF(r.right() - 2 * tr, r.top(), 2 * tr, 2 * tr), 90, -90);
            path.lineTo(r.right(), r.bottom() - br);
            path.arcTo(QRectF(r.right() - 2 * br, r.bottom() - 2 * br, 2 * br, 2 * br), 0, -90);
            path.lineTo(r.left() + bl, r.bottom());
            path.arcTo(QRectF(r.left(), r.bottom() - 2 * bl, 2 * bl, 2 * bl), 270, -90);
            path.lineTo(r.left(), r.top() + tl);
            path.arcTo(QRectF(r.left(), r.top(), 2 * tl, 2 * tl), 180, -90);
            path.closeSubpath();
            // (the edge stops at the corners of the joined side: drawn across it, the button stood on a dark line of
            // its own while the menu was still fading in under it)
            if (bottom) {
                joinOutline.moveTo(r.left() + bl, r.bottom());
                joinOutline.arcTo(QRectF(r.left(), r.bottom() - 2 * bl, 2 * bl, 2 * bl), 270, -90);
                joinOutline.lineTo(r.left(), r.top() + tl);
                joinOutline.arcTo(QRectF(r.left(), r.top(), 2 * tl, 2 * tl), 180, -90);
                joinOutline.lineTo(r.right() - tr, r.top());
                joinOutline.arcTo(QRectF(r.right() - 2 * tr, r.top(), 2 * tr, 2 * tr), 90, -90);
                joinOutline.lineTo(r.right(), r.bottom() - br);
                joinOutline.arcTo(QRectF(r.right() - 2 * br, r.bottom() - 2 * br, 2 * br, 2 * br), 0, -90);
            } else {
                joinOutline.moveTo(r.right() - tr, r.top());
                joinOutline.arcTo(QRectF(r.right() - 2 * tr, r.top(), 2 * tr, 2 * tr), 90, -90);
                joinOutline.lineTo(r.right(), r.bottom() - br);
                joinOutline.arcTo(QRectF(r.right() - 2 * br, r.bottom() - 2 * br, 2 * br, 2 * br), 0, -90);
                joinOutline.lineTo(r.left() + bl, r.bottom());
                joinOutline.arcTo(QRectF(r.left(), r.bottom() - 2 * bl, 2 * bl, 2 * bl), 270, -90);
                joinOutline.lineTo(r.left(), r.top() + tl);
                joinOutline.arcTo(QRectF(r.left(), r.top(), 2 * tl, 2 * tl), 180, -90);
            }
        } else if (joined == QLatin1String("bottom")) {
            frameRect.adjust(0, 0, 0, radius + 3);
            path = roundedPath(frameRect, CornersTop, radius);
        } else {
            frameRect.adjust(0, -radius - 3, 0, 0);
            path = roundedPath(frameRect, CornersBottom, radius);
        }
        bg = joinedBg.isValid() ? joinedBg : frameBackgroundColor(palette);
        if (!_aurora) {
            bg.setAlpha(255);
        }
        // the outline is the menu's translucent one, composited over the fill (never Source: it would turn black)
        edge = joinedEdge.isValid() ? KColorUtils::overlayColors(bg, joinedEdge) : QColor(0, 0, 0, 0);
    } else {
        path.addRoundedRect(frameRect, radius, radius);
    }
    // (2026-12-03: a pill is flat, a veil on the glass: the shadow under the key and the light along its top are gone
    // with the key. Kept behind this switch, should the raised look come back as an option)
    const bool raised = false;
    if (raised && (key || (_aurora && defaultButton && !checked)) && joined.isEmpty() && !down && enabled) {
        // the soft shadow under a key: its own shape a pixel lower, faint, under the fill
        painter->save();
        painter->setPen(Qt::NoPen);
        painter->setBrush(dark ? QColor(0, 0, 0, 45) : alphaColor(inkColor, defaultButton ? 0.16 : 0.08));
        // (only the sliver that shows below the key: the key's sheet is see-through, and a whole shadow under it
        // darkened all of it but its top row, a key pressed in instead of raised)
        painter->drawPath(path.translated(0, 1).subtracted(path));
        painter->restore();
    }
    if (rims && !flat) {
        // a sheet of glass: lighter towards the top
        QLinearGradient sheet(frameRect.topLeft(), frameRect.bottomLeft());
        sheet.setColorAt(0.0, alphaColor(inkColor, qMin(bg.alphaF() + 0.06, 0.5)));
        sheet.setColorAt(1.0, bg);
        painter->setBrush(sheet);
    } else {
        painter->setBrush(bg);
        if (_aurora && joined.isEmpty() && !destructive && ((defaultButton && !checked && enabled) || checked)) {
            // (Aurora: the primary action, and a button that is on, in the gradient of the two colours, 2026-12-18)
            painter->setBrush(auroraFillBrush(bg, frameRect.topLeft(), frameRect.topRight(), palette));
        }
    }
    painter->setPen(edge.alpha() > 0 ? QPen(edge, PenWidth::Frame) : QPen(Qt::NoPen));
    // (while the join fades, over the button as it is without it: a plain paint at the fade's opacity. The menu's own
    // fill starts from nothing, a hole down to the wallpaper under a partial opacity)
    const QPen joinPen = painter->pen();
    if (!joinOutline.isEmpty()) {
        painter->setPen(Qt::NoPen); // (the fill alone; its edge after it, without the joined side)
    }
    if (_aurora && !_ngInJoinFade && (joined == QLatin1String("bottom") || joined == QLatin1String("top"))) {
        joinedFill(painter, path, bg, painter->pen()); // the menu's see-through sheet, from nothing
    } else {
        painter->drawPath(path);
    }
    if (!joinOutline.isEmpty()) {
        painter->setPen(joinPen);
        if (joinPen.style() != Qt::NoPen) {
            painter->strokePath(joinOutline, joinPen);
        }
    }
    if (joined == QLatin1String("bottom") || joined == QLatin1String("top")) {
        joinedGrain(painter, path); // (the menu has the grain: without it the button was a smooth patch on a grained shape)
    }
    // (not on a dark scheme: there the light edge already draws the top, and a second line under it made the top
    // edge look twice as thick as the others)
    if (raised && (key || (_aurora && defaultButton && !checked)) && joined.isEmpty() && !down && enabled && !dark) {
        // the light along the top of a key, inside its edge
        painter->save();
        painter->setClipPath(path);
        painter->setPen(QPen(defaultButton ? QColor(255, 255, 255, 56) : (dark ? QColor(255, 255, 255, 50) : QColor(255, 255, 255, 230)), 1));
        painter->drawLine(QPointF(frameRect.left() + radius * 0.6, frameRect.top() + 1.0), QPointF(frameRect.right() - radius * 0.6, frameRect.top() + 1.0));
        painter->restore();
    }
    if (rims && !flat && !down) {
        // the bright hairline on the top edge, as on the panels
        painter->setClipPath(path);
        painter->setPen(QPen(alphaColor(inkColor, dark ? 0.16 : 0.5), 1));
        painter->drawLine(QPointF(frameRect.left() + radius, frameRect.top() + 1.0), QPointF(frameRect.right() - radius, frameRect.top() + 1.0));
    }
    // Aurora: a light that follows the pointer inside the button (the style repaints the button as the pointer moves),
    // its size in proportion to the button, faded in and out with the hover (it came and went at once, a jolt)
    const qreal glow = penAnimation != AnimationData::OpacityInvalid ? penAnimation : (hovered ? 1.0 : 0.0);
    if (_aurora && glow > 0.0 && !down && painter->device() && painter->device()->devType() == QInternal::Widget) {
        const QWidget *device = static_cast<const QWidget *>(painter->device());
        const QPointF pointer = device->mapFromGlobal(QCursor::pos());
        if (rect.adjusted(-30, -30, 30, 30).contains(pointer)) {
            painter->setClipPath(path);
            painter->setPen(Qt::NoPen);
            const qreal reach = qBound<qreal>(18.0, qMax(rect.height() * 1.1, rect.width() * 0.45), 160.0);
            QRadialGradient spot(pointer, reach);
            spot.setColorAt(0.0, alphaColor(inkColor, (dark ? 0.20 : 0.12) * glow));
            spot.setColorAt(0.55, alphaColor(inkColor, (dark ? 0.06 : 0.035) * glow));
            spot.setColorAt(1.0, alphaColor(inkColor, 0.0));
            painter->fillRect(rect, spot);
        }
    }
    painter->restore();
    if (visualFocus) {
        renderNgGlow(painter, rect, focusColor(palette), 1.0, radius);
    }
}

//______________________________________________________________________________
void Helper::renderToolBoxFrame(QPainter *painter, const QRectF &rect, int tabWidth, const QColor &outline) const
{
    if (!outline.isValid()) {
        return;
    }

    // round radius
    const qreal radius(frameRadius(PenWidth::Frame));
    const QSizeF cornerSize(2 * radius, 2 * radius);

    // if rect - tabwidth is even, need to increase tabWidth by 1 unit
    // for anti aliasing
    if (!((rect.toRect().width() - tabWidth) % 2)) {
        ++tabWidth;
    }

    // adjust rect for antialiasing
    QRectF baseRect(strokedRect(rect));

    // create path
    QPainterPath path;
    path.moveTo(0, baseRect.height() - 1);
    path.lineTo((baseRect.width() - tabWidth) / 2 - radius, baseRect.height() - 1);
    path.arcTo(QRectF(QPointF((baseRect.width() - tabWidth) / 2 - 2 * radius, baseRect.height() - 1 - 2 * radius), cornerSize), 270, 90);
    path.lineTo((baseRect.width() - tabWidth) / 2, radius);
    path.arcTo(QRectF(QPointF((baseRect.width() - tabWidth) / 2, 0), cornerSize), 180, -90);
    path.lineTo((baseRect.width() + tabWidth) / 2 - 1 - radius, 0);
    path.arcTo(QRectF(QPointF((baseRect.width() + tabWidth) / 2 - 1 - 2 * radius, 0), cornerSize), 90, -90);
    path.lineTo((baseRect.width() + tabWidth) / 2 - 1, baseRect.height() - 1 - radius);
    path.arcTo(QRectF(QPointF((baseRect.width() + tabWidth) / 2 - 1, baseRect.height() - 1 - 2 * radius), cornerSize), 180, 90);
    path.lineTo(baseRect.width() - 1, baseRect.height() - 1);

    // render
    painter->setRenderHints(QPainter::Antialiasing);
    painter->setBrush(Qt::NoBrush);
    painter->setPen(outline);
    painter->translate(baseRect.topLeft());
    painter->drawPath(path);
}

//______________________________________________________________________________
void Helper::renderTabWidgetFrame(QPainter *painter, const QRectF &rect, const QColor &color, const QColor &outline, Corners corners) const
{
    painter->setRenderHint(QPainter::Antialiasing);

    QRectF frameRect(rect.adjusted(1, 1, -1, -1));
    qreal radius(frameRadius(PenWidth::NoPen));

    // set pen
    if (outline.isValid()) {
        painter->setPen(outline);
        frameRect = strokedRect(frameRect);
        radius = frameRadiusForNewPenWidth(radius, PenWidth::Frame);

    } else {
        painter->setPen(Qt::NoPen);
    }

    // set brush
    if (color.isValid()) {
        painter->setBrush(color);
    } else {
        painter->setBrush(Qt::NoBrush);
    }

    // render
    QPainterPath path(roundedPath(frameRect, corners, radius));
    painter->drawPath(path);
}

//______________________________________________________________________________
void Helper::renderSeparator(QPainter *painter, const QRectF &rect, const QColor &color, bool vertical) const
{
    // Breeze NG: no separator lines, anywhere
    Q_UNUSED(painter)
    Q_UNUSED(rect)
    Q_UNUSED(color)
    Q_UNUSED(vertical)
    return;

    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->setBrush(Qt::NoBrush);
    painter->setPen(color);

    if (vertical) {
        painter->translate(rect.width() / 2, 0);
        painter->drawLine(rect.topLeft(), rect.bottomLeft());

    } else {
        painter->translate(0, rect.height() / 2);
        painter->drawLine(rect.topLeft(), rect.topRight());
    }
}

//______________________________________________________________________________
void Helper::renderCheckBoxBackground(QPainter *painter,
                                      const QRectF &rect,
                                      const QPalette &palette,
                                      CheckBoxState state,
                                      bool neutalHighlight,
                                      bool sunken,
                                      qreal animation) const
{
    // Breeze NG: Soft fills the box with a tone (the accent when checked); Glass with a sheet of ink and an edge
    {
        const bool glass = hasRims(); // Aurora: as Soft
        const QColor inkColor = ink(palette);
        const qreal on = (state == CheckOn || state == CheckPartial) ? 1.0 : (state == CheckAnimated ? animation : 0.0);
        QColor off = alphaColor(inkColor, glass ? 0.10 : 0.18); // an empty box must still read as a box
        // (on: the accent in every look. The application's accent, not the option's palette: a Qt Quick control
        // brings a palette whose highlight can be the light sheet of a selection, and its box was barely tinted)
        QColor onColor = _aurora ? auroraAccent(QApplication::palette(), 1.0) : palette.color(QPalette::Highlight);
        if (_aurora && isDark(palette)) {
            onColor = QColor::fromHslF(onColor.hslHueF(), onColor.hslSaturationF(), 0.60); // (the deeper accent under a white mark)
        }
        QColor edge = glass ? alphaColor(inkColor, 0.22 * (1.0 - on)) : QColor(0, 0, 0, 0);
        if (_aurora && !isDark(palette)) {
            // Aurora on a light scheme: an empty box is frost with a fine edge, not a grey disc of ink. (2026-12-04,
            // mock-up B: the frost and edge of a field and of a slider's pill)
            off = auroraControlFrost(palette, 0.85);
            edge = alphaColor(auroraInk(palette), 0.36 * (1.0 - on)); // (0.14 of the ink: on a card an empty box or circle all but vanished, 2026-12-21)
        } else if (_aurora) {
            // and on a dark one the veil of a field, no edge (mock-up B, 2026-12-04; it was a fainter slot with a light
            // edge)
            off = QColor(255, 255, 255, 28);
            edge = QColor(0, 0, 0, 0);
        }
        QColor fill = KColorUtils::mix(off, onColor, on);
        if (neutalHighlight) {
            edge = neutralText(palette);
        }
        if (sunken) {
            fill = fill.darker(110);
        }
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        // (Aurora, mock-up B: the box 2 px larger, 18 of the 20)
        QRectF frameRect(_aurora ? rect.adjusted(1, 1, -1, -1) : rect.adjusted(2, 2, -2, -2));
        painter->setBrush(fill);
        if (_aurora && on > 0 && !neutalHighlight) {
            // (Aurora: what is on in the gradient of the two colours, across it from its top left corner)
            QColor second = KColorUtils::mix(off, auroraSecondOf(onColor, palette), on);
            if (sunken) {
                second = second.darker(110);
            }
            QLinearGradient gradient(frameRect.topLeft(), frameRect.bottomRight());
            gradient.setColorAt(0.0, fill);
            gradient.setColorAt(1.0, second);
            painter->setBrush(gradient);
        }
        if (edge.alpha() > 0) {
            painter->setPen(QPen(edge, PenWidth::Frame));
            frameRect = strokedRect(frameRect);
        } else {
            painter->setPen(Qt::NoPen);
        }
        painter->drawRoundedRect(frameRect, Metrics::CheckBox_Radius, Metrics::CheckBox_Radius);
        painter->restore();
        return;
    }

    // setup painter
    painter->setRenderHint(QPainter::Antialiasing, true);

    // copy rect
    QRectF frameRect(rect);
    frameRect.adjust(2, 2, -2, -2);
    frameRect = strokedRect(frameRect);

    auto transparent = neutalHighlight ? neutralText(palette) : palette.highlight().color();
    transparent.setAlphaF(highlightBackgroundAlpha);

    QBrush penBrush;
    if (neutalHighlight) {
        penBrush = neutralText(palette);
    } else if (state == CheckOn || state == CheckPartial) {
        penBrush = palette.highlight().color();
    } else {
        penBrush = separatorColor(palette);
    }
    painter->setPen(QPen(penBrush, PenWidth::Frame));

    const auto radius = Metrics::CheckBox_Radius;

    painter->setBrush(palette.button().color().darker(sunken ? radioCheckSunkenDarkeningFactor : 100));
    painter->drawRoundedRect(frameRect, radius, radius);

    if (state == CheckOff) {
        return;
    }

    painter->setBrush(transparent);
    if (state == CheckAnimated) {
        painter->setOpacity(animation);
    }
    painter->drawRoundedRect(frameRect, radius, radius);
}

//______________________________________________________________________________
void Helper::renderCheckBox(QPainter *painter,
                            const QRectF &rect,
                            const QPalette &palette,
                            bool mouseOver,
                            CheckBoxState state,
                            CheckBoxState target,
                            bool neutalHighlight,
                            bool sunken,
                            qreal animation,
                            qreal hoverAnimation) const
{
    Q_UNUSED(sunken)

    // setup painter
    painter->setRenderHint(QPainter::Antialiasing, true);

    // copy rect and radius
    QRectF frameRect(rect);
    frameRect.adjust(2, 2, -2, -2);

    if (mouseOver) {
        painter->save();

        if (hoverAnimation != AnimationData::OpacityInvalid) {
            painter->setOpacity(hoverAnimation);
        }

        painter->setPen(QPen(neutalHighlight ? neutralText(palette).lighter() : focusColor(palette), PenWidth::Frame));
        painter->setBrush(Qt::NoBrush);

        const QRectF ring = _aurora ? QRectF(rect).adjusted(1, 1, -1, -1) : frameRect; // (round the box as it is drawn)
        painter->drawRoundedRect(ring.adjusted(0.5, 0.5, -0.5, -0.5), Metrics::CheckBox_Radius, Metrics::CheckBox_Radius);

        painter->restore();
    }

    // check
    auto leftPoint = frameRect.center();
    leftPoint.setX(frameRect.left() + 4);

    auto bottomPoint = frameRect.center();
    bottomPoint.setX(bottomPoint.x() - 1);
    bottomPoint.setY(frameRect.bottom() - 5);

    auto rightPoint = frameRect.center();
    rightPoint.setX(rightPoint.x() + 4.5);
    rightPoint.setY(frameRect.top() + 5.5);

    QPainterPath path;
    path.moveTo(leftPoint);
    path.lineTo(bottomPoint);
    path.lineTo(rightPoint);

    // dots
    auto centerDot = QRectF(frameRect.center(), QSize(2, 2));
    centerDot.adjust(-1, -1, -1, -1);
    auto leftDot = centerDot.adjusted(-4, 0, -4, 0);
    auto rightDot = centerDot.adjusted(4, 0, 4, 0);

    painter->setPen(Qt::transparent);
    painter->setBrush(Qt::transparent);

    // (the box that is on is a block of the accent in every look: its mark is the text colour on a selection)
    const QBrush mark = _aurora ? QBrush(QColor(255, 255, 255)) : palette.highlightedText();
    auto checkPen = QPen(mark, PenWidth::Frame * 2);
    checkPen.setJoinStyle(Qt::MiterJoin);

    switch (state) {
    case CheckOff:
        break;
    case CheckOn:
        painter->setPen(checkPen);
        painter->drawPath(path);
        break;
    case CheckPartial:
        painter->setBrush(mark);
        painter->drawRect(leftDot);
        painter->drawRect(centerDot);
        painter->drawRect(rightDot);
        break;
    case CheckAnimated:
        checkPen.setDashPattern({path.length() * animation, path.length()});

        switch (target) {
        case CheckOff:
            break;
        case CheckOn:
            painter->setPen(checkPen);
            painter->drawPath(path);
            break;
        case CheckPartial:
            if (animation >= 3.0 / 3.0) {
                painter->drawRect(rightDot);
            }
            if (animation >= 2.0 / 3.0) {
                painter->drawRect(centerDot);
            }
            if (animation >= 1.0 / 3.0) {
                painter->drawRect(leftDot);
            }
            break;
        case CheckAnimated:
            break;
        }
        break;
    }
}

//______________________________________________________________________________
void Helper::renderRadioButtonBackground(QPainter *painter,
                                         const QRectF &rect,
                                         const QPalette &palette,
                                         RadioButtonState state,
                                         bool neutalHighlight,
                                         bool sunken,
                                         qreal animation) const
{
    // Breeze NG: as the check box, round
    {
        const bool glass = hasRims(); // Aurora: as Soft
        const QColor inkColor = ink(palette);
        const qreal on = state == RadioOn ? 1.0 : (state == RadioAnimated ? animation : 0.0);
        QColor off = alphaColor(inkColor, glass ? 0.10 : 0.18); // an empty box must still read as a box
        // (on: the accent in every look. The application's accent, not the option's palette: a Qt Quick control
        // brings a palette whose highlight can be the light sheet of a selection, and its box was barely tinted)
        QColor onColor = _aurora ? auroraAccent(QApplication::palette(), 1.0) : palette.color(QPalette::Highlight);
        if (_aurora && isDark(palette)) {
            onColor = QColor::fromHslF(onColor.hslHueF(), onColor.hslSaturationF(), 0.60); // (the deeper accent under a white mark)
        }
        QColor edge = glass ? alphaColor(inkColor, 0.22 * (1.0 - on)) : QColor(0, 0, 0, 0);
        if (_aurora && !isDark(palette)) {
            // Aurora on a light scheme: an empty box is frost with a fine edge, not a grey disc of ink. (2026-12-04,
            // mock-up B: the frost and edge of a field and of a slider's pill)
            off = auroraControlFrost(palette, 0.85);
            edge = alphaColor(auroraInk(palette), 0.36 * (1.0 - on));
        } else if (_aurora) {
            // and on a dark one the veil of a field, no edge (mock-up B, 2026-12-04; it was a fainter slot with a light
            // edge)
            off = QColor(255, 255, 255, 28);
            edge = QColor(0, 0, 0, 0);
        }
        QColor fill = KColorUtils::mix(off, onColor, on);
        if (neutalHighlight) {
            edge = neutralText(palette);
        }
        if (sunken) {
            fill = fill.darker(110);
        }
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        // (Aurora, mock-up B: the box 2 px larger, 18 of the 20)
        QRectF frameRect(_aurora ? rect.adjusted(1, 1, -1, -1) : rect.adjusted(2, 2, -2, -2));
        painter->setBrush(fill);
        if (_aurora && on > 0 && !neutalHighlight) {
            // (Aurora: what is on in the gradient of the two colours, across it from its top left corner)
            QColor second = KColorUtils::mix(off, auroraSecondOf(onColor, palette), on);
            if (sunken) {
                second = second.darker(110);
            }
            QLinearGradient gradient(frameRect.topLeft(), frameRect.bottomRight());
            gradient.setColorAt(0.0, fill);
            gradient.setColorAt(1.0, second);
            painter->setBrush(gradient);
        }
        if (edge.alpha() > 0) {
            painter->setPen(QPen(edge, PenWidth::Frame));
            frameRect = strokedRect(frameRect);
        } else {
            painter->setPen(Qt::NoPen);
        }
        painter->drawEllipse(frameRect);
        painter->restore();
        return;
    }

    // setup painter
    painter->setRenderHint(QPainter::Antialiasing, true);

    // copy rect
    QRectF frameRect(rect);
    frameRect.adjust(2, 2, -2, -2);
    frameRect.adjust(0.5, 0.5, -0.5, -0.5);

    auto transparent = neutalHighlight ? neutralText(palette) : palette.highlight().color();
    transparent.setAlphaF(highlightBackgroundAlpha);

    QBrush penBrush;
    if (neutalHighlight) {
        penBrush = neutralText(palette);
    } else if (state == RadioOn) {
        penBrush = palette.highlight().color();
    } else {
        penBrush = separatorColor(palette);
    }
    painter->setPen(QPen(penBrush, PenWidth::Frame));

    painter->setBrush(palette.button().color().darker(sunken ? radioCheckSunkenDarkeningFactor : 100));
    painter->drawEllipse(frameRect);

    if (state == RadioOff) {
        return;
    }

    painter->setBrush(transparent);
    if (state == RadioAnimated) {
        painter->setOpacity(animation);
    }
    painter->drawEllipse(frameRect);
}

//______________________________________________________________________________
void Helper::renderRadioButton(QPainter *painter,
                               const QRectF &rect,
                               const QPalette &palette,
                               bool mouseOver,
                               RadioButtonState state,
                               bool neutralHighlight,
                               bool sunken,
                               qreal animation,
                               qreal animationHover) const
{
    Q_UNUSED(sunken)

    // copy rect
    QRectF frameRect(rect);
    frameRect.adjust(1, 1, -1, -1);

    if (mouseOver) {
        painter->save();

        if (animationHover != AnimationData::OpacityInvalid) {
            painter->setOpacity(animationHover);
        }

        painter->setPen(QPen(neutralHighlight ? neutralText(palette).lighter() : focusColor(palette), PenWidth::Frame));
        painter->setBrush(Qt::NoBrush);

        // (Aurora: round the disc as it is drawn, 18 of the 20)
        const QRectF contentRect((_aurora ? frameRect : frameRect.adjusted(1, 1, -1, -1)).adjusted(0.5, 0.5, -0.5, -0.5));
        painter->drawEllipse(contentRect);

        painter->restore();
    }

    painter->save();
    painter->setBrush(_aurora ? QBrush(QColor(255, 255, 255)) : palette.highlightedText()); // (on a block of the accent)
    painter->setPen(Qt::NoPen);
    // Breeze NG: antialiased like the ring around it. Without it Qt rounded the small disc unevenly: one pixel
    // narrower in height than in width and half a pixel below the ring's centre.
    painter->setRenderHint(QPainter::Antialiasing, true);

    // (Aurora: a larger white centre, a ring of the accent round it, as the mockup of 2026-11-24)
    const qreal radius = _aurora ? (std::min(frameRect.width(), frameRect.height()) - 10) / 2.0 : (std::min(frameRect.width(), frameRect.height()) - 12) / 2;
    const QPointF center = frameRect.center();

    // mark
    switch (state) {
    case RadioOn:
        painter->drawEllipse(center, radius, radius);
        break;
    case RadioAnimated: {
        const qreal animationRadius = radius * animation;
        painter->drawEllipse(center, animationRadius, animationRadius);
        break;
    }
    default:
        break;
    }
    painter->restore();
}

//______________________________________________________________________________
void Helper::renderSegmentTrack(QPainter *painter, const QRectF &rect, const QPalette &palette) const
{
    // Aurora, the controls of 2026-11-24: the track of a segmented control (the tabs of a page), across \a rect
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);
    painter->setBrush(isDark(palette) ? QColor(255, 255, 255, 22) : alphaColor(ink(palette), 0.08));
    // (2026-12-03: a pill, as the fields and buttons; it was a rounded rectangle of 10)
    const QRectF track = rect.adjusted(0, 3, 0, -3);
    painter->drawRoundedRect(track, track.height() / 2, track.height() / 2);
    painter->restore();
}

void Helper::renderSegmentTab(QPainter *painter, const QRectF &rect, const QPalette &palette, bool selected, bool first, bool last) const
{
    // the current tab: a raised segment on the track, white on a light scheme, a light veil on a dark one
    if (!selected) {
        return;
    }
    const bool dark = isDark(palette);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);
    const QRectF segment = rect.adjusted(first ? 2 : 1, 5, last ? -2 : -1, -5);
    // (2026-12-03, asked for: the current tab in the accent, a pill, as a selection is; it was a raised segment of
    // white or a light veil, grey beside the accent of everything else that is on. The accent as the primary button
    // has it, under a white label: Style::drawTabBarTabLabelControl)
    QColor accent = auroraAccent(palette, 1.0);
    if (dark) {
        accent = QColor::fromHslF(accent.hslHueF(), accent.hslSaturationF(), 0.60);
    }
    Q_UNUSED(first)
    Q_UNUSED(last)
    painter->setBrush(accent);
    painter->drawRoundedRect(segment, segment.height() / 2, segment.height() / 2);
    painter->restore();
}

//______________________________________________________________________________
void Helper::renderSliderGroove(QPainter *painter, const QRectF &rect, const QColor &fg, const QColor &bg) const
{
    // setup painter
    painter->setRenderHint(QPainter::Antialiasing, true);

    QRectF baseRect(rect);
    baseRect.adjust(0.5, 0.5, -0.5, -0.5);
    const qreal radius(0.5 * Metrics::Slider_GrooveThickness);

    // content
    // content
    if (fg.isValid()) {
        painter->setPen(QPen(transparentize(fg, frameIntensityBias()), PenWidth::Frame));
        painter->setBrush(KColorUtils::overlayColors(bg, alphaColor(fg, 0.7)));
        painter->drawRoundedRect(baseRect, radius, radius);
    }
}

//______________________________________________________________________________
void Helper::renderDialGroove(QPainter *painter, const QRectF &rect, const QColor &fg, const QColor &bg, qreal first, qreal last) const
{
    // setup painter
    painter->setRenderHint(QPainter::Antialiasing, true);

    const QRectF baseRect(rect);

    // content
    if (fg.isValid()) {
        const qreal penWidth(Metrics::Slider_GrooveThickness);
        const QRectF grooveRect(rect.adjusted(penWidth / 2, penWidth / 2, -penWidth / 2, -penWidth / 2));

        // setup angles
        const int angleStart(first * 180 * 16 / M_PI);
        const int angleSpan((last - first) * 180 * 16 / M_PI);
        const QPen bgPen(fg, penWidth, Qt::SolidLine, Qt::RoundCap);
        const QPen fgPen(transparentize(KColorUtils::overlayColors(bg, alphaColor(fg, 0.5)), frameIntensityBias()), penWidth - 2, Qt::SolidLine, Qt::RoundCap);

        // setup pen
        if (angleSpan != 0) {
            painter->setPen(bgPen);
            painter->setBrush(Qt::NoBrush);
            painter->drawArc(grooveRect, angleStart, angleSpan);
            painter->setPen(fgPen);
            painter->drawArc(grooveRect, angleStart, angleSpan);
        }
    }
}

//______________________________________________________________________________
void Helper::initSliderStyleOption(const QSlider *slider, QStyleOptionSlider *option) const
{
    option->initFrom(slider);
    option->subControls = QStyle::SC_None;
    option->activeSubControls = QStyle::SC_None;
    option->orientation = slider->orientation();
    option->maximum = slider->maximum();
    option->minimum = slider->minimum();
    option->tickPosition = slider->tickPosition();
    option->tickInterval = slider->tickInterval();
    option->upsideDown = (slider->orientation() == Qt::Horizontal) //
        ? (slider->invertedAppearance() != (option->direction == Qt::RightToLeft))
        : (!slider->invertedAppearance());
    option->direction = Qt::LeftToRight; // we use the upsideDown option instead
    option->sliderPosition = slider->sliderPosition();
    option->sliderValue = slider->value();
    option->singleStep = slider->singleStep();
    option->pageStep = slider->pageStep();
    if (slider->orientation() == Qt::Horizontal) {
        option->state |= QStyle::State_Horizontal;
    }
    // Can't fetch activeSubControls, because it's private API
}

//______________________________________________________________________________
QRectF Helper::pathForSliderHandleFocusFrame(QPainterPath &focusFramePath, const QRectF &rect, int hmargin, int vmargin) const
{
    // Mimics path and adjustments of renderSliderHandle
    QRectF frameRect(rect);
    frameRect.translate(hmargin, vmargin);
    frameRect.adjust(1, 1, -1, -1);
    frameRect = strokedRect(frameRect);
    focusFramePath.addEllipse(frameRect);
    frameRect.adjust(-hmargin, -vmargin, hmargin, vmargin);
    focusFramePath.addEllipse(frameRect);
    return frameRect;
}

//______________________________________________________________________________
void Helper::renderSliderHandle(QPainter *painter, const QRectF &rect, const QColor &color, const QColor &outline, const QColor &shadow, bool sunken) const
{
    // Breeze NG: a plain disc that contrasts with the surface, no outline
    {
        Q_UNUSED(outline)
        Q_UNUSED(shadow)
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        const bool darkSurface = color.lightnessF() < 0.5;
        QColor disc = darkSurface ? KColorUtils::mix(color, QColor(255, 255, 255), 0.82) : KColorUtils::mix(color, QColor(0, 0, 0), 0.55);
        if (sunken) {
            disc = darkSurface ? disc.darker(115) : disc.lighter(115);
        }
        painter->setPen(Qt::NoPen);
        QRectF knob = rect.adjusted(2.5, 2.5, -2.5, -2.5);
        if (_aurora) {
            // Aurora, the controls of 2026-11-24: a white knob in both schemes, round (the square of the smaller side,
            // centred: never stretched to an ellipse), lifted by a soft shadow, with a fine edge
            const qreal side = qMin(knob.width(), knob.height());
            knob = QRectF(knob.center().x() - side / 2, knob.center().y() - side / 2, side, side);
            painter->setBrush(QColor(0, 0, 0, darkSurface ? 70 : 34));
            painter->drawEllipse(knob.translated(0, 1).adjusted(-0.5, -0.5, 0.5, 0.5));
            disc = sunken ? QColor(232, 236, 243) : (darkSurface ? QColor(242, 244, 248) : QColor(255, 255, 255));
            painter->setPen(QPen(QColor(0, 0, 0, darkSurface ? 40 : 26), 0.8));
        }
        painter->setBrush(disc);
        painter->drawEllipse(knob);
        painter->restore();
        return;
    }
    // setup painter
    painter->setRenderHint(QPainter::Antialiasing, true);

    // copy rect
    QRectF frameRect(rect);
    frameRect.adjust(1, 1, -1, -1);

    // shadow
    if (!sunken) {
        renderEllipseShadow(painter, frameRect, shadow);
    }

    // set pen
    if (outline.isValid()) {
        painter->setPen(QPen(outline, PenWidth::Frame));
        frameRect = strokedRect(frameRect);

    } else {
        painter->setPen(Qt::NoPen);
    }

    // set brush
    if (color.isValid()) {
        painter->setBrush(color);
    } else {
        painter->setBrush(Qt::NoBrush);
    }

    // render
    painter->drawEllipse(frameRect);
}

//______________________________________________________________________________
void Helper::renderProgressBarGroove(QPainter *painter, const QRectF &rect, const QColor &fg, const QColor &bg) const
{
    // setup painter
    painter->setRenderHint(QPainter::Antialiasing, true);

    QRectF baseRect(rect);
    baseRect.adjust(0.5, 0.5, -0.5, -0.5);
    const qreal radius(0.5 * Metrics::ProgressBar_Thickness);

    // content
    if (fg.isValid()) {
        painter->setPen(QPen(transparentize(fg, frameIntensityBias()), PenWidth::Frame));
        painter->setBrush(KColorUtils::overlayColors(bg, alphaColor(fg, 0.7)));
        painter->drawRoundedRect(baseRect, radius, radius);
    }
}

//______________________________________________________________________________
void Helper::renderProgressBarBusyContents(QPainter *painter,
                                           const QRectF &rect,
                                           const QColor &first,
                                           const QColor &second,
                                           bool horizontal,
                                           bool reverse,
                                           int progress) const
{
    // setup painter
    painter->setRenderHint(QPainter::Antialiasing, true);

    const QRectF baseRect(rect);
    const qreal radius(0.5 * Metrics::ProgressBar_Thickness);

    // setup brush
    QPixmap pixmap(horizontal ? 2 * Metrics::ProgressBar_BusyIndicatorSize : 1, horizontal ? 1 : 2 * Metrics::ProgressBar_BusyIndicatorSize);
    pixmap.fill(second);
    if (horizontal) {
        QPainter painter(&pixmap);
        painter.setBrush(first);
        painter.setPen(Qt::NoPen);

        progress %= 2 * Metrics::ProgressBar_BusyIndicatorSize;
        if (reverse) {
            progress = 2 * Metrics::ProgressBar_BusyIndicatorSize - progress - 1;
        }
        painter.drawRect(QRect(0, 0, Metrics::ProgressBar_BusyIndicatorSize, 1).translated(progress, 0));

        if (progress > Metrics::ProgressBar_BusyIndicatorSize) {
            painter.drawRect(QRect(0, 0, Metrics::ProgressBar_BusyIndicatorSize, 1).translated(progress - 2 * Metrics::ProgressBar_BusyIndicatorSize, 0));
        }

    } else {
        QPainter painter(&pixmap);
        painter.setBrush(first);
        painter.setPen(Qt::NoPen);

        progress %= 2 * Metrics::ProgressBar_BusyIndicatorSize;
        progress = 2 * Metrics::ProgressBar_BusyIndicatorSize - progress - 1;
        painter.drawRect(QRect(0, 0, 1, Metrics::ProgressBar_BusyIndicatorSize).translated(0, progress));

        if (progress > Metrics::ProgressBar_BusyIndicatorSize) {
            painter.drawRect(QRect(0, 0, 1, Metrics::ProgressBar_BusyIndicatorSize).translated(0, progress - 2 * Metrics::ProgressBar_BusyIndicatorSize));
        }
    }

    painter->setPen(Qt::NoPen);
    painter->setBrush(pixmap);
    painter->drawRoundedRect(baseRect, radius, radius);
}

//______________________________________________________________________________
void Helper::renderScrollBarHandle(QPainter *painter, const QRectF &rect, const QColor &fg, const QColor &bg) const
{
    // setup painter
    painter->setRenderHint(QPainter::Antialiasing, true);

    const QRectF baseRect(rect);
    const qreal radius(0.5 * std::min({baseRect.width(), baseRect.height(), (qreal)Metrics::ScrollBar_SliderWidth}));

    Q_UNUSED(bg)
    painter->setPen(Qt::NoPen); // Breeze NG: no outline on the handle
    painter->setBrush(alphaColor(fg, 0.45));
    painter->drawRoundedRect(baseRect, radius, radius);
}

//______________________________________________________________________________
void Helper::renderScrollBarBorder(QPainter *painter, const QRectF &rect, const QColor &color) const
{
    // Breeze NG: no line between a view and its scroll bar
    Q_UNUSED(painter)
    Q_UNUSED(rect)
    Q_UNUSED(color)
    return;

    // content
    if (color.isValid()) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(color);
        painter->drawRect(rect);
    }
}

void Helper::renderStaticTabBarTab(QPainter *painter,
                                   const QRectF &rect,
                                   const QPalette &palette,
                                   const QHash<QByteArray, bool> &stateProperties,
                                   Corners corners,
                                   qreal animation) const
{
    bool enabled = stateProperties.value("enabled", true);
    bool hovered = stateProperties.value("hovered");
    bool selected = stateProperties.value("selected");
    bool documentMode = stateProperties.value("documentMode");
    bool north = stateProperties.value("north");
    bool south = stateProperties.value("south");
    bool west = stateProperties.value("west");
    bool east = stateProperties.value("east");
    bool isFirst = stateProperties.value("isFirst");
    bool isLast = stateProperties.value("isLast");
    bool isRightOfSelected = stateProperties.value("isRightOfSelected");
    bool animated = animation != AnimationData::OpacityInvalid;
    bool isQtQuickControl = stateProperties.value("isQtQuickControl");
    bool hasAlteredBackground = stateProperties.value("hasAlteredBackground");
    const auto baseColor = palette.color(QPalette::Base).darker(102);
    const auto windowColor = palette.color(QPalette::Window);

    // setup painter
    painter->setRenderHint(QPainter::Antialiasing, true);
    QRectF frameRect = rect;
    QColor bgBrush;

    if (_aurora && !isDark(palette) && (north || south)) {
        // Aurora, light: as the tabs of a document bar (renderTabBarTab), the current one in the accent, the one under
        // the pointer a faint veil (2026-12-21)
        Q_UNUSED(documentMode)
        Q_UNUSED(isQtQuickControl)
        Q_UNUSED(hasAlteredBackground)
        clearUnder(painter, frameRect);
        const QRectF pill = frameRect.adjusted(2, 4, -2, -4);
        const qreal radius = pill.height() / 2.0;
        const qreal under = animated ? animation : (enabled && hovered) ? 1.0 : 0.0;
        if (selected) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(auroraSelection(palette, 0.0));
            painter->drawRoundedRect(pill, radius, radius);
        } else if (under > 0.0) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(auroraControlFrost(palette, 0.38 * under));
            painter->drawRoundedRect(pill, radius, radius);
        }
        return;
    }
    if (isGlass()) {
        // Breeze NG Glass: every tab is a pill; the current one is a lit sheet of glass, a hovered one a faint veil
        Q_UNUSED(documentMode)
        Q_UNUSED(isQtQuickControl)
        Q_UNUSED(hasAlteredBackground)
        const QColor inkColor = ink(palette);
        qreal alpha = selected ? 0.16 : 0.0;
        if (animated) {
            alpha = std::max(alpha, 0.08 * animation);
        } else if (enabled && hovered && !selected) {
            alpha = 0.08;
        }
        clearUnder(painter, frameRect);
        if (alpha <= 0.0) {
            return;
        }
        const QRectF pill = frameRect.adjusted(2, 3, -2, -3);
        const qreal radius = pill.height() / 2.0;
        painter->setBrush(alphaColor(inkColor, alpha));
        painter->setPen(selected && hasRims() ? QPen(alphaColor(inkColor, 0.22), PenWidth::Frame) : QPen(Qt::NoPen));
        painter->drawRoundedRect(pill, radius, radius);
        if (selected && hasRims()) {
            painter->setPen(QPen(alphaColor(inkColor, isDark(palette) ? 0.18 : 0.5), 1));
            painter->drawLine(QPointF(pill.left() + radius, pill.top() + 1.5), QPointF(pill.right() - radius, pill.top() + 1.5));
        }
        return;
    }

    // Breeze NG Soft: the current tab is a tongue of the page lifted from the bar, the others are labels; no lines
    Q_UNUSED(baseColor)
    Q_UNUSED(isFirst)
    Q_UNUSED(isLast)
    Q_UNUSED(isRightOfSelected)
    Q_UNUSED(documentMode)
    Q_UNUSED(isQtQuickControl)
    Q_UNUSED(hasAlteredBackground)
    const Corners tongueCorners = north ? Corners(CornersTop) : south ? Corners(CornersBottom) : Corners(CornersTop | CornersBottom);
    QRectF tongue = frameRect;
    if (north) {
        tongue.adjust(3, 3, -3, 2);
    } else if (south) {
        tongue.adjust(3, -2, -3, -3);
    } else {
        tongue.adjust(3, 3, -3, -3);
    }
    painter->setPen(Qt::NoPen);
    if (selected) {
        painter->setBrush(tabPanelColor(palette));
        painter->drawPath(roundedPath(tongue, tongueCorners, frameRadius()));
    } else {
        qreal veil = 0.0;
        if (animated) {
            veil = 0.07 * animation;
        } else if (enabled && hovered) {
            veil = 0.07;
        }
        if (veil > 0.0) {
            painter->setBrush(alphaColor(ink(palette), veil));
            painter->drawPath(roundedPath(tongue, tongueCorners, frameRadius()));
        }
    }
}

//______________________________________________________________________________
void Helper::renderTabBarTab(QPainter *painter,
                             const QRectF &rect,
                             const QPalette &palette,
                             const QHash<QByteArray, bool> &stateProperties,
                             Corners corners,
                             qreal animation) const
{
    bool enabled = stateProperties.value("enabled", true);
    bool hovered = stateProperties.value("hovered");
    bool selected = stateProperties.value("selected");
    bool documentMode = stateProperties.value("documentMode");
    bool north = stateProperties.value("north");
    bool south = stateProperties.value("south");
    bool west = stateProperties.value("west");
    bool east = stateProperties.value("east");
    bool animated = animation != AnimationData::OpacityInvalid;
    bool isQtQuickControl = stateProperties.value("isQtQuickControl");
    bool hasAlteredBackground = stateProperties.value("hasAlteredBackground");
    const bool pillBar = stateProperties.value("pillBar");
    const bool pillsOnly = stateProperties.value("pillsOnly");

    // setup painter
    painter->setRenderHint(QPainter::Antialiasing, true);
    QRectF frameRect = rect;
    QColor bgBrush;


    // (Aurora: the current tab of a document bar was a tongue in the colour of a field, running into the page under it.
    // Right for an editor's white page only: on a page of glass it was a white patch that ended in a hard edge. A pill
    // in the accent, like everything else that is selected, 2026-12-16)
    if ((pillBar || pillsOnly) && (!selected || _aurora || pillsOnly)) {
        // Breeze NG: a tab at rest is a faint pill, a little brighter under the pointer
        // (Aurora: the current one too, brighter: no tongue in the opaque colour of the page, the page is glass)
        qreal veil = selected ? 0.16 : _aurora ? auroraVeil(palette, true) : 0.06;
        if (animated) {
            veil += 0.06 * animation;
        } else if (enabled && hovered) {
            veil += 0.06;
        }
        // Aurora: a tab at rest is only its label, its veil fades in under the pointer. A frosted pill on every tab
        // at rest (white on the light glass) stood out more than the current one in its pale accent: the bar read
        // the wrong way round
        if (_aurora && !selected && !pillsOnly) {
            const qreal under = animated ? animation : (enabled && hovered) ? 1.0 : 0.0;
            if (under <= 0.0) {
                return;
            }
            veil = auroraVeil(palette, true) * under;
        }
        QRectF pill = frameRect;
        if (north || south) {
            pill.adjust(2, 4, -2, -4);
        } else {
            pill.adjust(4, 2, -4, -2);
        }
        const qreal radius = (north || south) ? pill.height() / 2.0 : pill.width() / 2.0;
        // (no clean sheet here: the whole tab bar gets one before it paints, see Style::eventFilter. One per tab cut
        // the round ends off the neighbours of the current tab, whose rectangle reaches over them.)
        painter->setPen(Qt::NoPen);
        // Aurora, light: the current tab in the accent, as every selection (his choice of 2026-12-16); the one under the
        // pointer a faint veil of the controls' frost, well below it. (The hovered one was white at 79 %, over the pale
        // accent of the current one: the hovered tab looked the chosen one, 2026-12-21)
        if (_aurora && !isDark(palette) && !pillsOnly) {
            if (selected) {
                painter->setBrush(auroraSelection(palette, 0.0));
                painter->drawRoundedRect(pill, radius, radius);
            } else {
                painter->setBrush(auroraControlFrost(palette, 0.38 * qMin(1.0, veil / qMax(0.001, auroraVeil(palette, true)))));
                painter->drawRoundedRect(pill, radius, radius);
            }
            return;
        }
        // Aurora: the current tab wears the accent
        // (a bar of pills only: the current tab a pill of the bar's Base colour, which its owner sets)
        painter->setBrush(selected && _aurora   ? auroraSelection(palette, veil - 0.16)
                              : selected && pillsOnly ? palette.color(QPalette::Base)
                              : _aurora               ? auroraSheet(palette, veil)
                                                      : alphaColor(ink(palette), veil));
        painter->drawRoundedRect(pill, radius, radius);
        return;
    }

    if (selected) {
        // overlap border
        // This covers just enough of the border, so that both the border and its
        // antialiasing effect is covered. On 100% scale it does nothing
        const qreal overlap = devicePixelRatio(painter) * devicePixelRatio(painter);
        frameRect.adjust(east ? -overlap : 0, south ? -overlap : 0, west ? overlap : 0, north ? overlap : 0);

        // Breeze NG Soft: the current tab is a tongue lifted a little from the bar, no outline
        Q_UNUSED(documentMode)
        Q_UNUSED(isQtQuickControl)
        Q_UNUSED(hasAlteredBackground)
        // in a document bar the tongue takes the colour of the page under it, so that the two are one surface,
        // and runs past the edge of the bar (the bar clips it) so that no row of the bar shows between them
        bgBrush = pillBar ? palette.color(QPalette::Base) : tabPanelColor(palette);
        if (pillBar) {
            frameRect.adjust(east ? -4 : 0, south ? -4 : 0, west ? 4 : 0, north ? 4 : 0);
        }
        painter->setBrush(bgBrush);
        painter->setPen(Qt::NoPen);
        QRectF highlightRect = frameRect;
        if (north || south) {
            highlightRect.setHeight(Metrics::TabBar_ActiveEffectSize);
        } else if (west || east) {
            highlightRect.setWidth(Metrics::TabBar_ActiveEffectSize);
        }
        if (south) {
            highlightRect.moveBottom(frameRect.bottom());
        } else if (east) {
            highlightRect.moveRight(frameRect.right());
        }
        QPainterPath path = roundedPath(strokedRect(frameRect), corners, frameRadius(PenWidth::Frame));
        painter->drawPath(path);
        Q_UNUSED(highlightRect) // Breeze NG Soft: no accent stripe on the current tab
    } else {
        // don't overlap border
        // Since we don't set the rectangle as strokedRect here, modify only one side of it
        // the same amount strokedRect method would, to make it snap next to the border
        const qreal overlap = PenWidth::Frame;
        frameRect.adjust(east ? overlap : 0, south ? overlap : 0, west ? -overlap : 0, north ? -overlap : 0);

        // Breeze NG Soft: a tab at rest is only its label; under the pointer a faint veil fades in
        qreal veil = 0.0;
        if (animated) {
            veil = 0.07 * animation;
        } else if (enabled && hovered && !selected) {
            veil = 0.07;
        }
        if (veil <= 0.0) {
            return;
        }
        bgBrush = alphaColor(ink(palette), veil);
        painter->setBrush(bgBrush);
        painter->setPen(Qt::NoPen);
        QPainterPath path = roundedPath(frameRect, corners, Metrics::Frame_FrameRadius);
        painter->drawPath(path);
    }
}

//______________________________________________________________________________
void Helper::renderArrow(QPainter *painter, const QRectF &rect, const QColor &color, ArrowOrientation orientation) const
{
    int size = std::min({rect.toRect().width(), rect.toRect().height(), Metrics::ArrowSize});
    // No point in trying to draw if it's too small
    if (size <= 0) {
        return;
    }

    qreal penOffset = PenWidth::Symbol / 2.0;
    qreal center = size / 2.0;
    qreal maxExtent = size * 0.75;
    qreal minExtent = size / 4.0;
    qreal sizeOffset = 0;
    int remainder = size % 4;
    if (remainder == 2) {
        sizeOffset = 0.5;
    } else if (remainder == 1) {
        sizeOffset = -0.25;
    } else if (remainder == 3) {
        sizeOffset = 0.25;
    }

    QPolygonF arrow;
    switch (orientation) {
    case ArrowUp:
        arrow = QVector<QPointF>{
            {penOffset, maxExtent - penOffset - sizeOffset}, // left
            {center, minExtent - sizeOffset}, // mid
            {size - penOffset, maxExtent - penOffset - sizeOffset} // right
        };
        break;
    case ArrowDown:
        arrow = QVector<QPointF>{
            {penOffset, minExtent + penOffset + sizeOffset}, // left
            {center, maxExtent + sizeOffset}, // mid
            {size - penOffset, minExtent + penOffset + sizeOffset} // right
        };
        break;
    case ArrowLeft:
        arrow = QVector<QPointF>{
            {maxExtent - penOffset - sizeOffset, penOffset}, // top
            {minExtent - sizeOffset, center}, // mid
            {maxExtent - penOffset - sizeOffset, size - penOffset}, // bottom
        };
        break;
    case ArrowRight:
        arrow = QVector<QPointF>{
            {minExtent + penOffset + sizeOffset, penOffset}, // top
            {maxExtent + sizeOffset, center}, // mid
            {minExtent + penOffset + sizeOffset, size - penOffset}, // bottom
        };
        break;
    default:
        break;
    }

    arrow.translate(rect.x() + (rect.width() - size) / 2.0, rect.y() + (rect.height() - size) / 2.0);

    painter->save();
    painter->setRenderHints(QPainter::Antialiasing);
    painter->setBrush(Qt::NoBrush);
    QPen pen(color, PenWidth::Symbol);
    pen.setCapStyle(Qt::SquareCap);
    pen.setJoinStyle(Qt::MiterJoin);
    painter->setPen(pen);
    painter->drawPolyline(arrow);
    painter->restore();
}

//______________________________________________________________________________
void Helper::renderDecorationButton(QPainter *painter, const QRectF &rect, const QColor &color, ButtonType buttonType, bool inverted) const
{
    painter->save();
    painter->setViewport(rect.toRect());
    painter->setWindow(0, 0, 18, 18);
    painter->setRenderHints(QPainter::Antialiasing);

    // initialize pen
    QPen pen;
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::MiterJoin);

    if (inverted) {
        // render circle
        painter->setPen(Qt::NoPen);
        painter->setBrush(color);
        painter->drawEllipse(QRectF(0, 0, 18, 18));

        // take out the inner part
        painter->setCompositionMode(QPainter::CompositionMode_DestinationOut);
        painter->setBrush(Qt::NoBrush);
        pen.setColor(Qt::black);

    } else {
        painter->setBrush(Qt::NoBrush);
        pen.setColor(color);
    }

    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::MiterJoin);
    pen.setWidthF(PenWidth::Symbol * qMax(1.0, 18.0 / rect.width()));
    painter->setPen(pen);

    switch (buttonType) {
    case ButtonClose: {
        painter->drawLine(QPointF(5, 5), QPointF(13, 13));
        painter->drawLine(13, 5, 5, 13);
        break;
    }

    case ButtonMaximize: {
        painter->drawPolyline(QVector<QPointF>{QPointF(4, 11), QPointF(9, 6), QPointF(14, 11)});
        break;
    }

    case ButtonMinimize: {
        painter->drawPolyline(QVector<QPointF>{QPointF(4, 7), QPointF(9, 12), QPointF(14, 7)});
        break;
    }

    case ButtonRestore: {
        pen.setJoinStyle(Qt::RoundJoin);
        painter->setPen(pen);
        painter->drawPolygon(QVector<QPointF>{QPointF(4.5, 9), QPointF(9, 4.5), QPointF(13.5, 9), QPointF(9, 13.5)});
        break;
    }

    default:
        break;
    }

    painter->restore();
}

//______________________________________________________________________________
void Helper::renderRoundedRectShadow(QPainter *painter, const QRectF &rect, const QColor &color, qreal radius) const
{
    if (!color.isValid()) {
        return;
    }

    painter->setRenderHint(QPainter::Antialiasing, true);

    qreal adjustment = 0.5 * PenWidth::Shadow; // Translate for the pen
    QRectF shadowRect = rect.adjusted(adjustment, adjustment, -adjustment, adjustment);

    painter->setPen(QPen(color, PenWidth::Shadow));
    painter->setBrush(Qt::NoBrush);
    painter->drawRoundedRect(shadowRect, radius, radius);
}

//______________________________________________________________________________
void Helper::renderEllipseShadow(QPainter *painter, const QRectF &rect, const QColor &color) const
{
    if (!color.isValid()) {
        return;
    }

    painter->save();

    // Clipping does not improve performance here

    qreal adjustment = 0.5 * PenWidth::Shadow; // Adjust for the pen

    qreal radius = rect.width() / 2 - adjustment;

    /* The right side is offset by +0.5 for the visible part of the shadow.
     * The other sides are offset by +0.5 or -0.5 because of the pen.
     */
    QRectF shadowRect = rect.adjusted(adjustment, adjustment, adjustment, -adjustment);

    painter->translate(rect.center());
    painter->rotate(45);
    painter->translate(-rect.center());
    painter->setPen(color);
    painter->setBrush(Qt::NoBrush);
    painter->drawRoundedRect(shadowRect, radius, radius);

    painter->restore();
}

void Helper::renderViewItemPosition(QPainter *painter,
                                    const QStyleOptionViewItem::ViewItemPosition &pos,
                                    const Qt::LayoutDirection direction,
                                    const QRectF &rect,
                                    const QBrush &bg,
                                    const QColor &outline) const
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    QFlags<Breeze::Side> sides;
    const bool reverse = direction == Qt::RightToLeft;

    switch (pos) {
    case QStyleOptionViewItem::Invalid:
        painter->setBrush(bg);
        painter->setPen(outline);
        painter->drawRect(rect);
        painter->restore();
        return;
    case QStyleOptionViewItem::Beginning:
        painter->setClipping(true);
        painter->setClipRect(rect);
        sides = SideTop | SideBottom | (reverse ? SideRight : SideLeft);
        break;
    case QStyleOptionViewItem::Middle:;
        sides = SideTop | SideBottom;
        break;
    case QStyleOptionViewItem::End:
        painter->setClipping(true);
        painter->setClipRect(rect);
        sides = SideTop | SideBottom | (reverse ? SideLeft : SideRight);
        break;
    case QStyleOptionViewItem::OnlyOne:
        sides = SideTop | SideBottom | SideLeft | SideRight;
        break;
    }
    renderFocusRect(painter, rect, bg, outline, sides);
    painter->restore();
}

//______________________________________________________________________________
bool Helper::isX11()
{
    static const bool s_isX11 = KWindowSystem::isPlatformX11();
    return s_isX11;
}

//______________________________________________________________________________
bool Helper::isWayland()
{
    static const bool s_isWayland = KWindowSystem::isPlatformWayland();
    return s_isWayland;
}

//______________________________________________________________________________
QRectF Helper::strokedRect(const QRectF &rect, const qreal penWidth) const
{
    /* With a pen stroke width of 1, the rectangle should have each of its
     * sides moved inwards by half a pixel. This allows the stroke to be
     * pixel perfect instead of blurry from sitting between pixels and
     * prevents the rectangle with a stroke from becoming larger than the
     * original size of the rectangle.
     */
    qreal adjustment = 0.5 * penWidth;
    return rect.adjusted(adjustment, adjustment, -adjustment, -adjustment);
}

QMargins Helper::itemViewItemMargins(const QStyleOptionViewItem *option) const
{
    QMargins margins(Metrics::ItemView_ItemMarginLeft, Metrics::ItemView_ItemMarginTop, Metrics::ItemView_ItemMarginRight, Metrics::ItemView_ItemMarginBottom);
    if (!option) {
        return margins;
    }

    const QFrame *frame = qobject_cast<const QFrame *>(option->widget);
    const QAbstractItemView *abstractItemView = qobject_cast<const QAbstractItemView *>(option->widget);

    const bool isFirst = option->index.row() == 0;
    const bool hasFrame = frame && frame->frameShape() == QFrame::StyledPanel;
    const bool reverse = option->direction == Qt::RightToLeft;

    if (isFirst) {
        margins.setTop(Metrics::ItemView_FirstItemTopMarginHeight);
    }

    // Breeze frame has one extra white pixel
    if (hasFrame) {
        margins -= {1, isFirst ? 1 : 0, 1, 0};
    }

    // If a treeview wants to show the highlight separate for each column, always draw rounded borders
    // if (tree && !tree->allColumnsShowFocus()) {
    if (abstractItemView && abstractItemView->selectionBehavior() != QAbstractItemView::SelectRows) {
        return margins;
    }

    if ((reverse && option->viewItemPosition == QStyleOptionViewItem::End) || (!reverse && option->viewItemPosition == QStyleOptionViewItem::Beginning)
        || option->viewItemPosition == QStyleOptionViewItem::Middle) {
        margins.setRight(0);
    }
    if ((reverse && option->viewItemPosition == QStyleOptionViewItem::Beginning) || (!reverse && option->viewItemPosition == QStyleOptionViewItem::End)
        || option->viewItemPosition == QStyleOptionViewItem::Middle) {
        margins.setLeft(0);
    }

    return margins;
}

//______________________________________________________________________________
QPainterPath Helper::roundedPath(const QRectF &rect, Corners corners, qreal radius) const
{
    QPainterPath path;

    // simple cases
    if (corners == 0) {
        path.addRect(rect);
        return path;
    }

    if (corners == AllCorners) {
        path.addRoundedRect(rect, radius, radius);
        return path;
    }

    const QSizeF cornerSize(2 * radius, 2 * radius);

    // rotate counterclockwise
    // top left corner
    if (corners & CornerTopLeft) {
        path.moveTo(rect.topLeft() + QPointF(radius, 0));
        path.arcTo(QRectF(rect.topLeft(), cornerSize), 90, 90);

    } else {
        path.moveTo(rect.topLeft());
    }

    // bottom left corner
    if (corners & CornerBottomLeft) {
        path.lineTo(rect.bottomLeft() - QPointF(0, radius));
        path.arcTo(QRectF(rect.bottomLeft() - QPointF(0, 2 * radius), cornerSize), 180, 90);

    } else {
        path.lineTo(rect.bottomLeft());
    }

    // bottom right corner
    if (corners & CornerBottomRight) {
        path.lineTo(rect.bottomRight() - QPointF(radius, 0));
        path.arcTo(QRectF(rect.bottomRight() - QPointF(2 * radius, 2 * radius), cornerSize), 270, 90);

    } else {
        path.lineTo(rect.bottomRight());
    }

    // top right corner
    if (corners & CornerTopRight) {
        path.lineTo(rect.topRight() + QPointF(0, radius));
        path.arcTo(QRectF(rect.topRight() - QPointF(2 * radius, 0), cornerSize), 0, 90);

    } else {
        path.lineTo(rect.topRight());
    }

    path.closeSubpath();
    return path;
}

//________________________________________________________________________________________________________
bool Helper::compositingActive() const
{
    if (isX11()) {
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
        return KWindowSystem::compositingActive();
#elif __has_include(<KX11Extras>)
        return KX11Extras::compositingActive();
#endif
    }

    return true;
}

//____________________________________________________________________
bool Helper::blurAvailable() const
{
    if (qEnvironmentVariableIsSet("BREEZE_NG_ASSUME_BLUR")) {
        return true;
    }
    return compositingActive() && KWindowEffects::isEffectAvailable(KWindowEffects::BlurBehind);
}

//____________________________________________________________________
bool Helper::textShadow(const QPaintDevice *device, const QColor &text, QColor *shadow) const
{
    // On glass, text stands on whatever lies behind the window, which an application cannot see: light text over a
    // white page behind could not be read. As macOS does, a soft shadow of the opposite tone around it
    const int mode = StyleConfigData::textShadow();
    if (mode == StyleConfigData::EnumTextShadow::Never || !device || device->devType() != QInternal::Widget || _bareGlass
        || qApp->property("_breeze_ng_bare_glass").toBool()) {
        return false;
    }
    const QWidget *widget = static_cast<const QWidget *>(device);
    const QWidget *window = widget->window();
    if (!window || !window->property("_breeze_ng_glass").toBool()) {
        return false;
    }
    // an application can leave a part out (_breeze_ng_no_text_shadow on it or a parent): text there stands on fills of
    // its own (a bar of buttons with their own sheets, as Dolphin NG's), where the shadow only blurred it
    for (const QWidget *it = widget; it && it != window; it = it->parentWidget()) {
        if (it->property("_breeze_ng_no_text_shadow").toBool()) {
            return false;
        }
    }
    const bool light = text.lightnessF() > 0.5;
    if (mode == StyleConfigData::EnumTextShadow::LowContrast) {
        // what is behind the window cannot be seen: the worst case, a white window behind light text (a black one behind
        // dark text), seen through the glass's colour at its opacity; a shadow only where that falls below 4.5:1
        auto luminance = [](const QColor &c) {
            auto linear = [](qreal v) {
                return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
            };
            return 0.2126 * linear(c.redF()) + 0.7152 * linear(c.greenF()) + 0.0722 * linear(c.blueF());
        };
        const QColor sheet = window->palette().color(QPalette::Window);
        const qreal alpha = windowSheetAlpha();
        const qreal behind = light ? 1.0 : 0.0;
        const QColor ground = QColor::fromRgbF(alpha * sheet.redF() + (1 - alpha) * behind, alpha * sheet.greenF() + (1 - alpha) * behind,
                                               alpha * sheet.blueF() + (1 - alpha) * behind);
        const qreal a = luminance(text), b = luminance(ground);
        const qreal contrast = (qMax(a, b) + 0.05) / (qMin(a, b) + 0.05);
        if (contrast >= 4.5) {
            return false;
        }
    }
    *shadow = light ? QColor(0, 0, 0) : QColor(255, 255, 255);
    return true;
}

//____________________________________________________________________
bool Helper::hasAlphaChannel(const QWidget *widget) const
{
    return compositingActive() && widget && widget->testAttribute(Qt::WA_TranslucentBackground);
}

//______________________________________________________________________________________

QPixmap Helper::coloredIcon(const QIcon &icon, const QPalette &palette, const QSize &size, qreal devicePixelRatio, QIcon::Mode mode, QIcon::State state)
{
    const QPalette activePalette = KIconLoader::global()->customPalette();
    const bool changePalette = activePalette != palette;
    if (changePalette) {
        KIconLoader::global()->setCustomPalette(palette);
    }
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const QPixmap pixmap = icon.pixmap(size, devicePixelRatio, mode, state);
#else
    Q_UNUSED(devicePixelRatio);
    const QPixmap pixmap = icon.pixmap(size, mode, state);
#endif
    if (changePalette) {
        if (activePalette == QPalette()) {
            KIconLoader::global()->resetPalette();
        } else {
            KIconLoader::global()->setCustomPalette(activePalette);
        }
    }
    return pixmap;
}

bool Helper::shouldDrawToolsArea(const QWidget *widget) const
{
    if (!widget) {
        return false;
    }
    static bool isAuto = false;
    static QString borderSize;
    if (!_cachedAutoValid) {
        KConfigGroup kdecorationGroup(_kwinConfig->group(QStringLiteral("org.kde.kdecoration2")));
        isAuto = kdecorationGroup.readEntry("BorderSizeAuto", true);
        borderSize = kdecorationGroup.readEntry("BorderSize", "Normal");
        _cachedAutoValid = true;
    }
    if (isAuto) {
        auto window = widget->window();
        if (qobject_cast<const QDialog *>(widget)) {
            return true;
        }
        if (window) {
            auto handle = window->windowHandle();
            if (handle) {
                auto toolbar = qobject_cast<const QToolBar *>(widget);
                if (toolbar) {
                    if (toolbar->isFloating()) {
                        return false;
                    }
                }
                return true;
            }
        } else {
            return false;
        }
    }
    if (borderSize != "None" && borderSize != "NoSides") {
        return false;
    }
    return true;
}

Qt::Edges Helper::menuSeamlessEdges(const QWidget *widget)
{
    if (widget) {
        auto edges = widget->property(PropertyNames::menuSeamlessEdges).value<Qt::Edges>();
        // Fallback to older property
        if (edges == Qt::Edges() && widget->property(PropertyNames::isTopMenu).toBool()) {
            edges = Qt::TopEdge;
        }
        return edges;
    }
    return Qt::Edges();
}

qreal Helper::devicePixelRatio(QPainter *painter) const
{
    return painter->device() ? painter->device()->devicePixelRatioF() : qApp->devicePixelRatio();
}
}
