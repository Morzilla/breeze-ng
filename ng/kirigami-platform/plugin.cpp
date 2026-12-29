// SPDX-License-Identifier: LGPL-2.0-or-later
// Breeze NG Aurora for Kirigami.
//
// Kirigami asks a platform plugin for the theme object of every item that wants colours, at the moment the item is
// made. This plugin carries the name of the desktop style's plugin and stands before it in the plugin path: it loads
// the real one, lets it make the theme, and (with the Aurora look on) gives the theme see-through backgrounds before
// handing it out. The pages are glass from the first frame; a window made with Qt Quick becomes see-through by its
// own means, because Kirigami's application window takes its colour from its theme.
//
//   pages, headers, every colour set but View   nothing (the window's glass shows)
//   the View set (lists, fields)                the veil of every other surface in Aurora
//   the window itself (Qt Quick windows)        the window's sheet, as the widget style paints it
//   what floats (popups, menus, dialogs, ...)   untouched: solid, as the colour scheme says
//
// BREEZE_NG_NO_QUICK=1 switches it off for an application.

#include <Kirigami/Platform/PlatformPluginFactory>
#include <Kirigami/Platform/PlatformTheme>
#include <Kirigami/Platform/Units>

#include <KConfigGroup>
#include <KSharedConfig>
#include <KWindowEffects>

#include <QAbstractItemModel>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QHash>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlListReference>
#include <QQmlProperty>
#include <QSet>
#include <QLibraryInfo>
#include <QMetaMethod>
#include <QFile>
#include <QGuiApplication>
#include <QPalette>
#include <QPluginLoader>
#include <QPointer>
#include <QQuickRenderControl>
#include <QTimer>
#include <algorithm>
#include <functional>
#include <memory>
#include <utility>
#include <vector>
#include <QElapsedTimer>
#include <QRegion>
#include <QSurfaceFormat>
#include <QWindow>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QQuickItem>
#include <QStandardPaths>
#include <QQuickPaintedItem>
#include <QSGImageNode>
#include <QSGRendererInterface>
#include <atomic>
#include <QQuickWindow>
#include <QRadialGradient>
#include <cmath>

#include <dlfcn.h>

#include "../auroralights.h"
#include "../auroraring.h"

using namespace Kirigami::Platform;

namespace
{
struct Look {
    int stamp = 0; // counts the times the settings were read again: what was painted from an older look is stale
    bool aurora = false;
    QColor sheet; // the window's glass
    QColor veil; // what lists stand on
    QColor ground; // everything else: nothing, in the window's own colour
    bool dark = true;
    int body = 60; // settings of Breeze NG (breezengrc); resolved in colours(): the setting, or the scheme's preset
    int bodySet = -1; // as set (-1: the preset, 60 on a dark scheme and 40 on a light one)
    int sidebar = 40; // the sidebars' own opacity (AuroraSidebarOpacity), resolved in colours() as the widget style does
    int sidebarSet = -1; // as set (-1: the preset, 50 on a dark scheme and 40 on a light one)
    int panel = 5;
    bool lightGlass = false; // "Breeze NG Aurora Light"
    bool cornerLights = true; // AuroraCornerLights
    qreal lights = 1.0; // strength of the lights behind the window
    qreal accentStrength = 1.0, secondStrength = 1.0; // each colour's own (AuroraAccentStrength, AuroraSecondStrength)
    int grain = 30; // the grain over them
    int thickness = 0; // the thickness of the glass (AuroraThickness, see ng/auroralights.h)
    bool dim = true; // windows in the background dim their lights
    QColor second; // the second light, if the user chose its colour
    bool accentRight = false; // the accent's light from the top right, the second light from the top left
    bool fullSelection = false; // selections in the full accent with white text
    bool accentTint = true; // the text tinged by the accent, as the widget style's palette (Breeze NG's AccentTint)
    int plasmaPanel = 85; // the density of Plasma's panel (AuroraPlasmaPanel)
    int panelCorners = 14; // the radius of the panel's corners (AuroraPanelCorners: 6, 9, 14 or 18; make-plasma-style.py PANEL_RADII)
    bool panelInk = false; // the programs' icons on the panel in its text's one colour (AuroraPanelIcons=ink), where they are line drawings
    int sliderStyle = 0; // [Style] SliderStyle: 0 full, 1 small sliders and switches, 2 slim sliders
    int ring = 1; // how rings are drawn (AuroraRing: 0 plain, 1 gradient, 2 glow, 3 ticks)
    int accentText = 0; // titles in the accent (Breeze NG's AccentText: 1 accent, 2 gradient titles, 3 secondary titles too)
    QColor onSelection; // text on a selection, where it is not the scheme's own
    QColor listSheet; // a selected row of a list: the light sheet of the accent (dark schemes: the accent, see-through)
};

// Does qqc2-desktop-style draw a selected row of a list through the widget style (then Breeze NG's light sheet of the
// accent, KDE Frameworks 6.31 here), or as a rectangle of the full highlight colour (6.24, Kubuntu 26.04)? Read once
// from its QML. With the rectangle, the deep accent as the text of a selection was unreadable on the full accent
// (System Settings' sidebar): the rectangle takes the light sheet instead, as in Dolphin NG's sidebar.
bool listRowsStyled()
{
    static const bool styled = [] {
        const QStringList bases = QStringList{QLibraryInfo::path(QLibraryInfo::QmlImportsPath)} + qEnvironmentVariable("QML2_IMPORT_PATH").split(QLatin1Char(':'), Qt::SkipEmptyParts);
        for (const QString &base : bases) {
            QFile file(base + QStringLiteral("/org/kde/desktop/private/DefaultListItemBackground.qml"));
            if (file.open(QIODevice::ReadOnly)) {
                return file.readAll().contains("elementType: \"item\"");
            }
        }
        return true; // (not found: as on the newer Frameworks)
    }();
    return styled;
}

// The text of a theme tinged by the accent, as Style::polish(QPalette) tinges the widgets' text: near black leaning to
// the accent's hue (a light one only a hint). Kirigami takes its text from the colour scheme, not from the style's
// palette: in System Settings' sidebar the text was the scheme's grey beside the tinged text of Dolphin NG's.
// BREEZE_NG_TINTED_TEXT=0 leaves it, as in the widget style.
// AccentText 2 ("in an Aurora gradient") for a Kirigami title: a Text item takes no gradient as its colour, so the
// heading is drawn through a layer whose effect is a LinearGradient of Qt5Compat.GraphicalEffects, masked by the text
// itself, across the width of the text, from the accent to Aurora's second light, as the widget style's titles. (A layer:
// an item laid over the heading went into its ColumnLayout as one more row; the effect of a layer is left out of
// layouts.) Without Qt5Compat the heading keeps its plain colour.
void titleGradient(QQuickItem *heading, const QColor &first, const QColor &second)
{
    QPointer<QQuickItem> guard(heading);
    QTimer::singleShot(0, heading, [guard, first, second] {
        if (!guard) {
            return;
        }
        const bool had = guard->property("_breeze_ng_title_gradient").toBool();
        if (!first.isValid()) {
            if (had) {
                QQmlProperty::write(guard, QStringLiteral("layer.enabled"), false);
                guard->setProperty("_breeze_ng_title_gradient", QVariant());
            }
            return;
        }
        QQmlEngine *engine = qmlEngine(guard);
        if (!engine) {
            return;
        }
        // one holder per engine and pair of colours: a QML object whose property is the effect's component (a
        // component made from C++ has no creation context, and the layer, creating the effect in it, crashed)
        static QHash<QString, QObject *> holders;
        const QString key = QString::number(quintptr(engine)) + first.name() + second.name();
        QObject *holder = holders.value(key);
        if (!holder) {
            QQmlComponent maker(engine);
            maker.setData(QStringLiteral(R"(
import QtQuick
import Qt5Compat.GraphicalEffects
QtObject {
    property Component effect: Component {
        LinearGradient {
            start: Qt.point(0, 0)
            end: Qt.point(Math.max(1, Math.min(width, source && source.sourceItem && source.sourceItem.contentWidth > 0 ? source.sourceItem.contentWidth : width)), 0)
            gradient: Gradient {
                GradientStop { position: 0.0; color: "%1" }
                GradientStop { position: 1.0; color: "%2" }
            }
        }
    }
}
)").arg(first.name(), second.name()).toUtf8(), QUrl(QStringLiteral("breeze-ng:/TitleGradient.qml")));
            if (!maker.isReady()) {
                return; // (no Qt5Compat.GraphicalEffects: the plain colour stays)
            }
            holder = maker.create(engine->rootContext());
            if (!holder) {
                return;
            }
            holder->setParent(engine);
            holders.insert(key, holder);
            QObject::connect(holder, &QObject::destroyed, [key] {
                holders.remove(key);
            });
        }
        auto component = holder->property("effect").value<QQmlComponent *>();
        if (!component) {
            return;
        }
        if (guard->property("_breeze_ng_shadow").toBool()) { // (the halo off: it would be masked into the gradient)
            guard->setProperty("style", 0);
            guard->setProperty("_breeze_ng_shadow", false);
        }
        QQmlProperty::write(guard, QStringLiteral("layer.effect"), QVariant::fromValue(component), qmlContext(guard));
        QQmlProperty::write(guard, QStringLiteral("layer.enabled"), true, qmlContext(guard));
        guard->setProperty("_breeze_ng_title_gradient", true);
    });
}

// a Kirigami.Heading, or a type made from one (Plasma's notifications draw their title with Summary, a Heading)
bool isHeading(const QObject *object)
{
    for (const QMetaObject *meta = object ? object->metaObject() : nullptr; meta; meta = meta->superClass()) {
        if (QByteArray(meta->className()).startsWith("Heading")) {
            return true;
        }
    }
    return false;
}

// AccentText for a title: only a Kirigami.Heading of level 1, the title of a page, takes the accent (as the widget
// style, Helper::accentTitleColor), or Aurora's gradient through titleGradient. Every other heading is text:
// FormLayout's labels ("General:") are headings of level 5. The surfaces of the window's own colours only: not the
// dark ones of a light scheme (Complementary), not the text of a selection or a tooltip. True when the theme is a title's.
bool titleText(PlatformTheme *theme, int accentText, const QColor &secondLight, bool dark)
{
    const QObject *owner = theme->parent();
    const int headingLevel = (owner && owner->property("level").isValid()) ? owner->property("level").toInt() : 1;
    // (AccentText 3: the secondary titles too, headings down to level 4: a section's title, a list's header, the name
    // in the launcher, a notification's title. Level 5 stays text: FormLayout's labels)
    if (accentText <= 0 || !owner || headingLevel > (accentText == 3 ? 4 : 1) || !isHeading(owner)
        || !(theme->colorSet() == PlatformTheme::Window || theme->colorSet() == PlatformTheme::View || theme->colorSet() == PlatformTheme::Header)) {
        return false;
    }
    const QColor accent = QGuiApplication::palette().color(QPalette::Active, QPalette::Highlight);
    const qreal hue = accent.hslHueF() < 0 ? 0.58 : accent.hslHueF();
    const QColor colour = accentText >= 2 ? (dark ? QColor::fromHslF(hue, 0.90, 0.78) : QColor::fromHslF(hue, 0.70, 0.38))
                                          : (dark ? QColor::fromHslF(hue, 0.80, 0.90) : QColor::fromHslF(hue, 0.62, 0.31));
    if (auto heading = qobject_cast<QQuickItem *>(const_cast<QObject *>(owner))) {
        if (accentText >= 2) {
            // (the second light: the user's colour, or the hue next to the accent's, as Helper::accentTitleBrush)
            const qreal hue2 = (secondLight.isValid() && secondLight.hslHueF() >= 0) ? secondLight.hslHueF() : std::fmod(hue + 0.17, 1.0);
            titleGradient(heading, colour, dark ? QColor::fromHslF(hue2, 0.85, 0.80) : QColor::fromHslF(hue2, 0.62, 0.45));
        } else {
            titleGradient(heading, QColor(), QColor());
        }
    }
    if (theme->textColor() != colour) {
        theme->setCustomTextColor(colour);
    }
    theme->setProperty("_breeze_ng_tinted", true);
    return true;
}

// the gradient of a heading that is no longer a title (its level changed, the option is off, a grey accent)
void dropGradient(PlatformTheme *theme)
{
    if (auto heading = qobject_cast<QQuickItem *>(theme->parent()); heading && heading->property("_breeze_ng_title_gradient").toBool()) {
        titleGradient(heading, QColor(), QColor());
    }
}

// a theme whose text is left as it is (AccentTint off): only the titles take AccentText
void titleOnly(PlatformTheme *theme, int accentText, const QColor &secondLight)
{
    const QPalette palette = QGuiApplication::palette();
    const QColor accent = palette.color(QPalette::Active, QPalette::Highlight);
    const bool dark = palette.color(QPalette::Window).lightnessF() < 0.5;
    if (accent.hslSaturationF() >= 0.15 && qEnvironmentVariable("BREEZE_NG_TINTED_TEXT") != QLatin1String("0") && titleText(theme, accentText, secondLight, dark)) {
        return;
    }
    dropGradient(theme);
    if (theme->property("_breeze_ng_tinted").toBool()) {
        theme->setCustomTextColor();
        theme->setProperty("_breeze_ng_tinted", QVariant());
    }
}

bool qtGlassFixed(); // (below: Breeze NG's Qt Gui with the glass blending fixed)
bool glassRight(const QQuickWindow *window); // (below: what this view paints see-through comes out as it should)

void tintText(PlatformTheme *theme, int accentText, const QColor &secondLight)
{
    // (an icon of a button that is on has its text colour set by checkedIcon: left to it)
    if (theme->property("_breeze_ng_checked_icon").toBool()) {
        return;
    }
    // the tinge set here before is dropped whenever the theme no longer takes it (its colour set changed to one that
    // is not tinged, as Complementary: the dark text of a light window stayed on its dark surface)
    auto release = [theme] {
        dropGradient(theme);
        if (theme->property("_breeze_ng_tinted").toBool()) {
            theme->setCustomTextColor();
            theme->setProperty("_breeze_ng_tinted", QVariant());
        }
    };
    const QPalette palette = QGuiApplication::palette();
    const QColor accent = palette.color(QPalette::Active, QPalette::Highlight);
    if (accent.hslSaturationF() < 0.15 || qEnvironmentVariable("BREEZE_NG_TINTED_TEXT") == QLatin1String("0")) {
        release();
        return;
    }
    const bool dark = palette.color(QPalette::Window).lightnessF() < 0.5;
    if (titleText(theme, accentText, secondLight, dark)) {
        return;
    }
    dropGradient(theme);
    // (titles in Aurora's gradient: the rest of the text plain, as the widget style leaves its palette)
    if (accentText >= 2) {
        release();
        return;
    }
    QPalette::ColorRole role;
    switch (theme->colorSet()) {
    case PlatformTheme::View:
        role = QPalette::Text;
        break;
    case PlatformTheme::Button:
        role = QPalette::ButtonText;
        break;
    case PlatformTheme::Window:
    case PlatformTheme::Header:
        role = QPalette::WindowText;
        break;
    default:
        release();
        return;
    }
    // (from the palette, not from the theme's own colour: read back right after a change it was not there yet, and the
    // text came out empty. In an application of widgets the palette is the style's, already tinged: tinging is the same)
    const QColor text = palette.color(QPalette::Active, role);
    if (!text.isValid() || text.alpha() < 128 || text.hslSaturationF() > 0.35) {
        release(); // (coloured text is left as it is)
        return;
    }
    if (text.lightnessF() >= 0.5) {
        release(); // (the light text of a dark scheme stays white, as the widget style leaves it)
        return;
    }
    // A Qt Quick view inside a window of widgets (System Settings' sidebar and pages) is drawn into a picture of its
    // own with an alpha channel, where text gets plain greyscale smoothing, no sub-pixel one: the same word in the same
    // colour had 16 % more ink there than in Discover's own window (measured on a screenshot, 2026-12-03: 257 against
    // 221), and read as bold beside it. The dark text of a light scheme is that much lighter there.
    qreal lightness = text.lightnessF();
    // (not where the glass is right, glassRight: the heaviness was the view's opacity added to the window's)
    if (const auto *item = qobject_cast<const QQuickItem *>(theme->parent()); item && item->window() && item->window()->inherits("QQuickWidgetOffscreenWindow") && !glassRight(item->window())) {
        lightness += (1.0 - lightness) * 0.16;
    }
    // (for a comparison: the tinted text's lightness set outright, BREEZE_NG_TEXT_LIGHTNESS=0.17)
    if (const QByteArray set = qgetenv("BREEZE_NG_TEXT_LIGHTNESS"); !set.isEmpty()) {
        lightness = qBound(0.0, set.toDouble(), 0.49);
    }
    QColor tinted = QColor::fromHslF(accent.hslHueF(), 0.24, lightness);
    tinted.setAlphaF(text.alphaF());
    if (theme->textColor() != tinted) {
        theme->setCustomTextColor(tinted);
    }
    theme->setProperty("_breeze_ng_tinted", true);
}

// The colours that depend on the palette, worked out when they are used: the plugin is made very early (at login,
// the first application was seen to get a light grey sheet: the palette of the colour scheme was not there yet).
void colours(Look &look)
{
    const QColor window = QGuiApplication::palette().color(QPalette::Window);
    const bool dark = window.lightnessF() < 0.5;
    look.dark = dark;
    look.body = look.bodySet < 0 ? (dark ? 60 : 40) : qBound(10, look.bodySet, 100); // (as Helper::auroraBodyOpacity)
    look.sidebar = look.sidebarSet < 0 ? (dark ? 50 : 40) : qBound(0, look.sidebarSet, 100);
    look.sheet = window;
    look.sheet.setAlphaF(qBound(10, look.body - ((dark && look.lightGlass) ? 22 : 0), 100) / 100.0); // as Helper::windowSheetAlpha in the widget style
    // Some components take a background colour and make it solid, or mix it with the text colour: "nothing" is the
    // window's colour with no alpha. The veil is ink, as in the widget style.
    look.ground = window;
    look.ground.setAlpha(0);
    // (light schemes: frost, white and denser, as Helper::auroraVeilColor: black ink on light glass read as grey)
    look.veil = QColor(255, 255, 255);
    if (!dark && look.accentTint) {
        // (frost with a tinge of the accent, 12 %, as Helper::auroraVeilColor and Dolphin NG's ngAuroraFrost: plain
        // white, the sidebars of Discover and System Settings were white slabs beside Dolphin NG's tinted one)
        const QColor highlight = QGuiApplication::palette().color(QPalette::Active, QPalette::Highlight);
        if (highlight.hslSaturationF() >= 0.15) {
            const qreal t = 0.12;
            look.veil = QColor::fromRgbF(1.0 - t + t * highlight.redF(), 1.0 - t + t * highlight.greenF(), 1.0 - t + t * highlight.blueF());
        }
    }
    look.veil.setAlphaF(dark ? look.panel / 100.0 : qMin(look.panel / 100.0 * 0.75 * 8.8, 0.92));
    // a selected row is a light sheet of the accent: on a light scheme its text is the deep accent, not white
    look.onSelection = QColor();
    if (!dark && !look.fullSelection) {
        const QColor highlight = QGuiApplication::palette().color(QPalette::Active, QPalette::Highlight);
        look.onSelection = QColor::fromHslF(highlight.hslHueF() < 0 ? 0.58 : highlight.hslHueF(), (highlight.hslSaturationF() < 0.15 ? highlight.hslSaturationF() : qBound(0.55, highlight.hslSaturationF() * 1.3, 0.90)), 0.38);
    }
    // (as Helper::auroraSelection in the widget style: white at 0.55 with the accent at 0.22 over it, as one colour)
    {
        const QColor highlight = QGuiApplication::palette().color(QPalette::Active, QPalette::Highlight);
        const QColor accent = QColor::fromHslF(highlight.hslHueF() < 0 ? 0.58 : highlight.hslHueF(),
                                               (highlight.hslSaturationF() < 0.15 ? highlight.hslSaturationF() : qBound(0.55, highlight.hslSaturationF() * 1.3, 0.90)),
                                               dark ? 0.66 : 0.52);
        if (dark) {
            look.listSheet = accent;
            look.listSheet.setAlphaF(0.34);
        } else {
            const qreal a = 0.22, w = 0.55 * (1.0 - a), alpha = w + a;
            look.listSheet = QColor::fromRgbF((w + accent.redF() * a) / alpha, (w + accent.greenF() * a) / alpha, (w + accent.blueF() * a) / alpha, alpha);
        }
    }
}

Look readLook()
{
    Look look;
    if (qEnvironmentVariableIsSet("BREEZE_NG_NO_QUICK")) {
        return look;
    }
    // the look is the window decoration's theme, as the widget style reads it; and the widget style must be Breeze NG
    const QString theme = KSharedConfig::openConfig(QStringLiteral("kwinrc"))->group(QStringLiteral("org.kde.kdecoration2")).readEntry("theme", QString());
    const QString style = KSharedConfig::openConfig()->group(QStringLiteral("KDE")).readEntry("widgetStyle", QString());
    look.aurora = theme.startsWith(QLatin1String("Breeze NG Aurora"), Qt::CaseInsensitive) && style.compare(QLatin1String("breezeng"), Qt::CaseInsensitive) == 0;
    const bool lightGlass = theme.endsWith(QLatin1String("Light"), Qt::CaseInsensitive);
    if (!look.aurora) {
        return look;
    }
    const KConfigGroup common = KSharedConfig::openConfig(QStringLiteral("breezengrc"))->group(QStringLiteral("Common"));
    look.bodySet = common.readEntry("AuroraBodyOpacity", -1);
    look.sidebarSet = common.readEntry("AuroraSidebarOpacity", -1);
    look.panel = qBound(0, common.readEntry("AuroraPanelVeil", 5), 40);
    look.lightGlass = lightGlass;
    look.lights = qBound(0, common.readEntry("AuroraLights", 100), 180) / 100.0;
    look.accentStrength = qBound(0, common.readEntry("AuroraAccentStrength", 100), 200) / 100.0;
    look.secondStrength = qBound(0, common.readEntry("AuroraSecondStrength", 100), 200) / 100.0;
    look.grain = qBound(0, common.readEntry("AuroraGrain", 30), 100);
    look.thickness = qBound(0, common.readEntry("AuroraThickness", 0), 100);
    look.dim = common.readEntry("AuroraDimInactive", true);
    look.fullSelection = common.readEntry("AuroraFullSelection", false);
    look.accentTint = common.readEntry("AccentTint", true);
    look.accentText = qBound(0, common.readEntry("AccentText", 0), 3);
    look.plasmaPanel = qBound(0, common.readEntry("AuroraPlasmaPanel", 85), 100);
    {
        const int corners = common.readEntry("AuroraPanelCorners", 14);
        look.panelCorners = corners <= 6 ? 6 : corners <= 9 ? 9 : corners <= 14 ? 14 : 18;
    }
    look.panelInk = common.readEntry("AuroraPanelIcons", QString()) == QLatin1String("ink");
    look.ring = qBound(0, common.readEntry("AuroraRing", 1), 3);
    look.sliderStyle = qBound(0, KSharedConfig::openConfig(QStringLiteral("breezengrc"))->group(QStringLiteral("Style")).readEntry("SliderStyle", 0), 2);
    const QString secondAccent = common.readEntry("AuroraSecondAccent", QString());
    look.second = secondAccent.isEmpty() ? QColor() : QColor(secondAccent);
    look.accentRight = common.readEntry("AuroraAccentRight", false);
    look.cornerLights = common.readEntry("AuroraCornerLights", true);
    colours(look);
    return look;
}

// what floats over the page keeps the solid colours of the scheme; a drawer that stays open beside the page (not
// modal) is a sidebar: glass, like the page (its items sit inside popup items too: the drawer decides)
bool floats(const QObject *object)
{
    bool floating = false;
    for (int depth = 0; object && depth < 64; object = object->parent(), ++depth) {
        // (a window of its own, though made inside something that floats, does not: System Monitor's "Configure Columns"
        // had solid bands on its glass)
        if (object->inherits("QQuickWindow") && !object->inherits("PlasmaQuick::Dialog") && !object->inherits("PlasmaQuick::PlasmaWindow") && !object->inherits("QQuickPopupWindow")) {
            return floating;
        }
        // (by what it is as well as by its name: a dialog made in a file of its own is a type of that file's name,
        // the printers' "CUPS Server Settings" is a Kirigami.Dialog called Global, and it was left as glass over the
        // page, the page's text showing through it; 2026-12-21)
        const QByteArray name = object->metaObject()->className();
        // (a menu opened from a sidebar is a child of it, but lies over the page: KDE's System Monitor's, which had the
        // page showing through it; 2026-12-22)
        if (object->inherits("QQuickMenu")) {
            return true;
        }
        if (name.contains("Drawer") || object->inherits("QQuickDrawer")) {
            const QVariant modal = object->property("modal");
            if (modal.isValid()) {
                return modal.toBool();
            }
            floating = true;
        } else if (name.contains("Popup") || name.contains("Dialog") || name.contains("Menu") || name.contains("ToolTip") || name.contains("Overlay") || name.contains("Sheet")
                   || object->inherits("QQuickPopup")) {
            floating = true;
        }
    }
    return floating;
}

// an item of the View set inside another one already stands on its veil: a second veil would make it lighter
bool onVeil(const QObject *owner)
{
    for (const QObject *object = owner ? owner->parent() : nullptr; object; object = object->parent()) {
        const auto children = object->children();
        for (const QObject *child : children) {
            const int kind = child->inherits("Kirigami::Platform::PlatformTheme") ? child->property("_breeze_ng_glass").toInt() : 0;
            if (kind == 1 || kind == 5) {
                return true;
            }
        }
    }
    return false;
}

// the grain of Aurora: a tile of faint light and dark specks
const QPixmap &auroraGrainTile(int grain)
{
    static QPixmap tile;
    static int tileGrain = -1;
    if (tile.isNull() || tileGrain != grain) {
        tileGrain = grain;
        const int reach = 2 + grain / 10;
        QImage image(128, 128, QImage::Format_ARGB32_Premultiplied);
        quint32 seed = 0x9e3779b9u;
        for (int y = 0; y < image.height(); ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < image.width(); ++x) {
                seed ^= seed << 13;
                seed ^= seed >> 17;
                seed ^= seed << 5;
                const int value = int(seed % quint32(2 * reach + 1)) - reach;
                line[x] = value >= 0 ? qPremultiply(qRgba(255, 255, 255, value)) : qPremultiply(qRgba(0, 0, 0, -value));
            }
        }
        tile = QPixmap::fromImage(image);
    }
    return tile;
}

// The lights of Aurora (and the window's sheet, when asked) over a rectangle: AuroraBackdrop behind a Qt Quick
// window, PlasmaLights over the sheet of a Plasma popup
void paintAuroraLights(QPainter *painter, const QRectF &rect, Look &m_look, bool active, bool sheet, bool quick = false)
{
    colours(m_look); // (with the palette of now)
    if (sheet) {
        painter->fillRect(rect, m_look.sheet); // the window's glass
    }
    // (computed pixel by pixel and dithered over the sheet, as the widget style's: filled as gradients the lights
    // showed rings of different hues. See ng/auroralights.h)
    QList<QColor> washes;
    QList<BreezeNg::AuroraLight> lights;
    const qreal strength = (m_look.dark ? 1.0 : 0.95) * ((active || !m_look.dim) ? 1.0 : 0.6) * m_look.lights;
    if (strength > 0.0) {
        const QColor highlight = QGuiApplication::palette().color(QPalette::Active, QPalette::Highlight);
        const qreal hue = highlight.hslHueF() < 0 ? 0.58 : highlight.hslHueF();
        const qreal saturation = (highlight.hslSaturationF() < 0.15 ? highlight.hslSaturationF() : qBound(0.60, highlight.hslSaturationF() * 1.4, 0.95));
        // (as Helper::renderAuroraLights: 0.76 / 0.78 on light schemes. This copy had stayed at 0.90, nearly white
        // lights, and a Qt Quick window came out lighter and plainer than its own title bar)
        const QColor accent = QColor::fromHslF(hue, saturation, (m_look.dark) ? 0.62 : 0.76);
        QColor second = QColor::fromHslF(std::fmod(hue + 0.17, 1.0), saturation, (m_look.dark) ? 0.64 : 0.78);
        if (m_look.second.isValid()) {
            second = QColor::fromHslF(m_look.second.hslHueF() < 0 ? hue : m_look.second.hslHueF(), (m_look.second.hslSaturationF() < 0.15 ? m_look.second.hslSaturationF() : qBound(0.60, m_look.second.hslSaturationF() * 1.4, 0.95)), (m_look.dark) ? 0.64 : 0.78);
        }
        const qreal radius = qBound(260.0, rect.width() * 0.55, 620.0);
        if (!m_look.dark) { // (as Helper::renderAuroraLights: the wash of the accent on light schemes)
            washes.append(QColor(255, 255, 255, qMin(120, 2 * m_look.body))); // (as the widget style: with the body's opacity)
            QColor wash = accent;
            wash.setAlphaF(qMin(1.0, 0.10 * strength));
            washes.append(wash);
        }
        if (m_look.cornerLights) { // (the corners' lights off: the sheet, the wash and the grain only)
            lights.append({m_look.accentRight ? rect.topRight() : rect.topLeft(), radius, accent, 0.52 * m_look.accentStrength * strength}); // (as the widget style)
            lights.append({m_look.accentRight ? rect.topLeft() : rect.topRight(), radius * 0.8, second, 0.36 * m_look.secondStrength * strength});
            lights.append({m_look.accentRight ? rect.bottomLeft() : rect.bottomRight(), radius * 0.9, accent, 0.32 * m_look.accentStrength * strength});
        }
    }
    if (quick) {
        // (a window being resized: the lights as gradients, each copied from a small picture of its own. The fine way
        // computes every pixel of the window, a tenth of a second and more for a large one, at every step)
        for (const QColor &wash : std::as_const(washes)) {
            painter->fillRect(rect, wash);
        }
        for (const BreezeNg::AuroraLight &light : std::as_const(lights)) {
            BreezeNg::paintAuroraLightQuick(painter, rect, light.centre, light.radius, light.colour, light.alpha);
        }
        if (m_look.grain > 0) {
            painter->fillRect(rect, QBrush(BreezeNg::auroraGrainImage(m_look.grain))); // (the tile from rect's own corner, which is the painter's origin here)
        }
        return;
    }
    // (over the sheet just painted when there is one; over a Plasma popup's own background, which is not ours to know)
    BreezeNg::paintAuroraLights(painter, rect, sheet ? m_look.sheet : QColor(), washes, lights, m_look.grain);
}

// A window's change of focus, told to its themes after the window has been painted in its new state.
//
// The desktop style's theme connects every theme object to its window's activeChanged, and lays the colours of the
// other group (active, inactive) the moment the focus changes: every binding on a colour of every item is worked out
// again, at once, before anything is painted. System Settings has some 6400 theme objects: a tenth of a second
// (96 to 111 ms, measured) in which the window still showed the lights of its old state under a title bar that had
// changed already, at every change of focus (2026-12-15). The lights are painted first, then the colours are laid:
// the themes are told by this object, one for each window, a moment after the backdrop has been painted, or after
// a while if nothing was.
class LateActivation : public QObject
{
    Q_OBJECT
public:
    static LateActivation *of(QWindow *window)
    {
        if (auto late = window->findChild<LateActivation *>(QString(), Qt::FindDirectChildrenOnly)) {
            return late;
        }
        return new LateActivation(window);
    }
    // (painted in the new state: the frame is on its way, the colours can follow. Called in the windows' thread)
    static void painted(QWindow *window)
    {
        auto late = window ? window->findChild<LateActivation *>(QString(), Qt::FindDirectChildrenOnly) : nullptr;
        if (late && late->m_waiting) {
            late->m_waiting = false;
            late->m_timer.start(12); // (the frame composed and handed over: a QQuickWidget's goes through its window's)
        }
    }
    static std::atomic<int> s_waiting; // windows waiting for their paint (read where the backdrop is painted)

Q_SIGNALS:
    void told();

private:
    explicit LateActivation(QWindow *window)
        : QObject(window)
    {
        m_timer.setSingleShot(true);
        connect(&m_timer, &QTimer::timeout, this, [this] {
            if (m_counted) {
                m_counted = false;
                --s_waiting;
            }
            m_waiting = false;
            Q_EMIT told();
        });
        connect(window, &QWindow::activeChanged, this, [this] {
            m_waiting = true;
            if (!m_counted) {
                m_counted = true;
                ++s_waiting;
            }
            m_timer.start(70); // (nothing painted: a window with no backdrop, or hidden)
        });
    }
    ~LateActivation() override
    {
        if (m_counted) {
            --s_waiting;
        }
    }
    QTimer m_timer;
    bool m_waiting = false;
    bool m_counted = false;
};
std::atomic<int> LateActivation::s_waiting = 0;

// The lights and the grain of Aurora behind the content of a Qt Quick window, as the widget style paints them in its
// windows (Helper::renderAuroraLights) and the window decoration in the title bar: the same centres, so that the
// title bar and the window are one sheet.
// The sidebars of a Qt Quick application's window (a page or a drawer along an edge of it, narrow and tall), whose glass
// the window's backdrop paints at the sidebars' own opacity (AuroraSidebarOpacity), as the widget style does for the
// sidebars of windows of widgets and Dolphin NG for its panels: System Monitor's sidebar stood on the window's full
// glass, denser than System Settings' beside it ("perché le due sidebar hanno opacità differenti?", 2026-12-22)
QHash<QQuickWindow *, QList<QPointer<QQuickItem>>> &windowSides()
{
    static QHash<QQuickWindow *, QList<QPointer<QQuickItem>>> sides;
    return sides;
}

// where an item is a sidebar of this window: along its left or right edge, at most two fifths of its width, at least half
// of its height. Nothing for any other item, a hidden one, or one that is no longer in this window
QRectF windowSideRect(const QQuickItem *item, const QQuickWindow *window)
{
    if (!item || !window || item->window() != window || !item->isVisible() || window->width() <= 0) {
        return QRectF();
    }
    const QRectF at = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
    const bool edge = at.left() <= 2 || at.right() >= window->width() - 2;
    const bool side = edge && at.width() > 0 && at.width() <= window->width() * 0.4 && at.height() >= window->height() * 0.5;
    return side ? at : QRectF();
}

class AuroraBackdrop : public QQuickPaintedItem
{
public:
    AuroraBackdrop(QQuickWindow *window, Look *look, QObject *notifier)
        : QQuickPaintedItem(window->contentItem())
        , m_window(window)
        , m_look(look)
    {
        setZ(-100000);
        setAntialiasing(false);
        // (a window that is the active one already when its backdrop is made, the first themed item coming late,
        // is not "just opened, not yet told": it dims as soon as it loses the focus; a review's finding)
        m_new = !window->isActive();
        QObject::connect(notifier, SIGNAL(changed()), this, SLOT(update()));
        auto fit = [this] {
            setSize(QSizeF(m_window->width(), m_window->height()));
            update();
        };
        // A window being resized: painted the quick way at every step, and the fine way once the size has stayed for
        // a third of a second. The fine way computes every pixel of the window: at every step of a resize, a Qt
        // Quick window (Discover, System Settings) followed the pointer at a few frames a second (2026-12-10)
        m_settle.setSingleShot(true);
        m_settle.setInterval(330);
        connect(&m_settle, &QTimer::timeout, this, [this] {
            m_quick = false;
            update();
        });
        auto resized = [this, fit] {
            m_quick = true;
            m_settle.start();
            fit();
        };
        connect(window, &QWindow::widthChanged, this, resized);
        connect(window, &QWindow::heightChanged, this, resized);
        connect(window, &QWindow::activeChanged, this, [this] {
            if (m_window->isActive()) {
                m_new = false;
            }
            update();
        });
        // A window that has just opened is painted as the active one until it is known not to be: it is told that it
        // has the focus some time after its first frames (Discover: first frame at 0.52 s, active at 1.35 s), and
        // meanwhile its lights were the dimmed ones of a window in the background, under a title bar that had the
        // full ones already: a body darker than its title bar for most of a second, 2026-12-15.
        QTimer::singleShot(2500, this, [this] {
            if (m_new.exchange(false) && !m_window->isActive()) {
                update();
            }
        });
        fit();
    }

    // Painted again if this item is a sidebar elsewhere than where it was last painted as one, is one now, or is none
    // any more: hidden, gone, or in another window. Compared with what was painted, not with an earlier look at the
    // item: a window made wider turns a page into a sidebar with no change of the item. (Any veiled list or card of a
    // page is asked about, and each repaint is a picture as large as the window.)
    void checkSide(const QQuickItem *item)
    {
        if (windowSideRect(item, m_window) != m_paintedSides.value(item)) {
            update();
        }
    }

    void paint(QPainter *painter) override
    {
        if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_QUICK")) {
            qWarning("breeze-ng kirigami: backdrop painted %.0fx%.0f, active %d, new %d, quick %d", width(), height(), int(m_window->isActive()), int(m_new.load()), int(m_quick.load()));
        }
        const bool active = m_window->isActive() || m_new;
        if (LateActivation::s_waiting > 0) {
            // (the themes of this window wait for this paint to lay the colours of its new state: see LateActivation.
            // This may be the thread that renders)
            QMetaObject::invokeMethod(this, [this] {
                QWindow *shown = QQuickRenderControl::renderWindowFor(m_window);
                LateActivation::painted(shown ? shown : m_window);
            }, Qt::QueuedConnection);
        }
        if (m_quick) {
            paintAuroraLights(painter, QRectF(0, 0, width(), height()), *m_look, active, true, true);
            paintSides(painter);
            paintThickness(painter);
            return;
        }
        // The fine picture is kept, one for the window in front and one for the window in the background. It was
        // computed anew at every paint, every pixel of the window: when the focus changed the body of a Qt Quick
        // window took its new look a tenth of a second after the title bar, the time of that computing, every time
        // (2026-12-15; the widget style keeps its pictures, and its windows changed with their title bars).
        const qreal dpr = painter->device() ? painter->device()->devicePixelRatioF() : 1.0;
        const QSize pixels = (QSizeF(width(), height()) * dpr).toSize();
        if (pixels.isEmpty() || qint64(pixels.width()) * pixels.height() > 40 * 1000 * 1000) {
            paintAuroraLights(painter, QRectF(0, 0, width(), height()), *m_look, active, true, false);
            paintThickness(painter);
            return;
        }
        const qint64 made = (qint64(m_look->stamp) << 40) ^ QGuiApplication::palette().cacheKey();
        Kept &kept = m_kept[active ? 1 : 0];
        if (kept.picture.size() != pixels || kept.made != made || kept.dpr != dpr) {
            kept.picture = QImage(pixels, QImage::Format_ARGB32_Premultiplied);
            if (kept.picture.isNull()) {
                paintAuroraLights(painter, QRectF(0, 0, width(), height()), *m_look, active, true, false);
                paintThickness(painter);
                return;
            }
            kept.picture.setDevicePixelRatio(dpr);
            kept.picture.fill(Qt::transparent);
            kept.made = made;
            kept.dpr = dpr;
            QPainter own(&kept.picture);
            paintAuroraLights(&own, QRectF(0, 0, width(), height()), *m_look, active, true, false);
        }
        painter->drawImage(QPointF(0, 0), kept.picture);
        paintSides(painter);
        paintThickness(painter);
    }

private:
    // the glass under the window's sidebars at the sidebars' own opacity: thinned where it is denser than they want,
    // thickened with the window's colour where it is thinner (as Helper::renderSidebarCard in the widget style)
    void paintSides(QPainter *painter)
    {
        m_paintedSides.clear();
        const auto found = windowSides().constFind(m_window);
        if (found == windowSides().constEnd()) {
            return;
        }
        for (const QPointer<QQuickItem> &side : *found) {
            if (const QRectF at = windowSideRect(side, m_window); !at.isEmpty()) {
                m_paintedSides.insert(side, at);
            }
        }
        const qreal window = qBound(10, m_look->body - ((m_look->dark && m_look->lightGlass) ? 22 : 0), 100) / 100.0;
        const qreal wanted = m_look->sidebar / 100.0;
        if (qAbs(wanted - window) < 0.005) {
            return;
        }
        for (const QRectF &at : std::as_const(m_paintedSides)) {
            // (the edges that lie on the window's run past it: no rounding seen there)
            const qreal radius = 8;
            QRectF card = at.adjusted(at.left() <= 2 ? -radius : 0, at.top() <= 2 ? -radius : 0, at.right() >= width() - 2 ? radius : 0,
                                      at.bottom() >= height() - 2 ? radius : 0);
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing, true);
            painter->setPen(Qt::NoPen);
            painter->setClipRect(at);
            if (wanted < window) {
                painter->setCompositionMode(QPainter::CompositionMode_DestinationOut);
                painter->setBrush(QColor::fromRgbF(0, 0, 0, 1.0 - wanted / window));
            } else {
                QColor thicker = QGuiApplication::palette().color(QPalette::Window);
                thicker.setAlphaF((wanted - window) / (1.0 - window + 1e-6));
                painter->setBrush(thicker);
            }
            painter->drawRoundedRect(card, radius, radius);
            painter->restore();
        }
    }

    // the thickness of the glass over the lights (Breeze NG's AuroraThickness): under the decoration's title bar the
    // window has no top edge of its own, the title bar draws that one
    void paintThickness(QPainter *painter) const
    {
        if (m_look->thickness <= 0) {
            return;
        }
        const bool frameless = m_window->flags() & Qt::FramelessWindowHint;
        BreezeNg::paintAuroraThickness(painter, QRectF(0, 0, width(), height()), Qt::LeftEdge | Qt::RightEdge | Qt::BottomEdge | (frameless ? Qt::TopEdge : Qt::Edges()),
                                       frameless ? 40 : 0, m_look->thickness, m_look->dark, 1.0,
                                       QGuiApplication::palette().color(QPalette::Active, QPalette::Highlight), m_look->second,
                                       (m_window->windowStates() & Qt::WindowMaximized) ? 0 : 14);
    }

    QQuickWindow *m_window;
    Look *m_look; // (the plugin's own: a change of the settings reaches what is already shown)
    // the sidebars as last painted, and where. The items are only compared, never read: they may be gone. (Written
    // while the scene is synchronised, the windows' thread waiting)
    QHash<const QQuickItem *, QRectF> m_paintedSides;
    QTimer m_settle;
    std::atomic<bool> m_quick = false; // (read where the item is painted, which may be the thread that renders)
    std::atomic<bool> m_new = true; // just opened, not yet told whether it is the active window
    struct Kept {
        QImage picture;
        qint64 made = -1; // the look and the palette it was painted from
        qreal dpr = 0;
    };
    Kept m_kept[2]; // the fine picture: in the background, in front (touched only where the item is painted)
};

// the backdrop of a window asked to look again at an item that may be one of its sidebars. The item may have outlived the
// window, and while a window is taken down the backdrop may go before the item: both pointers are guarded
void repaintSide(const QQuickItem *item, const QPointer<QQuickWindow> &window)
{
    if (!window) {
        return;
    }
    const auto guard = window->property("_breeze_ng_backdrop").value<QPointer<QObject>>();
    if (auto backdrop = dynamic_cast<AuroraBackdrop *>(guard.data())) {
        backdrop->checkSide(item);
    }
}

// What the plugin lays into other people's scenes (lights, cards, sheets): taken out again before the application
// tears its windows down. Left in, plasmashell crashed now and then when it stopped (in the destruction of a system
// tray applet, an item taking leave of a window that was gone)
QList<QPointer<QQuickItem>> &injected()
{
    static QList<QPointer<QQuickItem>> items;
    return items;
}
void inject(QQuickItem *item)
{
    static bool hooked = false;
    if (!hooked) {
        hooked = true;
        QObject::connect(qApp, &QCoreApplication::aboutToQuit, qApp, [] {
            const auto items = injected();
            injected().clear();
            for (const QPointer<QQuickItem> &one : items) {
                if (one) {
                    one->setParentItem(nullptr);
                    delete one.data();
                }
            }
        }, Qt::DirectConnection);
    }
    injected().removeAll(QPointer<QQuickItem>());
    injected().append(item);
}

// The lights of Aurora in a popup of Plasma (the launcher, the system tray, the calendar, a notification), as in the
// windows: laid on the popup's own background (the Plasma style's sheet), under its content, inside its rounded
// corners. The sheet itself stays the Plasma style's.
// The panel's glass (2026-12-24, the "Vetrina" mock-up): the tint of the launcher's, from the accent's blue at the start
// to a violet next to it at the end, all along the panel, deep on a dark scheme and pale on a light one. No halos and no
// gloss (those of 2026-12-18): a flat sheet and a fine lit edge.
QLinearGradient panelTint(const QRectF &rect, const Look &look, qreal alpha)
{
    const QColor highlight = QGuiApplication::palette().color(QPalette::Active, QPalette::Highlight);
    const qreal hue = highlight.hslHueF() < 0 ? 0.58 : highlight.hslHueF();
    const bool grey = highlight.hslSaturationF() < 0.15; // (a grey accent: a grey glass)
    // (the second light, if its colour was chosen and is not the accent's own, gives the hue of the other end)
    qreal end = std::fmod(hue + 0.10, 1.0);
    if (look.second.isValid() && look.second.hslHueF() >= 0) {
        const qreal apart = std::abs(look.second.hslHueF() - hue);
        if (std::min(apart, 1.0 - apart) > 0.05) {
            end = look.second.hslHueF();
        }
    }
    QColor first = QColor::fromHslF(std::fmod(hue + 0.035, 1.0), grey ? 0.06 : look.dark ? 0.44 : 0.58, look.dark ? 0.345 : 0.885);
    QColor last = QColor::fromHslF(end, grey ? 0.06 : look.dark ? 0.36 : 0.52, look.dark ? 0.345 : 0.885);
    first.setAlphaF(alpha);
    last.setAlphaF(alpha);
    QLinearGradient tint(rect.topLeft(), rect.height() > rect.width() ? rect.bottomLeft() : rect.topRight());
    tint.setColorAt(0.0, first);
    tint.setColorAt(1.0, last);
    return tint;
}

class PlasmaLights : public QQuickPaintedItem
{
public:
    PlasmaLights(QQuickItem *background, Look *look, QObject *notifier, qreal radius, bool sheet = true)
        : QQuickPaintedItem(background)
        , m_look(look)
        , m_radius(radius)
        , m_sheet(sheet)
    {
        setAntialiasing(true);
        setObjectName(QStringLiteral("breeze-ng-plasma-lights"));
        QObject::connect(notifier, SIGNAL(changed()), this, SLOT(update()));
        auto fit = [this, background] {
            setSize(QSizeF(background->width(), background->height()));
            update();
        };
        if (background->metaObject()->indexOfSignal("enabledBordersChanged()") >= 0) {
            connect(background, SIGNAL(enabledBordersChanged()), this, SLOT(update()));
        }
        // (a popup's background keeps its borders in the frame inside it)
        const auto parts = m_sheet ? background->childItems() : QList<QQuickItem *>();
        for (QQuickItem *part : parts) {
            if (part->property("imagePath").toString().endsWith(QLatin1String("dialogs/background"))
                && part->metaObject()->indexOfSignal("enabledBordersChanged()") >= 0) {
                m_frame = part;
                connect(part, SIGNAL(enabledBordersChanged()), this, SLOT(update()));
                break;
            }
        }
        connect(background, &QQuickItem::widthChanged, this, fit);
        connect(background, &QQuickItem::heightChanged, this, fit);
        fit();
    }


    void paint(QPainter *painter) override
    {
        const QRectF rect(0, 0, width(), height());
        QPainterPath shape;
        if (!m_sheet) {
            // (a floating panel has all four borders and round corners: the glass keeps inside them. The corners are those
            // of the Plasma style's panel, the ones chosen in the settings: with the 14 px of before for every panel, the
            // glass of a panel with smaller corners kept round ones inside its square outline, a different tone in each
            // corner, 2026-12-19)
            const QQuickItem *frame = parentItem();
            const QVariant borders = frame ? frame->property("enabledBorders") : QVariant();
            const int sides = borders.isValid() ? borders.toInt() : 0;
            const qreal corner = m_look->panelCorners;
            painter->setRenderHint(QPainter::Antialiasing, true);
            if (sides == 15) {
                QPainterPath round;
                round.addRoundedRect(rect, corner, corner);
                painter->setClipPath(round);
            }
            colours(*m_look);
            // (the Plasma style's own panel sheet is the floor, 40 % of the scheme's background, the least the settings
            // offer, readable without this plugin: the tint adds what is missing to the density of the settings. With the
            // sheet at 85 % every density under it painted the same; review. make-plasma-style.py, translucent
            // panel-background: keep the two in step)
            const qreal floor = 0.40;
            const qreal density = qBound(0.0, (m_look->plasmaPanel / 100.0 - floor) / (1.0 - floor), 1.0);
            // (at the least density a hint of the tint all the same: the bare floor is a grey sheet)
            painter->fillRect(rect, panelTint(rect, *m_look, qMax(density, 0.12)));
            // the lit edge: the style's own line of near white, and more of it, most on a light scheme, where the style draws one
            {
                const QColor light = m_look->dark ? QColor::fromRgbF(0.84, 0.89, 1, 0.11) : QColor::fromRgbF(1, 1, 1, 0.50);
                if (sides == 15) {
                    painter->setPen(QPen(light, 1));
                    painter->setBrush(Qt::NoBrush);
                    painter->drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), corner - 0.5, corner - 0.5);
                } else { // (KSvg's borders: 1 top, 2 bottom, 4 left, 8 right)
                    if (sides & 1) painter->fillRect(QRectF(0, 0, rect.width(), 1), light);
                    if (sides & 2) painter->fillRect(QRectF(0, rect.height() - 1, rect.width(), 1), light);
                    if (sides & 4) painter->fillRect(QRectF(0, 0, 1, rect.height()), light);
                    if (sides & 8) painter->fillRect(QRectF(rect.width() - 1, 0, 1, rect.height()), light);
                }
            }
            if (m_look->grain > 0) {
                painter->fillRect(rect, QBrush(BreezeNg::auroraGrainImage(m_look->grain)));
            }
            return;
        }
        // (where the popup touches the panel or the screen's edge Plasma takes that border away, and the corners there are
        // square: round ones left the bare blur in them, a grey patch on each side, his screenshot of 2026-12-25. The
        // rounded shape goes on past that edge, where the clip of the item cuts it)
        const QVariant borders = m_frame ? m_frame->property("enabledBorders") : QVariant();
        const int sides = borders.isValid() ? borders.toInt() : 15; // (KSvg's borders: 1 top, 2 bottom, 4 left, 8 right)
        const qreal past = 2 * m_radius;
        const QRectF round = rect.adjusted(sides & 4 ? 1 : -past, sides & 1 ? 1 : -past, sides & 8 ? -1 : past, sides & 2 ? -1 : past);
        shape.addRoundedRect(round, m_radius - 1, m_radius - 1);
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setClipPath(shape);
        // the window's glass, as AuroraBackdrop lays it: over the Plasma style's faint sheet (make-plasma-style.py
        // AURORA_POPUP_SVG), together as dense as a window's body
        colours(*m_look);
        QColor sheet = m_look->sheet;
        const qreal svg = 0.20;
        sheet.setAlphaF(qBound(0.0, 1.0 - (1.0 - m_look->sheet.alphaF()) / (1.0 - svg), 1.0));
        painter->fillRect(rect, sheet);
        paintAuroraLights(painter, rect, *m_look, true, false);
    }

private:
    Look *m_look; // (the plugin's own: a change of the settings reaches what is already shown)
    QPointer<QQuickItem> m_frame; // (a popup's: the Plasma style's sheet, which knows the borders)
    qreal m_radius;
    bool m_sheet;
};

// A card of glass under a list of a Plasma popup (the launcher's sidebar, a system tray page's list), as the widget
// style lays under a sidebar (Helper::renderAuroraCard): lighter and denser at the top, a hairline all round. Under
// the list's content (a child with a negative z), a little larger than the list
class PlasmaCard : public QQuickPaintedItem
{
public:
    PlasmaCard(QQuickItem *list, Look *look, QObject *notifier, qreal reach)
        : QQuickPaintedItem(list)
        , m_look(look)
    {
        setZ(-1);
        setAntialiasing(true);
        setObjectName(QStringLiteral("breeze-ng-plasma-card"));
        QObject::connect(notifier, SIGNAL(changed()), this, SLOT(update()));
        auto fit = [this, list, reach] {
            setPosition(QPointF(-reach, -reach));
            setSize(QSizeF(list->width() + 2 * reach, list->height() + 2 * reach));
            update();
        };
        connect(list, &QQuickItem::widthChanged, this, fit);
        connect(list, &QQuickItem::heightChanged, this, fit);
        fit();
    }

    void paint(QPainter *painter) override
    {
        colours(*m_look);
        const QRectF rect = QRectF(0, 0, width(), height()).adjusted(0.5, 0.5, -0.5, -0.5);
        QLinearGradient fill(rect.topLeft(), rect.bottomLeft());
        QColor edge;
        if (m_look->dark) {
            // (from the scheme's window colour, darker towards the bottom: a neutral or warm scheme keeps its tone)
            // (2026-12-01: the bottom was the top six times darker, black: under a page with a few rows, most of the
            // card empty, it read as a black box in the popup. A shade of the window's colour all the way down)
            QColor top = QGuiApplication::palette().color(QPalette::Active, QPalette::Window).darker(125);
            QColor bottom = top.darker(150);
            top.setAlpha(120);
            bottom.setAlpha(100);
            fill.setColorAt(0.0, top);
            fill.setColorAt(1.0, bottom);
            edge = QColor(255, 255, 255, 22);
        } else {
            // (a veil over the popup's lights, not a sheet: denser, it turned a list that fills its popup white and
            // the lights showed only round the title)
            fill.setColorAt(0.0, QColor(255, 255, 255, 84));
            fill.setColorAt(1.0, QColor(255, 255, 255, 26));
            edge = QColor(255, 255, 255, 150);
        }
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setBrush(fill);
        painter->setPen(QPen(edge, 1));
        painter->drawRoundedRect(rect, 10, 10);
    }

private:
    Look *m_look; // (the plugin's own: a change of the settings reaches what is already shown)
};

// The rows of a table (QtQuick's TableView, as System Monitor's lists of applications and processes) on one card with
// round corners. Every cell paints its own background in the View set, the veil: one beside the other they made a
// block with square corners (his screenshot, 2026-12-18). The cells are made see-through (see the themes) and this
// card lies under the table's content, as tall as the rows are, scrolling with them.
class TableCard : public QQuickPaintedItem
{
public:
    TableCard(QQuickItem *table, Look *look, QObject *notifier)
        : QQuickPaintedItem(table)
        , m_table(table)
        , m_look(look)
    {
        setZ(-1);
        setAntialiasing(true);
        setObjectName(QStringLiteral("breeze-ng-table-card"));
        QObject::connect(notifier, SIGNAL(changed()), this, SLOT(update()));
        for (const char *signal : {SIGNAL(contentHeightChanged()), SIGNAL(contentWidthChanged()), SIGNAL(contentYChanged()), SIGNAL(contentXChanged())}) {
            QObject::connect(table, signal, this, SLOT(update()));
        }
        auto fit = [this] {
            setPosition(QPointF(0, 0));
            setSize(QSizeF(m_table->width(), m_table->height()));
            update();
        };
        connect(table, &QQuickItem::widthChanged, this, fit);
        connect(table, &QQuickItem::heightChanged, this, fit);
        fit();
    }

    void paint(QPainter *painter) override
    {
        if (!m_table) {
            return;
        }
        const qreal contentY = m_table->property("contentY").toReal() - m_table->property("originY").toReal();
        const qreal contentX = m_table->property("contentX").toReal() - m_table->property("originX").toReal();
        const qreal rowsHeight = m_table->property("contentHeight").toReal();
        const qreal rowsWidth = qMin(m_table->property("contentWidth").toReal(), width() + contentX);
        if (rowsHeight <= 0 || rowsWidth <= 0) {
            return;
        }
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setClipRect(QRectF(0, 0, width(), height()));
        painter->setPen(Qt::NoPen);
        painter->setBrush(m_look->veil);
        painter->drawRoundedRect(QRectF(-contentX, -contentY, rowsWidth, rowsHeight), 10, 10);
    }

private:
    QPointer<QQuickItem> m_table;
    Look *m_look;
};

// A card of the glass under one part of a System Settings page made of a list (KCMUtils' ScrollViewKCM and
// GridViewKCM: the keyboard's page, his screenshot of 2026-12-21): the form above the list, the list with its title,
// the form under it. The very card of a group box of widgets, asked of the widget style (Style::ngPaintCard), so that
// the two cannot drift apart. Under its host's content, the host's size less the given margins
// Breeze NG's build of Qt Gui with the alpha of translucent views blended over the window as it should be
// (ng-testpc/qt-vetro.patch: the stock one adds a view's opacity to the window's, QBackingStoreDefaultCompositor),
// marked by a symbol of its own. With it, what Qt Quick paints see-through inside a window of widgets comes out right,
// and the ways round it are not needed. BREEZE_NG_QUICK_CARDS=1 says so without looking
bool qtGlassFixed()
{
    static const bool fixed = dlsym(RTLD_DEFAULT, "ng_qt_glass_blend") != nullptr || qEnvironmentVariableIsSet("BREEZE_NG_QUICK_CARDS");
    return fixed;
}

// told when Breeze NG's settings change (the titles' option): the themes already handed out lay their colours again
class LookNotifier : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
Q_SIGNALS:
    void changed();
};

// Whether what a view inside a window of widgets paints see-through comes out right on screen: with Breeze NG's Qt Gui,
// or because the view paints its own piece of the window's glass (GlassUnder)
bool glassRight(const QQuickWindow *window)
{
    return qtGlassFixed() || (window && window->property("_breeze_ng_glass_right").toBool());
}

// With the system's Qt Gui: the bottom of a view inside a window of widgets, the very piece of glass that the widgets
// would have painted under it. The opacity of a view is added to that of the window under it, not blended over it; with
// nothing under it there is nothing to add to, and all the view paints comes out as it should. The widget style makes the
// picture, takes the view off the top of the window, and asks for a new picture when something under it changes (OwnGlass
// in kstyle/breezeownglass.h, through Style::ngGlassUnder).
// Only with OpenGL: drawn in software the view is blended right already; with Vulkan (chosen by hand) the widgets of
// such a window come out too dark with any Qt, and right views would show beside them, so all stays as it was.
// BREEZE_NG_NO_OWN_GLASS=1 leaves everything as it was before, for a comparison
class GlassUnder : public QQuickItem
{
    Q_OBJECT
public:
    static void on(QQuickWindow *window, LookNotifier *notifier)
    {
        static const bool off = qEnvironmentVariableIsSet("BREEZE_NG_NO_OWN_GLASS");
        if (off || qtGlassFixed() || window->property("_breeze_ng_glass_asked").toBool()) {
            return;
        }
        const QObject *style = widgetStyle();
        if (!style) {
            return;
        }
        window->setProperty("_breeze_ng_glass_asked", true);
        if (style->metaObject()->indexOfMethod("ngGlassUnder(QObject*)") < 0) {
            return; // (a widget style older than this plugin, in the middle of an update)
        }
        const auto api = window->rendererInterface()->graphicsApi();
        if (api == QSGRendererInterface::Software) {
            window->setProperty("_breeze_ng_glass_right", true);
        } else if (api == QSGRendererInterface::OpenGL) {
            // (taken for granted until the style says no, which it can only say once the view is shown: the colours of the
            // text are chosen before)
            window->setProperty("_breeze_ng_glass_right", true);
            window->setProperty("_breeze_ng_glass_item", QVariant::fromValue(QPointer<QObject>(new GlassUnder(window, notifier))));
            QMetaObject::invokeMethod(const_cast<QObject *>(style), "ngGlassUnderWanted", Qt::DirectConnection, Q_ARG(QObject *, window));
        }
    }

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override
    {
        QElapsedTimer clock;
        clock.start();
        QImage under;
        if (QObject *style = widgetStyle()) {
            // (a program that paints under the scene itself, a video player's picture: the glass would lie over it)
            if (paintedUnder()) {
                QMetaObject::invokeMethod(style, "ngGlassUnderRefuse", Qt::DirectConnection, Q_ARG(QObject *, window()));
            } else {
                QMetaObject::invokeMethod(style, "ngGlassUnder", Qt::DirectConnection, Q_RETURN_ARG(QImage, under), Q_ARG(QObject *, window()));
            }
        }
        if (const bool right = window()->property("_breeze_ng_glass_right").toBool(); right != m_right) {
            // the cards, the rows and the text go by it
            m_right = right;
            QMetaObject::invokeMethod(m_notifier, &LookNotifier::changed, Qt::QueuedConnection);
        }
        if (under.isNull()) {
            delete old;
            m_shown = 0;
            return nullptr;
        }
        auto *node = static_cast<QSGImageNode *>(old);
        // (the same picture again: asked for in case, nothing to send to the graphics card)
        const size_t mark = qHashMulti(0, qHashBits(under.constBits(), under.sizeInBytes()), under.width(), under.offset().x(), under.offset().y(), under.devicePixelRatio());
        const bool same = node && mark == m_shown;
        if (!same) {
            m_shown = mark;
            if (!node) {
                node = window()->createImageNode();
                node->setOwnsTexture(true);
                node->setFiltering(QSGTexture::Nearest);
            }
            node->setTexture(window()->createTextureFromImage(under, QQuickWindow::TextureHasAlphaChannel));
            node->setRect(QRectF(QPointF(under.offset()), QSizeF(under.size()) / under.devicePixelRatio()));
            node->setSourceRect(QRectF(QPointF(), QSizeF(under.size())));
        }
        static const bool debug = qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_GLASSUNDER");
        if (debug) {
            qWarning("breeze-ng glass under: %s %dx%d, taken in %.2f ms", same ? "same" : "new", under.width(), under.height(), clock.nsecsElapsed() / 1e6);
        }
        return node;
    }

private:
    GlassUnder(QQuickWindow *window, LookNotifier *notifier)
        : QQuickItem(window->contentItem())
        , m_notifier(notifier)
    {
        setObjectName(QStringLiteral("breeze-ng-glass-under"));
        setFlag(ItemHasContents);
        setZ(-1e9);
        auto fit = [this, window] {
            setSize(QSizeF(window->width(), window->height()));
            update();
        };
        connect(window, &QWindow::widthChanged, this, fit);
        connect(window, &QWindow::heightChanged, this, fit);
        fit();
    }

    static QObject *widgetStyle()
    {
        return QCoreApplication::instance()->property("_breeze_ng_style").value<QObject *>();
    }

    bool paintedUnder() const
    {
        // (QObject::isSignalConnected is protected: reached through a class that may name it)
        struct Open : public QObject {
            static auto connected()
            {
                return &Open::isSignalConnected;
            }
        };
        const QObject *shown = window();
        return (shown->*Open::connected())(QMetaMethod::fromSignal(&QQuickWindow::beforeRendering))
            || (shown->*Open::connected())(QMetaMethod::fromSignal(&QQuickWindow::beforeRenderPassRecording));
    }

    LookNotifier *m_notifier;
    size_t m_shown = 0;
    bool m_right = true;
};

class KcmCard : public QQuickPaintedItem
{
public:
    KcmCard(QQuickItem *host, const QMarginsF &inset, QObject *notifier)
        : QQuickPaintedItem(host)
        , m_inset(inset)
        , m_host(host)
    {
        setZ(-1);
        setAntialiasing(true);
        setObjectName(QStringLiteral("breeze-ng-kcm-card"));
        QObject::connect(notifier, SIGNAL(changed()), this, SLOT(update()));
        connect(static_cast<LookNotifier *>(notifier), &LookNotifier::changed, this, &KcmCard::schedule); // (who paints it may have changed, see glassRight)
        // (the card is the host's rectangle less the margins: a negative one makes it reach out of the host. With
        // margins that reach out, a form's: what its rows lay past its width too, Animations' buttons beside the
        // selects stood out of the card)
        m_fit = [this, host] {
            QRectF area(0, 0, host->width(), host->height());
            if (m_inset.left() < 0) {
                // (the host's children but the card itself: it is one of them, and taking it in moved it at each
                // move, for ever: kcmshell6 crashed on every page with a form)
                // (down to the rows' own children: Animations' buttons are a form entry's trailing items, five levels down)
                std::function<void(QQuickItem *, int)> take = [&](QQuickItem *node, int depth) {
                    const auto children = node->childItems();
                    for (QQuickItem *child : children) {
                        if (child == this || !child->isVisible() || child->opacity() <= 0 || child->width() <= 0 || child->height() <= 0) {
                            continue;
                        }
                        area = area.united(child->mapRectToItem(host, QRectF(0, 0, child->width(), child->height())));
                        // (not into what clips or scrolls: a list inside a form is as tall as its view, not as its rows)
                        if (depth < 6 && !child->clip() && !child->inherits("QQuickFlickable")) {
                            take(child, depth + 1);
                        }
                    }
                };
                take(host, 0);
            }
            QRectF card = area.marginsRemoved(m_inset);
            if (m_inset.top() < 0 || m_inset.bottom() < 0) {
                // (reaching out of the host, not onto what lies above or under it in the page: Window Behaviour's tab
                // bar sits right over its form, and the card ran under the tabs' names)
                qreal top = card.top(), bottom = card.bottom();
                int depth = 0;
                for (QQuickItem *chain = host; chain && chain->parentItem() && depth < 6; chain = chain->parentItem(), ++depth) {
                    const auto siblings = chain->parentItem()->childItems();
                    for (QQuickItem *other : siblings) {
                        if (other == chain || other == this || !other->isVisible() || other->opacity() <= 0 || other->width() <= 0 || other->height() <= 0
                            || other->objectName().startsWith(QLatin1String("breeze-ng-"))) {
                            continue;
                        }
                        const QRectF there = other->mapRectToItem(host, QRectF(0, 0, other->width(), other->height()));
                        if (there.right() <= card.left() || there.left() >= card.right()) {
                            continue;
                        }
                        if (there.bottom() <= 0.5) {
                            top = qMax(top, there.bottom() + 4);
                        } else if (there.top() >= host->height() - 0.5) {
                            bottom = qMin(bottom, there.top() - 4);
                        }
                    }
                }
                card.setTop(qMin(top, 0.0));
                card.setBottom(qMax(bottom, host->height()));
            }
            // two cards one over the other (two forms of a page, the groups of a form) closer than 8 px: each stops at
            // the middle of what lies between their hosts, 4 px short of it. (Both reckon the middle from their hosts'
            // own rectangles, so that they agree.) The widget style does the same where it paints the cards; here for
            // the cards Qt Quick paints, which overlapped: Display Configuration, 2026-12-21
            const QRectF own = QRectF(0, 0, host->width(), host->height()).marginsRemoved(m_inset);
            for (KcmCard *other : std::as_const(cards())) {
                if (other == this || !other->m_host || other->m_host->window() != host->window() || !other->m_host->isVisible()) {
                    continue;
                }
                const QRectF there = other->m_host->mapRectToItem(host, QRectF(0, 0, other->m_host->width(), other->m_host->height()).marginsRemoved(other->m_inset));
                if (there.right() <= card.left() || there.left() >= card.right()) {
                    continue;
                }
                if (there.top() >= own.center().y() && there.top() - own.bottom() < 8) {
                    card.setBottom(qMin(card.bottom(), (own.bottom() + there.top()) / 2 - 4));
                } else if (there.bottom() <= own.center().y() && own.top() - there.bottom() < 8) {
                    card.setTop(qMax(card.top(), (own.top() + there.bottom()) / 2 + 4));
                }
            }
            // reaching a little out of the view that scrolls it (the first card of a page, by its margin): drawn whole
            // inside it, as the widget style does with the cards it paints (Mouse's first card lost its top)
            for (QQuickItem *up = host->parentItem(); up; up = up->parentItem()) {
                if (!up->clip()) {
                    continue;
                }
                const QRectF view = up->mapRectToItem(host, QRectF(0, 0, up->width(), up->height()));
                constexpr qreal reach = 48;
                if (card.top() < view.top() + 1 && view.top() - card.top() <= reach) {
                    card.setTop(view.top() + 1);
                }
                if (card.bottom() > view.bottom() - 1 && card.bottom() - view.bottom() <= reach) {
                    card.setBottom(view.bottom() - 1);
                }
                break;
            }
            if (m_inset.left() < 0) {
                // a form's card is as wide as the column it stands in, 12 px in from each side, whatever the form's
                // own width: all the cards of a page alike ("la larghezza delle schede sempre uguale, al 100% della
                // finestra ma con un po' di margine", 2026-12-21). The column: the view that scrolls the form, else
                // the page
                for (QQuickItem *up = host->parentItem(); up; up = up->parentItem()) {
                    if (up->clip() || up->property("_breeze_ng_kcm_walk").isValid()) {
                        const QRectF column = up->mapRectToItem(host, QRectF(0, 0, up->width(), up->height()));
                        if (column.width() > 48) {
                            card.setLeft(column.left() + 12);
                            card.setRight(column.right() - 12);
                        }
                        break;
                    }
                }
            }
            setPosition(card.topLeft());
            setSize(card.size());
            update();
        };
        auto fit = [this] {
            m_fit();
        };
        connect(host, &QQuickItem::widthChanged, this, fit);
        connect(host, &QQuickItem::heightChanged, this, fit);
        connect(host, &QQuickItem::childrenRectChanged, this, fit);
        // (the column a form's card spans: fitted again when any item up to it changes width or place)
        for (QQuickItem *up = host->parentItem(); up; up = up->parentItem()) {
            connect(up, &QQuickItem::widthChanged, this, fit);
            connect(up, &QQuickItem::xChanged, this, fit);
        }
        cards().insert(this);
        fit();
        // (the cards beside it fitted again: they stop short of this one now)
        for (KcmCard *other : std::as_const(cards())) {
            if (other != this && other->m_host && other->m_host->window() == host->window()) {
                QPointer<KcmCard> again(other);
                QTimer::singleShot(0, other, [again] {
                    if (again && again->m_fit) {
                        again->m_fit();
                    }
                });
            }
        }
        // (where it lies in its window: told again when it, or any item it stands in, moves, grows or hides)
        for (QQuickItem *up = this; up; up = up->parentItem()) {
            for (auto signal : {&QQuickItem::xChanged, &QQuickItem::yChanged, &QQuickItem::widthChanged, &QQuickItem::heightChanged, &QQuickItem::visibleChanged}) {
                connect(up, signal, this, &KcmCard::schedule);
            }
        }
        connect(this, &QQuickItem::windowChanged, this, &KcmCard::schedule);
        schedule();
    }

    ~KcmCard() override
    {
        cards().remove(this);
        if (m_window) {
            publish(m_window);
        }
    }

    void paint(QPainter *painter) override
    {
        // a view inside a window of widgets (System Settings): its see-through paint is added to the window's glass,
        // not laid over it, and a card turned a solid grey there (his screenshot, 2026-12-21). The widget style paints
        // it under the view instead, on the glass itself (published(), Style::ngQuickCardsChanged)
        if (window() && window()->inherits("QQuickWidgetOffscreenWindow") && !glassRight(window())) {
            return;
        }
        QObject *style = QCoreApplication::instance()->property("_breeze_ng_style").value<QObject *>();
        const QRectF card(0, 0, width(), height());
        if (!style || card.width() < 16 || card.height() < 16) {
            return;
        }
        QMetaObject::invokeMethod(style, "ngPaintCard", Qt::DirectConnection, Q_ARG(QPainter *, painter), Q_ARG(QRectF, card),
                                  Q_ARG(QPalette, QGuiApplication::palette()));
    }

private:
    static QSet<KcmCard *> &cards()
    {
        static QSet<KcmCard *> all;
        return all;
    }

    void schedule()
    {
        if (m_scheduled) {
            return;
        }
        m_scheduled = true;
        QTimer::singleShot(0, this, [this] {
            m_scheduled = false;
            QQuickWindow *shown = window();
            if (m_window && m_window != shown) {
                publish(m_window);
            }
            m_window = shown;
            if (shown) {
                publish(shown);
            }
        });
    }

    // the cards of a view inside a window of widgets, in the view's coordinates, on its offscreen window; the widget
    // style is told when they change
    static void publish(QQuickWindow *window)
    {
        // (where the glass is right, glassRight: the cards are painted by Qt Quick itself, nothing to publish)
        if (!window->inherits("QQuickWidgetOffscreenWindow") || (glassRight(window) && !window->property("_breeze_ng_quick_cards").isValid())) {
            return;
        }
        QList<QPair<QRectF, QRectF>> found; // (the whole card, the part of it shown)
        for (KcmCard *card : std::as_const(cards())) {
            if (glassRight(window) || card->window() != window || !card->isVisible() || !card->parentItem() || !card->parentItem()->isVisible()) {
                continue;
            }
            QRectF rect = card->mapRectToScene(QRectF(0, 0, card->width(), card->height()));
            if (rect.width() < 16 || rect.height() < 16) {
                continue;
            }
            // (a card that scrolls with a page is cut where the view that scrolls it ends: the item that clips)
            QRectF limit(0, 0, window->width(), window->height());
            bool shownAll = true;
            for (QQuickItem *up = card->parentItem(); up; up = up->parentItem()) {
                shownAll = shownAll && up->isVisible() && up->opacity() > 0;
                // (not the card's own host: a list's scroll view clips, and the card, as large as it, was pulled 10 px
                // in from it, out of line with the cards above and under it)
                if (up->clip() && up != card->parentItem()) {
                    limit &= up->mapRectToScene(QRectF(0, 0, up->width(), up->height()));
                }
            }
            // (out of it by no more than its own margin, at rest: the card is drawn whole inside it, its corners round;
            // the first card of a page reached past the top of its view and lost the top of its corners)
            // (10 px in from the view's sides: a card that ran to the side looked cut there)
            constexpr qreal reach = 48, margin = 10;
            if (rect.top() < limit.top() + margin && limit.top() - rect.top() <= reach) {
                rect.setTop(limit.top() + 1);
            }
            if (rect.bottom() > limit.bottom() - 1 && rect.bottom() - limit.bottom() <= reach) {
                rect.setBottom(limit.bottom() - 1);
            }
            if (rect.left() < limit.left() + margin && limit.left() - rect.left() <= reach) {
                rect.setLeft(limit.left() + margin);
            }
            if (rect.right() > limit.right() - margin && rect.right() - limit.right() <= reach) {
                rect.setRight(limit.right() - margin);
            }
            const QRectF shown = rect & limit;
            if (shownAll && !shown.isEmpty()) {
                // (the whole card and the part of it to show: its corners stay round where it is cut)
                found.append({rect, shown});
            }
        }
        // two cards one over the other (two forms of a page, the groups of a form) closer than 8 px: cut at the middle
        // of what lies between them, 8 px apart
        for (int i = 0; i < found.size(); ++i) {
            for (int j = 0; j < found.size(); ++j) {
                QRectF &upper = found[i].first, &lower = found[j].first;
                if (i == j || upper.top() >= lower.top() || upper.right() <= lower.left() || lower.right() <= upper.left()) {
                    continue;
                }
                if (lower.top() - upper.bottom() < 8 && upper.bottom() < lower.bottom()) {
                    const qreal middle = (upper.bottom() + lower.top()) / 2;
                    upper.setBottom(middle - 4);
                    lower.setTop(middle + 4);
                    found[i].second &= upper;
                    found[j].second &= lower;
                }
            }
        }
        QVariantList rects;
        for (const auto &card : std::as_const(found)) {
            if (!card.second.isEmpty()) {
                rects.append(QVariant(QVariantList{card.first, card.second})); // (one entry: append() of a list would add its items)
            }
        }
        if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_KCM")) {
            qWarning("breeze-ng kcm: %d cards published on %s %dx%d", int(rects.size()), window->metaObject()->className(), window->width(), window->height());
        }
        if (window->property("_breeze_ng_quick_cards").toList() == rects) {
            return;
        }
        window->setProperty("_breeze_ng_quick_cards", rects);
        if (QObject *style = QCoreApplication::instance()->property("_breeze_ng_style").value<QObject *>()) {
            // (the window kept by a QPointer: a view that goes away takes its cards first, which come here, and its
            // window right after, before the queued call)
            QMetaObject::invokeMethod(
                style,
                [style, shown = QPointer<QQuickWindow>(window)] {
                    if (shown) {
                        QMetaObject::invokeMethod(style, "ngQuickCardsChanged", Qt::DirectConnection, Q_ARG(QObject *, shown.data()));
                    }
                },
                Qt::QueuedConnection);
        }
    }

    QMarginsF m_inset;
    QPointer<QQuickItem> m_host;
    std::function<void()> m_fit;
    QPointer<QQuickWindow> m_window;
    bool m_scheduled = false;
};

// the hairline under a list's title on a card (kcmCards), in from the card's sides: Kirigami's, under its band, ran
// from side to side of the list and went with the band
class TitleLine : public QQuickPaintedItem
{
public:
    TitleLine(QQuickItem *title, QObject *notifier)
        : QQuickPaintedItem(title)
    {
        setAntialiasing(false);
        setObjectName(QStringLiteral("breeze-ng-title-line"));
        QObject::connect(notifier, SIGNAL(changed()), this, SLOT(update()));
        auto fit = [this, title] {
            setPosition(QPointF(0, title->height() - 1));
            setSize(QSizeF(title->width(), 1));
            update();
        };
        connect(title, &QQuickItem::widthChanged, this, fit);
        connect(title, &QQuickItem::heightChanged, this, fit);
        fit();
    }

    void paint(QPainter *painter) override
    {
        QColor ink = QGuiApplication::palette().color(QPalette::Active, QPalette::WindowText);
        ink.setAlphaF(ink.lightnessF() < 0.5 ? 0.12 : 0.14);
        painter->fillRect(QRectF(12, 0, qMax(0.0, width() - 24), 1), ink);
    }
};

// a form: Kirigami's FormLayout, or a group of the newer Kirigami forms (FormGroup). A page's own form is a type made
// from one
bool isForm(const QQuickItem *node)
{
    for (const QMetaObject *meta = node->metaObject(); meta; meta = meta->superClass()) {
        const QByteArray type(meta->className());
        if (type.startsWith("FormLayout_") || type == "FormLayout" || type.startsWith("FormGroup_") || type.startsWith("GridFormGroup_")) {
            return true;
        }
        if (type.startsWith("QQuick")) {
            return false;
        }
    }
    return false;
}

// the settings page (KCMUtils' SimpleKCM, ScrollViewKCM, GridViewKCM, AbstractKCM) an item is in, if any. A page's own
// root is a type of its own (its main.qml), with KCMUtils' type among the ones it derives from
QQuickItem *kcmListPage(QQuickItem *item)
{
    int depth = 0;
    for (QQuickItem *up = item; up && depth < 30; up = up->parentItem(), ++depth) {
        for (const QMetaObject *meta = up->metaObject(); meta; meta = meta->superClass()) {
            // (compared in place: this runs for every themed item, a few times each)
            const char *name = meta->className();
            if (!qstrncmp(name, "ScrollViewKCM", 13) || !qstrncmp(name, "GridViewKCM", 11) || !qstrncmp(name, "SimpleKCM", 9) || !qstrncmp(name, "AbstractKCM", 11)) {
                return up;
            }
            if (!qstrncmp(name, "QQuick", 6)) {
                break; // (past the types of QML: Qt's own)
            }
        }
    }
    return nullptr;
}

// the table an item is a cell of (its own item or its background's), if any
QQuickItem *tableOf(QObject *owner)
{
    int depth = 0;
    for (QQuickItem *up = qobject_cast<QQuickItem *>(owner); up && depth < 4; up = up->parentItem(), ++depth) {
        QQuickItem *content = up->parentItem();
        if (content && content->parentItem() && content->parentItem()->inherits("QQuickTableView")) {
            return content->parentItem();
        }
    }
    return nullptr;
}

// The card of a sidebar under an application's own drawer (Discover's), the very one the widget style lays under a
// sidebar of widgets and under a Qt Quick sidebar view (Helper::renderAuroraSideCard): asked of the style itself,
// through the object it leaves on the application (Style::polish), so that the two cannot drift apart. With another
// widget style there is no such object, and no card
class SideCard : public QQuickPaintedItem
{
public:
    SideCard(QQuickItem *under, QObject *notifier)
        : QQuickPaintedItem(under)
    {
        setZ(-1);
        setAntialiasing(true);
        setObjectName(QStringLiteral("breeze-ng-side-card"));
        QObject::connect(notifier, SIGNAL(changed()), this, SLOT(update()));
        auto fit = [this, under] {
            setPosition(QPointF(0, 0));
            setSize(QSizeF(under->width(), under->height()));
            update();
        };
        connect(under, &QQuickItem::widthChanged, this, fit);
        connect(under, &QQuickItem::heightChanged, this, fit);
        fit();
    }

    void paint(QPainter *painter) override
    {
        QObject *style = QCoreApplication::instance()->property("_breeze_ng_style").value<QObject *>();
        if (!style) {
            return;
        }
        // (the sides of the card that lie on the window's edges, for Breeze NG's SidebarFlush: the style decides)
        int edges = 0;
        if (const QQuickWindow *shown = window()) {
            const QRectF in = mapRectToScene(QRectF(0, 0, width(), height()));
            edges |= in.left() <= 8 ? int(Qt::LeftEdge) : 0;
            edges |= in.right() >= shown->width() - 8 ? int(Qt::RightEdge) : 0;
            edges |= in.bottom() >= shown->height() - 8 ? int(Qt::BottomEdge) : 0;
        }
        if (!QMetaObject::invokeMethod(style, "ngPaintSideCardEdges", Qt::DirectConnection, Q_ARG(QPainter *, painter), Q_ARG(QRectF, QRectF(0, 0, width(), height())),
                                       Q_ARG(QPalette, QGuiApplication::palette()), Q_ARG(int, edges))) {
            QMetaObject::invokeMethod(style, "ngPaintSideCard", Qt::DirectConnection, Q_ARG(QPainter *, painter), Q_ARG(QRectF, QRectF(0, 0, width(), height())),
                                      Q_ARG(QPalette, QGuiApplication::palette()));
        }
    }
};

// A menu of Qt Quick joined to its button (Menu.qml of org.kde.breezeng says so in ngJoined): the button is told, on a
// property the widget style reads when it draws it (Style::drawPanelButtonToolPrimitive), and drawn again
class MenuJoin : public QObject
{
    Q_OBJECT
public:
    explicit MenuJoin(QObject *menu)
        : QObject(menu)
        , m_menu(menu)
    {
        const QMetaObject *meta = menu->metaObject();
        const int signal = meta->indexOfSignal("ngJoinedChanged()");
        if (signal >= 0) {
            QObject::connect(menu, meta->method(signal), this, metaObject()->method(metaObject()->indexOfSlot("sync()")));
        }
        sync();
    }

public Q_SLOTS:
    void sync()
    {
        const QString joined = m_menu ? m_menu->property("ngJoined").toString() : QString();
        QQuickItem *button = m_menu ? m_menu->property("parent").value<QQuickItem *>() : nullptr;
        if (m_button && m_button != button) {
            mark(m_button, QString());
        }
        if (button) {
            mark(button, joined);
        }
        m_button = button;
    }

private:
    static void mark(QQuickItem *button, const QString &joined)
    {
        if (button->property("_breeze_ng_menu_joined").toString() == joined) {
            return;
        }
        button->setProperty("_breeze_ng_menu_joined", joined);
        if (auto *background = button->property("background").value<QQuickItem *>()) {
            if (background->metaObject()->indexOfMethod("updateItem()") >= 0) {
                QMetaObject::invokeMethod(background, "updateItem");
            } else {
                background->update();
            }
        }
    }

    QPointer<QObject> m_menu;
    QPointer<QQuickItem> m_button;
};

// The top of the shape a joined menu and its button make, over a button the widget style does not draw: one of Plasma
// (its own SVG background, PlasmaComponents3.ToolButton). The ☰ of the Bluetooth popup opens a QMenu under itself and
// stayed a round hover with the menu hanging under it ("riusciamo a fare i pannelli unify anche su plasma?",
// 2026-12-20). Laid in the button's background, over what it draws (hidden while joined) and under the icon; the same
// shape as Style::drawPanelButtonToolPrimitive draws for a button of the style
class JoinPatch : public QQuickPaintedItem
{
public:
    explicit JoinPatch(QQuickItem *background)
        : QQuickPaintedItem(background)
    {
        setObjectName(QStringLiteral("_breeze_ng_join_patch"));
        setZ(1000);
        setAntialiasing(true);
        fit();
        QObject::connect(background, &QQuickItem::widthChanged, this, &JoinPatch::fit);
        QObject::connect(background, &QQuickItem::heightChanged, this, &JoinPatch::fit);
    }

    // the patch laid in this background, if any
    static JoinPatch *of(QQuickItem *background)
    {
        const auto children = background->childItems();
        for (QQuickItem *child : children) {
            if (child->objectName() == QLatin1String("_breeze_ng_join_patch")) {
                return static_cast<JoinPatch *>(child);
            }
        }
        return nullptr;
    }

    void set(const QString &side, const QColor &sheet, const QColor &edge = QColor())
    {
        m_top = side == QLatin1String("top");
        m_sheet = sheet;
        m_edge = edge;
        update();
    }

    void paint(QPainter *painter) override
    {
        const QRectF r(0, 0, width(), height());
        if (r.isEmpty()) {
            return;
        }
        painter->setRenderHint(QPainter::Antialiasing, true);
        const qreal radius = qMin(r.height() / 2.0, 12.0);
        QPainterPath shape;
        shape.moveTo(r.left(), r.bottom() + 1);
        shape.lineTo(r.left(), r.top() + radius);
        shape.arcTo(QRectF(r.left(), r.top(), 2 * radius, 2 * radius), 180, -90);
        shape.lineTo(r.right() - radius, r.top());
        shape.arcTo(QRectF(r.right() - 2 * radius, r.top(), 2 * radius, 2 * radius), 90, -90);
        shape.lineTo(r.right(), r.bottom() + 1);
        shape.closeSubpath();
        if (m_top) { // (the menu above the button: the shape upside down)
            QTransform flip;
            flip.translate(0, r.top() + r.bottom());
            flip.scale(1, -1);
            shape = flip.map(shape);
        }
        painter->fillPath(shape, m_sheet);
        // the menu's edge on the sides and top, as Style::drawPanelButtonToolPrimitive draws it
        if (m_edge.isValid() && m_edge.alpha() > 0) {
            const QRectF e = r.adjusted(0.5, 0.5, -0.5, 0);
            const qreal er = qMax(0.0, radius - 0.5);
            QPainterPath line;
            line.moveTo(e.left(), e.bottom() + 1);
            line.lineTo(e.left(), e.top() + er);
            line.arcTo(QRectF(e.left(), e.top(), 2 * er, 2 * er), 180, -90);
            line.lineTo(e.right() - er, e.top());
            line.arcTo(QRectF(e.right() - 2 * er, e.top(), 2 * er, 2 * er), 90, -90);
            line.lineTo(e.right(), e.bottom() + 1);
            if (m_top) {
                QTransform flip;
                flip.translate(0, r.top() + r.bottom());
                flip.scale(1, -1);
                line = flip.map(line);
            }
            painter->setPen(QPen(m_edge, 1));
            painter->setBrush(Qt::NoBrush);
            painter->drawPath(line);
        }
    }

private:
    void fit()
    {
        if (QQuickItem *background = parentItem()) {
            setSize(QSizeF(background->width(), background->height()));
        }
    }

    bool m_top = false;
    QColor m_sheet;
    QColor m_edge;
};

// The widget style asks here for a button of Qt Quick under a menu of widgets that opens against it: System Settings'
// sidebar button (a Qt Quick ToolButton) opens a QMenu right under itself (SettingsBase::showActionMenu), and the
// style, which links no Qt Quick, found no button there to join the menu to ("per menu unito intendevo pulsante e
// menu stesso, non è unito nelle app Qt", 2026-12-19). Left on the application as _breeze_ng_quick.
class QuickBridge : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    // the button of Qt Quick at a point of the screen: [the button, its rectangle on the screen], or nothing
    Q_INVOKABLE QVariantList ngButtonAt(const QPoint &global) const
    {
        const auto windows = QGuiApplication::allWindows();
        for (QWindow *candidate : windows) {
            auto *window = qobject_cast<QQuickWindow *>(candidate);
            if (!window || !window->contentItem()) {
                continue;
            }
            QPoint offset;
            const QWindow *host = QQuickRenderControl::renderWindowFor(window, &offset);
            const QPoint origin = host ? host->mapToGlobal(offset) : (window->isVisible() ? window->mapToGlobal(QPoint(0, 0)) : QPoint(-1, -1));
            if (!host && !window->isVisible()) {
                continue;
            }
            const QPointF local = QPointF(global - origin);
            if (local.x() < 0 || local.y() < 0 || local.x() >= window->width() || local.y() >= window->height()) {
                continue;
            }
            // every visible button of the view whose rectangle holds the point, the last one drawn (the topmost). Not
            // QQuickItem::childAt down the tree: it stops at an item of no size that holds others, as layouts and the
            // header of System Settings' sidebar have, and its button was never reached (2026-12-19)
            QQuickItem *found = nullptr;
            std::function<void(QQuickItem *, int)> walk = [&](QQuickItem *node, int depth) {
                if (!node->isVisible() || node->opacity() <= 0.0 || depth > 80) {
                    return;
                }
                if (node->inherits("QQuickAbstractButton") && !node->inherits("QQuickMenuItem") && node->width() > 0 && node->height() > 0
                    && node->mapRectToScene(QRectF(0, 0, node->width(), node->height())).contains(local)) {
                    found = node;
                }
                // (in the order they are painted: by z, then as declared; the last one found is the one on top)
                auto children = node->childItems();
                std::stable_sort(children.begin(), children.end(), [](const QQuickItem *a, const QQuickItem *b) {
                    return a->z() < b->z();
                });
                for (QQuickItem *child : std::as_const(children)) {
                    walk(child, depth + 1);
                }
            };
            walk(window->contentItem(), 0);
            if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG")) {
                qWarning("breeze-ng quick button at %d,%d: window %dx%d at %d,%d, found %s", global.x(), global.y(), window->width(), window->height(), origin.x(), origin.y(),
                         found ? found->metaObject()->className() : "none");
            }
            if (found) {
                const QRectF scene = found->mapRectToScene(QRectF(0, 0, found->width(), found->height()));
                const QRect onScreen(origin + scene.topLeft().toPoint(), scene.size().toSize());
                return {QVariant::fromValue<QObject *>(found), onScreen};
            }
        }
        return {};
    }

    // the button joined to its menu ("bottom": the menu under it, "top": above it), or let go (empty)
    // (sheet: the menu's own colour, which the button takes; none for a menu of Qt Quick, which has the menus' solid one)
    Q_INVOKABLE void ngMarkButton(QObject *button, const QString &side, const QColor &sheet = QColor(), const QColor &edge = QColor()) const
    {
        auto *item = qobject_cast<QQuickItem *>(button);
        if (!item || item->property("_breeze_ng_menu_joined").toString() == side) {
            return;
        }
        item->setProperty("_breeze_ng_menu_joined", side);
        item->setProperty("_breeze_ng_menu_joined_bg", sheet.isValid() ? QVariant(sheet) : QVariant());
        item->setProperty("_breeze_ng_menu_joined_edge", edge.isValid() ? QVariant(edge) : QVariant());
        if (auto *background = item->property("background").value<QQuickItem *>()) {
            if (background->metaObject()->indexOfMethod("updateItem()") >= 0) {
                QMetaObject::invokeMethod(background, "updateItem");
            } else if (JoinPatch *patch = JoinPatch::of(background); patch || (sheet.isValid() && !side.isEmpty())) {
                // a button drawn by someone else (Plasma's): the patch over its background, whose own drawing (a round
                // hover, the pressed frame) is hidden meanwhile and given back after (let go: no sheet then)
                const bool joined = !side.isEmpty();
                if (joined && !patch) {
                    patch = new JoinPatch(background);
                }
                const auto children = background->childItems();
                for (QQuickItem *child : children) {
                    if (child == patch) {
                        continue;
                    }
                    if (joined && !child->property("_breeze_ng_join_hidden").isValid()) {
                        child->setProperty("_breeze_ng_join_hidden", child->isVisible());
                        child->setVisible(false);
                    } else if (!joined && child->property("_breeze_ng_join_hidden").isValid()) {
                        child->setVisible(child->property("_breeze_ng_join_hidden").toBool());
                        child->setProperty("_breeze_ng_join_hidden", QVariant());
                    }
                }
                if (patch) {
                    patch->set(side, sheet, edge);
                    patch->setVisible(joined);
                }
            } else {
                background->update();
            }
        }
    }
};

// debugging: BREEZE_NG_DEBUG_QUICK=1 lists the large coloured items of each window a few seconds after it opens
// debugging (BREEZE_NG_DEBUG_QUICK=3): the tree of a Plasma popup, with the text items' level, weight and colour
void dumpTree(QQuickItem *item, int depth)
{
    if (!item || depth > 40) {
        return;
    }
    const QVariant text = item->property("text");
    const QVariant level = item->property("level");
    const QFont font = item->property("font").value<QFont>();
    const QVariant colour = item->property("color");
    const QVariant image = item->property("imagePath");
    const QVariant prefix = item->property("prefix");
    qWarning("breeze-ng tree: %*s%s %dx%d op %.2f%s%s%s%s%s", depth * 2, "", item->metaObject()->className(), int(item->width()), int(item->height()), item->opacity(),
             text.isValid() ? qPrintable(QStringLiteral(" text=\"%1\"").arg(text.toString().left(40))) : "",
             level.isValid() ? qPrintable(QStringLiteral(" level=%1").arg(level.toInt())) : "",
             text.isValid() ? qPrintable(QStringLiteral(" weight=%1").arg(font.weight())) : "",
             (colour.isValid() && !text.isValid()) ? qPrintable(QStringLiteral(" color=%1").arg(colour.value<QColor>().name(QColor::HexArgb))) : "",
             image.isValid() ? qPrintable(QStringLiteral(" svg=%1:%2").arg(image.toString(), prefix.toString())) : "");
    const auto children = item->childItems();
    for (QQuickItem *child : children) {
        dumpTree(child, depth + 1);
    }
}

void dumpItems(QQuickItem *item, int depth)
{
    if (!item || depth > 80) {
        return;
    }
    const QVariant colour = item->property("color");
    static const bool thin = qgetenv("BREEZE_NG_DEBUG_QUICK") == "4"; // thin coloured items (lines) with their parents
    if (thin && item->isVisible() && item->width() > 100 && item->height() <= 3 && item->height() > 0 && colour.isValid()) {
        QByteArray chain;
        for (const QQuickItem *o = item; o && chain.size() < 400; o = o->parentItem()) {
            chain += QByteArray(o->metaObject()->className()) + " < ";
        }
        qWarning("breeze-ng kirigami line: %dx%d at y %d color %s opacity %.2f in %s", int(item->width()), int(item->height()), int(item->mapToScene(QPointF(0, 0)).y()),
                 qPrintable(colour.value<QColor>().name(QColor::HexArgb)), item->opacity(), chain.constData());
    }
    static const bool all = qgetenv("BREEZE_NG_DEBUG_QUICK") == "2"; // every large item, coloured or not
    if (all && item->isVisible() && item->width() > 900 && item->height() > 300) {
        qWarning("breeze-ng kirigami big: %s %dx%d flags %d opacity %.2f clip %d color %s", item->metaObject()->className(), int(item->width()), int(item->height()),
                 int(item->flags()), item->opacity(), item->clip(), colour.isValid() ? qPrintable(colour.value<QColor>().name(QColor::HexArgb)) : "-");
    }
    if (item->isVisible() && item->width() > 100 && item->height() > 60 && colour.isValid() && colour.value<QColor>().alpha() > 0) {
        QByteArray chain;
        for (const QObject *o = item; o && chain.size() < 900; o = o->parent()) {
            chain += o->metaObject()->className();
            for (const QObject *c : o->children()) {
                if (c->inherits("Kirigami::Platform::PlatformTheme")) {
                    chain += "[theme set " + QByteArray::number(c->property("colorSet").toInt()) + " kind " + QByteArray::number(c->property("_breeze_ng_glass").toInt()) + " inherit "
                        + QByteArray::number(c->property("inherit").toBool()) + " bg " + c->property("backgroundColor").value<QColor>().name(QColor::HexArgb).toLatin1() + " text "
                        + c->property("textColor").value<QColor>().name(QColor::HexArgb).toLatin1() + "]";
                }
            }
            chain += " < ";
        }
        qWarning("breeze-ng kirigami item: %s %dx%d color %s opacity %.2f in %s", item->metaObject()->className(), int(item->width()), int(item->height()),
                 qPrintable(colour.value<QColor>().name(QColor::HexArgb)), item->opacity(), chain.constData());
    }
    const auto children = item->childItems();
    for (QQuickItem *child : children) {
        dumpItems(child, depth + 1);
    }
}

// the hooks already set on a window (bits: 1 air, 2 cover, 4 shadow): kept here, not as dynamic properties of the
// window. Setting one sends the window a DynamicPropertyChange event, and Plasma's PlasmaQuick::Dialog, met before it
// had its main item, crashed on it: plasmashell would not start on Kubuntu 26.04 with this plugin in QT_PLUGIN_PATH.
QHash<const QObject *, int> &windowHooks()
{
    static QHash<const QObject *, int> hooks;
    return hooks;
}

bool hasHook(const QQuickWindow *window, int bit)
{
    return windowHooks().value(window) & bit;
}

void setHook(QQuickWindow *window, int bit)
{
    auto &hooks = windowHooks();
    if (!hooks.contains(window)) {
        QObject::connect(window, &QObject::destroyed, qApp, [window] {
            windowHooks().remove(window);
        });
    }
    hooks[window] |= bit;
}

// is this object in a Qt Quick view that the widget style treats as a sidebar (it marks the view's offscreen window)?
bool sideView(const QObject *owner)
{
    for (const QObject *object = owner; object; object = object->parent()) {
        if (auto item = qobject_cast<const QQuickItem *>(object)) {
            QQuickWindow *window = item->window();
            if (!window) {
                return false;
            }
            if (window->property("_breeze_ng_side").toBool()) {
                return true; // (the widget style says so, when it has looked: it may be later than this)
            }
            // the same rule as the widget style's, from here: a narrow, tall view at the side of the window it is shown in
            const QWindow *host = QQuickRenderControl::renderWindowFor(window);
            return host && host != window && window->width() * 5 <= host->width() * 2 && window->height() * 2 > host->height();
        }
    }
    return false;
}

// Is this the theme of an item that fills (nearly) the window it is in? That is a page, not a card on it: on a light
// scheme, where the veil is dense frost, a veil over the whole page (and another over the list inside it) made the
// window a white slab under a tinted title bar.
bool fillsWindow(const QObject *owner)
{
    for (const QObject *object = owner; object; object = object->parent()) {
        if (auto item = qobject_cast<const QQuickItem *>(object)) {
            const QQuickWindow *window = item->window();
            return window && item->width() >= window->width() * 0.8 && item->height() >= window->height() * 0.6;
        }
    }
    return false;
}

// A row of a sidebar (an item delegate in a side view): air around its selection, as the rows of Dolphin NG's sidebar,
// which stand 8 px in from the card's edges with their text further in. The delegates fill the list's width and paint
// their background edge to edge: insets move the background in, padding moves the content with it.
// Breeze NG's SidebarCompact: the rows of a sidebar compact, as Dolphin NG's (one line, a small icon)
bool compactSide()
{
    static const bool on = KSharedConfig::openConfig(QStringLiteral("breezengrc"))->group(QStringLiteral("Common")).readEntry("SidebarCompact", true);
    return on;
}

// Breeze NG's panels in relief (PanelLook, Aurora): the sidebar's card stands inside the window, with its shadow
bool panelsInRelief()
{
    static const bool on = [] {
        const KConfigGroup common = KSharedConfig::openConfig(QStringLiteral("breezengrc"))->group(QStringLiteral("Common"));
        const QString look = common.readEntry("PanelLook", QString());
        // (Aurora as the style decides it, Helper::loadConfig: the decoration's theme first, the Variant key when the
        // theme says nothing)
        const QString theme = KSharedConfig::openConfig(QStringLiteral("kwinrc"))->group(QStringLiteral("org.kde.kdecoration2")).readEntry("theme", QString());
        bool aurora;
        if (theme.startsWith(QLatin1String("Breeze NG Aurora"), Qt::CaseInsensitive)) {
            aurora = true;
        } else if (theme.compare(QLatin1String("Breeze NG Glass"), Qt::CaseInsensitive) == 0 || theme.compare(QLatin1String("Breeze NG Soft"), Qt::CaseInsensitive) == 0) {
            aurora = false;
        } else {
            aurora = common.readEntry("Variant", QString()) == QLatin1String("Aurora");
        }
        return aurora && (look == QLatin1String("raised") || look == QLatin1String("tinted"));
    }();
    return on;
}

void giveAir(QObject *owner, bool drawer = false)
{
    owner->setProperty("_breeze_ng_air", true);
    // (written as QML writes a property, which takes the row's own binding away: since KDE Frameworks 6.31 a row
    // binds its insets to its padding (inset = padding - 4), so a plain setProperty of the insets was taken back as
    // soon as the padding below changed: a selection of 22 px in a row of 36, squashed, the rows far apart)
    auto write = [owner](const char *name, qreal value) {
        QQmlProperty(owner, QString::fromLatin1(name)).write(value);
    };
    const qreal inset = 8;
    for (const char *name : {"leftPadding", "rightPadding"}) {
        // (once: a row given its air again after its insets were reset may have kept its padding, which already holds
        // the inset: the padding we set is remembered, and added to only when the row has another one now)
        const QByteArray mark = QByteArray("_breeze_ng_padded_") + name;
        const qreal now = owner->property(name).toReal();
        if (!owner->property(mark).isValid() || owner->property(mark).toReal() != now) {
            write(name, now + inset);
            owner->setProperty(mark, now + inset);
        }
    }
    if (compactSide() && drawer) {
        // (a drawer's rows: Kirigami fixes the size of their icons, 22 px, in a layout of its own that a property
        // written from here does not reach. The same rows of 32 px, round the icons as they are)
        for (const char *name : {"topPadding", "bottomPadding"}) {
            write(name, 5.0);
        }
    } else if (compactSide()) {
        for (const char *name : {"topPadding", "bottomPadding"}) {
            write(name, 7.0); // (rows of 32 px, as Dolphin NG's)
        }
        for (const char *name : {"icon.width", "icon.height"}) {
            write(name, 16);
        }
    }
    // (the insets last: whatever a binding made of them while the padding changed, they end as these)
    for (const char *name : {"leftInset", "rightInset"}) {
        write(name, inset);
    }
    for (const char *name : {"topInset", "bottomInset"}) {
        write(name, 1.0);
    }
}

// debugging (BREEZE_NG_DEBUG_GRAB=folder): a few seconds after a window is first seen, a picture of it in that folder
// and the geometry of every row (item delegate) in it. With QT_QPA_PLATFORM=offscreen nothing opens on a screen
void debugGrab(QObject *owner)
{
    static const QString folder = qEnvironmentVariable("BREEZE_NG_DEBUG_GRAB");
    const auto item = qobject_cast<QQuickItem *>(owner);
    QQuickWindow *window = item ? item->window() : nullptr;
    if (folder.isEmpty() || !window || window->property("_breeze_ng_grab").toBool()) {
        return;
    }
    window->setProperty("_breeze_ng_grab", true);
    static int count = 0;
    const int number = ++count;
    QPointer<QQuickWindow> guard(window);
    QTimer::singleShot(qEnvironmentVariableIntValue("BREEZE_NG_DEBUG_GRAB_MS") > 0 ? qEnvironmentVariableIntValue("BREEZE_NG_DEBUG_GRAB_MS") : 6000, window, [guard, number] {
        if (!guard) {
            return;
        }
        const QString name = QStringLiteral("%1/%2-%3x%4.png").arg(folder).arg(number).arg(guard->width()).arg(guard->height());
        qWarning("breeze-ng grab: %s %s side %d saved %d", guard->metaObject()->className(), qPrintable(name), int(guard->property("_breeze_ng_side").toBool()),
                 int(guard->grabWindow().save(name)));
        std::function<void(QQuickItem *, int)> visit = [&](QQuickItem *node, int depth) {
            if (node->inherits("QQuickItemDelegate") && node->isVisible() && node->width() > 0) {
                const QQuickItem *bg = node->property("background").value<QQuickItem *>();
                const QQuickItem *up = node->parentItem();
                const QPointF at = node->mapToScene(QPointF(0, 0));
                qWarning("breeze-ng row: %s \"%s\" at %.0f,%.0f w %.0f h %.0f air %d (parent %s w %.0f) insets l%.0f r%.0f t%.0f b%.0f padding l%.0f r%.0f t%.0f b%.0f bg %s x %.0f y %.0f w %.0f h %.0f",
                         node->metaObject()->className(), qPrintable(node->property("text").toString().left(18)), at.x(), at.y(), node->width(), node->height(),
                         int(node->property("_breeze_ng_air").toBool()), up ? up->metaObject()->className() : "-", up ? up->width() : 0.0,
                         node->property("leftInset").toReal(), node->property("rightInset").toReal(), node->property("topInset").toReal(), node->property("bottomInset").toReal(),
                         node->property("leftPadding").toReal(), node->property("rightPadding").toReal(), node->property("topPadding").toReal(), node->property("bottomPadding").toReal(),
                         bg ? bg->metaObject()->className() : "-", bg ? bg->x() : 0.0, bg ? bg->y() : 0.0, bg ? bg->width() : 0.0, bg ? bg->height() : 0.0);
            }
            if (depth < 60) {
                const auto children = node->childItems();
                for (QQuickItem *child : children) {
                    visit(child, depth + 1);
                }
            }
        };
        visit(guard->contentItem(), 0);
    });
}

// The delegates do not ask for a theme of their own, and a list makes them as it scrolls: once a sidebar's window is
// known, its rows are looked at after its animations, now and then
// A row of a Kirigami application's own sidebar (its global drawer: Discover's): the same rows as a sidebar view's
static bool drawerRow(const QQuickItem *node)
{
    const QByteArray name = node->metaObject()->className();
    return name.startsWith("BaseGlobalDrawerActionItem") || name.startsWith("GlobalDrawerActionItem") || name.startsWith("ActionListItem");
}

// A row of an application's own drawer: its icon as small as a sidebar's (16 px: Kirigami fixes it at 22 through the
// layout's attached properties, which are written here in its place), and, once per drawer, the sidebar's card
// under the drawer's content
static void drawerExtras(QQuickItem *row, QObject *notifier)
{
    if (compactSide()) {
        bool small = false; // (an icon was found and made small: only then the padding of a row with a small icon)
        std::function<void(QQuickItem *, int)> icons = [&](QQuickItem *node, int depth) {
            const QByteArray name = node->metaObject()->className();
            if (name == "Icon" || name.startsWith("Icon_") || name.contains("KirigamiIcon") || name.contains("Primitives::Icon")) {
                if (node->width() > 16 && node->width() <= 24) {
                    for (QObject *child : node->children()) {
                        if (QByteArray(child->metaObject()->className()).contains("LayoutAttached")) {
                            for (const char *prop : {"preferredWidth", "preferredHeight", "minimumWidth", "minimumHeight", "maximumWidth", "maximumHeight"}) {
                                QQmlProperty(child, QString::fromLatin1(prop)).write(16);
                            }
                            small = true;
                        }
                    }
                }
                return;
            }
            if (depth < 6) {
                const auto children = node->childItems();
                for (QQuickItem *child : children) {
                    icons(child, depth + 1);
                }
            }
        };
        icons(row, 0);
        if (small || row->property("icon").isValid()) {
            for (const char *name : {"icon.width", "icon.height"}) {
                QQmlProperty(row, QString::fromLatin1(name)).write(16); // (a row that takes its icon's size as a property)
            }
        }
        if (small || row->property("icon").isValid()) {
            for (const char *name : {"topPadding", "bottomPadding"}) {
                QQmlProperty(row, QString::fromLatin1(name)).write(7.0); // (16 px of icon: rows of 32 with 7 above and below, as a sidebar view's)
            }
        }
    }
    // the drawer's own item: the popup item its rows are in
    for (QQuickItem *up = row->parentItem(); up; up = up->parentItem()) {
        const QByteArray name = up->metaObject()->className();
        if (name.contains("PopupItem") || name.contains("DrawerItem")) {
            if (!up->property("_breeze_ng_side_carded").toBool()) {
                up->setProperty("_breeze_ng_side_carded", true);
                new SideCard(up, notifier);
                // (in relief the card stands 6 px inside the drawer: its content, the search field of System Settings'
                // header first, would lie on the card's edge, "c'è bisogno di un po' di margin intorno alla ricerca",
                // 2026-12-19. The drawer's padding grows by as much)
                if (panelsInRelief()) {
                    for (const char *name : {"leftPadding", "rightPadding", "topPadding", "bottomPadding"}) {
                        QQmlProperty padding(up, QString::fromLatin1(name));
                        if (padding.isValid()) {
                            padding.write(padding.read().toReal() + 6.0);
                        }
                    }
                }
            }
            break;
        }
    }
}

// Panels in relief (PanelLook): the widget style lays the card of a sidebar view 6 px inside the view when the view lies
// on its window's side, and the view's content ran to its own edges: System Settings' search field lay on the card's
// edge ("c'è bisogno di un po' di margin intorno alla ricerca in alto nella sidebar", 2026-12-19). The view's root item
// is kept 6 px in from every side, inside the card.
static void insetSideRoot(QQuickWindow *window)
{
    if (!window || window->property("_breeze_ng_relief_inset").toBool()) {
        return;
    }
    QPoint offset;
    const QWindow *host = QQuickRenderControl::renderWindowFor(window, &offset);
    if (!host || host == window || !(offset.x() <= 8 || offset.x() + window->width() >= host->width() - 8)) {
        return; // (a list inside a page: its card is the whole view, the content already inside it)
    }
    QQuickItem *content = window->contentItem();
    QQuickItem *root = nullptr;
    const auto children = content ? content->childItems() : QList<QQuickItem *>();
    for (QQuickItem *child : children) {
        if (child->width() >= content->width() - 1 && child->height() >= content->height() - 1) {
            root = child;
            break;
        }
    }
    if (!root) {
        return;
    }
    window->setProperty("_breeze_ng_relief_inset", true);
    const QPointer<QQuickItem> rootGuard(root);
    auto fit = [rootGuard, content] {
        if (!rootGuard) {
            return;
        }
        const qreal m = 6;
        const QPointF at(m, m);
        const QSizeF size(qMax(0.0, content->width() - 2 * m), qMax(0.0, content->height() - 2 * m));
        if (rootGuard->position() != at || rootGuard->size() != size) {
            rootGuard->setPosition(at);
            rootGuard->setSize(size);
        }
    };
    // (the view sizes its root to itself at each resize: taken back in at once)
    QObject::connect(content, &QQuickItem::widthChanged, root, fit);
    QObject::connect(content, &QQuickItem::heightChanged, root, fit);
    QObject::connect(root, &QQuickItem::widthChanged, root, fit);
    QObject::connect(root, &QQuickItem::heightChanged, root, fit);
    fit();
}

void sideRowAir(QObject *owner, QObject *notifier)
{
    if (!owner) {
        return;
    }
    const auto item = qobject_cast<QQuickItem *>(owner);
    QQuickWindow *window = item ? item->window() : nullptr;
    if (window && panelsInRelief() && sideView(owner)) {
        insetSideRoot(window);
    }
    if (!window || hasHook(window, 1)) {
        return;
    }
    // (a sidebar view inside a window of widgets, all of its rows; in a window of an application's own, only the rows
    // of its drawer: Discover's stood 36 px apart beside System Settings' 32)
    const bool side = sideView(owner);
    if (!side && !(window->inherits("QQuickApplicationWindow") && !window->inherits("PlasmaQuick::PlasmaWindow"))) {
        return;
    }
    setHook(window, 1);
    QPointer<QObject> notifierGuard(notifier);
    auto walk = [window, side, notifierGuard] {
        QObject *notifier = notifierGuard.data();
        if (!notifier) {
            return;
        }
        std::function<void(QQuickItem *, int)> visit = [&](QQuickItem *node, int depth) {
            // (a sidebar's list a little in from its top: its first row stood right against the line under the page's
            // title, System Settings' second column, 2026-12-21)
            if (side && node->inherits("QQuickListView") && !node->property("_breeze_ng_top_air").toBool()) {
                node->setProperty("_breeze_ng_top_air", true);
                if (node->property("topMargin").toReal() < 1) {
                    node->setProperty("topMargin", 6.0);
                }
            }
            // (given again when its insets are not ours any more: a list reuses its rows as it scrolls or reloads,
            // and a reused row got its own insets back while keeping our mark: its icon stood further left)
            // A section header of a sidebar (Kirigami.ListSectionHeader: "Input & Output" in System Settings): Kirigami
            // draws its title at 75 %, which on the frost of a light scheme came out washed: full ink there
            if (node->inherits("QQuickItemDelegate") && QByteArray(node->metaObject()->className()).startsWith("ListSectionHeader")
                && !node->property("_breeze_ng_header_ink").toBool() && QGuiApplication::palette().color(QPalette::Window).lightnessF() >= 0.5) {
                node->setProperty("_breeze_ng_header_ink", true);
                std::function<void(QQuickItem *, int)> ink = [&](QQuickItem *item, int level) {
                    if (item->inherits("QQuickText") && item->opacity() < 1.0 && item->opacity() >= 0.7) {
                        item->setOpacity(1.0);
                    }
                    if (level < 5) {
                        const auto children = item->childItems();
                        for (QQuickItem *child : children) {
                            ink(child, level + 1);
                        }
                    }
                };
                ink(node, 0);
            }
            // (a row of a sidebar drawn inside a window of widgets: told to the widget style, which paints its
            // selection otherwise there. See Style::drawPanelItemViewItemPrimitive)
            // (and only where that selection's opacity would be added to the window's, see glassRight)
            if (side && node->inherits("QQuickItemDelegate")) {
                const bool added = node->window() && node->window()->inherits("QQuickWidgetOffscreenWindow") && !glassRight(node->window());
                if (const QVariant before = node->property("_breeze_ng_in_widgets"); !before.isValid() || before.toBool() != added) {
                    node->setProperty("_breeze_ng_in_widgets", added);
                }
            }
            if (node->inherits("QQuickItemDelegate") && (side || drawerRow(node)) && (!node->property("_breeze_ng_air").toBool() || node->property("leftInset").toReal() != node->property("_breeze_ng_air_at").toReal()
                                                           || node->property("topInset").toReal() != 1.0 || node->property("bottomInset").toReal() != 1.0)) {
                node->setProperty("_breeze_ng_air", true);
                giveAir(node, !side);
                if (!side) {
                    drawerExtras(node, notifier);
                }
                node->setProperty("_breeze_ng_air_at", node->property("leftInset").toReal());
                if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_AIR")) {
                    const QQuickItem *bg = node->property("background").value<QQuickItem *>();
                    const QQuickItem *up = node->parentItem();
                    qWarning("breeze-ng air: %s \"%s\" x %.0f w %.0f h %.0f (parent %s w %.0f, its parent w %.0f) insets l%.0f r%.0f t%.0f b%.0f padding l%.0f r%.0f t%.0f b%.0f bg %s x %.0f w %.0f h %.0f",
                             node->metaObject()->className(), qPrintable(node->property("text").toString().left(20)), node->x(), node->width(), node->height(),
                             up ? up->metaObject()->className() : "-", up ? up->width() : 0.0, up && up->parentItem() ? up->parentItem()->width() : 0.0,
                             node->property("leftInset").toReal(), node->property("rightInset").toReal(), node->property("topInset").toReal(), node->property("bottomInset").toReal(),
                             node->property("leftPadding").toReal(), node->property("rightPadding").toReal(), node->property("topPadding").toReal(), node->property("bottomPadding").toReal(),
                             bg ? bg->metaObject()->className() : "-", bg ? bg->x() : 0.0, bg ? bg->width() : 0.0, bg ? bg->height() : 0.0);
                }
            }
            if (depth < 40) {
                const auto children = node->childItems();
                for (QQuickItem *child : children) {
                    visit(child, depth + 1);
                }
            }
        };
        visit(window->contentItem(), 0);
    };
    auto last = std::make_shared<QElapsedTimer>();
    auto pending = std::make_shared<bool>(false);
    QPointer<QQuickWindow> guard(window);
    const int pause = side ? 250 : 1000; // (a whole application's window is a larger tree than a sidebar's: looked at less often)
    QObject::connect(window, &QQuickWindow::afterAnimating, window, [walk, last, pending, guard, pause] {
        if (!last->isValid() || last->elapsed() > pause) {
            last->start();
            walk();
        } else if (!*pending && guard) {
            // (a frame inside the pause: looked at once more when it ends. A row made by the last frames of a
            // page's loading was otherwise never seen, and stood without its air, its icon further left)
            *pending = true;
            QTimer::singleShot(300, guard, [walk, last, pending] {
                *pending = false;
                last->start();
                walk();
            });
        }
    });
    walk();
}

// Is this item the background of the control above it (a card's DefaultCardBackground, a form card's rounded sheet)?
// Under a veiled control only its background takes the veil: content inside it (a table in a card) stands on that
// veil already, and a second one made it a lighter block.
bool isBackground(const QObject *owner)
{
    const auto item = qobject_cast<const QQuickItem *>(owner);
    if (!item) {
        return false;
    }
    const QByteArray name = item->metaObject()->className();
    if (name.contains("Background") || name.startsWith("ShadowedRectangle")) {
        return true;
    }
    const QQuickItem *parent = item->parentItem();
    return parent && parent->property("background").value<QQuickItem *>() == item;
}

// Calls a function when a signal found by name is sent (a signal of a QML type, unknown at compile time)
// The sheet of a Kirigami inline message: a gradient of the message's colour, more of it at the icon's side, fading
// to nearly white (a dark scheme: to nearly nothing), in place of the block of colour Kirigami draws
class MessageSheet : public QQuickPaintedItem
{
public:
    explicit MessageSheet(QQuickItem *background)
        : QQuickPaintedItem(background)
    {
        setAntialiasing(true);
        auto fit = [this, background] {
            setSize(QSizeF(background->width(), background->height()));
            update();
        };
        connect(background, &QQuickItem::widthChanged, this, fit);
        connect(background, &QQuickItem::heightChanged, this, fit);
        fit();
    }
    // the message's own icon (an emblem of the icon theme, a flat square or triangle) gives way to a badge drawn
    // here, where it stood: a disc of the message's colour with a white sign
    void setBadge(QQuickItem *icon, int type)
    {
        m_type = type;
        if (m_icon == icon) {
            update();
            return;
        }
        m_icon = icon;
        if (icon) {
            icon->setOpacity(0.0);
            connect(icon, &QQuickItem::xChanged, this, [this] {
                update();
            });
            connect(icon, &QQuickItem::yChanged, this, [this] {
                update();
            });
        }
        update();
    }
    void setInset(qreal x, qreal y)
    {
        m_insetX = x;
        m_insetY = y;
        update();
    }
    bool hasKind() const
    {
        return m_kind.isValid();
    }
    void setKind(const QColor &kind, qreal radius)
    {
        m_kind = kind;
        m_radius = radius;
        update();
    }
    void paint(QPainter *painter) override
    {
        if (!m_kind.isValid()) {
            return;
        }
        const bool dark = QGuiApplication::palette().color(QPalette::Window).lightnessF() < 0.5;
        const bool reversed = QGuiApplication::layoutDirection() == Qt::RightToLeft;
        const QRectF rect = QRectF(0, 0, width(), height()).adjusted(m_insetX, m_insetY, -m_insetX, -m_insetY);
        const qreal m_radius = (m_insetX > 0 && this->m_radius < 1) ? 8 : this->m_radius;
        // a card of glass, as the panels (lighter and denser at the top), and the message's colour over it,
        // see-through: more at the icon's side, a breath at the other; a hairline of the colour round it
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setPen(Qt::NoPen);
        QLinearGradient card(rect.topLeft(), rect.bottomLeft());
        card.setColorAt(0.0, dark ? QColor(30, 34, 52, 110) : QColor(255, 255, 255, 110));
        card.setColorAt(1.0, dark ? QColor(4, 5, 12, 80) : QColor(255, 255, 255, 50));
        painter->setBrush(card);
        painter->drawRoundedRect(rect, m_radius, m_radius);
        auto kind = [&](qreal alpha) {
            QColor c = m_kind;
            c.setAlphaF(alpha);
            return c;
        };
        QLinearGradient fill(reversed ? rect.topRight() : rect.topLeft(), reversed ? rect.topLeft() : rect.topRight());
        fill.setColorAt(0.0, kind(dark ? 0.42 : 0.34));
        fill.setColorAt(1.0, kind(dark ? 0.12 : 0.10));
        painter->setBrush(fill);
        painter->setPen(QPen(kind(dark ? 0.45 : 0.30), 1));
        painter->drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), m_radius, m_radius);
        if (m_icon && m_icon->width() > 4) {
            const QRectF disc(m_icon->mapToItem(this, QPointF(0, 0)), QSizeF(m_icon->width(), m_icon->height()));
            QLinearGradient body(disc.topLeft(), disc.bottomLeft());
            body.setColorAt(0.0, m_kind.lighter(118));
            body.setColorAt(1.0, m_kind);
            painter->setPen(Qt::NoPen);
            painter->setBrush(body);
            painter->drawEllipse(disc);
            const QPointF c = disc.center();
            const qreal u = disc.width() / 22.0;
            painter->setPen(QPen(QColor(255, 255, 255), 2.0 * u, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter->setBrush(Qt::NoBrush);
            switch (m_type) {
            case 1: // positive: a tick
                painter->drawPolyline(QPolygonF({c + QPointF(-4.5, 0.5) * u, c + QPointF(-1.5, 3.5) * u, c + QPointF(4.5, -3.5) * u}));
                break;
            case 2: // warning: an exclamation mark
                painter->drawLine(c + QPointF(0, -5) * u, c + QPointF(0, 1) * u);
                painter->drawPoint(c + QPointF(0, 4.6) * u);
                break;
            case 3: // error: a cross
                painter->drawLine(c + QPointF(-3.5, -3.5) * u, c + QPointF(3.5, 3.5) * u);
                painter->drawLine(c + QPointF(3.5, -3.5) * u, c + QPointF(-3.5, 3.5) * u);
                break;
            default: // information: an i
                painter->drawPoint(c + QPointF(0, -4.6) * u);
                painter->drawLine(c + QPointF(0, -1) * u, c + QPointF(0, 5) * u);
                break;
            }
        }
    }

private:
    QColor m_kind;
    qreal m_radius = 0;
    qreal m_insetX = 0, m_insetY = 0;
    QPointer<QQuickItem> m_icon;
    int m_type = 0;
};

class Relay : public QObject
{
    Q_OBJECT
public:
    Relay(QObject *parent, std::function<void()> call)
        : QObject(parent)
        , m_call(std::move(call))
    {
    }
public Q_SLOTS:
    void fire()
    {
        m_call();
    }

private:
    std::function<void()> m_call;
};

// A ring chart of KQuickCharts with one value (System Monitor's gauges: CPU, memory) drawn as the rings of the widget
// style are (BreezeNg::paintAuroraRing, the setting AuroraRing): the chart itself only takes a colour and a thickness. The
// gauge lies over the chart, which is hidden while the gauge draws; a chart of several values, or the plain ring of the
// settings, is left to the chart
class RingGauge : public QQuickPaintedItem
{
public:
    RingGauge(QQuickItem *chart, Look *look, QObject *notifier)
        : QQuickPaintedItem(chart->parentItem())
        , m_chart(chart)
        , m_look(look)
    {
        setAntialiasing(true);
        setZ(chart->z() + 0.5);
        auto fit = [this] {
            if (m_chart) {
                setPosition(m_chart->position());
                setSize(m_chart->size());
                update();
            }
        };
        for (auto signal : {&QQuickItem::xChanged, &QQuickItem::yChanged, &QQuickItem::widthChanged, &QQuickItem::heightChanged}) {
            connect(chart, signal, this, fit);
        }
        connect(chart, &QQuickItem::visibleChanged, this, [this] {
            setVisible(m_chart && m_chart->isVisible());
        });
        connect(chart, &QObject::destroyed, this, &QObject::deleteLater);
        QObject::connect(notifier, SIGNAL(changed()), this, SLOT(update()));
        for (const char *signal : {"valueSourcesChanged()", "rangeChanged()"}) {
            if (chart->metaObject()->indexOfSignal(signal) >= 0) {
                QObject::connect(chart, QByteArray("2" + QByteArray(signal)).constData(), this, SLOT(update()));
            }
        }
        if (QObject *range = chart->property("range").value<QObject *>(); range && range->metaObject()->indexOfSignal("rangeChanged()") >= 0) {
            QObject::connect(range, SIGNAL(rangeChanged()), this, SLOT(update()));
        }
        connect(chart, &QQuickItem::opacityChanged, this, [this] {
            if (m_hidden && m_chart && m_chart->opacity() != 0.0) {
                update(); // (paint() takes the new value over)
            }
        });
        watch();
        fit();
    }

    void paint(QPainter *painter) override
    {
        if (!m_chart) {
            return;
        }
        // (the chart may be given another source, or the source another model, after the gauge was made)
        watch();
        qreal fraction = 0.0;
        const qreal side = qMin(width(), height());
        const QRectF rect((width() - side) / 2, (height() - side) / 2, side, side);
        const qreal thickness = qMax(5.0, m_chart->property("thickness").toReal());
        // (a chart too small for the ring of the settings is left to the chart)
        const bool ours = m_look->ring != BreezeNg::RingPlain && BreezeNg::auroraRingFits(rect, thickness, m_look->ring) && reading(&fraction);
        if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_QUICK") && !m_told) {
            m_told = true;
            QQmlListReference sources(m_chart, "valueSources");
            qWarning("breeze-ng ring gauge: sources valid %d count %d, source %s, ours %d, ring %d", int(sources.isValid()), int(sources.isValid() ? sources.count() : -1),
                     m_source ? m_source->metaObject()->className() : "-", int(ours), m_look->ring);
        }
        // (the chart is hidden only while the gauge stands in for it, and gets back the opacity it had: a chart the
        // gauge does not draw is the application's own)
        if (ours && !m_hidden) {
            m_hidden = true;
            m_opacity = m_chart->opacity();
            m_chart->setOpacity(0.0);
            setOpacity(m_opacity);
        } else if (!ours && m_hidden) {
            m_hidden = false;
            m_chart->setOpacity(m_opacity);
        } else if (ours && m_chart->opacity() != 0.0) {
            // (the application gave the chart another opacity meanwhile: that is the one to keep, and to give back)
            m_opacity = m_chart->opacity();
            m_chart->setOpacity(0.0);
            setOpacity(m_opacity);
        }
        if (!ours) {
            return;
        }
        const qreal fromAngle = m_chart->property("fromAngle").isValid() ? m_chart->property("fromAngle").toReal() : 0.0;
        const qreal toAngle = m_chart->property("toAngle").isValid() ? m_chart->property("toAngle").toReal() : 360.0;
        const QPalette palette = QGuiApplication::palette();
        const bool dark = palette.color(QPalette::Window).lightnessF() < 0.5;
        const QColor accent = palette.color(QPalette::Active, QPalette::Highlight);
        const bool grey = accent.hslSaturationF() < 0.15;
        const qreal hue = accent.hslHueF() < 0 ? 0.58 : accent.hslHueF();
        // (a second accent with next to no colour stays as it is, like the first: only one not set gets the hue next
        // to the accent's)
        const bool second = m_look->second.isValid();
        const bool grey2 = second && (m_look->second.hslHueF() < 0 || m_look->second.hslSaturationF() < 0.15);
        const qreal hue2 = second && !grey2 ? m_look->second.hslHueF() : std::fmod(hue + 0.17, 1.0);
        QColor track = palette.color(QPalette::WindowText);
        track.setAlphaF(dark ? 0.16 : 0.13);
        // (the chart's angles run clockwise from twelve o'clock)
        BreezeNg::paintAuroraRing(painter, rect, thickness, 90.0 - fromAngle, -(toAngle - fromAngle), fraction, m_look->ring,
                                  grey ? accent : QColor::fromHslF(hue, dark ? 0.90 : 0.80, dark ? 0.66 : 0.50),
                                  grey2 ? m_look->second : ((grey && !second) ? accent : QColor::fromHslF(hue2, dark ? 0.88 : 0.68, dark ? 0.72 : 0.56)), track);
    }

private:
    // The one source of a chart with one ring; none for a chart of several rings (one source each), left to the chart
    QObject *valueSource() const
    {
        QQmlListReference sources(m_chart, "valueSources");
        return (sources.isValid() && sources.count() == 1) ? sources.at(0) : nullptr;
    }

    // Follows the chart's source and the source's model, whichever they are now
    void watch()
    {
        QObject *source = m_chart ? valueSource() : nullptr;
        if (source != m_source) {
            if (m_source) {
                m_source->disconnect(this);
            }
            m_source = source;
            if (source) {
                for (const char *signal : {"dataChanged()", "modelChanged()", "columnChanged()", "roleNameChanged()", "indexColumnsChanged()"}) {
                    if (source->metaObject()->indexOfSignal(signal) >= 0) {
                        QObject::connect(source, QByteArray("2" + QByteArray(signal)).constData(), this, SLOT(update()));
                    }
                }
            }
        }
        QAbstractItemModel *model = source ? qobject_cast<QAbstractItemModel *>(source->property("model").value<QObject *>()) : nullptr;
        if (model != m_model) {
            if (m_model) {
                m_model->disconnect(this);
            }
            m_model = model;
            if (model) {
                auto again = [this] {
                    update();
                };
                connect(model, &QAbstractItemModel::dataChanged, this, again);
                connect(model, &QAbstractItemModel::modelReset, this, again);
                connect(model, &QAbstractItemModel::layoutChanged, this, again);
                connect(model, &QAbstractItemModel::columnsInserted, this, again);
                connect(model, &QAbstractItemModel::columnsRemoved, this, again);
                connect(model, &QAbstractItemModel::rowsInserted, this, again);
                connect(model, &QAbstractItemModel::rowsRemoved, this, again);
            }
        }
    }

    // The part of the ring to fill, worked out as the chart does (PieChart::onDataChanged, RangeGroup::calculateRange
    // and ModelSource::item of KQuickCharts; the source's count and values are C++ methods out of reach here, so they
    // are read from its model). False when this is not a chart of one value the gauge can draw as the chart would
    bool reading(qreal *fraction) const
    {
        if (!m_source || !m_model) {
            return false;
        }
        const bool byColumns = m_source->property("indexColumns").toBool();
        if ((byColumns ? m_model->columnCount() : m_model->rowCount()) != 1) {
            return false;
        }
        const int role = m_model->roleNames().key(m_source->property("roleName").toString().toLatin1(), -1);
        const int column = byColumns ? 0 : m_source->property("column").toInt();
        const QModelIndex index = m_model->index(0, column);
        const QObject *range = m_chart->property("range").value<QObject *>();
        if (role < 0 || !index.isValid() || !range) {
            return false;
        }
        const qreal value = m_model->data(index, role).toReal();
        const bool automatic = range->property("automatic").toBool();
        if (!automatic && !(range->property("to").toReal() > range->property("from").toReal())) {
            return false; // (RangeGroup::isValid: the chart draws nothing with such a range)
        }
        // (an automatic range starts at nought and ends at the value or at the limit its model carries, the sensors'
        // own, whichever is more)
        const QVariant least = m_model->property("minimum"), most = m_model->property("maximum");
        const qreal start = automatic ? 0.0 : range->property("from").toReal();
        // (ModelSource::maximum: a model's maximum that tells its changes is taken as it is, also when equal to the
        // minimum; one that does not only when the two differ)
        const int mostIndex = m_model->metaObject()->indexOfProperty("maximum");
        const bool told = mostIndex >= 0 && m_model->metaObject()->property(mostIndex).hasNotifySignal();
        qreal end = automatic ? qMax(value, (most.isValid() && (told || most != least)) ? most.toReal() : value) : range->property("to").toReal();
        end = qMax(end, range->property("minimum").toReal());
        if (const qreal step = range->property("increment").toReal(); step > 0.0) {
            end = step * std::ceil(end / step);
        }
        if (!(end - start > 0.0)) {
            return false;
        }
        *fraction = qBound(0.0, qMin(value - start, end) / (end - start), 1.0);
        return true;
    }

    QPointer<QQuickItem> m_chart;
    Look *m_look;
    QPointer<QObject> m_source;
    QPointer<QAbstractItemModel> m_model;
    qreal m_opacity = 1.0;
    bool m_hidden = false;
    bool m_told = false;
};

// The ring charts of KQuickCharts on glass: their track is worked out from the theme's background, see-through here, and
// came out a thick ring of solid white (or dark) with a dull arc. A thinner ring with round ends on a quiet track, and a
// RingGauge over each. Charts come and go with the pages: looked for now and then while the window shows
void ringCharts(QQuickWindow *window, Look *look, QObject *notifier)
{
    auto timer = new QTimer(window);
    timer->setInterval(1500);
    QPointer<QQuickWindow> guard(window);
    QObject::connect(timer, &QTimer::timeout, window, [guard, look, notifier] {
        if (!guard || !guard->isVisible()) {
            return;
        }
        const bool dark = QGuiApplication::palette().color(QPalette::Window).lightnessF() < 0.5;
        std::function<void(QQuickItem *, int)> visit = [&](QQuickItem *node, int depth) {
            if (node->inherits("PieChart") && !node->property("_breeze_ng_ring").toBool() && node->property("thickness").isValid() && node->parentItem()) {
                node->setProperty("_breeze_ng_ring", true);
                // (through QQmlProperty: the face binds these, and a bound value would come back. A solid tone for the
                // track: the chart adds a see-through colour to what is under it, and a faint ink came out lighter than
                // the card, a white ring again)
                const QPalette palette = QGuiApplication::palette();
                const QColor window = palette.color(QPalette::Window), text = palette.color(QPalette::WindowText);
                const qreal t = dark ? 0.20 : 0.16;
                QQmlProperty(node, QStringLiteral("backgroundColor"))
                    .write(QColor::fromRgbF(window.redF() + (text.redF() - window.redF()) * t, window.greenF() + (text.greenF() - window.greenF()) * t,
                                            window.blueF() + (text.blueF() - window.blueF()) * t));
                QQmlProperty(node, QStringLiteral("thickness")).write(qMax(5.0, node->property("thickness").toReal() * 0.62));
                QQmlProperty(node, QStringLiteral("smoothEnds")).write(true);
                inject(new RingGauge(node, look, notifier));
            }
            if (depth < 60) {
                const auto children = node->childItems();
                for (QQuickItem *child : children) {
                    visit(child, depth + 1);
                }
            }
        };
        visit(guard->contentItem(), 0);
    });
    timer->start();
}

// A Kirigami.Separator laid across the top of a window, right under the title bar (the authentication dialog has one):
// its colour is worked out from a background that is see-through here and came out a solid dark line between the title
// bar and the glass. Aurora has no line there: the two are one sheet. Looked for when the window shows
void topLine(QQuickWindow *window)
{
    QPointer<QQuickWindow> guard(window);
    auto hide = [guard] {
        if (!guard) {
            return;
        }
        std::function<void(QQuickItem *, int)> visit = [&](QQuickItem *node, int depth) {
            if (QByteArray(node->metaObject()->className()).startsWith("Separator") && node->height() <= 2 && node->width() >= guard->width() - 2
                && qAbs(node->mapToScene(QPointF(0, 0)).y()) <= 1) {
                node->setOpacity(0.0);
            }
            if (depth < 5) {
                const auto children = node->childItems();
                for (QQuickItem *child : children) {
                    visit(child, depth + 1);
                }
            }
        };
        visit(guard->contentItem(), 0);
    };
    QObject::connect(window, &QWindow::visibleChanged, window, [guard, hide](bool visible) {
        if (visible) {
            QTimer::singleShot(0, guard, hide);
            QTimer::singleShot(300, guard, hide);
        }
    });
    QTimer::singleShot(0, window, hide);
    QTimer::singleShot(600, window, hide);
}

// A plain Rectangle that covers (nearly) the whole window in the scheme's solid base or window colour is the page's
// background painted by the application itself (Elisa's main view is one: palette.base, not Kirigami's theme): in
// Aurora it hid the glass, the body was a solid block under a glass title bar. It is cleared to show the glass.
void unfillCovers(QQuickWindow *window)
{
    // (only a background as large as the window, near the top of the tree, and only while the window fills: walking
    // the items at every frame made System Settings stutter, and an object of ours among a rectangle's children
    // crashed Kirigami's theme updates)
    if (!window || hasHook(window, 2)) {
        return;
    }
    setHook(window, 2);
    QPointer<QQuickWindow> guard(window);
    auto walk = [guard] {
        if (!guard) {
            return;
        }
        const QPalette palette = QGuiApplication::palette();
        const QColor base = palette.color(QPalette::Base), ground = palette.color(QPalette::Window);
        const QSizeF size = guard->size();
        auto close = [](const QColor &a, const QColor &b) {
            return qAbs(a.red() - b.red()) + qAbs(a.green() - b.green()) + qAbs(a.blue() - b.blue()) <= 6;
        };
        std::function<void(QQuickItem *, int)> visit = [&](QQuickItem *node, int depth) {
            if (node->inherits("QQuickRectangle") && node->width() >= size.width() * 0.95 && node->height() >= size.height() * 0.6) {
                const QColor colour = node->property("color").value<QColor>();
                const bool neutral = colour.hslSaturationF() < 0.12 && qAbs(colour.lightnessF() - ground.lightnessF()) < 0.12;
                if (colour.alpha() == 255 && (close(colour, base) || close(colour, ground) || neutral)) {
                    // (by QQmlProperty, which takes the application's binding off too: with setProperty the colour
                    // came back the first time the binding was worked out again, and Elisa's view was a solid
                    // white block whenever its window lost the focus, 2026-12-16)
                    QQmlProperty::write(node, QStringLiteral("color"), QColor(Qt::transparent));
                }
            }
            if (depth < 3) {
                const auto children = node->childItems();
                for (QQuickItem *child : children) {
                    visit(child, depth + 1);
                }
            }
        };
        visit(guard->contentItem(), 0);
    };
    for (int delay : {0, 300, 900, 2000, 4000}) {
        QTimer::singleShot(delay, window, walk);
    }
}


// Text on the glass gets a shadow of the opposite tone, as in the widget applications (Breeze NG's "Text shadow":
// Never, When the contrast may be low, Always): QtQuick's own Text.Raised, a copy of the text one pixel below in a
// colour of its own, cheap to draw. "When the contrast may be low" reckons the worst case, as Helper::textShadow
// does: a white window behind light text (a black one behind dark text) seen through the glass, against 4.5:1.
// Not under text on a selection (its own solid fill), nor under dimmed or disabled text (the shadow smudged it), and
// never over a style the application chose. Texts come and go as pages change and lists scroll: looked at after the
// window's animations, now and then.
bool shadowNeeded(const Look &look)
{
    const QString mode = KSharedConfig::openConfig(QStringLiteral("breezengrc"))->group(QStringLiteral("Common")).readEntry("TextShadow", QStringLiteral("LowContrast"));
    if (mode == QLatin1String("Never")) {
        return false;
    }
    if (mode == QLatin1String("Always")) {
        return true;
    }
    const QPalette palette = QGuiApplication::palette();
    const QColor text = palette.color(QPalette::WindowText), sheet = palette.color(QPalette::Window);
    auto luminance = [](const QColor &c) {
        auto linear = [](qreal v) {
            return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
        };
        return 0.2126 * linear(c.redF()) + 0.7152 * linear(c.greenF()) + 0.0722 * linear(c.blueF());
    };
    const qreal alpha = look.sheet.alphaF();
    const qreal behind = text.lightnessF() > 0.5 ? 1.0 : 0.0;
    const QColor ground = QColor::fromRgbF(alpha * sheet.redF() + (1 - alpha) * behind, alpha * sheet.greenF() + (1 - alpha) * behind,
                                           alpha * sheet.blueF() + (1 - alpha) * behind);
    const qreal a = luminance(text), b = luminance(ground);
    return (qMax(a, b) + 0.05) / (qMin(a, b) + 0.05) < 4.5;
}

void textShadows(QQuickWindow *window, const Look &look)
{
    if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_QUICK")) {
        qWarning("breeze-ng kirigami shadow: window %p needed %d", static_cast<void *>(window), int(shadowNeeded(look)));
    }
    if (!window || hasHook(window, 4) || qEnvironmentVariableIsSet("BREEZE_NG_QUICK_NO_SHADOW") || !shadowNeeded(look)) {
        return;
    }
    setHook(window, 4);
    QPointer<QQuickWindow> guard(window);
    const QColor onSelection = look.onSelection;
    auto walk = [guard, onSelection] {
        if (!guard) {
            return;
        }
        const QPalette palette = QGuiApplication::palette();
        const QColor windowText = palette.color(QPalette::Active, QPalette::WindowText);
        const QColor highlighted = palette.color(QPalette::Active, QPalette::HighlightedText);
        const QColor disabled = palette.color(QPalette::Disabled, QPalette::WindowText);
        // (no blur behind the window, as the widget style found: the window is solid, no shadow wanted)
        const bool bare = qApp->property("_breeze_ng_bare_glass").toBool();
        auto close = [](const QColor &a, const QColor &b) {
            return qAbs(a.red() - b.red()) + qAbs(a.green() - b.green()) + qAbs(a.blue() - b.blue()) <= 12;
        };
        std::function<void(QQuickItem *, int)> visit = [&](QQuickItem *node, int depth) {
            if (node->inherits("QQuickText")) {
                const QColor colour = node->property("color").value<QColor>();
                const bool ours = node->property("_breeze_ng_shadow").toBool();
                // (a title drawn through the Aurora gradient: its halo would take the gradient too, a bold rim)
                // (2026-12-02: no halo round dark text. On a light scheme the text stands on frost and reads by itself;
                // the outline made the Qt Quick pages' text heavier than the same text in the windows of widgets, seen
                // on System Settings' sidebar beside Discover's)
                const bool skip = bare || colour.lightnessF() <= 0.5 || node->property("_breeze_ng_title_gradient").toBool() || !node->isEnabled() || node->opacity() < 0.75 || colour.alphaF() < 0.75
                    || (close(colour, highlighted) && !close(colour, windowText)) || (onSelection.isValid() && close(colour, onSelection))
                    || (close(colour, disabled) && !close(colour, windowText));
                if (skip) {
                    if (ours) {
                        node->setProperty("style", 0); // Text.Normal
                        node->setProperty("_breeze_ng_shadow", false);
                    }
                } else if (ours || node->property("style").toInt() == 0) {
                    // a halo all round, as the text of Dolphin NG's sidebar (a blurred drop shadow there, which Qt Quick
                    // has not for text): a faint outline. (Text.Raised, one copy a pixel below, hardly showed)
                    // (faint: at 120 the outline was a rim round every letter and the text looked bold)
                    // (2026-12-02: half of that. Beside the widgets' soft shadow, in System Settings, the outline still read
                    // as a marked shadow round the text of the Qt Quick pages)
                    const QColor shadow = colour.lightnessF() > 0.5 ? QColor(0, 0, 0, 32) : QColor(255, 255, 255, 26);
                    if (!ours || node->property("styleColor").value<QColor>() != shadow || node->property("style").toInt() != 1) {
                        node->setProperty("styleColor", shadow);
                        node->setProperty("style", 1); // Text.Outline
                        node->setProperty("_breeze_ng_shadow", true);
                    }
                }
            }
            if (depth < 60) {
                const auto children = node->childItems();
                for (QQuickItem *child : children) {
                    visit(child, depth + 1);
                }
            }
        };
        visit(guard->contentItem(), 0);
        if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_QUICK")) {
            int texts = 0, shaded = 0;
            std::function<void(QQuickItem *)> count = [&](QQuickItem *node) {
                if (node->inherits("QQuickText")) {
                    ++texts;
                    shaded += node->property("_breeze_ng_shadow").toBool();
                }
                for (QQuickItem *child : node->childItems()) {
                    count(child);
                }
            };
            count(guard->contentItem());
            qWarning("breeze-ng kirigami shadow: %d texts, %d shaded", texts, shaded);
        }
    };
    auto last = std::make_shared<QElapsedTimer>();
    QObject::connect(window, &QQuickWindow::afterAnimating, window, [walk, last] {
        if (!last->isValid() || last->elapsed() > 400) {
            last->start();
            walk();
        }
    });
    for (int delay : {0, 500, 1500, 4000}) {
        QTimer::singleShot(delay, window, walk);
    }
}

// An icon inside a button that is on (an orientation in the display settings, a view switch): it takes the colour of
// text on a selection, as the button's sheet is one (the deep accent on its light sheet, white on the full accent).
// The icon asks for a theme of its own; the button above it is watched for being switched on and off.
void checkedIcon(PlatformTheme *theme, QObject *owner, const Look &look)
{
    if (!theme || !owner || theme->property("_breeze_ng_checked_icon").toBool() || !QByteArray(owner->metaObject()->className()).contains("Icon")) {
        return;
    }
    QObject *button = nullptr;
    int depth = 0;
    for (QObject *object = owner->parent(); object && depth < 4; object = object->parent(), ++depth) {
        if (object->inherits("QQuickAbstractButton")) {
            button = object;
            break;
        }
    }
    const QColor onSelection = look.fullSelection ? QColor(255, 255, 255) : look.onSelection;
    if (!button || !onSelection.isValid()) {
        return;
    }
    theme->setProperty("_breeze_ng_checked_icon", true);
    QPointer<PlatformTheme> guard(theme);
    QPointer<QObject> watched(button);
    auto follow = [guard, watched, onSelection] {
        if (!guard || !watched) {
            return;
        }
        if (watched->property("checked").toBool()) {
            guard->setCustomTextColor(onSelection);
        } else {
            guard->setCustomTextColor();
        }
    };
    if (qEnvironmentVariableIsSet("BREEZE_NG_QUICK_NO_CHECKED")) {
        return;
    }
    const int signal = button->metaObject()->indexOfSignal("checkedChanged()");
    if (signal >= 0) {
        auto *relay = new Relay(theme, follow);
        QObject::connect(button, button->metaObject()->method(signal), relay, relay->metaObject()->method(relay->metaObject()->indexOfSlot("fire()")));
    }
    follow();
}

// The kind of the nearest theme above this object that has our colours: 1 a veil, 2 nothing (0: none; the window's
// own does not count). A theme inherits along the items: one attached to a popup or a drawer, which are not items,
// does not reach the items inside it.
int oursAbove(const QObject *owner)
{
    for (const QObject *object = owner ? owner->parent() : nullptr; object; object = object->parent()) {
        if (!object->inherits("QQuickItem")) {
            return 0;
        }
        const auto children = object->children();
        for (const QObject *child : children) {
            const int kind = child->inherits("Kirigami::Platform::PlatformTheme") ? child->property("_breeze_ng_glass").toInt() : 0;
            if (kind == 1 || kind == 5) {
                return 1;
            }
            if (kind == 2 || kind == 3 || kind == 6) {
                return 2;
            }
        }
    }
    return 0;
}

// asks the compositor for the blur behind a Qt Quick window, each time it gets a native window
// A window that was given its native surface before it became glass told the compositor that all of it is opaque
// (Qt does that for a format without alpha), and Qt never takes that back: once the format has alpha it only stops
// repeating it. KWin then does not repaint what lies behind the window, and the blur under it shows stale content,
// which comes and goes with every small repaint near it (seen on Spectacle: its body went dark and back at each blink
// of a text cursor in another window). Qt Wayland sets the opaque region from the window's mask while the format has
// no alpha: so the mask is one pixel for a moment, which leaves an opaque region of one pixel, and then is dropped.
// Breeze NG's Qt Wayland client takes a stale opaque region back by itself, and says so with a symbol of its own.
// The Wayland client is loaded with the platform plugin, not in the global scope: it is looked for by name.
bool qtWaylandOpaqueFixed()
{
    static const bool fixed = [] {
        void *library = dlopen("libQt6WaylandClient.so.6", RTLD_LAZY | RTLD_NOLOAD);
        const bool found = library && dlsym(library, "ng_qt_wayland_opaque");
        if (library) {
            dlclose(library);
        }
        return found;
    }();
    return fixed;
}

void dropOpaqueRegion(QWindow *window)
{
    if (!window || !window->handle() || !QGuiApplication::platformName().startsWith(QLatin1String("wayland")) || qtWaylandOpaqueFixed()) {
        return;
    }
    QSurfaceFormat format = window->requestedFormat();
    format.setAlphaBufferSize(-1);
    window->setFormat(format);
    window->setMask(QRegion(0, 0, 1, 1));
    format.setAlphaBufferSize(8);
    window->setFormat(format);
    window->setMask(QRegion());
    window->requestUpdate();
}

class BlurBehind : public QObject
{
public:
    using QObject::QObject;
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Expose || event->type() == QEvent::PlatformSurface) {
            if (auto window = qobject_cast<QWindow *>(watched); window && window->handle()) {
                KWindowEffects::enableBlurBehind(window, true);
            }
        }
        return false;
    }
};
}

// What a view inside a ScrollView shows fades out at the top and at the bottom when there is more that way, as the
// scrolling sections of Breeze NG's settings do (NgScrollFade, widgets): a row cut by the edge of the view said
// nothing of there being more, and stood hard against the buttons under the view (the system tray's settings,
// 2026-12-15). On glass there is nothing to paint over the rows, the desktop is behind them: the view's own picture
// is made see-through there, by a mask (the view becomes a layer, with MultiEffect as its effect; QtQuick.Effects,
// Qt 6.5). Only while the view has more than it shows. A header or a footer that stays in place over the rows
// (ListView's OverlayHeader) is left whole: the fade begins under it.
// BREEZE_NG_NO_SCROLL_FADE turns it off.
class ScrollFade : public QObject
{
    Q_OBJECT
public:
    static void on(QQuickItem *view)
    {
        if (!view || view->property("_breeze_ng_fade").isValid() || qEnvironmentVariableIsSet("BREEZE_NG_NO_SCROLL_FADE")) {
            return;
        }
        view->setProperty("_breeze_ng_fade", true);
        // (a view that is a layer already, or has an effect: the application's own business)
        if (QQmlProperty(view, QStringLiteral("layer.enabled")).read().toBool() || QQmlProperty(view, QStringLiteral("layer.effect")).read().value<QQmlComponent *>()) {
            return;
        }
        QQmlEngine *engine = qmlEngine(view);
        if (!engine) {
            return;
        }
        new ScrollFade(view, engine);
    }

public Q_SLOTS:
    void lay()
    {
        const qreal height = m_view->height();
        const qreal content = m_view->property("contentHeight").toReal();
        const qreal origin = m_view->property("originY").toReal();
        const qreal at = m_view->property("contentY").toReal() - origin;
        const qreal topMargin = m_view->property("topMargin").toReal();
        const qreal bottomMargin = m_view->property("bottomMargin").toReal();
        const bool more = m_view->isVisible() && height > 3 * Band && content + topMargin + bottomMargin > height + 1;
        if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_QUICK") && !m_told) {
            m_told = true;
            qWarning("breeze-ng kirigami: scroll fade watches a %s %.0fx%.0f, content %.0f, visible %d", m_view->metaObject()->className(), m_view->width(), height, content, int(m_view->isVisible()));
        }
        if (more != m_on) {
            m_on = more;
            if (more && !m_effect) {
                // (The effect is a Component written in QML, inside an object made here: a layer makes its effect in
                // the context the component was declared in, and one made in C++ has none. Handed to the layer as
                // it was, Qt crashed in QQmlComponent::beginCreate: System Settings, on the test PC, 2026-12-15.)
                QQmlComponent holder(qmlEngine(m_view));
                holder.setData(QByteArrayLiteral(R"(
import QtQuick
import QtQuick.Window
import QtQuick.Effects
QtObject {
property Component effect: Component {
MultiEffect {
    id: fx
    property bool ngScrollFade: true
    property real ngTop: 0
    property real ngBottom: 0
    property real ngTopFrom: 0
    property real ngBottomFrom: 0
    property real ngBand: 28
    maskEnabled: true
    // (tried alone on the test PC: with the threshold at 0 the mask did nothing at all; at a half, and this spread,
    // the picture goes from nothing to whole as the mask's alpha does)
    maskThresholdMin: 0.5
    maskSpreadAtMin: 1.0
    maskSource: mask
    Item {
        id: mask
        width: fx.width
        height: fx.height
        visible: false
        layer.enabled: true
        // (under a header or over a footer that stays in place nothing of the view is shown: the header itself is
        // drawn again over the view, see ScrollFade::lay(), and the rows do not go by under its words)
        Rectangle {
            y: fx.ngTopFrom; width: mask.width; height: fx.ngBand
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.rgba(0, 0, 0, 1 - fx.ngTop) }
                GradientStop { position: 1; color: "black" }
            }
        }
        Rectangle { y: fx.ngTopFrom + fx.ngBand; width: mask.width; height: Math.max(0, mask.height - fx.ngTopFrom - fx.ngBottomFrom - 2 * fx.ngBand); color: "black" }
        Rectangle {
            y: mask.height - fx.ngBottomFrom - fx.ngBand; width: mask.width; height: fx.ngBand
            gradient: Gradient {
                GradientStop { position: 0; color: "black" }
                GradientStop { position: 1; color: Qt.rgba(0, 0, 0, 1 - fx.ngBottom) }
            }
        }
    }
}
}
property Component again: Component {
    ShaderEffectSource {
        live: true
        hideSource: false
        textureSize: Qt.size(Math.ceil(width * Screen.devicePixelRatio), Math.ceil(height * Screen.devicePixelRatio))
    }
}
}
)"), QUrl(QStringLiteral("file:///breeze-ng/ScrollFade.qml"))); // (a local address: with one of another kind the component stays "loading")
                QObject *made = holder.isError() ? nullptr : holder.create(qmlContext(m_view));
                if (made) {
                    made->setParent(this);
                    m_effect = qobject_cast<QQmlComponent *>(made->property("effect").value<QObject *>());
                    m_again = qobject_cast<QQmlComponent *>(made->property("again").value<QObject *>());
                }
                if (!m_effect) {
                    qWarning("breeze-ng kirigami: the scroll fade's effect was not made (%s)", made ? "no component in it" : qPrintable(QStringLiteral("status %1: %2").arg(int(holder.status())).arg(holder.errorString())));
                    m_broken = true;
                }
            }
            if (m_broken) {
                return;
            }
            QQmlProperty(m_view, QStringLiteral("layer.effect")).write(QVariant::fromValue(more ? m_effect : nullptr));
            QQmlProperty(m_view, QStringLiteral("layer.enabled")).write(more);
            m_shown = nullptr;
            if (!more) {
                for (QPointer<QQuickItem> &one : m_over) {
                    delete one.data();
                }
            }
        }
        if (!more) {
            return;
        }
        if (!m_shown) {
            // (the effect's item is made by the layer, beside the view: the one over the view's own place)
            QQuickItem *beside = m_view->parentItem();
            const auto items = beside ? beside->childItems() : QList<QQuickItem *>();
            for (QQuickItem *item : items) {
                if (item->property("ngScrollFade").toBool() && qFuzzyCompare(item->width(), m_view->width()) && qFuzzyCompare(item->height(), m_view->height())
                    && qFuzzyCompare(item->x() + 1, m_view->x() + 1) && qFuzzyCompare(item->y() + 1, m_view->y() + 1)) {
                    m_shown = item;
                }
            }
            if (!m_shown) {
                // (not made yet: a few more looks, not for ever)
                if (++m_looks <= 12) {
                    QTimer::singleShot(m_looks < 4 ? 0 : 50, this, &ScrollFade::lay);
                } else if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_QUICK")) {
                    QByteArray beside;
                    for (QQuickItem *item : items) {
                        beside += item->metaObject()->className() + QByteArray(" ") + QByteArray::number(item->width()) + "x" + QByteArray::number(item->height()) + ", ";
                    }
                    qWarning("breeze-ng kirigami: scroll fade of a %s %.0fx%.0f: its effect was not found beside it (%s)", m_view->metaObject()->className(), m_view->width(), m_view->height(), beside.constData());
                }
                return;
            }
            m_looks = 0;
        }
        // A header or footer that stays over the rows (ListView.OverlayHeader is 1). Its background is the view's
        // colour, which here is glass: the rows went by under its words, one writing over the other. Given a dense
        // colour it was a black band across the glass ("nero, assai brutto", 2026-12-15). So nothing of the view is
        // shown where it stands, the rows fade out as they reach it, and the header itself is drawn once more over
        // the view, from its own picture: it stays glass, with nothing under it.
        qreal topFrom = 0, bottomFrom = 0;
        const char *const places[2] = {"headerPositioning", "footerPositioning"};
        const char *const items[2] = {"headerItem", "footerItem"};
        for (int i = 0; i < 2; ++i) {
            auto part = m_view->property(places[i]).toInt() == 1 ? m_view->property(items[i]).value<QQuickItem *>() : nullptr;
            if (!part || !part->isVisible() || part->height() <= 0 || !m_again) {
                delete m_over[i].data();
                continue;
            }
            (i == 0 ? topFrom : bottomFrom) = part->height();
            if (!m_over[i]) {
                m_over[i] = qobject_cast<QQuickItem *>(m_again->create(qmlContext(m_view)));
                if (!m_over[i]) {
                    continue;
                }
                m_over[i]->setParent(this);
                m_over[i]->setParentItem(m_view->parentItem());
                m_over[i]->setProperty("sourceItem", QVariant::fromValue(part));
            }
            m_over[i]->setZ(m_view->z());
            m_over[i]->stackAfter(m_shown);
            m_over[i]->setPosition(m_view->position() + QPointF(0, i == 0 ? 0 : height - part->height()));
            m_over[i]->setSize(QSizeF(m_view->width(), part->height()));
        }
        const qreal above = at + topMargin;
        const qreal below = content + bottomMargin - at - height;
        if (qEnvironmentVariableIsSet("BREEZE_NG_FADE_BAND")) {
            m_shown->setProperty("ngBand", qEnvironmentVariableIntValue("BREEZE_NG_FADE_BAND")); // (to see it at work)
        }
        m_shown->setProperty("ngTopFrom", topFrom);
        m_shown->setProperty("ngBottomFrom", bottomFrom);
        m_shown->setProperty("ngTop", qBound(0.0, above / Band, 1.0));
        m_shown->setProperty("ngBottom", qBound(0.0, below / Band, 1.0));
        if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_QUICK")) {
            qWarning("breeze-ng kirigami: scroll fade of a %s %.0fx%.0f, content %.0f, above %.0f below %.0f, header %.0f footer %.0f",
                     m_view->metaObject()->className(), m_view->width(), height, content, above, below, topFrom, bottomFrom);
        }
    }

private:
    static constexpr qreal Band = 28;
    ScrollFade(QQuickItem *view, QQmlEngine *)
        : QObject(view)
        , m_view(view)
    {
        connect(view, SIGNAL(contentYChanged()), this, SLOT(lay()));
        connect(view, SIGNAL(contentHeightChanged()), this, SLOT(lay()));
        connect(view, &QQuickItem::heightChanged, this, &ScrollFade::lay);
        connect(view, &QQuickItem::widthChanged, this, [this] {
            m_shown = nullptr;
            lay();
        });
        connect(view, &QQuickItem::visibleChanged, this, &ScrollFade::lay);
        QTimer::singleShot(0, this, &ScrollFade::lay);
    }
    QQuickItem *m_view;
    QQmlComponent *m_effect = nullptr;
    QQmlComponent *m_again = nullptr;
    QPointer<QQuickItem> m_shown;
    QPointer<QQuickItem> m_over[2]; // the header and the footer that stay in place, drawn again over the view
    bool m_on = false;
    bool m_broken = false;
    int m_looks = 0;
    bool m_told = false;
};

// The sizes of the settings (SliderStyle) for Plasma's own sliders and switches: the Plasma style has a picture for each
// beside the full one, "widgets/slider-small" for "widgets/slider", and here every part of the control is given it.
// Returns the picture's object (to read its hints from), or nothing where the style has no such picture: the parts
// then keep the full one. (Asked each time, whatever was set before: a control still being made sets its own after.)
QObject *dressControl(QQuickItem *item, const QString &picture, const QString &suffix, const char *hint)
{
    QObject *found = nullptr;
    auto give = [&picture](QObject *object, const QString &path) {
        const QString now = object->property("imagePath").toString();
        if (now.startsWith(picture) && now != path) {
            object->setProperty("imagePath", path);
        }
        return now.startsWith(picture);
    };
    std::function<void(QQuickItem *, const QString &)> walk = [&](QQuickItem *part, const QString &path) {
        give(part, path);
        if (auto svg = part->property("svg").value<QObject *>(); svg && give(svg, path)) {
            found = svg;
        }
        const auto children = part->childItems();
        for (QQuickItem *child : children) {
            walk(child, path);
        }
    };
    walk(item, picture + suffix);
    if (found && !suffix.isEmpty()) {
        bool there = false;
        QMetaObject::invokeMethod(found, "hasElement", Q_RETURN_ARG(bool, there), Q_ARG(QString, QString::fromLatin1(hint)));
        if (!there) {
            walk(item, picture);
            return nullptr;
        }
    }
    return found;
}

// a switch of Plasma's own, in the size of the settings (its indicator follows the picture's hints by itself)
class SwitchSize : public QObject
{
    Q_OBJECT
public:
    SwitchSize(QObject *control, const Look *look, LookNotifier *notifier)
        : QObject(control)
        , m_look(look)
    {
        connect(notifier, &LookNotifier::changed, this, &SwitchSize::lay);
        connect(control, SIGNAL(indicatorChanged()), this, SLOT(lay()));
        QTimer::singleShot(0, this, &SwitchSize::lay);
        QTimer::singleShot(300, this, &SwitchSize::lay);
    }

public Q_SLOTS:
    void lay()
    {
        if (auto indicator = parent()->property("indicator").value<QQuickItem *>()) {
            dressControl(indicator, QStringLiteral("widgets/switch"), m_look->sliderStyle == 1 ? QStringLiteral("-small") : QString(), "hint-bar-size");
        }
    }

private:
    const Look *m_look;
};

// A slider of Plasma's own (org.kde.plasma.components): its filled part reaches the knob's far side.
//
// The widget style's slider is a pill that the accent fills from its start up to and round the knob, a white disc
// inside the pill; at the start the accent is not there, and comes in over the first half of the knob's way. Plasma's
// slider lays its filled part to a little short of the knob's middle (position * (width - knob / 2)), whatever the
// style's pictures are: drawn as that pill, the knob stood out of the accent, half of it over the empty part (his
// screenshot of the brightness slider, 2026-12-15). Nothing in a Plasma style can say otherwise. So the filled part's
// width is laid here, in the place of Plasma's own rule: to the knob's far side, and its opacity by the knob's way.
// Horizontal sliders, left to right; the others are left as Plasma lays them.
// Breeze NG Aurora: the filled part of a slider (volume, brightness...) in a gradient from the accent to the second
// colour of the lights, laid over the Plasma style's one-colour fill. The gradient spans the filled part only, so its
// two colours always show, whatever the value (2026-12-18, he asked: not from 0 to 100)
// A search field anchored to the very top of a page that fills a view inside a window of widgets (System Settings'
// Advanced connections): the widget style lays a card under that whole view, and the field lay on the card's edge.
// Some room around it; the list under it is anchored to the field and follows (2026-12-23)
void searchFieldMargins(QQuickItem *field)
{
    QQuickItem *content = field->parentItem();
    QQuickItem *page = content ? content->parentItem() : nullptr;
    if (!page || !page->inherits("QQuickPage") || !field->window() || page->parentItem() != field->window()->contentItem()
        || !field->window()->inherits("QQuickWidgetOffscreenWindow") || !QByteArray(field->metaObject()->className()).startsWith("SearchField")
        || !field->position().isNull()) {
        return;
    }
    // (through the object, not as "anchors.margins": a name with a dot is looked up in the imports of the field's context,
    // and that crashes where it has none, see actionFieldPadding)
    auto *anchors = field->property("anchors").value<QObject *>();
    if (anchors && qFuzzyIsNull(anchors->property("margins").toReal())) {
        anchors->setProperty("margins", 8.0);
    }
}

// Kirigami's ActionTextField (the password field of the authentication dialog, 2026-12-22): its padding is a small space
// and the width of the buttons on that side, so without buttons the text touched the pill's round end. Only a side with
// no buttons at all is widened: elsewhere the binding makes room for buttons that come and go. Written past the field's
// Behavior, which would slide the text along each time a dialog opens
void actionFieldPadding(QQuickItem *field)
{
    // (from the attached object, which the field's own bindings have made: asked for by name, "LayoutMirroring.enabled",
    // Qt looks it up in the imports of the field's context, and crashes where that has none, as in a KCM's compiled page)
    bool mirrored = QGuiApplication::isRightToLeft();
    const QObjectList attached = field->children();
    for (const QObject *object : attached) {
        if (object->inherits("QQuickLayoutMirroringAttached")) {
            mirrored = object->property("enabled").toBool();
        }
    }
    for (const bool left : {true, false}) {
        if (QQmlListReference(field, left != mirrored ? "leftActions" : "rightActions").count() > 0) {
            continue;
        }
        const char *name = left ? "leftPadding" : "rightPadding";
        const qreal now = field->property(name).toReal();
        if (now < 3.0 || now > 6.5) { // (one the application chose)
            continue;
        }
        const QMetaObject *meta = field->metaObject();
        const int index = meta->indexOfProperty(name);
        while (meta && meta->propertyOffset() > index) {
            meta = meta->superClass();
        }
        if (index < 0 || !meta || !meta->d.static_metacall) {
            continue;
        }
        qreal room = 12.0;
        int status = -1;
        int flags = 0;
        void *arguments[] = {&room, nullptr, &status, &flags};
        meta->d.static_metacall(field, QMetaObject::WriteProperty, index - meta->propertyOffset(), arguments);
    }
}

// The two ends of Aurora's accent gradient (sliders, the chosen items of the panel): the accent and the second colour
void auroraGradientColours(const Look &look, QColor *first, QColor *second)
{
    const QColor highlight = QGuiApplication::palette().color(QPalette::Active, QPalette::Highlight);
    const qreal hue = highlight.hslHueF() < 0 ? 0.58 : highlight.hslHueF();
    const qreal saturation = highlight.hslSaturationF() < 0.15 ? highlight.hslSaturationF() : qBound(0.55, highlight.hslSaturationF() * 1.3, 0.90);
    const qreal lightness = look.dark ? 0.66 : 0.52; // (as Helper::auroraAccent)
    *first = QColor::fromHslF(hue, saturation, lightness);
    qreal secondHue = std::fmod(hue + 0.17, 1.0);
    // (the second colour chosen, unless it is the accent's own hue: a gradient from a colour to itself shows nothing,
    // and the lights may well have one colour on purpose; then the hue next to it)
    if (look.second.isValid() && look.second.hslHueF() >= 0) {
        const qreal chosen = look.second.hslHueF();
        const qreal apart = std::abs(chosen - hue);
        if (std::min(apart, 1.0 - apart) > 0.05) {
            secondHue = chosen;
        }
    }
    *second = QColor::fromHslF(secondHue, saturation, lightness);
}

// Breeze NG Aurora: what is chosen in a panel (the active window in the task manager, the open applet of the system
// tray) in the accent's gradient, as the sliders' filled part, laid over the Plasma style's one-colour sheet of the
// same shape (make-plasma-style.py: widgets/tasks focus, widgets/tabbar active tab). Without this plugin the sheet
// stays. (2026-12-18, asked for: "sul pannello plasma, puoi utilizzare i gradienti dei colori accent?")
// A task's tile stays the style's own, a thin sheet of ink or of the accent; what is laid here is the mark only, short
// and in one calm tone (2026-12-24, the "Vetrina" mock-up; before, a gradient in the tile's edge and marks)
class ChosenGradient : public QQuickPaintedItem
{
public:
    ChosenGradient(QQuickItem *frame, const Look *look, QObject *notifier, bool task)
        : QQuickPaintedItem(frame)
        , m_frame(frame)
        , m_look(look)
        , m_task(task)
    {
        setAntialiasing(true);
        setObjectName(QStringLiteral("breeze-ng-chosen-gradient"));
        auto fit = [this] {
            setPosition(QPointF(0, 0));
            setSize(QSizeF(m_frame->width(), m_frame->height()));
            update();
        };
        connect(frame, &QQuickItem::widthChanged, this, fit);
        connect(frame, &QQuickItem::heightChanged, this, fit);
        if (frame->metaObject()->indexOfSignal("usedPrefixChanged()") >= 0) {
            connect(frame, SIGNAL(usedPrefixChanged()), this, SLOT(update()));
        }
        if (frame->metaObject()->indexOfSignal("prefixChanged()") >= 0) {
            connect(frame, SIGNAL(prefixChanged()), this, SLOT(update()));
        }
        if (frame->metaObject()->indexOfSignal("basePrefixChanged()") >= 0) {
            connect(frame, SIGNAL(basePrefixChanged()), this, SLOT(update()));
        }
        QObject::connect(notifier, SIGNAL(changed()), this, SLOT(update()));
        // (a second window of a program makes its task a group while it is shown: the mark is the style's then)
        if (const QObject *model = m_task ? taskModel() : nullptr) {
            const QMetaProperty group = model->metaObject()->property(model->metaObject()->indexOfProperty("IsGroupParent"));
            if (group.hasNotifySignal()) {
                connect(model, group.notifySignal(), this, metaObject()->method(metaObject()->indexOfSlot("update()")));
            }
        }
        fit();
    }

    void paint(QPainter *painter) override
    {
        if (!m_frame || width() < 4 || height() < 4) {
            return;
        }
        QString prefix = m_frame->property("usedPrefix").toString();
        if (prefix.isEmpty()) {
            prefix = m_frame->property("prefix").toStringList().value(0);
        }
        // (a task's own state, under the pointer too: the task manager lays the "hover" picture over it then, and the
        // active task under the pointer lost its gradient, 2026-12-18. Its frame keeps the state in basePrefix
        // ("focus", "normal", "minimized"…); the location ("north-"…) stays read from the prefix in use)
        if (m_task) {
            const QString base = m_frame->property("basePrefix").toString();
            if (!base.isEmpty()) {
                const int dash = prefix.indexOf(QLatin1Char('-'));
                const QString place = dash > 0 && (prefix.startsWith(QLatin1String("north")) || prefix.startsWith(QLatin1String("east")) || prefix.startsWith(QLatin1String("west")) || prefix.startsWith(QLatin1String("south")))
                    ? prefix.left(dash + 1)
                    : QString();
                prefix = place + base;
            }
        }
        // a task in the background (open, hovered or minimised): a short mark on the panel's edge side, as the open
        // applications of other desktops have, so that it reads beside a launcher with no window (2026-12-18: "le
        // applicazioni aperte ma in seconod piano si vedono poco")
        if (m_task && !prefix.endsWith(QLatin1String("focus"))) {
            if (prefix.endsWith(QLatin1String("normal")) || prefix.endsWith(QLatin1String("minimized")) || prefix.endsWith(QLatin1String("attention"))) {
                paintMark(painter, prefix, prefix.endsWith(QLatin1String("minimized")) ? 0.50 : 0.80, 6.0);
            }
            return;
        }
        if (m_task) {
            paintMark(painter, prefix, 1.0, 15.0);
            return;
        }
        // (the tray's highlight is shown only when an applet is open)
        if (!prefix.contains(QLatin1String("active-tab")) || m_frame->property("imagePath").toString().endsWith(QLatin1String("panel-chosen"))) {
            return;
        }
        // the shape the Plasma style draws there: inside its band, with its radius
        const bool across = prefix.startsWith(QLatin1String("east")) || prefix.startsWith(QLatin1String("west"));
        const QMarginsF band = across ? QMarginsF(3, 8, 3, 8) : QMarginsF(8, 3, 8, 3);
        const qreal radius = 7.0;
        const QRectF shape = QRectF(0, 0, width(), height()).marginsRemoved(band);
        if (shape.width() < 2 || shape.height() < 2) {
            return;
        }
        QColor first;
        QColor second;
        auroraGradientColours(*m_look, &first, &second);
        const qreal alpha = 0.66;
        first.setAlphaF(alpha);
        second.setAlphaF(alpha);
        QLinearGradient gradient(shape.topLeft(), shape.bottomRight());
        gradient.setColorAt(0, first);
        gradient.setColorAt(1, second);
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setPen(Qt::NoPen);
        painter->setBrush(gradient);
        painter->drawRoundedRect(shape, radius, radius);
    }

    // the mark of a task, on the side of the panel's edge, inside the style's band
    const QObject *taskModel() const
    {
        const QQuickItem *task = m_frame ? m_frame->parentItem() : nullptr;
        return task ? task->property("model").value<QObject *>() : nullptr;
    }

    void paintMark(QPainter *painter, const QString &prefix, qreal alpha, qreal length)
    {
        // (a task with more windows has the style's own sign there, two short marks: widgets/tasks group-expander)
        const QObject *model = taskModel();
        if (model && model->property("IsGroupParent").toBool()) {
            return;
        }
        // (the style's band above and below its tile, or beside it on a panel at the side, make-plasma-style.py
        // TASK_BAND, and 2 px more)
        const qreal off = 6.0 + 2.0;
        const qreal thick = 3.0;
        const QRectF whole(0, 0, width(), height());
        QRectF mark;
        if (prefix.startsWith(QLatin1String("east")) || prefix.startsWith(QLatin1String("west"))) {
            const qreal x = prefix.startsWith(QLatin1String("east")) ? whole.right() - off - thick : whole.left() + off;
            mark = QRectF(x, whole.center().y() - length / 2, thick, length);
        } else {
            const qreal y = prefix.startsWith(QLatin1String("north")) ? whole.top() + off : whole.bottom() - off - thick;
            mark = QRectF(whole.center().x() - length / 2, y, length, thick);
        }
        // (the text's ink, as the style's own sign of a group; the active one in the accent's hue, near white on a dark
        // scheme and deep on a light one: 4.5:1 and more on the glass)
        const QColor highlight = QGuiApplication::palette().color(QPalette::Active, QPalette::Highlight);
        const qreal hue = highlight.hslHueF() < 0 ? 0.58 : highlight.hslHueF();
        QColor tone = QColor::fromHslF(hue, highlight.hslSaturationF() < 0.15 ? 0.05 : m_look->dark ? 0.90 : 0.58, m_look->dark ? 0.86 : 0.39);
        if (!prefix.endsWith(QLatin1String("focus"))) {
            tone = QGuiApplication::palette().color(QPalette::Active, QPalette::WindowText);
        }
        tone.setAlphaF(alpha);
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setPen(Qt::NoPen);
        painter->setBrush(tone);
        painter->drawRoundedRect(mark, thick / 2, thick / 2);
    }

private:
    QPointer<QQuickItem> m_frame;
    const Look *m_look;
    bool m_task;
};

// The icon of a program on the panel in the panel's one ink (AuroraPanelIcons=ink): white glyphs on a dark glass, dark
// ones on a light one, whatever the colours of the icon theme. Only an icon that is a line drawing, as NeoLine's: one
// that fills its place would be a blot, and keeps its colours.
class PanelGlyph : public QObject
{
    Q_OBJECT
public:
    PanelGlyph(QQuickItem *icon, const Look *look, LookNotifier *notifier)
        : QObject(icon)
        , m_icon(icon)
        , m_look(look)
    {
        setObjectName(QStringLiteral("breeze-ng-panel-glyph"));
        connect(notifier, &LookNotifier::changed, this, &PanelGlyph::lay);
        connect(icon, SIGNAL(sourceChanged()), this, SLOT(lay()));
        connect(icon, SIGNAL(activeChanged()), this, SLOT(calm()));
        lay();
    }

    static QQuickItem *iconOf(QQuickItem *task)
    {
        QList<QQuickItem *> queue = task->childItems();
        for (int i = 0; i < queue.size() && i < 60; ++i) {
            // (Kirigami.Icon, the only one with these; in the task's own box, not the sign of a program that plays)
            if (queue.at(i)->property("isMask").isValid() && queue.at(i)->property("source").isValid()
                && !queue.at(i)->parentItem()->property("indicatorScale").isValid()) {
                return queue.at(i);
            }
            queue += queue.at(i)->childItems();
        }
        return nullptr;
    }

public Q_SLOTS:
    void lay()
    {
        const bool ink = m_look->aurora && m_look->panelInk && lineDrawing(picture(m_icon));
        if (m_icon->property("isMask").toBool() != ink) {
            m_icon->setProperty("isMask", ink); // (with no colour of its own, Kirigami takes the text's of the panel)
        }
        m_ink = ink;
        calm();
    }

    // (the lighter picture of an icon under the pointer made a dark glyph on a light glass pale grey: the tile shows the
    // pointer. Written from here the property keeps its binding: an icon that is no glyph any more is lit as ever)
    void calm()
    {
        if (m_ink && m_icon->property("active").toBool()) {
            m_icon->setProperty("active", false);
        }
    }

    // the picture of a Kirigami.Icon, to be looked at
    static QImage picture(const QQuickItem *item)
    {
        const QVariant source = item->property("source");
        const QIcon icon = source.canConvert<QIcon>() && source.metaType().id() != QMetaType::QString ? source.value<QIcon>() : QIcon::fromTheme(source.toString());
        return icon.pixmap(QSize(48, 48), 1.0).toImage().convertToFormat(QImage::Format_ARGB32);
    }

    static bool lineDrawing(const QImage &image)
    {
        if (image.isNull()) {
            return false;
        }
        int solid = 0;
        for (int y = 0; y < image.height(); ++y) {
            const auto *row = reinterpret_cast<const QRgb *>(image.constScanLine(y));
            for (int x = 0; x < image.width(); ++x) {
                solid += qAlpha(row[x]) > 110;
            }
        }
        return solid < 0.36 * image.width() * image.height(); // (NeoLine's are under 0.30, a filled disc 0.6)
    }

private:
    QQuickItem *m_icon; // (its parent)
    const Look *m_look;
    bool m_ink = false;
};

// The icon of a widget on the panel (the menu's button, the tray's). Under the pointer Plasma draws an icon lighter: on a light
// glass a coloured one, the menu's four rings or a low battery, went pale and all but vanished. There it keeps its colours.
// And with AuroraPanelIcons=ink a line drawing in the accent's own hue, as the menu's button, takes a deep accent on a light
// scheme and a pale one on a dark scheme, more so under the pointer: 3:1 and more on the tile of an open widget too, where
// the plain accent had 1.9:1 and 2.4:1.
class PanelAppletIcon : public QObject
{
    Q_OBJECT
public:
    PanelAppletIcon(QQuickItem *icon, const Look *look, LookNotifier *notifier)
        : QObject(icon)
        , m_icon(icon)
        , m_look(look)
    {
        setObjectName(QStringLiteral("breeze-ng-panel-glyph"));
        connect(notifier, &LookNotifier::changed, this, &PanelAppletIcon::study);
        connect(icon, SIGNAL(sourceChanged()), this, SLOT(study()));
        connect(icon, SIGNAL(activeChanged()), this, SLOT(lay()));
        const auto children = icon->childItems();
        for (QQuickItem *child : children) {
            if (child->property("containsMouse").isValid()) { // (the mouse area of a widget that is one icon)
                m_mouse = child;
                connect(child, SIGNAL(hoveredChanged()), this, SLOT(lay()));
                break;
            }
        }
        study();
    }

public Q_SLOTS:
    void study()
    {
        m_accent = m_look->aurora && m_look->panelInk && (m_laid || !m_icon->property("isMask").toBool()) && accentDrawing();
        lay();
    }

    void lay()
    {
        const bool light = m_look->aurora && QGuiApplication::palette().color(QPalette::Window).lightnessF() >= 0.5;
        // (written from here the property keeps its binding: on a dark scheme the pointer lights the other icons as ever)
        if ((light || m_accent) && m_icon->property("active").toBool()) {
            m_icon->setProperty("active", false);
        }
        if (m_accent) {
            const QColor highlight = QGuiApplication::palette().color(QPalette::Active, QPalette::Highlight);
            const bool hovered = m_mouse && m_mouse->property("containsMouse").toBool();
            m_icon->setProperty("color", QColor::fromHslF(qMax(0.0f, highlight.hslHueF()), light ? 0.58 : 0.85, light ? (hovered ? 0.28 : 0.39) : (hovered ? 0.88 : 0.76)));
            m_icon->setProperty("isMask", true);
            m_laid = true;
        } else if (m_laid) {
            m_icon->setProperty("isMask", false);
            m_icon->setProperty("color", QColor(Qt::transparent));
            m_laid = false;
        }
    }

private:
    // a line drawing whose colour is the accent's, or beside it (not the red of a battery, nor the text's ink)
    bool accentDrawing() const
    {
        const QColor highlight = QGuiApplication::palette().color(QPalette::Active, QPalette::Highlight);
        const QImage image = PanelGlyph::picture(m_icon);
        if (highlight.hslSaturationF() < 0.15 || !PanelGlyph::lineDrawing(image)) {
            return false;
        }
        qreal red = 0, green = 0, blue = 0, all = 0;
        for (int y = 0; y < image.height(); ++y) {
            const auto *row = reinterpret_cast<const QRgb *>(image.constScanLine(y));
            for (int x = 0; x < image.width(); ++x) {
                const qreal a = qAlpha(row[x]) / 255.0;
                red += a * qRed(row[x]);
                green += a * qGreen(row[x]);
                blue += a * qBlue(row[x]);
                all += a * 255.0;
            }
        }
        if (all <= 0) {
            return false;
        }
        const QColor mean = QColor::fromRgbF(qMin(1.0, red / all), qMin(1.0, green / all), qMin(1.0, blue / all));
        const qreal apart = std::abs(mean.hslHueF() - highlight.hslHueF());
        return mean.hslSaturationF() > 0.40 && std::min(apart, 1.0 - apart) < 0.08;
    }

    QQuickItem *m_icon; // (its parent)
    QPointer<QQuickItem> m_mouse;
    const Look *m_look;
    bool m_accent = false;
    bool m_laid = false;
};

// How far a program is with its work, on its task: the tile filled from its start in a little more ink. The task manager
// lays a frame of the style as wide as the part done, and a frame narrower than its two corners comes out crushed: here
// the whole tile, cut at that width.
class PanelProgress : public QQuickPaintedItem
{
public:
    PanelProgress(QQuickItem *frame, QObject *notifier)
        : QQuickPaintedItem(frame->parentItem())
        , m_frame(frame)
    {
        setAntialiasing(true);
        setObjectName(QStringLiteral("breeze-ng-panel-progress"));
        QQuickItem *whole = frame->parentItem();
        auto fit = [this, whole] {
            setSize(whole->size());
            update();
        };
        connect(whole, &QQuickItem::widthChanged, this, fit);
        connect(whole, &QQuickItem::heightChanged, this, fit);
        connect(frame, &QQuickItem::widthChanged, this, fit);
        connect(notifier, SIGNAL(changed()), this, SLOT(update()));
        frame->setVisible(false);
        fit();
    }

    void paint(QPainter *painter) override
    {
        if (!m_frame) {
            return;
        }
        const QString prefix = m_frame->property("usedPrefix").toString() + m_frame->property("prefix").toStringList().join(QLatin1Char(' '));
        const bool side = prefix.contains(QLatin1String("east")) || prefix.contains(QLatin1String("west"));
        const QRectF tile = QRectF(0, 0, width(), height()).marginsRemoved(side ? QMarginsF(6, 3, 6, 3) : QMarginsF(3, 6, 3, 6)); // (TASK_BAND, TASK_R)
        QPainterPath path;
        path.addRoundedRect(tile, 12, 12);
        const qreal done = tile.width() * qBound(0.0, m_frame->width() / qMax(1.0, width()), 1.0);
        const bool mirrored = m_frame->x() > 0.5;
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setClipRect(QRectF(mirrored ? tile.right() - done : tile.left(), 0, done, height()));
        QColor ink = QGuiApplication::palette().color(QPalette::Active, QPalette::WindowText);
        ink.setAlphaF(0.20);
        painter->fillPath(path, ink);
    }

private:
    QPointer<QQuickItem> m_frame;
};

class SliderGradient : public QQuickPaintedItem
{
public:
    SliderGradient(QQuickItem *fill, const Look *look, bool horizontal)
        : QQuickPaintedItem(fill)
        , m_fill(fill)
        , m_look(look)
        , m_horizontal(horizontal)
    {
        setZ(1);
        setAntialiasing(true);
        setObjectName(QStringLiteral("breeze-ng-slider-gradient"));
        auto fit = [this] {
            setPosition(QPointF(0, 0));
            setSize(QSizeF(m_fill->width(), m_fill->height()));
            update();
        };
        connect(fill, &QQuickItem::widthChanged, this, fit);
        connect(fill, &QQuickItem::heightChanged, this, fit);
        fit();
    }

    void paint(QPainter *painter) override
    {
        if (width() < 1 || height() < 1) {
            return;
        }
        QColor first;
        QColor second;
        auroraGradientColours(*m_look, &first, &second);
        // (from the filled part's start to its end: the knob's side has the second colour)
        QLinearGradient gradient = m_horizontal ? QLinearGradient(QPointF(0, 0), QPointF(width(), 0)) : QLinearGradient(QPointF(0, height()), QPointF(0, 0));
        gradient.setColorAt(0, first);
        gradient.setColorAt(1, second);
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setPen(Qt::NoPen);
        painter->setBrush(gradient);
        const qreal radius = qMin(width(), height()) / 2.0;
        painter->drawRoundedRect(QRectF(0, 0, width(), height()), radius, radius);
    }

private:
    QPointer<QQuickItem> m_fill;
    const Look *m_look;
    bool m_horizontal;
};

class SliderFill : public QObject
{
    Q_OBJECT
public:
    SliderFill(QObject *slider, const Look *look, LookNotifier *notifier)
        : QObject(slider)
        , m_slider(slider)
        , m_look(look)
    {
        connect(notifier, &LookNotifier::changed, this, &SliderFill::lay);
        connect(slider, SIGNAL(positionChanged()), this, SLOT(lay()));
        connect(slider, SIGNAL(widthChanged()), this, SLOT(lay()));
        connect(slider, SIGNAL(backgroundChanged()), this, SLOT(lay()));
        connect(slider, SIGNAL(handleChanged()), this, SLOT(lay()));
        // (its parts are made after the slider itself)
        QTimer::singleShot(0, this, &SliderFill::lay);
        QTimer::singleShot(300, this, &SliderFill::lay);
    }

public Q_SLOTS:
    void lay()
    {
        auto background = m_slider->property("background").value<QQuickItem *>();
        auto handle = m_slider->property("handle").value<QQuickItem *>();
        if (!background || !handle || !background->property("imagePath").toString().startsWith(QLatin1String("widgets/slider"))) {
            return;
        }
        const bool horizontal = m_slider->property("horizontal").toBool();
        QQuickItem *fill = nullptr;
        const auto parts = background->childItems();
        for (QQuickItem *part : parts) {
            if (part->property("prefix").toString() == QLatin1String("groove-highlight")) {
                fill = part;
                break;
            }
        }
        if (!fill) {
            return;
        }
        // the size of the settings: the parts' picture, and the knob's room from its hint (read once by Plasma's rule)
        const QString picture = QStringLiteral("widgets/slider");
        const QString size = m_look->sliderStyle == 1 ? QStringLiteral("-small")
            : m_look->sliderStyle == 2                ? (horizontal ? QStringLiteral("-slim") : QStringLiteral("-slim-vertical"))
                                                      : QString();
        QObject *svg = dressControl(handle, picture, size, "hint-handle-size");
        const bool slim = svg && m_look->sliderStyle == 2;
        dressControl(background, picture, svg ? size : QString(), "hint-handle-size");
        if (!svg) { // (a Plasma style without this size: the full one's picture, and its room too)
            svg = dressControl(handle, picture, QString(), "hint-handle-size");
        }
        // (across, always the room of the full one, the groove in its middle: a small slider lower than a line of text
        // stood against the label over it, and off the one beside it)
        QSizeF room;
        if (svg && QMetaObject::invokeMethod(svg, "elementSize", Q_RETURN_ARG(QSizeF, room), Q_ARG(QString, QStringLiteral("hint-handle-size"))) && !room.isEmpty()) {
            room = horizontal ? QSizeF(room.width(), qMax(24.0, room.height())) : QSizeF(qMax(24.0, room.width()), room.height());
        }
        if (!room.isEmpty() && QSizeF(handle->implicitWidth(), handle->implicitHeight()) != room) {
            QQmlProperty(handle, QStringLiteral("implicitWidth")).write(room.width());
            QQmlProperty(handle, QStringLiteral("implicitHeight")).write(room.height());
        }
        if (m_look->aurora && !fill->property("_breeze_ng_gradient").toBool()) {
            fill->setProperty("_breeze_ng_gradient", true);
            new SliderGradient(fill, m_look, horizontal);
        } else if (QQuickItem *gradient = fill->findChild<QQuickItem *>(QStringLiteral("breeze-ng-slider-gradient"))) {
            gradient->update(); // (the colours may have changed: laid again with the rest)
        }
        if (!horizontal || m_slider->property("mirrored").toBool()) {
            return;
        }
        if (m_handle != handle) {
            // (the knob's place follows the position a moment after it is told: laid again when the knob has moved)
            if (m_handle) {
                disconnect(m_handle, nullptr, this, nullptr);
            }
            m_handle = handle;
            connect(handle, &QQuickItem::xChanged, this, &SliderFill::lay);
            connect(handle, &QQuickItem::widthChanged, this, &SliderFill::lay);
        }
        const qreal way = handle->x() - background->x();
        const qreal knob = qMax<qreal>(1.0, handle->width());
        // (written as QML would: Plasma's own rule for the width goes, or it would lay it again at the next change)
        // (slim: to the knob's middle, and the empty band at the picture's end)
        QQmlProperty(fill, QStringLiteral("width")).write(slim ? way + knob / 2.0 + 4.0 : qMax(knob, way + knob));
        QQmlProperty(fill, QStringLiteral("opacity")).write(qBound(0.0, way / (knob / 2.0), 1.0));
    }

private:
    QObject *m_slider;
    const Look *m_look;
    QPointer<QQuickItem> m_handle;
};

class BreezeNgKirigamiFactory : public PlatformPluginFactory
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID PlatformPluginFactory_iid)
    Q_INTERFACES(Kirigami::Platform::PlatformPluginFactory)

public:
    explicit BreezeNgKirigamiFactory(QObject *parent = nullptr)
        : PlatformPluginFactory(parent)
        , m_look(readLook())
        , m_notifier(new LookNotifier(this))
    {
        // (for the widget style: a button of Qt Quick its menus of widgets can join, see QuickBridge)
        if (qApp && !qApp->property("_breeze_ng_quick").isValid()) {
            qApp->setProperty("_breeze_ng_quick", QVariant::fromValue<QObject *>(new QuickBridge(qApp)));
        }
        // the titles' option (AccentText, the second light, the text's tint) followed while the application runs:
        // the settings' Apply reaches the windows already open, and Plasma. (The signal the widget style listens to;
        // the settings are not written with KConfig's notification)
        QDBusConnection::sessionBus().connect(QString(), QStringLiteral("/BreezeStyle"), QStringLiteral("org.kde.Breeze.Style"),
                                              QStringLiteral("reparseConfiguration"), this, SLOT(reloadLook()));
        // (the shell's scripting answers once the shell is up)
        QTimer::singleShot(6000, this, [this] {
            floatingPanels();
        });
        // a new colour scheme or accent while the application runs: see eventFilter
        if (qApp) {
            qApp->installEventFilter(this);
        }
        if (m_look.aurora) {
            greyText();
        }
    }

    // Aurora: the application's text without sub-pixel smoothing. Text smoothed for the colours of the screen's
    // sub-pixels is right only over an opaque ground it knows; over the glass of a see-through window it came out with
    // orange and blue rims round every letter (a chroma of 130 out of 255, measured on a menu, 2026-12-21: "i testi si
    // vedono/leggono male, sono poco definiti"). Grey smoothing on the glass, as the same text is anywhere else drawn
    // over something it cannot see. Asked again whenever the application's font changes (the platform theme sets it
    // anew from the settings). BREEZE_NG_SUBPIXEL_TEXT=1 leaves it as it was.
    static void greyText()
    {
        if (!qGuiApp || qEnvironmentVariableIsSet("BREEZE_NG_SUBPIXEL_TEXT") || qGuiApp->property("_breeze_ng_grey_text").toBool()) {
            return;
        }
        qGuiApp->setProperty("_breeze_ng_grey_text", true);
        auto apply = [] {
            QFont font = QGuiApplication::font();
            if (!(font.styleStrategy() & QFont::NoSubpixelAntialias)) {
                font.setStyleStrategy(QFont::StyleStrategy(font.styleStrategy() | QFont::NoSubpixelAntialias));
                QGuiApplication::setFont(font);
            }
        };
        apply();
        QObject::connect(qGuiApp, &QGuiApplication::fontChanged, qGuiApp, apply, Qt::QueuedConnection);
    }

    // The application's palette changed (a new colour scheme, a new accent). What the plugin paints itself, the
    // lights and the mask of Plasma's panels and popups, the backdrop and the cards of Qt Quick windows, is painted
    // from the palette but kept as a picture: nothing asked for a new one, and after a change from the light scheme
    // to the dark one Plasma's panel stayed frost under white text until the shell was started again. Everything
    // that listens to the settings' notice is told, now and once more when the change has settled.
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        static bool s_echo = false; // a change of palette this plugin tells again itself
        if (watched == qApp && event->type() == QEvent::ApplicationPaletteChange && !s_echo) {
            auto again = [this] {
                Q_EMIT m_notifier->changed();
            };
            QTimer::singleShot(50, this, again);
            QTimer::singleShot(900, this, again);
            // The colours of Qt Quick are read by Kirigami's theme from the application's own copy of the colours'
            // file, which nobody has read again at this point: the widgets' palette comes from the platform theme's
            // copy. After a change of global theme from light to dark, System Settings kept the dark text and icons of
            // the light scheme in every Qt Quick page, invisible on the dark glass, beside buttons of widgets that had
            // turned (2026-12-03). The file is read again, and the change of palette told once more for whoever
            // answered the first with the old colours.
            KSharedConfig::openConfig()->reparseConfiguration();
            QTimer::singleShot(150, this, [this] {
                KSharedConfig::openConfig()->reparseConfiguration();
                s_echo = true; // (ours: not to be answered with another)
                QEvent told(QEvent::ApplicationPaletteChange);
                QCoreApplication::sendEvent(qApp, &told);
                s_echo = false;
                Q_EMIT m_notifier->changed();
            });
        }
        return PlatformPluginFactory::eventFilter(watched, event);
    }

public Q_SLOTS:
    // Aurora's preset for Plasma's panels (AuroraFloatingPanel): floating or not, told to the shell through its own
    // scripting, once each time the setting changes (the value last applied is kept in breezengrc): a panel the user
    // then sets otherwise in Plasma is left alone. Only inside plasmashell
    void floatingPanels()
    {
#ifdef BREEZE_NG_PLASMA_STYLE
        if (!m_look.aurora || QCoreApplication::applicationName() != QLatin1String("plasmashell")) {
            return;
        }
        KSharedConfig::Ptr config = KSharedConfig::openConfig(QStringLiteral("breezengrc"));
        const bool wanted = config->group(QStringLiteral("Common")).readEntry("AuroraFloatingPanel", true);
        KConfigGroup applied = config->group(QStringLiteral("Plasma"));
        const QString mark = wanted ? QStringLiteral("true") : QStringLiteral("false");
        if (applied.readEntry("FloatingPanelApplied", QString()) == mark) {
            return;
        }
        if (m_floatingPending) {
            return;
        }
        m_floatingPending = true;
        QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.kde.plasmashell"), QStringLiteral("/PlasmaShell"), QStringLiteral("org.kde.PlasmaShell"),
                                                           QStringLiteral("evaluateScript"));
        call << QStringLiteral("for (const p of panels()) { p.floating = %1; }").arg(mark);
        // (noted as applied only when the shell has run the script: a call that fails, the shell not ready yet or its
        // scripting locked, is tried again at the next Apply or start)
        auto watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, mark](QDBusPendingCallWatcher *done) {
            done->deleteLater();
            m_floatingPending = false;
            if (done->isError()) {
                qWarning("breeze-ng: the floating panel preset was not applied: %s", qPrintable(done->error().message()));
                return;
            }
            KConfigGroup applied = KSharedConfig::openConfig(QStringLiteral("breezengrc"))->group(QStringLiteral("Plasma"));
            applied.writeEntry("FloatingPanelApplied", mark);
            applied.sync();
        });
#endif
    }

    void reloadLook()
    {
        // (the whole look again: titles, lights, grain, the second light, the glass' density; a change of the look
        // itself, Aurora on or off, needs the application started again, as the glass is set up when it starts)
        KSharedConfig::openConfig(QStringLiteral("breezengrc"))->reparseConfiguration();
        const bool aurora = m_look.aurora;
        const int stamp = m_look.stamp + 1;
        m_look = readLook();
        m_look.aurora = aurora;
        m_look.stamp = stamp;
        Q_EMIT m_notifier->changed();
        floatingPanels();
    }

public:

    // The same for what does not go by the application's font, in a view inside a window of widgets: the fonts Kirigami's
    // themes hand out, and those of Qt Quick's controls, which come from the platform theme and go down from a control to
    // all that is in it (the page titles and the sidebar of System Settings had coloured rims on a light scheme)
    static void greyView(PlatformTheme *theme, QQuickItem *item)
    {
        static const bool off = qEnvironmentVariableIsSet("BREEZE_NG_SUBPIXEL_TEXT");
        if (off) {
            return;
        }
        QQuickItem *top = nullptr;
        for (QQuickItem *up = item; up; up = up->parentItem()) {
            if (!up->inherits("QQuickControl") && !up->inherits("QQuickLabel")) {
                continue;
            }
            if (up->property("font").value<QFont>().styleStrategy() & QFont::NoSubpixelAntialias) {
                top = nullptr; // (it has it from above already)
                break;
            }
            top = up;
        }
        if (top) {
            // (only this is asked of it: the rest stays as the control has it, by the font's resolve mask)
            QFont font = top->property("font").value<QFont>();
            font.setStyleStrategy(QFont::StyleStrategy(font.styleStrategy() | QFont::NoSubpixelAntialias));
            top->setProperty("font", font);
        }
        if (theme->property("_breeze_ng_grey_fonts").toBool()) {
            return;
        }
        theme->setProperty("_breeze_ng_grey_fonts", true);
        // (the setters are for a platform's plugin, protected: reached through a class that may name them)
        struct Open : public PlatformTheme {
            static auto small()
            {
                return &Open::setSmallFont;
            }
            static auto plain()
            {
                return &Open::setDefaultFont;
            }
        };
        auto apply = [theme] {
            auto grey = [](QFont font) {
                font.setStyleStrategy(QFont::StyleStrategy(font.styleStrategy() | QFont::NoSubpixelAntialias));
                return font;
            };
            if (const QFont font = theme->smallFont(); !(font.styleStrategy() & QFont::NoSubpixelAntialias)) {
                (theme->*Open::small())(grey(font));
            }
            if (const QFont font = theme->defaultFont(); !(font.styleStrategy() & QFont::NoSubpixelAntialias)) {
                (theme->*Open::plain())(grey(font));
            }
        };
        apply();
        QObject::connect(theme, &PlatformTheme::smallFontChanged, theme, apply, Qt::QueuedConnection);
        QObject::connect(theme, &PlatformTheme::defaultFontChanged, theme, apply, Qt::QueuedConnection);
    }

    PlatformTheme *createPlatformTheme(QObject *parent) override
    {
        PlatformPluginFactory *factory = real();
        PlatformTheme *theme = factory ? factory->createPlatformTheme(parent) : nullptr;
#ifdef BREEZE_NG_PLASMA_STYLE
        // (a slider of Plasma's own asks for a theme, for its pictures' colours: that is where it is met)
        if (theme && m_look.aurora && parent && parent->inherits("QQuickSlider") && !parent->findChild<SliderFill *>(QString(), Qt::FindDirectChildrenOnly)) {
            new SliderFill(parent, &m_look, m_notifier);
        }
        if (theme && m_look.aurora && parent && parent->inherits("QQuickSwitch") && !parent->findChild<SwitchSize *>(QString(), Qt::FindDirectChildrenOnly)) {
            new SwitchSize(parent, &m_look, m_notifier);
        }
        // (a frame of the Plasma style asks for a theme too: in a panel, the active task's and the open applet's take the
        // accent's gradient. Its picture is set after: looked at once the item is in its window)
        if (theme && m_look.aurora && parent && parent->inherits("KSvg::FrameSvgItem")) {
            QPointer<QQuickItem> frame = qobject_cast<QQuickItem *>(parent);
            QTimer::singleShot(0, parent, [this, frame] {
                chosenGradient(frame);
            });
        }
        // in Plasma (the shell's panels and popups) only the titles, as the windows have them: the glass and the
        // rest of the colours are the Plasma style's own
        if (theme && m_look.aurora && parent && isHeading(parent)) {
            plasmaTitle(theme); // (with the option off too: it can be turned on while Plasma runs)
        }
        if (theme && m_look.aurora && !qEnvironmentVariableIsSet("BREEZE_NG_PLASMA_NO_LIGHTS")) {
            if (auto item = qobject_cast<QQuickItem *>(parent)) {
                // (the item has no window yet when its theme is asked for)
                QPointer<QQuickItem> guard(item);
                QTimer::singleShot(0, item, [this, guard] {
                    popupLights(guard);
                    popupCard(guard);
                });
                // (a popup's content is made when Plasma starts, its window when it first opens)
                QObject::connect(item, &QQuickItem::windowChanged, item, [this, guard](QQuickWindow *window) {
                    if (window) {
                        popupLights(guard);
                        popupCard(guard);
                    }
                });
            }
        }
#else
        if (theme && m_look.aurora) {
            glass(theme, parent);
            lateActive(theme, parent);
        }
#endif
        return theme;
    }

    Units *createUnits(QObject *parent) override
    {
        PlatformPluginFactory *factory = real();
        return factory ? factory->createUnits(parent) : nullptr;
    }

private:
    // The theme hears of its window's change of focus from LateActivation, after the paint, and no longer from the
    // window: the desktop style's connection (PlasmaDesktopTheme::syncWindow: the window's activeChanged to the
    // theme's syncColors) is taken off each time it is made, when the item changes window and when the window's scene
    // graph is ready, and the theme is then told with the event that makes it lay its colours again.
    void lateActive(PlatformTheme *theme, QObject *parent)
    {
        auto item = qobject_cast<QQuickItem *>(parent);
        if (!item || qEnvironmentVariableIsSet("BREEZE_NG_NO_LATE_ACTIVE")) {
            return;
        }
        struct Held {
            QMetaObject::Connection late;
            QMetaObject::Connection ready;
        };
        auto held = std::make_shared<Held>();
        QPointer<PlatformTheme> guard(theme);
        QPointer<QQuickItem> at(item);
        auto take = std::make_shared<std::function<void()>>();
        std::weak_ptr<std::function<void()>> again = take;
        *take = [guard, at, held, again] {
            QObject::disconnect(held->late);
            QObject::disconnect(held->ready);
            if (!guard || !at) {
                return;
            }
            QQuickWindow *scene = at->window();
            QWindow *window = scene ? QQuickRenderControl::renderWindowFor(scene) : nullptr;
            if (!window) {
                window = scene;
            }
            if (!window) {
                return;
            }
            QObject::disconnect(window, &QWindow::activeChanged, guard.data(), nullptr);
            held->late = QObject::connect(LateActivation::of(window), &LateActivation::told, guard.data(), [guard] {
                PlatformThemeEvents::ColorGroupChangedEvent told(guard.data(), guard->colorGroup(), guard->colorGroup());
                QCoreApplication::sendEvent(guard.data(), &told);
            });
            if (!scene->isSceneGraphInitialized()) {
                // (the desktop style looks for the window again then, and connects again: after it)
                held->ready = QObject::connect(scene, &QQuickWindow::sceneGraphInitialized, guard.data(), [again] {
                    if (auto call = again.lock()) {
                        (*call)();
                    }
                });
            }
        };
        (*take)();
        // (connected after the desktop style's own, made when the theme was: called after it)
        QObject::connect(item, &QQuickItem::windowChanged, theme, [take] {
            (*take)();
        });
    }

    // the desktop style's own plugin: the file of this name in a later directory of the plugin path
    PlatformPluginFactory *real()
    {
        if (m_searched) {
            return m_real;
        }
        m_searched = true;
        Dl_info info;
        QString own;
        if (dladdr(reinterpret_cast<void *>(&readLook), &info) && info.dli_fname) {
            own = QFileInfo(QString::fromLocal8Bit(info.dli_fname)).canonicalFilePath();
        }
        const auto paths = QCoreApplication::libraryPaths();
        for (const QString &path : paths) {
#ifdef BREEZE_NG_PLASMA_STYLE
            const QString file = QFileInfo(path + QStringLiteral("/kf6/kirigami/platform/KirigamiPlasmaStyle.so")).canonicalFilePath();
#else
            const QString file = QFileInfo(path + QStringLiteral("/kf6/kirigami/platform/org.kde.desktop.so")).canonicalFilePath();
#endif
            if (file.isEmpty() || file == own) {
                continue;
            }
            QPluginLoader loader(file);
            // (not another copy of this plugin, one in the user's folder before the system's: each took the other for the
            // desktop style's own and asked it without end, and Plasma stopped as it started, 2026-12-24. Read from the
            // file, without loading it)
            if (loader.metaData().value(QStringLiteral("className")).toString() == QLatin1String("BreezeNgKirigamiFactory")) {
                continue;
            }
            if (auto factory = qobject_cast<PlatformPluginFactory *>(loader.instance())) {
                m_real = factory;
                break;
            }
        }
        if (!m_real) {
            qWarning("breeze-ng: the desktop style's Kirigami plugin was not found: Kirigami falls back to its own colours");
        }
        return m_real;
    }

    // the lights of Aurora in the Plasma popup this item is shown in (PlasmaLights), once per popup: on the popup's
    // background, the Plasma style's frame, which every popup of Plasma 6 lays first in its window. Not in tooltips
    void popupLights(QQuickItem *item)
    {
        QQuickWindow *window = item ? item->window() : nullptr;
        if (!window || hasHook(window, 8)) {
            return;
        }
        const bool popup = (window->inherits("PlasmaQuick::PlasmaWindow") || window->inherits("PlasmaQuick::Dialog")) && !window->inherits("ToolTipDialog")
            && !QByteArray(window->metaObject()->className()).contains("ToolTip");
        if (qgetenv("BREEZE_NG_DEBUG_QUICK") == "3" && !window->property("_breeze_ng_dumped").toBool()) {
            window->setProperty("_breeze_ng_dumped", true);
            QByteArray chain;
            for (const QMetaObject *meta = window->metaObject(); meta; meta = meta->superClass()) {
                chain += QByteArray(meta->className()) + " < ";
            }
            qWarning("breeze-ng window: %s popup %d", chain.constData(), int(popup));
            QPointer<QQuickWindow> seen(window);
            QObject::connect(window, &QWindow::visibleChanged, window, [seen](bool visible) {
                if (visible) {
                    QTimer::singleShot(1500, seen, [seen] {
                        if (seen && seen->isVisible()) {
                            dumpTree(seen->contentItem(), 0);
                        }
                    });
                }
            });
        }
        if (popup && !window->property("_breeze_ng_footer").toBool()) {
            window->setProperty("_breeze_ng_footer", true);
            footerTab(window);
        }
        if (!popup) {
            setHook(window, 8);
            if (window->inherits("PanelView")) {
                if (!window->property("_breeze_ng_highlights").toBool()) {
                    window->setProperty("_breeze_ng_highlights", true);
                    panelHighlights(window);
                }
                // Aurora's lights in the panel too, over its background (the largest frame of the Plasma style's
                // panel-background), under its applets
                // (each of the panel's background frames, shown or not: Plasma keeps one for a floating panel and one
                // for a panel against the edge and shows one of them; the overlay of each follows its frame)
                int laid = 0;
                std::function<void(QQuickItem *, int)> look = [&](QQuickItem *node, int depth) {
                    const QString path = node->property("imagePath").toString();
                    if (path.endsWith(QLatin1String("widgets/panel-background")) && !path.contains(QLatin1String("solid/"))
                        && qMax(node->width(), node->height()) > 100 && qMin(node->width(), node->height()) > 8) {
                        ++laid;
                        if (!node->property("_breeze_ng_lights").toBool()) {
                            node->setProperty("_breeze_ng_lights", true);
                            inject(new PlasmaLights(node, &m_look, m_notifier, 0, false));
                        }
                    }
                    if (depth < 3) {
                        const auto children = node->childItems();
                        for (QQuickItem *child : children) {
                            look(child, depth + 1);
                        }
                    }
                };
                look(window->contentItem(), 0);
                if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_QUICK")) {
                    qWarning("breeze-ng plasma: panel frames with lights %d", laid);
                }
                if (laid == 0) {
                    windowHooks()[window] &= ~8; // (not laid out yet: the next item asks again)
                }
            }
            return;
        }
        QQuickItem *background = nullptr;
        qreal area = 0;
        std::function<void(QQuickItem *, int)> find = [&](QQuickItem *node, int depth) {
            const QByteArray name = node->metaObject()->className();
            if ((name.contains("FrameSvgItem") || name.contains("DialogBackground")) && node->width() * node->height() > area) {
                background = node;
                area = node->width() * node->height();
            }
            if (depth < 2) {
                const auto children = node->childItems();
                for (QQuickItem *child : children) {
                    find(child, depth + 1);
                }
            }
        };
        find(window->contentItem(), 0);
        if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_QUICK")) {
            qWarning("breeze-ng plasma: popup %s, background %s %.0fx%.0f", window->metaObject()->className(),
                     background ? background->metaObject()->className() : "-", background ? background->width() : 0.0, background ? background->height() : 0.0);
        }
        if (!background || area < 400) {
            // (not laid out yet: asked again a little later, a few times)
            const int tries = window->property("_breeze_ng_light_tries").toInt();
            if (tries < 20) {
                window->setProperty("_breeze_ng_light_tries", tries + 1);
                QPointer<QQuickItem> guard(item);
                QTimer::singleShot(250, item, [this, guard] {
                    popupLights(guard);
                });
            }
            return;
        }
        setHook(window, 8);
        // the Plasma style's own sheet (readable by itself, 80 %) is thinned to a fifth under the glass laid here
        bool thinned = false;
        const auto parts = background->childItems();
        for (QQuickItem *part : parts) {
            if (part->property("imagePath").toString().endsWith(QLatin1String("dialogs/background"))) {
                part->setOpacity(0.25);
                thinned = true;
            }
        }
        if (!thinned) {
            setHook(window, 8);
            return; // (a popup built another way: left as the Plasma style draws it)
        }
        inject(new PlasmaLights(background, &m_look, m_notifier, 14)); // (the radius of the Plasma style's popups, make-plasma-style.py R_POPUP)
    }

    // the card under a list of a Plasma popup (PlasmaCard), once per list: the launcher's sidebar (its categories,
    // a KickoffListView in the TriangleMouseFilter of its applications page) and the main list of a system tray
    // page (a ScrollView that fills most of its popup). Other popups and lists are left as they are
    void popupCard(QQuickItem *item)
    {
        QQuickWindow *window = item ? item->window() : nullptr;
        if (!window || !window->inherits("PlasmaQuick::AppletPopup") || qEnvironmentVariableIsSet("BREEZE_NG_PLASMA_NO_CARDS")) {
            return;
        }
        // (the themes are asked for by the rows and the labels, not by the lists: from the item up to its list)
        QQuickItem *target = nullptr;
        qreal reach = 0;
        bool inLauncher = false;
        int depth = 0;
        for (QQuickItem *node = item; node && depth < 16 && !target; node = node->parentItem(), ++depth) {
            if (node->property("_breeze_ng_card").toBool()) {
                return; // (its list has its card already)
            }
            const QByteArray name = node->metaObject()->className();
            if (name.startsWith("KickoffListView") && node->parentItem() && node->parentItem()->parentItem()
                && QByteArray(node->parentItem()->parentItem()->metaObject()->className()).startsWith("TriangleMouseFilter")) {
                target = node->parentItem()->parentItem(); // the launcher's sidebar
                reach = -4; // (inside the sidebar's own room: its rows' highlight reaches its edges)
            } else if (name.startsWith("NormalPage") || name.startsWith("ApplicationsPage") || name.startsWith("KickoffListView") || name.startsWith("DropAreaGridView")) {
                inLauncher = true;
            } else if (!inLauncher && name.startsWith("ScrollView") && node->width() > window->width() * 0.6 && node->height() > window->height() * 0.3) {
                target = node; // the main list of a system tray page
                // (inside the popup's edges, with room round it: reaching them, the card read as the popup cut in two
                // under its header. The list's own padding grows with it, so that its rows stay inside the card)
                reach = -12;
                // (2026-12-01: 10 and 6 px left the rows two pixels outside the card's edge, 12 px in: only the rows'
                // own margins kept them inside it, and a page whose rows have none (Power and Battery) stood against
                // the card's edge. Now the card's inset and room inside it. Written as QML would: a plain setProperty
                // leaves the list's own binding of its padding (the scroll bar's width) in place, which then takes it back)
                for (const char *side : {"leftPadding", "rightPadding"}) {
                    QQmlProperty(node, QString::fromLatin1(side)).write(node->property(side).toReal() + 12 + 10);
                }
                for (const char *side : {"topPadding", "bottomPadding"}) {
                    QQmlProperty(node, QString::fromLatin1(side)).write(node->property(side).toReal() + 12 + 8);
                }
            }
        }
        if (!target || target->property("_breeze_ng_card").toBool()) {
            return;
        }
        target->setProperty("_breeze_ng_card", true);
        inject(new PlasmaCard(target, &m_look, m_notifier, reach));
    }

    // The launcher's chosen tab (Applications, Places): its highlight is laid over the whole height of the footer, the
    // footer's padding included, and its key ended two pixels from the popup's edge with eight above it. A little lower
    // in height, round the label, which stays where it is. Looked for each time the popup shows: the highlight is made
    // with the list, and the negative margins tell it from the other tabs' (2026-12-16)
    static void footerTab(QQuickWindow *window)
    {
        QPointer<QQuickWindow> guard(window);
        auto trim = [guard] {
            if (!guard || !guard->isVisible()) {
                return;
            }
            std::function<void(QQuickItem *, int)> visit = [&](QQuickItem *node, int depth) {
                if (node->property("imagePath").toString().endsWith(QLatin1String("widgets/tabbar")) && !node->property("_breeze_ng_trimmed").toBool()) {
                    QQmlProperty above(node, QStringLiteral("anchors.topMargin")), below(node, QStringLiteral("anchors.bottomMargin"));
                    if (above.read().toReal() < 0 && below.read().toReal() < 0) {
                        node->setProperty("_breeze_ng_trimmed", true);
                        above.write(above.read().toReal() + 4);
                        below.write(below.read().toReal() + 4);
                    }
                }
                if (depth < 30) {
                    const auto children = node->childItems();
                    for (QQuickItem *child : children) {
                        visit(child, depth + 1);
                    }
                }
            };
            visit(guard->contentItem(), 0);
        };
        QObject::connect(window, &QWindow::visibleChanged, window, [window, trim](bool visible) {
            if (visible) {
                trim();
                QTimer::singleShot(0, window, trim);
                QTimer::singleShot(250, window, trim);
            }
        });
        QTimer::singleShot(0, window, trim);
    }

    // The highlight of an open applet in a panel (the system tray's icon, the launcher's button) is the Plasma
    // style's active tab, which the panel lays a little larger than the applet's cell: in the system tray it reached
    // into the icons beside. In a panel it is drawn smaller, round its centre (the same tab is the launcher's and the
    // calendar's segment, at its full size). Looked for when the panel shows and again a little later (the tray makes
    // its highlight when it is first needed)
    void chosenGradient(QQuickItem *frame)
    {
        if (!frame || frame->findChild<QQuickItem *>(QStringLiteral("breeze-ng-chosen-gradient"), Qt::FindDirectChildrenOnly)) {
            return;
        }
        if (!frame->window() || !frame->window()->inherits("PanelView")) {
            if (!frame->window()) { // (not in its window yet: asked again when it is)
                connect(frame, &QQuickItem::windowChanged, frame, [this, guard = QPointer<QQuickItem>(frame)] {
                    chosenGradient(guard);
                }, Qt::SingleShotConnection);
            }
            return;
        }
        const QString path = frame->property("imagePath").toString();
        const bool task = path.endsWith(QLatin1String("widgets/tasks"));
        int depth = 0;
        for (QQuickItem *up = frame->parentItem(); up; up = up->parentItem()) {
            ++depth;
        }
        // (the tab bar's picture inside an applet only: near the root it is the panel's keyboard focus indicator)
        if (!task && !(path.endsWith(QLatin1String("widgets/tabbar")) && depth > 3)) {
            return;
        }
        if (task && frame->property("prefix").toStringList().value(0).contains(QLatin1String("progress"))) {
            if (frame->parentItem() && !frame->parentItem()->findChild<QQuickItem *>(QStringLiteral("breeze-ng-panel-progress"), Qt::FindDirectChildrenOnly)) {
                new PanelProgress(frame, m_notifier);
            }
            return;
        }
        new ChosenGradient(frame, &m_look, m_notifier, task);
        if (task && frame->parentItem()) {
            // (the icon is made beside the frame, a moment after it)
            QTimer::singleShot(0, frame, [this, frame] {
                QQuickItem *icon = frame->parentItem() ? PanelGlyph::iconOf(frame->parentItem()) : nullptr;
                if (icon && !icon->findChild<QObject *>(QStringLiteral("breeze-ng-panel-glyph"), Qt::FindDirectChildrenOnly)) {
                    new PanelGlyph(icon, &m_look, m_notifier);
                }
            });
        }
    }

    void panelHighlights(QQuickWindow *window)
    {
        QPointer<QQuickWindow> guard(window);
        // (a Plasma style from before that picture: the tab, smaller, as it was)
        const bool softTile = !QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("plasma/desktoptheme/breeze-ng-aurora/widgets/panel-chosen.svgz")).isEmpty();
        auto shrink = [this, guard, softTile] {
            if (!guard) {
                return;
            }
            QQuickWindow *const window = guard;
            std::function<void(QQuickItem *, int)> visit = [&](QQuickItem *node, int depth) {
                // (inside an applet only: the same asset, laid by the panel itself near the root, is its keyboard focus
                // indicator, which keeps its size)
                const bool tab = depth > 3 && node->property("imagePath").toString().endsWith(QLatin1String("widgets/tabbar")) && !node->property("_breeze_ng_shrunk").toBool();
                if (tab && softTile) {
                    // the soft tile of the active program (make-plasma-style.py, widgets/panel-chosen): in its picture a
                    // band of 11 px beside it, which the tray's highlight reaches past the icon's cell by itself; an
                    // applet's own is as long as the applet, and is let past its ends by as much
                    node->setProperty("_breeze_ng_shrunk", true);
                    QQmlProperty(node, QStringLiteral("imagePath")).write(QStringLiteral("widgets/panel-chosen"));
                    const bool across = window->height() > window->width();
                    QQmlProperty start(node, across ? QStringLiteral("anchors.topMargin") : QStringLiteral("anchors.leftMargin"));
                    QQmlProperty end(node, across ? QStringLiteral("anchors.bottomMargin") : QStringLiteral("anchors.rightMargin"));
                    if (node->property("containerMargins").isValid() && node->metaObject()->indexOfProperty("highlightedItem") < 0) {
                        start.write(-11);
                        end.write(-11);
                    }
                } else if (tab) {
                    node->setProperty("_breeze_ng_shrunk", true);
                    node->setTransformOrigin(QQuickItem::Center);
                    node->setScale(0.78);
                    // (an applet of one icon, the launcher: the band beside the key, made for the system tray's narrow
                    // cells, left a key narrower than the icon on it. Wider by that band; the tray's own highlight is
                    // placed by x and width, not by anchors, and is not touched)
                    QQmlProperty left(node, QStringLiteral("anchors.leftMargin")), right(node, QStringLiteral("anchors.rightMargin"));
                    if (left.isValid() && right.isValid() && node->width() < 1.5 * node->height()) {
                        left.write(left.read().toReal() - 8);
                        right.write(right.read().toReal() - 8);
                    }
                }
                if (node->property("isMask").isValid() && node->property("source").isValid() && node->property("active").isValid()
                    && !node->findChild<QObject *>(QStringLiteral("breeze-ng-panel-glyph"), Qt::FindDirectChildrenOnly)) {
                    new PanelAppletIcon(node, &m_look, m_notifier);
                }
                // (not into a task: its icon is PanelGlyph's)
                if (depth < 30 && !node->property("audioStreams").isValid()) {
                    const auto children = node->childItems();
                    for (QQuickItem *child : children) {
                        visit(child, depth + 1);
                    }
                }
            };
            visit(guard->contentItem(), 0);
        };
        QTimer::singleShot(1000, window, shrink);
        QTimer::singleShot(5000, window, shrink);
        QObject::connect(window, &QWindow::activeChanged, window, shrink); // (an applet opened from the panel)
    }

    // a heading of Plasma: the title's colour (or gradient) once it has its level and colour set. On Plasma's own
    // surfaces: dark or light from the theme's background, not from the application's palette (a Plasma style can
    // have colours of its own)
    void plasmaTitle(PlatformTheme *theme)
    {
        QPointer<PlatformTheme> guard(theme);
        auto apply = [guard, this] {
            const int accentText = m_look.accentText;
            const QColor second = m_look.second;
            if (!guard || !guard->parent() || !isHeading(guard->parent())) {
                return;
            }
            const bool tinted = guard->property("_breeze_ng_tinted").toBool();
            const QColor ground = guard->property("_breeze_ng_ground").value<QColor>();
            // (the background read before the title's colour was set: the theme's own)
            const QColor background = (tinted && ground.isValid()) ? ground : guard->backgroundColor();
            guard->setProperty("_breeze_ng_ground", background);
            // (as tintText and titleOnly: a grey accent, or the tint switched off for the application, leaves titles plain)
            const QColor accent = QGuiApplication::palette().color(QPalette::Active, QPalette::Highlight);
            const bool allowed = accent.hslSaturationF() >= 0.15 && qEnvironmentVariable("BREEZE_NG_TINTED_TEXT") != QLatin1String("0");
            if (!allowed || !titleText(guard, accentText, second, background.lightnessF() < 0.5)) {
                dropGradient(guard);
                if (tinted) {
                    guard->setCustomTextColor();
                    guard->setProperty("_breeze_ng_tinted", QVariant());
                }
            }
        };
        QObject::connect(theme, &PlatformTheme::colorSetChanged, theme, apply);
        QObject::connect(theme, &PlatformTheme::inheritChanged, theme, apply);
        QObject::connect(m_notifier, &LookNotifier::changed, theme, apply);
        QTimer::singleShot(0, theme, apply);
        QTimer::singleShot(500, theme, apply);
    }

    // A System Settings page made of a list (KCMUtils' ScrollViewKCM, GridViewKCM: Keyboard, Autostart, …) laid on
    // cards, as the mockup of 2026-12-21: the form above the list on one, the list with its title on another, the form
    // under it on a third, a little in from the page's sides. The list's title (Kirigami's InlineViewHeader) loses
    // its band, a block of solid grey on the glass, and keeps its hairline; the lines between the parts go (the gaps
    // between the cards part them). Pages laid out otherwise (a form alone, SimpleKCM) are not touched.
    // the rows of a list on a card stand in from its edges: the scroll view's padding, 6 px more on each side (Sound's
    // sections and sliders touched the card's left edge, his screenshot of 2026-12-21)
    static void listRoom(QQuickItem *scroll)
    {
        for (const char *name : {"leftPadding", "rightPadding", "topPadding", "bottomPadding"}) {
            QQmlProperty padding(scroll, QString::fromLatin1(name));
            if (padding.isValid()) {
                padding.write(padding.read().toReal() + 6);
            }
        }
    }

    // A list's title (Kirigami's InlineViewHeader), in any application: its band, a block of solid grey on the glass,
    // is hidden with the hairline under it, and a hairline of our own takes its place, in from the sides. A title
    // that heads a list in a scroll view puts the list on a card of the glass (KcmCard) and scrolls with the rows:
    // fixed over them, as Kirigami lays it, rows would pass under its words with nothing between
    void listTitle(QQuickItem *title)
    {
        if (title->property("_breeze_ng_list_title").toBool()) {
            return;
        }
        title->setProperty("_breeze_ng_list_title", true);
        QPointer<QQuickItem> guard(title);
        QTimer::singleShot(0, title, [guard, this] {
            if (!guard || !m_look.aurora) {
                return;
            }
            if (auto *band = guard->property("background").value<QQuickItem *>()) {
                band->setVisible(false);
            }
            new TitleLine(guard, m_notifier);
            // (the title in semibold, as the mockup's: a heading of level 2 in the plain weight read as a label)
            const auto parts = guard->findChildren<QQuickItem *>();
            for (QQuickItem *part : parts) {
                if (isHeading(part)) {
                    QQmlProperty(part, QStringLiteral("font.weight")).write(int(QFont::DemiBold));
                }
            }
            QQuickItem *content = guard->parentItem();
            QQuickItem *view = content ? content->parentItem() : nullptr;
            if (!view || view->property("headerItem").value<QQuickItem *>() != guard.data()) {
                // a title over a view beside it, not its header (the wallpaper's "Images" over its grid): the view
                // right under it, in the same parent, on a card. (Looked for again later: when the title is made, the
                // layout has not placed the items under it yet)
                QPointer<QQuickItem> title = guard;
                auto cardBelow = [title, this] {
                    if (!title || !title->parentItem()) {
                        return;
                    }
                    QQuickItem *below = nullptr;
                    qreal belowY = 0;
                    const auto siblings = title->parentItem()->childItems();
                    if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_KCM")) {
                        for (QQuickItem *other : siblings) {
                            QByteArray kids;
                            for (QQuickItem *part : other->childItems()) {
                                kids += QByteArray(part->metaObject()->className()) + " ";
                            }
                            qWarning("breeze-ng kcm title sibling: %s y %.0f h %.0f (title y %.0f h %.0f) kids %s", other->metaObject()->className(), other->y(), other->height(), title->y(),
                                     title->height(), kids.constData());
                        }
                    }
                    for (QQuickItem *other : siblings) {
                        if (other == title.data() || !other->isVisible() || other->y() < title->y() + title->height() - 1 || (below && other->y() >= belowY)) {
                            continue;
                        }
                        // (the scroll view itself, or a frame round it: the wallpaper's grid is in a Rectangle)
                        QQuickItem *scroll = other->inherits("QQuickScrollView") ? other : nullptr;
                        const auto inside = other->childItems();
                        for (QQuickItem *part : inside) {
                            if (!scroll && part->inherits("QQuickScrollView") && part->isVisible()) {
                                scroll = part;
                            }
                        }
                        if (scroll) {
                            below = scroll;
                            belowY = other->y();
                        }
                    }
                    if (below && !below->property("_breeze_ng_kcm_card").toBool()) {
                        below->setProperty("_breeze_ng_kcm_card", true);
                        below->setClip(true);
                        listRoom(below);
                        new KcmCard(below, QMarginsF(), m_notifier);
                    }
                };
                cardBelow();
                QTimer::singleShot(500, guard.data(), cardBelow);
                QTimer::singleShot(1500, guard.data(), cardBelow);
                return;
            }
            if (view->property("headerPositioning").isValid()) {
                view->setProperty("headerPositioning", 0); // (ListView.InlineHeader)
            }
            QQuickItem *scroll = view->parentItem();
            if (scroll && scroll->inherits("QQuickScrollView") && !scroll->property("_breeze_ng_kcm_card").toBool() && scroll->objectName() != QLatin1String("ng-native-card")) {
                scroll->setProperty("_breeze_ng_kcm_card", true);
                scroll->setClip(true);
                listRoom(scroll);
                new KcmCard(scroll, QMarginsF(), m_notifier);
            }
        });
    }

    // the forms and lists inside a settings page, each on a card (a page laid out by hand, as Accessibility's: a list
    // of sections beside a form; a page that is a form, SimpleKCM). Looked for again a moment after new items appear
    // in the page (a section loaded in its place). The outermost form only; a list's card is the scroll view's
    void kcmInnerCards(QQuickItem *page)
    {
        // (Breeze NG's own SimpleKCM, ng/native/kcmutils, lays its forms on cards itself)
        if (page->property("_breeze_ng_kcm_walk").toBool() || page->property("ngNativeForms").toBool()) {
            return;
        }
        page->setProperty("_breeze_ng_kcm_walk", true);
        QPointer<QQuickItem> guard(page);
        QTimer::singleShot(150, page, [guard, this] {
            if (!guard) {
                return;
            }
            guard->setProperty("_breeze_ng_kcm_walk", false);
            if (!m_look.aurora) {
                return;
            }
            std::function<void(QQuickItem *, int)> walk = [&](QQuickItem *node, int depth) {
                if (!node || depth > 40 || !node->isVisible() || node->property("_breeze_ng_kcm_card").toBool() || node->objectName() == QLatin1String("ng-native-card")) {
                    return;
                }
                const QByteArray name(node->metaObject()->className());
                static const bool debug = qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_KCM");
                if (debug && depth < 14) {
                    qWarning("breeze-ng kcm walk: %*s%s %.0fx%.0f", depth * 2, "", name.constData(), node->width(), node->height());
                }
                // a form: Kirigami's FormLayout, or a group of the newer Kirigami forms (FormGroup: a page of them, as
                // Accessibility's sections, has a card for each group). A page's own form is a type made from one
                if (isForm(node) && node->width() > 40 && node->height() > 20) {
                    node->setProperty("_breeze_ng_kcm_card", true);
                    new KcmCard(node, QMarginsF(-16, -12, -16, -12), m_notifier);
                    return;
                }
                if (node->inherits("QQuickScrollView")) {
                    auto *view = node->property("contentItem").value<QQuickItem *>();
                    // (a list, a grid, or text: the pages of Info Centre that show a command's output)
                    bool text = view && view->inherits("QQuickTextEdit");
                    if (view && !text && view->inherits("QQuickFlickable")) {
                        if (auto *inside = view->property("contentItem").value<QQuickItem *>()) {
                            const auto rows = inside->childItems();
                            // (the text itself, or a control around it: Kirigami's SelectableLabel)
                            text = std::any_of(rows.begin(), rows.end(), [](QQuickItem *row) {
                                if (!row->isVisible()) {
                                    return false;
                                }
                                const auto inner = row->childItems();
                                return row->inherits("QQuickTextEdit") || std::any_of(inner.begin(), inner.end(), [](QQuickItem *part) {
                                    return part->inherits("QQuickTextEdit");
                                });
                            });
                        }
                    }
                    if (view && (view->inherits("QQuickListView") || view->inherits("QQuickGridView") || text) && node->width() > 40) {
                        node->setProperty("_breeze_ng_kcm_card", true);
                        node->setClip(true);
                        listRoom(node);
                        new KcmCard(node, QMarginsF(), m_notifier);
                        return;
                    }
                }
                const auto children = node->childItems();
                for (QQuickItem *child : children) {
                    walk(child, depth + 1);
                }
            };
            auto *content = guard->property("contentItem").value<QQuickItem *>();
            walk(content ? content : guard.data(), 0);
        });
    }

    void kcmCards(QQuickItem *page)
    {
        kcmInnerCards(page);
        // (Breeze NG's own KCMUtils pages, ng/native/kcmutils, lay their header, list and footer on cards themselves)
        if (page->property("_breeze_ng_kcm").toBool() || page->property("ngNativeCards").toBool()) {
            return;
        }
        page->setProperty("_breeze_ng_kcm", true);
        QPointer<QQuickItem> guard(page);
        auto apply = std::make_shared<std::function<void()>>();
        *apply = [guard, this, weak = std::weak_ptr<std::function<void()>>(apply)] {
            if (!guard || !m_look.aurora) {
                return;
            }
            constexpr qreal side = 12; // (from the page's sides to a card)
            constexpr qreal gap = 4; // (above and under a card: two cards one over the other stand 8 px apart)
            // the form above the list and the one under it: KCMUtils puts each in a Padding of a Column, a line beside it
            for (const char *part : {"header", "footer"}) {
                auto *column = guard->property(part).value<QQuickItem *>();
                if (!column) {
                    continue;
                }
                const auto children = column->childItems();
                for (QQuickItem *child : children) {
                    const QByteArray name(child->metaObject()->className());
                    if (name.startsWith("Separator")) {
                        child->setOpacity(0); // (its visibility is a binding of the page's: left to it)
                        continue;
                    }
                    if (!name.startsWith("Padding") || child->property("_breeze_ng_kcm_card").toBool()) {
                        continue;
                    }
                    auto *content = child->property("contentItem").value<QQuickItem *>();
                    // (a form, or a layout that holds one: Desktop Switching's options, File Search's choices above
                    // its list)
                    std::function<bool(QQuickItem *, int)> holdsForm = [&](QQuickItem *node, int depth) {
                        if (!node || depth > 3) {
                            return false;
                        }
                        if (isForm(node)) {
                            return true;
                        }
                        const auto kids = node->childItems();
                        return std::any_of(kids.begin(), kids.end(), [&](QQuickItem *kid) {
                            return holdsForm(kid, depth + 1);
                        });
                    };
                    if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_KCM")) {
                        qWarning("breeze-ng kcm %s: %s %.0fx%.0f visible %d form %d", part, content ? content->metaObject()->className() : "-", content ? content->width() : 0.0,
                                 content ? content->height() : 0.0, content ? int(content->isVisible()) : 0, int(holdsForm(content, 0)));
                    }
                    if (!content || !content->isVisible() || content->height() < 8 || !holdsForm(content, 0)) {
                        continue;
                    }
                    child->setProperty("_breeze_ng_kcm_card", true);
                    child->setProperty("leftPadding", side + 18);
                    child->setProperty("rightPadding", side + 18);
                    child->setProperty("topPadding", gap + 12);
                    child->setProperty("bottomPadding", gap + 12);
                    new KcmCard(child, QMarginsF(side, gap, side, gap), m_notifier);
                }
            }
            // the list: on a card as wide as the forms' cards, between them (a page made of a list only)
            bool listPage = false;
            for (const QMetaObject *meta = guard->metaObject(); meta && !listPage; meta = meta->superClass()) {
                listPage = QByteArray(meta->className()).startsWith("ScrollViewKCM") || QByteArray(meta->className()).startsWith("GridViewKCM");
            }
            if (!listPage) {
                return;
            }
            auto *content = guard->property("contentItem").value<QQuickItem *>();
            const auto children = content ? content->childItems() : QList<QQuickItem *>();
            static const bool debug = qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_KCM");
            for (QQuickItem *scroll : children) {
                if (debug) {
                    qWarning("breeze-ng kcm: page child %s %.0fx%.0f", scroll->metaObject()->className(), scroll->width(), scroll->height());
                }
                // (KCMUtils' veil of the View colours under the whole list, when the list has no frame: the card is it now)
                if (scroll->inherits("QQuickRectangle") && qAbs(scroll->width() - content->width()) < 1 && qAbs(scroll->height() - content->height()) < 1) {
                    scroll->setOpacity(0);
                    continue;
                }
                if (!scroll->inherits("QQuickScrollView")) {
                    continue;
                }
                if (!scroll->property("_breeze_ng_kcm_card").toBool()) {
                    scroll->setProperty("_breeze_ng_kcm_card", true);
                    guard->setProperty("leftPadding", side);
                    guard->setProperty("rightPadding", side);
                    guard->setProperty("topPadding", gap);
                    guard->setProperty("bottomPadding", gap);
                    scroll->setClip(true);
                    listRoom(scroll);
                    new KcmCard(scroll, QMarginsF(), m_notifier);
                }
                // the list's title: no band. (made when the list has its model: looked for again at each pass)
                auto *view = scroll->property("contentItem").value<QQuickItem *>();
                auto *title = view ? view->property("headerItem").value<QQuickItem *>() : nullptr;
                if (debug) {
                    qWarning("breeze-ng kcm: view %s, title %s", view ? view->metaObject()->className() : "-", title ? title->metaObject()->className() : "-");
                }
                if (title && QByteArray(title->metaObject()->className()).startsWith("InlineViewHeader")) {
                    listTitle(title);
                }
                if (view && !view->property("_breeze_ng_kcm_watch").toBool() && view->metaObject()->indexOfSignal("headerItemChanged()") >= 0) {
                    view->setProperty("_breeze_ng_kcm_watch", true);
                    // (the relay holds the pass itself, alive as long as the view)
                    if (auto again = weak.lock()) {
                        auto *relay = new Relay(view, [again] {
                            QTimer::singleShot(0, [again] {
                                (*again)();
                            });
                        });
                        QObject::connect(view, SIGNAL(headerItemChanged()), relay, SLOT(fire()));
                    }
                }
            }
        };
        QTimer::singleShot(0, page, [apply] {
            (*apply)();
        });
        QTimer::singleShot(400, page, [apply] {
            (*apply)();
        });
        // (a header loaded later: File Search's choices above its list)
        QTimer::singleShot(1500, page, [apply] {
            (*apply)();
        });
    }

    // What a theme was given last, and what it is waiting for
    struct Given {
        QColor background, onSelection;
        int set = -1;
        bool waiting = false;

        // Its glass. Only what is not there already: Kirigami tells everything that uses the theme's colours of a colour
        // it is given even when it is the one it had
        void give(PlatformTheme *theme, const QColor &colour, const QColor &selected)
        {
            if (background != colour || theme->backgroundColor() != colour || theme->alternateBackgroundColor() != colour) {
                theme->setCustomBackgroundColor(colour);
                theme->setCustomAlternateBackgroundColor(colour);
                background = colour;
            }
            if (selected.isValid() && (onSelection != selected || theme->highlightedTextColor() != selected)) {
                theme->setCustomHighlightedTextColor(selected);
                onSelection = selected;
            } else if (!selected.isValid() && onSelection.isValid()) {
                // (from a light scheme to a dark one: the scheme's own again, and not the deep accent on a dark selection.
                // Taken back, the colour is nothing until the theme lays its colours again: told to, as in lateActive)
                onSelection = QColor();
                theme->setCustomHighlightedTextColor();
                PlatformThemeEvents::ColorGroupChangedEvent told(theme, theme->colorGroup(), theme->colorGroup());
                QCoreApplication::sendEvent(theme, &told);
            }
        }
    };

    // The passes that wait are made all together: when the program is done with what it is doing, or right before the
    // window of one of them is painted, if that comes first
    void waitForPaint(QObject *owner)
    {
        if (auto item = qobject_cast<QQuickItem *>(owner); item && item->window() && !item->window()->property("_breeze_ng_passes").toBool()) {
            item->window()->setProperty("_breeze_ng_passes", true);
            QObject::connect(item->window(), &QQuickWindow::afterAnimating, this, &BreezeNgKirigamiFactory::makePasses);
        }
        if (!m_passesAsked) {
            m_passesAsked = true;
            QTimer::singleShot(0, this, [this] {
                m_passesAsked = false;
                makePasses();
            });
        }
    }

    void makePasses()
    {
        const auto passes = std::exchange(m_waiting, {});
        for (const auto &[theme, pass] : passes) {
            if (theme) {
                pass();
            }
        }
    }

    void glass(PlatformTheme *theme, QObject *parent)
    {
        QPointer<PlatformTheme> guard(theme);
        QPointer<QObject> owner(parent);
        auto given = std::make_shared<Given>();
        auto apply = [guard, owner, given, this] {
            if (!guard) {
                return;
            }
            colours(m_look); // (with the palette of now)
            const Look look = m_look;
            // the background of a list row of the older qqc2-desktop-style: its theme's highlight is the light sheet
            if (!look.fullSelection && owner && !listRowsStyled() && QByteArray(owner->metaObject()->className()).startsWith("DefaultListItemBackground")) {
                guard->setCustomHighlightColor(look.listSheet);
                return;
            }
            const bool window = owner && owner->inherits("QQuickWindow") && !owner->inherits("QQuickWidgetOffscreenWindow");
            // a Qt Quick view inside a window of widgets (System Settings' sidebar and pages) is drawn offscreen and
            // cleared with its own colour, white by default: it showed white for a moment before the widget style
            // made it glass. Cleared to nothing from the first frame
            for (QObject *up = owner; up; up = up->parent()) {
                if (auto item = qobject_cast<QQuickItem *>(up)) {
                    QQuickWindow *itemWindow = item->window();
                    if (itemWindow && itemWindow->inherits("QQuickWidgetOffscreenWindow") && !itemWindow->property("_breeze_ng_clear").toBool()) {
                        itemWindow->setProperty("_breeze_ng_clear", true);
                        itemWindow->setColor(Qt::transparent);
                    }
                    if (look.aurora && itemWindow && itemWindow->inherits("QQuickWidgetOffscreenWindow")) {
                        GlassUnder::on(itemWindow, m_notifier);
                        greyView(guard, item);
                    }
                    // the text shadow, in any window the item is shown in: a Qt Quick window, or the one a view inside
                    // a window of widgets (System Settings) is drawn in offscreen
                    if (itemWindow) {
                        textShadows(itemWindow, look);
                    }
                    // A text field is a pill since 2026-12-03 (the widget style draws it, Helper::renderAuroraPillField). The
                    // style gives a field of widgets room for its round ends; Qt Quick's TextField has its own padding,
                    // 6 px, and its text stood on the curve. Twice that, where the field still has the plain padding
                    // (a search field with an icon inside sets its own, and keeps it). Kirigami's ActionTextField, the
                    // password field among them, counts 4 px and its buttons: see actionFieldPadding
                    if (look.aurora && item->inherits("QQuickTextField") && !item->property("_breeze_ng_pill").toBool()) {
                        item->setProperty("_breeze_ng_pill", true);
                        QPointer<QQuickItem> field(item);
                        QTimer::singleShot(0, item, [field] {
                            if (!field) {
                                return;
                            }
                            searchFieldMargins(field);
                            if (field->metaObject()->indexOfProperty("leftActions") >= 0) {
                                actionFieldPadding(field);
                                return;
                            }
                            for (const char *name : {"leftPadding", "rightPadding"}) {
                                QQmlProperty padding(field, QString::fromLatin1(name));
                                if (qFuzzyCompare(padding.read().toReal(), 6.0)) {
                                    padding.write(12.0);
                                }
                            }
                        });
                    }
                    // a settings page made of a list (System Settings, a Plasma widget's settings, Info Centre): its
                    // parts on cards (kcmCards); a list's title anywhere: on the list's card, without its band
                    if (look.aurora && itemWindow) {
                        if (QQuickItem *page = kcmListPage(item)) {
                            kcmCards(page);
                        }
                        // (the theme asked about is the title's band's, or the title's own)
                        int depth = 0;
                        for (QQuickItem *up = item; up && depth < 2; up = up->parentItem(), ++depth) {
                            if (QByteArray(up->metaObject()->className()).startsWith("InlineViewHeader")) {
                                listTitle(up);
                                break;
                            }
                        }
                    }
                    // (debugging: the coloured items of a view inside a window of widgets too, once per view)
                    if (itemWindow && itemWindow->inherits("QQuickWidgetOffscreenWindow") && qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_QUICK")) {
                        static QSet<const QObject *> dumped;
                        if (!dumped.contains(itemWindow)) {
                            dumped.insert(itemWindow);
                            QPointer<QQuickWindow> seen(itemWindow);
                            QTimer::singleShot(4000, itemWindow, [seen] {
                                if (seen) {
                                    qWarning("breeze-ng kirigami: offscreen view %dx%d", seen->width(), seen->height());
                                    dumpItems(seen->contentItem(), 0);
                                }
                            });
                        }
                    }
                    break;
                }
            }
            debugGrab(owner);
            // (the view this item is in, when it is one inside a ScrollView: see ScrollFade)
            if (look.aurora) {
                // (looked for now and once more a moment later: an item is asked about when it is made, often before
                // it is put into its view; the rows of a settings page's list were never found in one)
                const QPointer<QObject> asked(owner);
                auto seek = [asked] {
                    int depth = 0;
                    for (QQuickItem *up = qobject_cast<QQuickItem *>(asked.data()); up && depth < 8; up = up->parentItem(), ++depth) {
                        if (up->inherits("QQuickFlickable")) {
                            QQuickItem *around = up->parentItem();
                            if (around && (around->inherits("QQuickScrollView") || (around->parentItem() && around->parentItem()->inherits("QQuickScrollView")))) {
                                ScrollFade::on(up);
                            } else if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_QUICK") && !up->property("_breeze_ng_fade_told").toBool()) {
                                up->setProperty("_breeze_ng_fade_told", true);
                                QByteArray chain;
                                for (QQuickItem *a = up; a && chain.size() < 300; a = a->parentItem()) {
                                    chain += a->metaObject()->className();
                                    chain += " < ";
                                }
                                qWarning("breeze-ng kirigami: no scroll fade for %s", chain.constData());
                            }
                            break;
                        }
                    }
                };
                seek();
                if (owner && !owner->property("_breeze_ng_fade_sought").toBool()) {
                    owner->setProperty("_breeze_ng_fade_sought", true);
                    QTimer::singleShot(0, owner, seek);
                }
            }
            sideRowAir(owner, m_notifier);
            // (before checkedIcon: a button that is on has its own text colour. The titles take AccentText with
            // the text's tint off too)
            if (look.accentTint) {
                tintText(guard, look.accentText, look.second);
            } else {
                titleOnly(guard, look.accentText, look.second);
            }
            checkedIcon(guard, owner, look);
            // the indicators of switches and check boxes draw their track and handle in the theme's background
            // colour: made see-through, the handle vanished and the track was a dark smudge. They keep the scheme's
            // solid colours (as in the widget style)
            if (!window && owner) {
                bool indicator = false;
                for (QObject *up = owner; up && !indicator; up = up->parent()) {
                    const QByteArray name = up->metaObject()->className();
                    indicator = name.startsWith("SwitchIndicator") || name.startsWith("CheckIndicator");
                }
                if (indicator) {
                    if (guard->property("_breeze_ng_glass").toInt() != 0) {
                        guard->setCustomBackgroundColor();
                        guard->setCustomAlternateBackgroundColor();
                        guard->setProperty("_breeze_ng_glass", 0);
                    }
                    return;
                }
            }
            if (!window && floats(owner) && look.aurora) {
                // A menu of Qt Quick (the list of a select in System Settings, an application's own menus) was the
                // scheme's solid view colour, nearly black on a dark scheme, with corners of 5: nothing like the menus
                // of the widgets beside it (2026-12-03). It takes the sheet the widget style gives its menus, asked of
                // the style so that there is one reckoning of it, and their corners.
                QObject *menu = nullptr;
                for (QObject *up = owner; up && !menu; up = up->parent()) {
                    if (up->inherits("QQuickMenu")) {
                        menu = up;
                    }
                }
                // (the entries a menu makes from actions, Kirigami's ActionsMenu: Discover's sort menu, his screenshot of
                // 2026-12-21, are made by an Instantiator and are not the menu's QObject children. Up the items, then:
                // a popup's item is the popup's child)
                int depth = 0;
                for (QQuickItem *up = qobject_cast<QQuickItem *>(owner.data()); up && !menu && depth < 16; up = up->parentItem(), ++depth) {
                    if (up->parent() && up->parent()->inherits("QQuickMenu")) {
                        menu = up->parent();
                    }
                }
                QObject *style = QCoreApplication::instance()->property("_breeze_ng_style").value<QObject *>();
                QColor sheet;
                if (menu && style && QMetaObject::invokeMethod(style, "ngMenuSheetColour", Qt::DirectConnection, Q_RETURN_ARG(QColor, sheet)) && sheet.isValid()) {
                    if (guard->backgroundColor() != sheet) {
                        guard->setCustomBackgroundColor(sheet);
                    }
                    // the text on the current item as the widgets' menus have it (MenuItem.qml of org.kde.breezeng, whose
                    // block the widget style draws itself)
                    QColor onSelection;
                    if (QMetaObject::invokeMethod(style, "ngMenuSelectionTextColour", Qt::DirectConnection, Q_RETURN_ARG(QColor, onSelection)) && onSelection.isValid()
                        && guard->highlightedTextColor() != onSelection) {
                        guard->setCustomHighlightedTextColor(onSelection);
                    }
                    guard->setProperty("_breeze_ng_glass", 0);
                    // (once a menu, from the first of its items the plugin is asked about: no theme is attached to the
                    // menu itself, and a test for it alone never held; the radius of the last commit never reached one)
                    if (!menu->property("_breeze_ng_menu_seen").toBool()) {
                        menu->setProperty("_breeze_ng_menu_seen", true);
                        if (menu->metaObject()->indexOfProperty("ngJoined") >= 0) {
                            new MenuJoin(menu); // (its button drawn as the top of the one shape)
                        }
                        if (auto *background = menu->property("background").value<QQuickItem *>(); background && background->property("radius").isValid()) {
                            background->setProperty("radius", 12.0);
                        }
                        // (the list of a select is joined to it by Breeze NG's own Qt Quick Controls style, org.kde.breezeng,
                        // in its ComboBox: ng/qqc2-style. It was done here from outside until 2026-12-03, by placing
                        // the list after the fact)
                    }
                    return;
                }
            }
            if (!window && floats(owner)) {
                if (guard->property("_breeze_ng_glass").toInt() != 0) {
                    guard->setCustomBackgroundColor();
                    guard->setCustomAlternateBackgroundColor();
                    guard->setProperty("_breeze_ng_glass", 0);
                }
                return;
            }
            // the cells of a table: see-through, the rows stand on one round card under the table (TableCard)
            if (look.aurora && !window && guard->colorSet() == PlatformTheme::View) {
                if (QQuickItem *table = tableOf(owner)) {
                    guard->setCustomBackgroundColor(QColor(Qt::transparent));
                    guard->setCustomAlternateBackgroundColor(QColor(Qt::transparent));
                    guard->setProperty("_breeze_ng_glass", 2);
                    if (!table->property("_breeze_ng_table_card").toBool()) {
                        table->setProperty("_breeze_ng_table_card", true);
                        new TableCard(table, &m_look, m_notifier);
                    }
                    return;
                }
            }
            if (const int above = (!window && guard->inherit()) ? oursAbove(owner) : 0) {
                // It would take its colours from the theme above it, which has ours: but custom colours were seen
                // not to reach it every time (a solid block in the middle of a glass page). Give it the same ones.
                const bool veil = above == 1 && !sideView(owner) && (look.dark || !fillsWindow(owner)) && isBackground(owner);
                given->give(guard, veil ? look.veil : look.ground, look.onSelection);
                guard->setProperty("_breeze_ng_glass", veil ? 5 : 6);
                cardShadow(owner);
                messageGlass(owner);
                navigationTab(owner);
                subtitleInk(owner);
                return;
            }
            const bool view = guard->colorSet() == PlatformTheme::View && !window;
            // (a sidebar view inside a window of widgets has its card painted under it by the widget style, which
            // marks the view's window: no veil of its own on top of that)
            const bool veiled = view && !onVeil(owner) && !sideView(owner) && (look.dark || !fillsWindow(owner));
            // (the window's own theme is nothing too: the sheet is painted once, by the backdrop; as the window's
            // colour it was laid again by every item that took its colour from the window)
            const QColor background = veiled ? look.veil : look.ground;
            given->give(guard, background, look.onSelection);
            guard->setProperty("_breeze_ng_glass", window ? 4 : veiled ? 1 : view ? 3 : 2); // (the widget style's own pass leaves these alone)
            // (a veiled view of an application's own window may be one of its sidebars: the window's backdrop paints the
            // glass under it at the sidebars' opacity, see windowSides)
            if (veiled) {
                if (auto item = qobject_cast<QQuickItem *>(owner.data()); item && item->window() && !item->window()->inherits("QQuickWidgetOffscreenWindow")) {
                    QQuickWindow *itemWindow = item->window();
                    const bool known = windowSides().contains(itemWindow);
                    auto &sides = windowSides()[itemWindow];
                    sides.removeAll(QPointer<QQuickItem>()); // (the items of pages gone since)
                    const QPointer<QQuickWindow> shown(itemWindow);
                    if (!sides.contains(QPointer<QQuickItem>(item))) {
                        if (!known) {
                            QObject::connect(itemWindow, &QObject::destroyed, qApp, [itemWindow] {
                                windowSides().remove(itemWindow);
                            });
                        }
                        sides.append(QPointer<QQuickItem>(item));
                        auto repaint = [item, shown] {
                            repaintSide(item, shown);
                        };
                        QObject::connect(item, &QQuickItem::xChanged, item, repaint);
                        QObject::connect(item, &QQuickItem::widthChanged, item, repaint);
                        QObject::connect(item, &QQuickItem::heightChanged, item, repaint);
                        QObject::connect(item, &QQuickItem::visibleChanged, item, repaint);
                        QObject::connect(item, &QQuickItem::windowChanged, item, repaint); // (taken out, or being destroyed)
                    }
                    repaintSide(item, shown); // (at each pass: the first often comes before the item has its place)
                }
            }
            cardShadow(owner);
            messageGlass(owner);
            navigationTab(owner);
            subtitleInk(owner);
            // the window this item is shown in: its glass is set up here too, when the window's own theme came
            // first in a way that missed it (the Welcome Center was seen with a plain white window: QQuickWindow's
            // own default colour, no sheet and no lights, under a title bar that had them)
            QObject *glassOwner = window ? owner.data() : nullptr;
            if (!glassOwner && owner) {
                for (QObject *object = owner; object; object = object->parent()) {
                    if (auto item = qobject_cast<QQuickItem *>(object)) {
                        QQuickWindow *itemWindow = item->window();
                        // An application's window that has no native surface yet is asked for one with alpha, and is
                        // glass before its first frame. Left to the check below it was found without alpha at this
                        // point and set up only by the second try, half a second later: Discover showed three frames
                        // of a plain dark window under a title bar that had the lights already (measured 2026-12-14:
                        // frames from 0.67 s, glass at 0.76 s)
                        if (itemWindow && !itemWindow->handle() && !itemWindow->format().hasAlpha() && itemWindow->inherits("QQuickApplicationWindow")
                            && QGuiApplication::platformName().startsWith(QLatin1String("wayland"))) {
                            QSurfaceFormat format = itemWindow->requestedFormat();
                            format.setAlphaBufferSize(8);
                            itemWindow->setFormat(format);
                        }
                        if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_QUICK") && itemWindow && !itemWindow->property("_breeze_ng_blur").toBool()) {
                            qWarning("breeze-ng kirigami: window of %s: %s, surface %d, alpha %d", item->metaObject()->className(), itemWindow->metaObject()->className(),
                                     int(itemWindow->handle() != nullptr), int(itemWindow->format().hasAlpha()));
                        }
                        if (itemWindow && !itemWindow->inherits("QQuickWidgetOffscreenWindow") && itemWindow->format().hasAlpha()) {
                            glassOwner = itemWindow;
                        }
                        break;
                    }
                }
            }
            if (glassOwner && !glassOwner->property("_breeze_ng_blur").toBool()) {
                glassOwner->setProperty("_breeze_ng_blur", true);
                glassOwner->installEventFilter(new BlurBehind(glassOwner));
                if (auto shown = qobject_cast<QWindow *>(glassOwner); shown && shown->handle()) {
                    KWindowEffects::enableBlurBehind(shown, true); // (already on screen: no expose to wait for)
                }
                if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_QUICK")) {
                    qWarning("breeze-ng kirigami: glass for %s (from %s)", glassOwner->metaObject()->className(), owner ? owner->metaObject()->className() : "-");
                }
                if (auto quickWindow = qobject_cast<QQuickWindow *>(glassOwner)) {
                    // The window is cleared with its colour as it is, not premultiplied: "nothing in the window's
                    // colour" (the ground, alpha 0) was added by the compositor to what lies behind the window, which
                    // made the body brighter than the title bar (on a light scheme, plain white). The window itself
                    // is cleared to true nothing, whatever Kirigami binds its colour to.
                    // (Any colour but true nothing, the opaque ones too: a window set up before its first frame is
                    // given its colour by Kirigami after this, the theme's opaque background, and Discover came up as
                    // a solid dark window with the lights painted on it, 2026-12-15.)
                    auto clear = [quickWindow] {
                        if (quickWindow->color() != QColor(Qt::transparent)) {
                            quickWindow->setColor(Qt::transparent);
                            dropOpaqueRegion(quickWindow);
                        }
                    };
                    QObject::connect(quickWindow, &QQuickWindow::colorChanged, quickWindow, clear, Qt::QueuedConnection);
                    quickWindow->setColor(Qt::transparent);
                    dropOpaqueRegion(quickWindow);
                    quickWindow->setProperty("_breeze_ng_backdrop", QVariant::fromValue(QPointer<QObject>(new AuroraBackdrop(quickWindow, &m_look, m_notifier))));
                    topLine(quickWindow);
                    ringCharts(quickWindow, &m_look, m_notifier);
                    if (!qEnvironmentVariableIsSet("BREEZE_NG_QUICK_NO_COVERS")) {
                        unfillCovers(quickWindow);
                    }
                    textShadows(quickWindow, look);
                    if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_QUICK")) {
                        QTimer::singleShot(4000, quickWindow, [quickWindow] {
                            dumpItems(quickWindow->contentItem(), 0);
                        });
                    }
                }
            }
        };
        apply();
        // Kirigami says "the colour set has changed" also when a theme only gets another theme to take its colours from,
        // which happens to every theme under an item each time that item is put into its place while a page is made: ten
        // and more times for each, all with the same colour set. A real change is answered at once; for the others one
        // pass is enough, when the page is made and before anything of it is painted (what the item is in may be new).
        auto later = [this, guard, owner, given, apply] {
            if (!guard) {
                return;
            }
            if (!given->waiting) {
                given->waiting = true;
                m_waiting.push_back({guard, [given, apply] {
                    given->waiting = false;
                    apply();
                }});
            }
            waitForPaint(owner); // (also when it waits already: the item may have had no window yet)
        };
        given->set = theme->colorSet();
        QObject::connect(theme, &PlatformTheme::colorSetChanged, theme, [guard, given, apply, later] {
            const int set = guard ? int(guard->colorSet()) : given->set;
            if (set == given->set) {
                later();
                return;
            }
            given->set = set;
            apply();
        });
        QObject::connect(theme, &PlatformTheme::inheritChanged, theme, apply);
        QObject::connect(m_notifier, &LookNotifier::changed, theme, apply);
        // the item is given its parent, and a popup its content, a moment after the theme is asked for; the widget
        // style finds out which view is a sidebar a little later still
        later();
        QTimer::singleShot(500, theme, apply);
        QTimer::singleShot(1500, theme, apply);
    }

    // Kirigami's card background lays a dark slab under itself as a drop shadow (60 % of the background colour,
    // darkened): hidden by a solid card, it shows through a glass one and turns it dark. Fade it out.
    static void cardShadow(QObject *owner)
    {
        auto card = qobject_cast<QQuickItem *>(owner);
        if (!card || !QByteArray(card->metaObject()->className()).startsWith("DefaultCardBackground")) {
            return;
        }
        QPointer<QQuickItem> guard(card);
        auto fade = [guard] {
            if (!guard) {
                return;
            }
            const auto children = guard->childItems();
            for (QQuickItem *child : children) {
                if (child->z() < 0 && child->inherits("QQuickRectangle")) {
                    child->setOpacity(0.0);
                }
            }
        };
        fade();
        QTimer::singleShot(0, card, fade);
        QTimer::singleShot(300, card, fade);
    }

    // The second line of Kirigami's rows (TitleSubtitle) is the text's colour mixed with a quarter of the background's.
    // Ours is see-through, and its opacity was mixed in as well: faded twice, thin on a dark scheme
    static void subtitleInk(QObject *owner)
    {
        auto row = qobject_cast<QQuickItem *>(owner);
        if (!row || qstrncmp(row->metaObject()->className(), "TitleSubtitle", 13) != 0 || row->property("_breeze_ng_subtitle").toBool()) {
            return;
        }
        const int index = row->metaObject()->indexOfProperty("subtitleColor");
        const QMetaMethod changed = index >= 0 ? row->metaObject()->property(index).notifySignal() : QMetaMethod();
        if (!changed.isValid()) {
            return;
        }
        row->setProperty("_breeze_ng_subtitle", true);
        auto apply = [row] {
            const QColor mixed = row->property("subtitleColor").value<QColor>();
            if (mixed.alpha() < 128 || mixed.alpha() == 255 || QGuiApplication::palette().color(QPalette::Window).lightnessF() >= 0.5) {
                return;
            }
            const auto children = row->childItems();
            for (QQuickItem *child : children) {
                if (child->inherits("QQuickText") && child->property("color").value<QColor>().rgba() == mixed.rgba()) {
                    child->setProperty("color", QColor(mixed.red(), mixed.green(), mixed.blue())); // (Kirigami's binding stays)
                }
            }
        };
        auto relay = new Relay(row, apply);
        // (queued: the text takes the new colour by a binding of its own)
        QObject::connect(row, changed, relay, relay->metaObject()->method(relay->metaObject()->indexOfSlot("fire()")), Qt::QueuedConnection);
        QTimer::singleShot(0, row, apply);
    }

    // The chosen tab of Kirigami's navigation bar ("Focus" in Window Behavior) is a square block with an outline: round,
    // as the version in ng/native/kirigami-controls, which no package installs, and with no outline
    static void navigationTab(QObject *owner)
    {
        auto ground = qobject_cast<QQuickItem *>(owner);
        QObject *tab = ground;
        for (int depth = 0; tab && depth < 3 && qstrncmp(tab->metaObject()->className(), "NavigationTabButton", 19) != 0; ++depth) {
            tab = tab->parent();
        }
        if (!tab || tab == ground || tab->property("background").value<QObject *>() != ground) {
            return;
        }
        const auto children = ground->childItems();
        for (QQuickItem *child : children) {
            if (child->inherits("QQuickRectangle")) {
                child->setProperty("radius", 12.0);
                // (the button's own; the other is the ring of the keyboard's focus, 3 px)
                if (auto *border = child->property("border").value<QObject *>(); border && border->property("width").toReal() <= 1.0) {
                    border->setProperty("width", 0);
                }
            }
        }
    }

    // Kirigami's inline message (the coloured strip: "codec not found", "restart needed") draws a block of its
    // kind's colour and, over it, the page's background to leave only a border: with a see-through background the
    // whole block shows, solid. Thin the block out instead: a sheet of glass tinted with the colour of its kind.
    // (by its superclasses too: System Settings puts the message of a page in a type derived from it)
    static bool isMessage(const QObject *object)
    {
        for (const QMetaObject *type = object->metaObject(); type; type = type->superClass()) {
            if (qstrncmp(type->className(), "InlineMessage", 13) == 0) { // (asked for every item: no copies of the names)
                return true;
            }
        }
        return false;
    }
    static void messageGlass(QObject *owner)
    {
        QObject *message = owner;
        for (int depth = 0; message && depth < 4 && !isMessage(message); ++depth) {
            message = message->parent();
        }
        if (!message || !isMessage(message) || message->property("_breeze_ng_glass").toBool()) {
            return;
        }
        QPointer<QObject> guard(message);
        auto thin = [guard] {
            if (!guard) {
                return;
            }
            if (auto background = qobject_cast<QQuickItem *>(guard->property("background").value<QObject *>())) {
                // a pale sheet with a tinge of the message's colour, not the colour itself (orange over the glass was a
                // muddy brown block under dark text). Kirigami lays the colour in the background and its children and
                // binds it again: each large coloured item is given the sheet, and given it again when Kirigami
                // writes its own
                MessageSheet *sheet = nullptr;
                const auto laid = background->childItems();
                for (QQuickItem *child : laid) {
                    if (child->objectName() == QLatin1String("breeze-ng-message-sheet")) {
                        sheet = dynamic_cast<MessageSheet *>(child);
                    }
                }
                if (!sheet) {
                    sheet = new MessageSheet(background);
                    sheet->setObjectName(QStringLiteral("breeze-ng-message-sheet"));
                }
                QPointer<MessageSheet> sheetGuard(sheet);
                std::function<void(QQuickItem *, int)> pale = [&](QQuickItem *node, int depth) {
                    const int index = node->metaObject()->indexOfProperty("color");
                    if (node != sheet && index >= 0 && node->width() >= background->width() * 0.5) {
                        QPointer<QQuickItem> item(node);
                        // (the item's own colour goes to the sheet, and the item is emptied; again whenever Kirigami
                        // writes its colour)
                        auto apply = [item, sheetGuard] {
                            if (!item || !sheetGuard) {
                                return;
                            }
                            const QColor now = item->property("color").value<QColor>();
                            if (!now.isValid() || now.alpha() == 0) {
                                return;
                            }
                            // (the message's colour is the background's own; its children, the fill in the theme's
                            // colour and the veil, are only emptied)
                            if (item->parentItem() && sheetGuard->parentItem() == item) {
                                QColor kind = now;
                                kind.setAlpha(255);
                                sheetGuard->setKind(kind, item->property("radius").toReal());
                            } else if (!sheetGuard->hasKind()) {
                                // (a background that is not a coloured item gives the sheet no colour, and the sheet
                                // draws nothing: the message keeps its own fill)
                                return;
                            }
                            QColor none = now;
                            none.setAlpha(0);
                            item->setProperty("color", none);
                        };
                        apply();
                        const QMetaMethod notify = node->metaObject()->property(index).notifySignal();
                        if (notify.isValid() && !node->property("_breeze_ng_pale").toBool()) {
                            node->setProperty("_breeze_ng_pale", true);
                            auto relay = new Relay(node, apply);
                            QObject::connect(node, notify, relay, relay->metaObject()->method(relay->metaObject()->indexOfSlot("fire()")));
                        }
                    }
                    if (depth < 3) {
                        const auto children = node->childItems();
                        for (QQuickItem *child : children) {
                            if (child != sheet) {
                                pale(child, depth + 1);
                            }
                        }
                    }
                };
                pale(background, 0);
                // More room round the content, a message across the top of a page a card a little inside the page's
                // edges, and the badge in place of the icon. A moment later: the message is not complete yet here (its
                // position and paddings unread). Kirigami binds the paddings (controls/InlineMessage.qml: the border's
                // margin plus smallSpacing): written through QQmlProperty, which takes the binding away
                if (!guard->property("_breeze_ng_roomy").toBool()) {
                    guard->setProperty("_breeze_ng_roomy", true);
                    QPointer<QObject> message(guard);
                    QTimer::singleShot(350, guard, [message, sheetGuard] {
                        if (!message || !sheetGuard) {
                            return;
                        }
                        const bool band = message->property("position").toInt() != 0;
                        sheetGuard->setInset(band ? 6 : 0, band ? 4 : 0);
                        for (const char *side : {"leftPadding", "rightPadding"}) {
                            QQmlProperty padding(message, QString::fromLatin1(side));
                            padding.write(padding.read().toReal() + (band ? 12 : 6));
                        }
                        for (const char *side : {"topPadding", "bottomPadding"}) {
                            QQmlProperty padding(message, QString::fromLatin1(side));
                            padding.write(padding.read().toReal() + (band ? 9 : 4));
                        }
                        // (the first Kirigami icon of the content: the message's own)
                        QQuickItem *icon = nullptr;
                        std::function<void(QQuickItem *, int)> find = [&](QQuickItem *node, int depth) {
                            if (!icon && node->inherits("Icon") && node != sheetGuard) {
                                icon = node;
                            }
                            if (!icon && depth < 4) {
                                const auto children = node->childItems();
                                for (QQuickItem *child : children) {
                                    find(child, depth + 1);
                                }
                            }
                        };
                        if (auto content = qobject_cast<QQuickItem *>(message->property("contentItem").value<QObject *>())) {
                            find(content, 0);
                        }
                        // (an icon the application chose stays: only Kirigami's default emblem gives way to the badge)
                        const QObject *chosen = message->property("icon").value<QObject *>();
                        if (chosen && (!chosen->property("name").toString().isEmpty() || chosen->property("source").isValid() && !chosen->property("source").toString().isEmpty())) {
                            return;
                        }
                        sheetGuard->setBadge(icon, message->property("type").toInt());
                        // (the badge follows the message's type: a message used again for another kind)
                        const int typeIndex = message->metaObject()->indexOfProperty("type");
                        const QMetaMethod typeChanged = typeIndex >= 0 ? message->metaObject()->property(typeIndex).notifySignal() : QMetaMethod();
                        if (typeChanged.isValid()) {
                            QPointer<QQuickItem> iconGuard(icon);
                            auto relay = new Relay(message, [message, sheetGuard, iconGuard] {
                                if (message && sheetGuard) {
                                    sheetGuard->setBadge(iconGuard, message->property("type").toInt());
                                }
                            });
                            QObject::connect(message, typeChanged, relay, relay->metaObject()->method(relay->metaObject()->indexOfSlot("fire()")));
                        }
                    });
                }
                background->setOpacity(1.0);
                guard->setProperty("_breeze_ng_glass", true);
            }
        };
        thin();
        QTimer::singleShot(0, message, thin);
        QTimer::singleShot(300, message, thin);
    }

    Look m_look;
    LookNotifier *m_notifier = nullptr;
    PlatformPluginFactory *m_real = nullptr;
    bool m_searched = false;
    bool m_floatingPending = false;
    std::vector<std::pair<QPointer<PlatformTheme>, std::function<void()>>> m_waiting; // (see waitForPaint)
    bool m_passesAsked = false;
};

#include "plugin.moc"
