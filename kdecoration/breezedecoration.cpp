/*
 * SPDX-FileCopyrightText: 2014 Martin Gräßlin <mgraesslin@kde.org>
 * SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
 * SPDX-FileCopyrightText: 2018 Vlad Zahorodnii <vlad.zahorodnii@kde.org>
 * SPDX-FileCopyrightText: 2021 Paul McAuley <kde@paulmcauley.com>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#include "breezedecoration.h"
#include "../ng/auroralights.h"
#include "../ng/ngcatalogue.h"

#include "breezesettingsprovider.h"

#include "breezebutton.h"

#include "breezeboxshadowrenderer.h"

#include <KDecoration3/DecorationButtonGroup>
#include <KDecoration3/DecorationShadow>
#include <KDecoration3/ScaleHelpers>

#include <KColorUtils>
#include <KConfig>
#include <KConfigGroup>
#include <KPluginFactory>
#include <KSharedConfig>

#include <KColorScheme>
#include <QStandardPaths>
#include <QDBusConnection>
#include <QIcon>
#include <QCoreApplication>
#include <QProcess>
#include <QElapsedTimer>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QGuiApplication>
#include <QEvent>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <cmath>
#include <QtMath>
#include <QPainterPath>
#include <QTextStream>
#include <QTimer>

#include <dlfcn.h>
#include <sys/stat.h>

K_PLUGIN_FACTORY_WITH_JSON(BreezeDecoFactory, "breeze.json", registerPlugin<Breeze::Decoration>(); registerPlugin<Breeze::Button>();)

namespace
{
struct ShadowParams {
    ShadowParams()
        : offset(QPoint(0, 0))
        , radius(0)
        , opacity(0)
    {
    }

    ShadowParams(const QPoint &offset, int radius, qreal opacity)
        : offset(offset)
        , radius(radius)
        , opacity(opacity)
    {
    }

    QPoint offset;
    int radius;
    qreal opacity;
};

struct CompositeShadowParams {
    CompositeShadowParams() = default;

    CompositeShadowParams(const QPoint &offset, const ShadowParams &shadow1, const ShadowParams &shadow2)
        : offset(offset)
        , shadow1(shadow1)
        , shadow2(shadow2)
    {
    }

    bool isNone() const
    {
        return qMax(shadow1.radius, shadow2.radius) == 0;
    }

    QPoint offset;
    ShadowParams shadow1;
    ShadowParams shadow2;
};

const CompositeShadowParams s_shadowParams[] = {
    // None
    CompositeShadowParams(),
    // Small
    // (Breeze NG, 2026-12-18: nearly centred, so that the shade lies on every side, wider and softer; Breeze's own
    // dropped the whole shadow by 4 to 16 px and the window seemed to sit on a dark bar at its foot)
    CompositeShadowParams(QPoint(0, 1), ShadowParams(QPoint(0, 0), 28, 0.68), ShadowParams(QPoint(0, 0), 10, 0.26)),
    // Medium
    CompositeShadowParams(QPoint(0, 1), ShadowParams(QPoint(0, 0), 48, 0.60), ShadowParams(QPoint(0, 0), 18, 0.19)),
    // Large
    CompositeShadowParams(QPoint(0, 1), ShadowParams(QPoint(0, 0), 68, 0.55), ShadowParams(QPoint(0, 0), 24, 0.15)),
    // Very large
    CompositeShadowParams(QPoint(0, 2), ShadowParams(QPoint(0, 0), 86, 0.50), ShadowParams(QPoint(0, 0), 30, 0.13)),
};

// The texts are written here in English and in Italian; the other languages are in po/<language>/breeze-ng.po, as the
// settings' (see ng/translations/README.md).
const NgCatalogue &ngCatalogue()
{
    static const NgCatalogue catalogue("breeze-ng", BREEZE_NG_LOCALEDIR);
    return catalogue;
}

QString ngText(const char *english, const char *italian)
{
    return ngCatalogue().text(english, italian);
}

// After an update (dnf, apt, Discover, pacman, the installer) the title bars keep the decoration KWin loaded when the
// session started: it loads it only then. So, when a window opens, the file of this plugin is looked at; if it is no
// longer the one that was loaded, a notification says to log out and in. Once a session; one stat() a window.
struct NgLoadedFile {
    QByteArray path;
    struct stat loaded {};
    NgLoadedFile()
    {
        // (taken when KWin loads the plugin: an update before the first window opens is seen too)
        Dl_info info{};
        if (dladdr(static_cast<const void *>(this), &info) && info.dli_fname && stat(info.dli_fname, &loaded) == 0) {
            path = info.dli_fname;
        }
    }
};
const NgLoadedFile ngLoadedFile;

void ngNoticeUpdate()
{
    static bool done = false;
    if (done || ngLoadedFile.path.isEmpty()) {
        return;
    }
    struct stat now {};
    if (stat(ngLoadedFile.path.constData(), &now) != 0) {
        return; // (in the middle of the update: the next window)
    }
    const struct stat &loaded = ngLoadedFile.loaded;
    if (now.st_dev == loaded.st_dev && now.st_ino == loaded.st_ino && now.st_mtim.tv_sec == loaded.st_mtim.tv_sec
        && now.st_mtim.tv_nsec == loaded.st_mtim.tv_nsec) {
        return;
    }
    done = true;
    QDBusMessage message = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.Notifications"),
                                                          QStringLiteral("/org/freedesktop/Notifications"),
                                                          QStringLiteral("org.freedesktop.Notifications"),
                                                          QStringLiteral("Notify"));
    QVariantMap hints;
    hints.insert(QStringLiteral("urgency"), QVariant::fromValue(uchar(1)));
    message << QStringLiteral("Breeze NG") << uint(0) << QStringLiteral("system-software-update")
            << ngText("Breeze NG was updated", "Breeze NG è stato aggiornato")
            << ngText("Log out and back in to finish: until then the window title bars stay as they were.",
                      "Esci e rientra per completare: fino ad allora le barre del titolo restano quelle di prima.")
            << QStringList() << hints << int(-1);
    QDBusConnection::sessionBus().call(message, QDBus::NoBlock);
}

inline CompositeShadowParams lookupShadowParams(int size)
{
    switch (size) {
    case Breeze::InternalSettings::ShadowNone:
        return s_shadowParams[0];
    case Breeze::InternalSettings::ShadowSmall:
        return s_shadowParams[1];
    case Breeze::InternalSettings::ShadowMedium:
        return s_shadowParams[2];
    case Breeze::InternalSettings::ShadowLarge:
        return s_shadowParams[3];
    case Breeze::InternalSettings::ShadowVeryLarge:
        return s_shadowParams[4];
    default:
        // Fallback to the Large size.
        return s_shadowParams[3];
    }
}
}

namespace Breeze
{
using KDecoration3::ColorGroup;
using KDecoration3::ColorRole;

//________________________________________________________________
static int g_sDecoCount = 0;
static int g_shadowSizeEnum = InternalSettings::ShadowLarge;
static int g_shadowStrength = 255;
static QColor g_shadowColor = Qt::black;
static bool g_shadowTucked = true; // (the shadow pushed under the window: see ngShadowTucked)
static std::shared_ptr<KDecoration3::DecorationShadow> g_sShadow;
static std::shared_ptr<KDecoration3::DecorationShadow> g_sShadowInactive;

//________________________________________________________________
Decoration::Decoration(QObject *parent, const QVariantList &args)
    : KDecoration3::Decoration(parent, args)
    , m_animation(new QVariantAnimation(this))
    , m_shadowAnimation(new QVariantAnimation(this))
{
    g_sDecoCount++;
}

//________________________________________________________________
Decoration::~Decoration()
{
    g_sDecoCount--;
    if (g_sDecoCount == 0) {
        // last deco destroyed, clean up shadow
        g_sShadow.reset();
    }
}

//________________________________________________________________
// KWin finds a window's icon by its name in the icon theme it had when it started, and goes on so when the theme is
// changed: after a change from a light scheme to a dark one the title bars kept the dark icons (KWin 6.8.4,
// 2026-12-22). The decoration runs inside KWin: it tells Qt the new theme, and the icons follow by themselves
void Decoration::iconThemeChanged()
{
    auto config = KSharedConfig::openConfig(QStringLiteral("kdeglobals"));
    config->reparseConfiguration();
    const QString theme = config->group(QStringLiteral("Icons")).readEntry("Theme", QString());
    if (!theme.isEmpty() && theme != QIcon::themeName()) {
        QIcon::setThemeName(theme);
    }
    ngReadIconInk(); // (and the ink the icons are drawn with, which is the icon theme's)
    update();
}

//________________________________________________________________
void Decoration::setOpacity(qreal value)
{
    if (m_opacity == value) {
        return;
    }
    m_opacity = value;
    update();
}

//________________________________________________________________
QColor Decoration::ngToneColor() const
{
    return m_ngToneMean;
}

QColor Decoration::ngToneColorUnder(const QRectF &part) const
{
    // the mean of the row under a part of the bar (the caption): the whole row's mean says little where the row has a
    // light stretch in a dark one
    if (m_ngTopTone.width() < 2 || part.width() <= 0) {
        return m_ngToneMean;
    }
    const qreal left = borderLeft(), width = qMax<qreal>(1, size().width() - borderLeft() - borderRight());
    const int from = qBound(0, int((part.left() - left) / width * m_ngTopTone.width()), m_ngTopTone.width() - 1);
    const int to = qBound(from + 1, int(std::ceil((part.right() - left) / width * m_ngTopTone.width())), m_ngTopTone.width());
    const QRgb *row = reinterpret_cast<const QRgb *>(m_ngTopTone.constScanLine(0));
    qint64 red = 0, green = 0, blue = 0;
    for (int x = from; x < to; ++x) {
        red += qRed(row[x]);
        green += qGreen(row[x]);
        blue += qBlue(row[x]);
    }
    const int count = to - from;
    return QColor(red / count, green / count, blue / count);
}

bool Decoration::event(QEvent *event)
{
    if (event->type() == QEvent::DynamicPropertyChange && static_cast<QDynamicPropertyChangeEvent *>(event)->propertyName() == "ngTopTone") {
        const QImage tone = property("ngTopTone").value<QImage>();
        if (tone != m_ngTopTone) {
            // (While the window is resized the effect tells a row at each new size, a little different from the one before:
            // shown at once. With a fade for each, begun anew before the last had ended, the bar was always one row
            // behind and was painted all the time. A fade under way goes on, towards the new row.)
            const bool atOnce = property("ngTopToneAtOnce").toBool() && !tone.isNull() && !m_ngTopTone.isNull();
            const bool fading = ngToneFading();
            if (!atOnce) {
                m_ngFontFrom = fontColor();
                m_ngToneFrom = m_ngTopTone;
            }
            m_ngTopTone = tone;
            m_ngToneMean = tone.isNull() ? QColor() : tone.scaled(1, 1, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).pixelColor(0, 0);
            if (atOnce) {
                if (!fading) {
                    m_ngToneShown = 1.0;
                    m_ngToneFrom = QImage();
                }
                update();
                return KDecoration3::Decoration::event(event);
            }
            if (!m_ngToneAnimation) {
                m_ngToneAnimation = new QVariantAnimation(this);
                m_ngToneAnimation->setStartValue(0.0);
                m_ngToneAnimation->setEndValue(1.0);
                m_ngToneAnimation->setDuration(240);
                m_ngToneAnimation->setEasingCurve(QEasingCurve::InOutQuad);
                connect(m_ngToneAnimation, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
                    m_ngToneShown = value.toReal();
                    update();
                });
                connect(m_ngToneAnimation, &QVariantAnimation::finished, this, [this] {
                    m_ngToneShown = 1.0;
                    m_ngToneFrom = QImage();
                    update();
                });
            }
            m_ngToneAnimation->stop();
            m_ngToneShown = 0.0;
            if (m_ngTitleTone) {
                m_ngToneAnimation->start();
            } else {
                m_ngToneShown = 1.0;
                m_ngToneFrom = QImage();
            }
            update();
        }
    }
    return KDecoration3::Decoration::event(event);
}

//________________________________________________________________
QColor Decoration::titleBarColor() const
{
    if (ngToned() && !hideTitleBar()) {
        return ngToneColor();
    }
    return ngThemeBarColor();
}

QColor Decoration::ngThemeBarColor() const
{
    if (hideTitleBar()) {
        return window()->color(ColorGroup::Inactive, ColorRole::TitleBar);
    } else if (m_animation->state() == QAbstractAnimation::Running && !ngSteady()) {
        return KColorUtils::mix(window()->color(ColorGroup::Inactive, ColorRole::TitleBar),
                                window()->color(ColorGroup::Active, ColorRole::TitleBar),
                                m_opacity);
    } else if (!ngSteady() && m_ngLevel > 0.0 && m_ngLevel < 1.0) {
        // (Breeze NG: on its way from one look to the other, see the constructor's note)
        return KColorUtils::mix(window()->color(ColorGroup::Inactive, ColorRole::TitleBar), window()->color(ColorGroup::Active, ColorRole::TitleBar), m_ngLevel);
    } else {
        return window()->color((ngActive() || ngSteady()) ? ColorGroup::Active : ColorGroup::Inactive, ColorRole::TitleBar);
    }
}

//________________________________________________________________
bool Decoration::ngToneFading() const
{
    return m_ngTitleTone && m_ngToneAnimation && m_ngToneAnimation->state() == QAbstractAnimation::Running;
}

QColor Decoration::fontColor() const
{
    // (while the bar fades from one look to another, the caption and the buttons go with it)
    return ngToneFading() && m_ngFontFrom.isValid() ? KColorUtils::mix(m_ngFontFrom, ngFontTarget(), m_ngToneShown) : ngFontTarget();
}

QColor Decoration::ngFontTarget() const
{
    if (ngToned()) {
        // on the window's own colours: light or dark as they need, quieter on a window that is not the active one
        // (the row under the caption itself; a format the row cannot be read in as 32 bits falls back to the whole mean)
        const QColor back = m_ngTopTone.depth() == 32 ? ngToneColorUnder(captionRect().first) : ngToneColor();
        const bool darkBack = (0.299 * back.redF() + 0.587 * back.greenF() + 0.114 * back.blueF()) < 0.55;
        const QColor ink = darkBack ? QColor(244, 245, 247) : QColor(28, 30, 36);
        const qreal strength = (window()->isActive() || ngSteady()) ? 1.0 : 0.6;
        const qreal shown = m_animation->state() == QAbstractAnimation::Running && !ngSteady() ? 0.6 + 0.4 * m_opacity : strength;
        return KColorUtils::mix(back, ink, shown);
    }
    if (m_animation->state() == QAbstractAnimation::Running && !ngSteady()) {
        return KColorUtils::mix(window()->color(ColorGroup::Inactive, ColorRole::Foreground),
                                window()->color(ColorGroup::Active, ColorRole::Foreground),
                                m_opacity);
    } else if (!ngSteady() && m_ngLevel > 0.0 && m_ngLevel < 1.0) {
        return KColorUtils::mix(window()->color(ColorGroup::Inactive, ColorRole::Foreground), window()->color(ColorGroup::Active, ColorRole::Foreground), m_ngLevel);
    } else {
        return window()->color((ngActive() || ngSteady()) ? ColorGroup::Active : ColorGroup::Inactive, ColorRole::Foreground);
    }
}

//________________________________________________________________
bool Decoration::init()
{
    ngNoticeUpdate();

    // active state change animation
    // It is important start and end value are of the same type, hence 0.0 and not just 0
    m_animation->setStartValue(0.0);
    m_animation->setEndValue(1.0);
    // Linear to have the same easing as Breeze animations
    m_animation->setEasingCurve(QEasingCurve::Linear);
    connect(m_animation, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        setOpacity(value.toReal());
    });

    m_shadowAnimation->setStartValue(0.0);
    m_shadowAnimation->setEndValue(1.0);
    m_shadowAnimation->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_shadowAnimation, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        m_shadowOpacity = value.toReal();
        updateShadow();
    });

    // use DBus connection to update on breeze configuration change
    auto dbus = QDBusConnection::sessionBus();
    dbus.connect(QString(),
                 QStringLiteral("/KIconLoader"),
                 QStringLiteral("org.kde.KIconLoader"),
                 QStringLiteral("iconChanged"),
                 this,
                 SLOT(iconThemeChanged()));
    dbus.connect(QString(),
                 QStringLiteral("/KGlobalSettings"),
                 QStringLiteral("org.kde.KGlobalSettings"),
                 QStringLiteral("notifyChange"),
                 this,
                 SLOT(reconfigure()));
    // breeze-ng: and, when it is the colours that changed, KWin is told (see ngColoursChanged)
    dbus.connect(QString(),
                 QStringLiteral("/KGlobalSettings"),
                 QStringLiteral("org.kde.KGlobalSettings"),
                 QStringLiteral("notifyChange"),
                 this,
                 SLOT(ngColoursChanged(int, int)));

    reconfigure();
    updateTitleBar();
    auto s = settings();
    connect(s.get(), &KDecoration3::DecorationSettings::borderSizeChanged, this, &Decoration::recalculateBorders);

    // a change in font might cause the borders to change
    connect(s.get(), &KDecoration3::DecorationSettings::fontChanged, this, &Decoration::recalculateBorders);
    connect(s.get(), &KDecoration3::DecorationSettings::spacingChanged, this, &Decoration::recalculateBorders);

    // buttons
    connect(s.get(), &KDecoration3::DecorationSettings::spacingChanged, this, &Decoration::updateButtonsGeometryDelayed);
    connect(s.get(), &KDecoration3::DecorationSettings::decorationButtonsLeftChanged, this, &Decoration::updateButtonsGeometryDelayed);
    connect(s.get(), &KDecoration3::DecorationSettings::decorationButtonsRightChanged, this, &Decoration::updateButtonsGeometryDelayed);

    // full reconfiguration
    // Breeze NG: reload SettingsProvider before Decoration::reconfigure so bordersFor() sees the new values immediately
    connect(s.get(), &KDecoration3::DecorationSettings::reconfigured, SettingsProvider::self(), &SettingsProvider::reconfigure, Qt::UniqueConnection);
    connect(s.get(), &KDecoration3::DecorationSettings::reconfigured, this, &Decoration::reconfigure);
    connect(s.get(), &KDecoration3::DecorationSettings::reconfigured, this, &Decoration::updateButtonsGeometryDelayed);

    connect(window(), &KDecoration3::DecoratedWindow::activeChanged, this, &Decoration::recalculateBorders);
    connect(window(), &KDecoration3::DecoratedWindow::adjacentScreenEdgesChanged, this, &Decoration::recalculateBorders);
    connect(window(), &KDecoration3::DecoratedWindow::maximizedHorizontallyChanged, this, &Decoration::recalculateBorders);
    connect(window(), &KDecoration3::DecoratedWindow::maximizedVerticallyChanged, this, &Decoration::recalculateBorders);
    connect(window(), &KDecoration3::DecoratedWindow::shadedChanged, this, &Decoration::recalculateBorders);
    connect(window(), &KDecoration3::DecoratedWindow::captionChanged, this, [this]() {
        // update the caption area
        update(titleBar());
    });

    connect(window(), &KDecoration3::DecoratedWindow::activeChanged, this, &Decoration::updateAnimationState);
    // Breeze NG: the title bar takes the look of an active or a background window a moment after the window became
    // one. KWin draws the title bar, and knows at once; the program draws the body, and has to be told first: its
    // lights dimmed or came up about a tenth of a second after the title bar's, every time, and the two were seen
    // to change apart (2026-12-15). The title bar waits for the body: 40 ms. Measured the same day with the two
    // clocks side by side (KWin's and the program's): a program is told 3 to 18 ms after KWin knows and paints at
    // once, and its picture is on the screen two or three frames after the title bar's would be. A longer wait (90 ms)
    // and a cross-fade (60 ms, then 130) were tried first, on a guess of 100 ms: they made the title bar the late one.
    // (The shadow does not wait: it is not seen against the body. And a title bar can still differ from its body for
    // as long as a window is not the active one for KWin but keeps the keyboard, as under the screenshot tool's
    // overlay: that is not a matter of time.)
    //
    // A window that has just opened and has not had the focus yet is drawn as the active one for its first two and a
    // half seconds, as its body is (Helper::windowActive in the widget style, AuroraBackdrop in the Kirigami plugin:
    // a program does not know that its new window is in the background, and paints it as the one in front). A window
    // that opens without the focus, while the user is at something else, had a dimmed title bar over a body with
    // the full lights for those seconds (2026-12-15).
    if (!m_ngBorn.isValid()) {
        m_ngBorn.start();
        QTimer::singleShot(2500, this, [this] {
            ngFollowActive();
        });
    }
    m_ngWasActive = m_ngWasActive || window()->isActive();
    m_ngActive = window()->isActive() || (!m_ngWasActive && m_ngBorn.elapsed() < 2450);
    m_ngLevel = m_ngActive ? 1.0 : 0.0;
    connect(window(), &KDecoration3::DecoratedWindow::activeChanged, this, [this] {
        // (noted at once: a window that had the focus for less than the wait below was still taken for one that
        // never had it, and kept the active look for its first seconds; a review's finding)
        m_ngWasActive = m_ngWasActive || window()->isActive();
        QTimer::singleShot(40, this, [this] {
            ngFollowActive();
        });
    });
    connect(this, &KDecoration3::Decoration::bordersChanged, this, &Decoration::updateTitleBar);
    connect(this, &KDecoration3::Decoration::bordersChanged, this, &Decoration::updateButtonsGeometry);
    connect(window(), &KDecoration3::DecoratedWindow::adjacentScreenEdgesChanged, this, &Decoration::updateTitleBar);
    connect(window(), &KDecoration3::DecoratedWindow::widthChanged, this, &Decoration::updateTitleBar);
    connect(window(), &KDecoration3::DecoratedWindow::maximizedChanged, this, &Decoration::updateTitleBar);
    // a maximized decoration is opaque, so KWin need not paint what is behind it. Breeze NG Glass: never, its title
    // bar stays translucent; declared opaque, what was behind it last (old buttons, cursors) shows through in trails
    connect(window(), &KDecoration3::DecoratedWindow::maximizedChanged, this, [this](bool maximized) {
        setOpaque(maximized && !m_ngGlass);
    });

    connect(window(), &KDecoration3::DecoratedWindow::widthChanged, this, &Decoration::updateButtonsGeometry);
    connect(window(), &KDecoration3::DecoratedWindow::maximizedChanged, this, &Decoration::updateButtonsGeometry);
    connect(window(), &KDecoration3::DecoratedWindow::adjacentScreenEdgesChanged, this, &Decoration::updateButtonsGeometry);
    connect(window(), &KDecoration3::DecoratedWindow::shadedChanged, this, &Decoration::updateButtonsGeometry);

    connect(window(), &KDecoration3::DecoratedWindow::nextScaleChanged, this, &Decoration::updateScale);
    // breeze-ng: a new accent or scheme repaints the lights of the title bar
    connect(window(), &KDecoration3::DecoratedWindow::paletteChanged, this, [this] {
        ngReadHighlight();
        update();
        updateShadow(); // (the shadow takes the accent)
    });

    createButtons();
    updateShadow();
    return true;
}

//________________________________________________________________
void Decoration::ngFollowActive()
{
    m_ngWasActive = m_ngWasActive || window()->isActive();
    const bool now = window()->isActive() || (!m_ngWasActive && m_ngBorn.elapsed() < 2450);
    if (m_ngActive != now) {
        m_ngActive = now;
        m_ngLevel = now ? 1.0 : 0.0;
        if (m_shadowAnimation->state() != QAbstractAnimation::Running) {
            updateShadow();
        }
        update();
    }
}

void Decoration::updateTitleBar()
{
    // The titlebar rect has margins around it so the window can be resized by dragging a decoration edge.
    auto s = settings();
    const bool maximized = isMaximized();
    // Breeze NG: keep a top resize strip up to 2*smallSpacing that never exceeds the snapped vertical padding,
    // so buttons (placed at >= snapped padding) never overlap the resize strip
    const qreal topResizeMargin = qMin<qreal>(KDecoration3::snapToPixelGrid(titleBarVerticalPadding(), window()->scale()), s->smallSpacing() * 2);
    const qreal width = maximized ? window()->width() : window()->width() - 2 * s->smallSpacing() * Metrics::TitleBar_SideMargin;
    const qreal height = (maximized || isTopEdge()) ? borderTop() : borderTop() - topResizeMargin;
    const qreal x = maximized ? 0 : s->smallSpacing() * Metrics::TitleBar_SideMargin;
    const qreal y = (maximized || isTopEdge()) ? 0 : topResizeMargin;
    setTitleBar(QRectF(x, y, width, height));

    // Breeze NG Glass: ask the compositor to blur what lies behind the translucent frame
    ngApplyBlurRegion();
}

void Decoration::ngApplyBlurRegion()
{
    // breezengrc [Common] DecorationBlur: "frame" (only the title bar and the borders, the default: the window asks
    // for its own part itself), "full" (the whole window's shape), "off" (none: the frame is see-through and sharp). With KWin 6.8's blur the title bar was seen
    // flashing between two pictures at every small repaint of the window; these are there to tell where it comes from.
    if (m_ngGlass && m_ngBlurMode != QLatin1String("off")) {
        QPainterPath path;
        path.addRoundedRect(QRectF(QPointF(0, 0), size()), m_scaledCornerRadius, m_scaledCornerRadius);
        QRegion region(path.toFillPolygon().toPolygon());
        if (m_ngBlurMode == QLatin1String("frame")) {
            // the hole for the window rounds inwards: with a fractional scale the borders are fractional, and a hole
            // rounded outwards left a sliver between the title bar and the window that nobody blurred (the desktop
            // showed sharp through a line under the title bar)
            const int left = qCeil(borderLeft()), top = qCeil(borderTop());
            const int right = qFloor(size().width() - borderRight()), bottom = qFloor(size().height() - borderBottom());
            if (right > left && bottom > top) {
                region -= QRegion(QRect(QPoint(left, top), QPoint(right - 1, bottom - 1)));
            }
        }
        setBlurRegion(region);
    } else {
        setBlurRegion(QRegion());
    }
}


//________________________________________________________________
void Decoration::updateAnimationState()
{
    // (Breeze NG: a new window is drawn as the active one from the start, shadow and outline included: see the
    // constructor's note. When it is then told that it is the active one, for the first time, nothing changes: the
    // shadow's animation, from half its strength up, was a flicker of the shadow and of the line round the window a
    // quarter of a second after the window had come; seen in the film of a pre-screen's hand-over, 2026-12-15.)
    if (window()->isActive() && !m_ngWasActive && m_ngActive) {
        m_shadowAnimation->stop();
        m_shadowOpacity = 1.0;
        updateShadow();
    } else if (m_shadowAnimation->duration() > 0) {
        m_shadowAnimation->setDirection(window()->isActive() ? QAbstractAnimation::Forward : QAbstractAnimation::Backward);
        m_shadowAnimation->setEasingCurve(window()->isActive() ? QEasingCurve::OutCubic : QEasingCurve::InCubic);
        if (m_shadowAnimation->state() != QAbstractAnimation::Running) {
            m_shadowAnimation->start();
        }

    } else {
        updateShadow();
    }

    if (m_animation->duration() > 0) {
        m_animation->setDirection(window()->isActive() ? QAbstractAnimation::Forward : QAbstractAnimation::Backward);
        if (m_animation->state() != QAbstractAnimation::Running) {
            m_animation->start();
        }

    } else {
        update();
    }
}

//________________________________________________________________
qreal Decoration::borderSize(bool bottom, qreal scale) const
{
    const qreal pixelSize = KDecoration3::pixelSize(scale);
    const qreal baseSize = std::max<qreal>(pixelSize, KDecoration3::snapToPixelGrid(settings()->smallSpacing(), scale));
    if (m_internalSettings && (m_internalSettings->mask() & BorderSize)) {
        switch (m_internalSettings->borderSize()) {
        case InternalSettings::BorderNone:
            return 0;
        case InternalSettings::BorderNoSides:
            if (bottom) {
                return KDecoration3::snapToPixelGrid(std::max(4.0, baseSize + Metrics::Frame_FrameRadius), scale);
            } else {
                return 0;
            }
        default:
        case InternalSettings::BorderTiny:
            if (bottom) {
                return KDecoration3::snapToPixelGrid(std::max(4.0, baseSize), scale);
            } else {
                return baseSize;
            }
        case InternalSettings::BorderNormal:
            return baseSize * 2;
        case InternalSettings::BorderLarge:
            return baseSize * 3;
        case InternalSettings::BorderVeryLarge:
            return baseSize * 4;
        case InternalSettings::BorderHuge:
            return baseSize * 5;
        case InternalSettings::BorderVeryHuge:
            return baseSize * 6;
        case InternalSettings::BorderOversized:
            return baseSize * 10;
        }
    } else {
        switch (settings()->borderSize()) {
        case KDecoration3::BorderSize::None:
            return 0;
        case KDecoration3::BorderSize::NoSides:
            if (bottom) {
                return KDecoration3::snapToPixelGrid(std::max(4.0, baseSize + Metrics::Frame_FrameRadius), scale);
            } else {
                return 0;
            }
        default:
        case KDecoration3::BorderSize::Tiny:
            if (bottom) {
                return KDecoration3::snapToPixelGrid(std::max(4.0, baseSize), scale);
            } else {
                return baseSize;
            }
        case KDecoration3::BorderSize::Normal:
            return baseSize * 2;
        case KDecoration3::BorderSize::Large:
            return baseSize * 3;
        case KDecoration3::BorderSize::VeryLarge:
            return baseSize * 4;
        case KDecoration3::BorderSize::Huge:
            return baseSize * 5;
        case KDecoration3::BorderSize::VeryHuge:
            return baseSize * 6;
        case KDecoration3::BorderSize::Oversized:
            return baseSize * 10;
        }
    }
}

//________________________________________________________________
bool Decoration::ngGlass() const
{
    // Breeze NG: the theme name KWin was given decides; breezengrc [Common] Variant is the fallback
    KSharedConfig::Ptr kwinConfig = KSharedConfig::openConfig(QStringLiteral("kwinrc"));
    const QString theme = kwinConfig->group(QStringLiteral("org.kde.kdecoration2")).readEntry("theme", QString());
    if (theme.compare(QLatin1String("Breeze NG Glass"), Qt::CaseInsensitive) == 0 || theme.startsWith(QLatin1String("Breeze NG Aurora"), Qt::CaseInsensitive)) {
        return true;
    }
    if (theme.compare(QLatin1String("Breeze NG Soft"), Qt::CaseInsensitive) == 0) {
        return false;
    }
    return m_internalSettings && (m_internalSettings->variant() == InternalSettings::Glass || m_internalSettings->variant() == InternalSettings::Aurora);
}

// Breeze NG Aurora: a fine grain for the lights. Their gradients are faint (a few levels of alpha over hundreds of
// pixels) and showed bands, as if the screen had 16 bits; a noise of two or three levels breaks the bands up.
static const QPixmap &ngGrainTile(int grain)
{
    // grain 0-100: the noise spans from 2 to 12 levels of alpha either way (a 6 bit panel needs about 4 levels of the
    // picture to hide its steps)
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
                const int value = int(seed % quint32(2 * reach + 1)) - reach; // white above zero, black below, as alpha
                line[x] = value >= 0 ? qPremultiply(qRgba(255, 255, 255, value)) : qPremultiply(qRgba(0, 0, 0, -value));
            }
        }
        tile = QPixmap::fromImage(image);
    }
    return tile;
}

qreal Decoration::ngSheetAlpha(const QColor &sheet) const
{
    if (!m_ngAurora) {
        return 0.70;
    }
    return qBound(10, ngBody(sheet.lightnessF() < 0.5) - ((sheet.lightnessF() < 0.5 && m_ngAuroraLight) ? 22 : 0), 100) / 100.0; // as Helper::windowSheetAlpha
}

bool Decoration::ngAurora() const
{
    KSharedConfig::Ptr kwinConfig = KSharedConfig::openConfig(QStringLiteral("kwinrc"));
    const QString theme = kwinConfig->group(QStringLiteral("org.kde.kdecoration2")).readEntry("theme", QString());
    if (theme.startsWith(QLatin1String("Breeze NG Aurora"), Qt::CaseInsensitive)) {
        return true;
    }
    if (theme.compare(QLatin1String("Breeze NG Glass"), Qt::CaseInsensitive) == 0 || theme.compare(QLatin1String("Breeze NG Soft"), Qt::CaseInsensitive) == 0) {
        return false;
    }
    return m_internalSettings && m_internalSettings->variant() == InternalSettings::Aurora;
}

// The colours changed (KGlobalSettings' notifyChange, type 0: a new scheme or a new accent, from whatever tool).
// KWin rebuilds the palette it hands to the decorations only on a change notification of the colour file itself
// (KConfigWatcher), and that one was seen not to come after a new accent: the lights of every title bar stayed in the
// old hue, blue beside windows lit in orange, until the next login. A key written to kdeglobals and removed again,
// each with a notification and from outside this process, is that notice. Once for all the windows.
// The accent, read from the colour file itself. KWin hands the decorations a palette it rebuilds when that file
// changes, and that palette was seen one change behind: after blue, green and then violet, the title bars were lit
// in green, whatever notice KWin was sent. The file is parsed anew here every time (a plain KConfig of its own: no
// shared copy, none of KConfig's kept global files), on every change of colours and of settings.
// The colour of the icon in the title bar when the icons are NeoLine Accent, whose colour is in their files. KWin goes on
// drawing the pictures it has read: after a change from a light look to a dark one the icon stayed in the deep colour of
// the light theme, hardly seen on the dark bar (2026-12-16).
void Decoration::ngReadIconInk()
{
    const QString theme = KConfig(QStringLiteral("kdeglobals"), KConfig::CascadeConfig).group(QStringLiteral("Icons")).readEntry("Theme", QString());
    QColor ink;
    if (theme.startsWith(QLatin1String("NeoLine-Accent"))) {
        const QString index = QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("icons/") + theme + QStringLiteral("/index.theme"));
        if (!index.isEmpty()) {
            ink = QColor(KConfig(index, KConfig::SimpleConfig).group(QStringLiteral("Icon Theme")).readEntry("X-NG-Accent", QString()));
        }
    }
    if (ink != m_ngIconInk) {
        m_ngIconInk = ink;
        update();
    }
}

void Decoration::ngReadHighlight()
{
    const KConfig globals(QStringLiteral("kdeglobals"), KConfig::SimpleConfig);
    const QColor now = globals.group(QStringLiteral("Colors:Selection")).readEntry("BackgroundNormal", QColor());
    if (now != m_ngHighlight) {
        m_ngHighlight = now;
        update();
        updateShadow();
    }
}

QColor Decoration::ngHighlight() const
{
    // (no colours in the user's file: a scheme never applied with an accent. The palette then)
    return m_ngHighlight.isValid() ? m_ngHighlight : window()->palette().color(QPalette::Active, QPalette::Highlight);
}

void Decoration::ngColoursChanged(int type, int)
{
    if (type == 0 || type == 4) { // (4: the icons)
        QTimer::singleShot(300, this, &Decoration::ngReadIconInk);
        QTimer::singleShot(1500, this, &Decoration::ngReadIconInk);
    }
    if (type != 0) {
        return;
    }
    // (each title bar: a moment after the notice, and once more when whoever changes the colours has surely done)
    QTimer::singleShot(300, this, &Decoration::ngReadHighlight);
    QTimer::singleShot(1500, this, &Decoration::ngReadHighlight);
    static QElapsedTimer last;
    if (last.isValid() && last.elapsed() < 3000) {
        return;
    }
    last.start();
    // (a moment later: whoever changed the colours is still writing them. KWin's own configuration, which holds the
    // colours it builds the palette from, is read again first: with the notice alone the palette came from what had
    // been read before, one colour behind)
    auto notice = [] {
        KSharedConfig::openConfig()->reparseConfiguration();
        QProcess::startDetached(QStringLiteral("sh"),
                                {QStringLiteral("-c"),
                                 QStringLiteral("kwriteconfig6 --notify --file kdeglobals --group General --key BreezeNGColoursApplied 1 && "
                                                "kwriteconfig6 --notify --file kdeglobals --group General --key BreezeNGColoursApplied --delete")});
    };
    QTimer::singleShot(800, qApp, notice);
    QTimer::singleShot(2500, qApp, notice);
    // The applications too. plasma-apply-colorscheme sends this very signal some ten milliseconds BEFORE it writes the
    // colours (measured): every application reads the file on it and gets the colours of before, one accent behind,
    // its windows' lights with them. Sent once more from here, the one process that is always there, when the file
    // is surely written (the guard above keeps it from answering itself)
    QTimer::singleShot(700, qApp, [] {
        QDBusMessage message = QDBusMessage::createSignal(QStringLiteral("/KGlobalSettings"), QStringLiteral("org.kde.KGlobalSettings"), QStringLiteral("notifyChange"));
        message << 0 << 0;
        QDBusConnection::sessionBus().send(message);
    });
}

void Decoration::reconfigure()
{
    ngReadIconInk();
    // (the accent as the colour file has it now; what follows repaints)
    m_ngHighlight = KConfig(QStringLiteral("kdeglobals"), KConfig::SimpleConfig).group(QStringLiteral("Colors:Selection")).readEntry("BackgroundNormal", QColor());
    m_internalSettings = SettingsProvider::self()->internalSettings(this);
    m_ngGlass = ngGlass();
    m_ngAurora = ngAurora();
    // (NG Title Tone can be turned off here; without the effect nothing sets the tone and the bar is the theme's)
    m_ngTitleTone = KConfig(QStringLiteral("breezengrc"), KConfig::SimpleConfig).group(QStringLiteral("Common")).readEntry("TitleTone", true);
    const QString ngTheme = KSharedConfig::openConfig(QStringLiteral("kwinrc"))->group(QStringLiteral("org.kde.kdecoration2")).readEntry("theme", QString());
    m_ngAuroraLight = ngTheme.endsWith(QLatin1String("Aurora Light"), Qt::CaseInsensitive);
    {
        // Aurora: the title bar is the same glass as the window's body, with the same lights (breezengrc, as the style)
        auto config = KSharedConfig::openConfig(QStringLiteral("breezengrc"));
        config->reparseConfiguration();
        const auto common = config->group(QStringLiteral("Common"));
        m_ngAuroraBody = common.readEntry("AuroraBodyOpacity", -1); // (-1: the scheme's preset, see ngBody)
        if (m_ngAurora && !ngTheme.startsWith(QLatin1String("Breeze NG Aurora"), Qt::CaseInsensitive)) {
            // (Aurora by the settings, under a theme's name that says nothing: Aurora Airy is in the settings too, as
            // the style reads it)
            m_ngAuroraLight = common.readEntry("AuroraAiry", false);
        }
        m_ngAuroraLights = qBound(0, common.readEntry("AuroraLights", 100), 180) / 100.0;
        m_ngAccentStrength = qBound(0, common.readEntry("AuroraAccentStrength", 100), 200) / 100.0;
        m_ngSecondStrength = qBound(0, common.readEntry("AuroraSecondStrength", 100), 200) / 100.0;
        m_ngAuroraGrain = qBound(0, common.readEntry("AuroraGrain", 30), 100);
        m_ngAuroraThickness = qBound(0, common.readEntry("AuroraThickness", 0), 100);
        m_ngAuroraDim = common.readEntry("AuroraDimInactive", true);
        const QString secondAccent = common.readEntry("AuroraSecondAccent", QString());
        m_ngAuroraSecond = secondAccent.isEmpty() ? QColor() : QColor(secondAccent);
        m_ngAuroraAccentRight = common.readEntry("AuroraAccentRight", false);
        m_ngAuroraCornerLights = common.readEntry("AuroraCornerLights", true);
        const QString blurMode = common.readEntry("DecorationBlur", QStringLiteral("frame")).toLower();
        if (blurMode != m_ngBlurMode) {
            m_ngBlurMode = blurMode;
            ngApplyBlurRegion();
        }
        // (always: the opacity, the lights, the grain or the second colour may be new, and nothing else of what follows
        // repaints a title bar whose borders and shadow stay the same. A new opacity of the windows showed in their
        // bodies at once and in their title bars only when something else made them repaint)
        update();
    }
    setOpaque(isMaximized() && !m_ngGlass); // (the look may have changed: Glass is never opaque)

    setScaledCornerRadius();

    // animation

    KSharedConfig::Ptr config = KSharedConfig::openConfig();
    const KConfigGroup cg(config, QStringLiteral("KDE"));

    m_animation->setDuration(0);
    // Syncing anis between client and decoration is troublesome, so we're not using
    // any animations right now.
    // m_animation->setDuration( cg.readEntry("AnimationDurationFactor", 1.0f) * 100.0f );

    // But the shadow is fine to animate like this!
    m_shadowAnimation->setDuration(cg.readEntry("AnimationDurationFactor", 1.0f) * 100.0f);

    // borders
    recalculateBorders();

    // Breeze NG: reposition buttons when padding or button size changed via DBus reconfigure
    if (m_leftButtons && m_rightButtons) {
        updateButtonsGeometryDelayed();
    }

    // shadow
    updateShadow();
}

QMarginsF Decoration::bordersFor(qreal scale) const
{
    const qreal left = isLeftEdge() ? 0 : borderSize(false, scale);
    const qreal right = isRightEdge() ? 0 : borderSize(false, scale);
    const qreal bottom = (window()->isShaded() || isBottomEdge()) ? 0 : borderSize(true, scale);

    qreal top = 0;
    if (hideTitleBar()) {
        top = bottom;
    } else {
        QFontMetrics fm(settings()->font());
        top += KDecoration3::snapToPixelGrid(std::max(fm.height(), buttonSize()), scale);

        // Breeze NG: configurable vertical padding above and below the title bar contents
        const qreal vMargin = KDecoration3::snapToPixelGrid(titleBarVerticalPadding(), scale);
        top += 2 * vMargin;
    }
    return QMarginsF(left, top, right, bottom);
}

void Decoration::recalculateBorders()
{
    setBorders(bordersFor(window()->nextScale()));

    // extended sizes
    const qreal extSize = KDecoration3::snapToPixelGrid(settings()->largeSpacing(), window()->nextScale());
    qreal extSides = 0;
    qreal extBottom = 0;
    if (hasNoBorders()) {
        if (!isMaximizedHorizontally()) {
            extSides = extSize;
        }
        if (!isMaximizedVertically()) {
            extBottom = extSize;
        }

    } else if (hasNoSideBorders() && !isMaximizedHorizontally()) {
        extSides = extSize;
    }

    setResizeOnlyBorders(QMarginsF(extSides, 0, extSides, extBottom));

    qreal topLeftRightRadius = 0;
    qreal bottomLeftRadius = 0;
    qreal bottomRightRadius = 0;
    if (m_internalSettings->roundedCorners()) {
        if (hideTitleBar()) {
            topLeftRightRadius = m_scaledCornerRadius;
        }

        if (hasNoBorders()) {
            if (!isBottomEdge()) {
                if (!isLeftEdge()) {
                    bottomLeftRadius = m_scaledCornerRadius;
                }
                if (!isRightEdge()) {
                    bottomRightRadius = m_scaledCornerRadius;
                }
            }
        }
    }
    setBorderRadius(KDecoration3::BorderRadius(topLeftRightRadius, topLeftRightRadius, bottomRightRadius, bottomLeftRadius));

    if (isMaximized() || !outlinesEnabled()) {
        setBorderOutline(KDecoration3::BorderOutline());
    } else {
        const QColor frame = window()->color(ngActive() ? ColorGroup::Active : ColorGroup::Inactive, ColorRole::Frame);
        auto color = KColorUtils::mix(frame, window()->palette().text().color(), KColorScheme::frameContrast());
        if (m_ngGlass && frame.lightnessF() < 0.5) {
            // Breeze NG glass on a dark scheme: a faint hairline of light, as the edge of Aurora's dark cards. The frame's
            // colour, solid, was a near black line around every window, apart from the glass it bounds. (Solid: KWin
            // draws the outline without its alpha, a see-through white came out plain white)
            color = KColorUtils::mix(frame, QColor(255, 255, 255), ngActive() ? 0.16 : 0.10);
        }
        const qreal thickness = std::max(KDecoration3::pixelSize(window()->nextScale()), KDecoration3::snapToPixelGrid(1, window()->nextScale()));

        qreal topLeftRightRadius = 0;
        qreal bottomLeftRadius = 0;
        qreal bottomRightRadius = 0;
        if (!hideTitleBar() || m_internalSettings->roundedCorners()) {
            topLeftRightRadius = m_scaledCornerRadius;
        }
        if (!hasNoBorders() || m_internalSettings->roundedCorners()) {
            bottomLeftRadius = m_scaledCornerRadius;
            bottomRightRadius = m_scaledCornerRadius;
        }

        const auto radius = KDecoration3::BorderRadius(topLeftRightRadius, topLeftRightRadius, bottomRightRadius, bottomLeftRadius);
        setBorderOutline(KDecoration3::BorderOutline(thickness, color, radius));
    }
}

//________________________________________________________________
void Decoration::createButtons()
{
    m_leftButtons = new KDecoration3::DecorationButtonGroup(KDecoration3::DecorationButtonGroup::Position::Left, this, &Button::create);
    m_rightButtons = new KDecoration3::DecorationButtonGroup(KDecoration3::DecorationButtonGroup::Position::Right, this, &Button::create);
    updateButtonsGeometry();
}

//________________________________________________________________
void Decoration::updateButtonsGeometryDelayed()
{
    QTimer::singleShot(0, this, &Decoration::updateButtonsGeometry);
}

//________________________________________________________________
void Decoration::updateButtonsGeometry()
{
    if (!m_leftButtons || !m_rightButtons) {
        return;
    }

    const auto s = settings();

    // Breeze NG: use snapped vertical padding as qreal so buttons and caption share the exact centre at fractional
    // scales, and compute contentHeight from font/buttonSize so buttons don't read uncommitted borderTop()
    const qreal scale = window()->scale();
    const qreal vMargin = KDecoration3::snapToPixelGrid(titleBarVerticalPadding(), scale);
    const qreal contentHeight = KDecoration3::snapToPixelGrid(std::max<qreal>(QFontMetrics(s->font()).height(), buttonSize()), scale);
    const qreal topPad = vMargin + std::max<qreal>(0.0, (contentHeight - buttonSize()) / 2.0);

    // adjust button position
    const auto buttonList = m_leftButtons->buttons() + m_rightButtons->buttons();
    for (KDecoration3::DecorationButton *button : buttonList) {
        auto btn = static_cast<Button *>(button);

        const qreal verticalOffset = (isTopEdge() ? topPad : 0.0);

        const QSizeF preferredSize = btn->preferredSize();
        const qreal bHeight = preferredSize.height() + verticalOffset;
        const qreal bWidth = preferredSize.width();

        btn->setGeometry(QRectF(QPointF(0, 0), QSizeF(bWidth, bHeight)));
        btn->setPadding(QMarginsF(0, verticalOffset, 0, 0));
    }

    // left buttons
    if (!m_leftButtons->buttons().isEmpty()) {
        // spacing
        m_leftButtons->setSpacing(s->smallSpacing() * Metrics::TitleBar_ButtonSpacing);

        // padding
        const qreal vPadding = isTopEdge() ? 0.0 : topPad;
        const int hPadding = s->smallSpacing() * Metrics::TitleBar_SideMargin;
        if (isLeftEdge()) {
            // add offsets on the side buttons, to preserve padding, but satisfy Fitts law
            auto button = static_cast<Button *>(m_leftButtons->buttons().front());

            QRectF geometry = button->geometry();
            geometry.adjust(-hPadding, 0, 0, 0);
            button->setGeometry(geometry);
            button->setLeftPadding(hPadding);

            m_leftButtons->setPos(QPointF(0, vPadding));

        } else {
            m_leftButtons->setPos(QPointF(hPadding + borderLeft(), vPadding));
        }
    }

    // right buttons
    if (!m_rightButtons->buttons().isEmpty()) {
        // spacing
        m_rightButtons->setSpacing(s->smallSpacing() * Metrics::TitleBar_ButtonSpacing);

        // padding
        const qreal vPadding = isTopEdge() ? 0.0 : topPad;
        const int hPadding = s->smallSpacing() * Metrics::TitleBar_SideMargin;
        if (isRightEdge()) {
            auto button = static_cast<Button *>(m_rightButtons->buttons().back());

            QRectF geometry = button->geometry();
            geometry.adjust(0, 0, hPadding, 0);
            button->setGeometry(geometry);
            button->setRightPadding(hPadding);

            m_rightButtons->setPos(QPointF(size().width() - m_rightButtons->geometry().width(), vPadding));

        } else {
            m_rightButtons->setPos(QPointF(size().width() - m_rightButtons->geometry().width() - hPadding - borderRight(), vPadding));
        }
    }

    update();
}

//________________________________________________________________
void Decoration::paint(QPainter *painter, const QRectF &repaintRegion)
{
    // TODO: optimize based on repaintRegion
    auto s = settings();
    QColor ngFrameSheet;
    // paint background
    if (!window()->isShaded()) {
        painter->fillRect(rect(), Qt::transparent);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(Qt::NoPen);
        QColor frameColor = window()->color((ngActive() || ngSteady()) ? ColorGroup::Active : ColorGroup::Inactive, ColorRole::Frame);
        if (m_ngGlass) {
            frameColor.setAlphaF(ngSheetAlpha(frameColor)); // Breeze NG
            painter->setCompositionMode(QPainter::CompositionMode_Source);
            ngFrameSheet = frameColor; // (what the lights of the borders are laid on)
        }
        painter->setBrush(frameColor);

        // clip away the top part
        if (!hideTitleBar()) {
            painter->setClipRect(QRectF(0, borderTop(), size().width(), size().height() - borderTop()), Qt::IntersectClip);
        }

        if (s->isAlphaChannelSupported()) {
            if (hasNoBorders()) {
                painter->drawRoundedRect(rect(), 0, 0);
            } else {
                painter->drawRoundedRect(rect(), m_scaledCornerRadius, m_scaledCornerRadius);
            }
        } else {
            painter->drawRect(rect());
        }

        painter->restore();

        // Aurora: the borders are the window's glass too, with its wash and lights. Filled with the bare sheet they were
        // a grey frame around the window, plainer than the body, the more so towards the bottom where the body is lit
        if (m_ngAurora && hasBorders() && s->isAlphaChannelSupported()) {
            painter->save();
            const QRectF contents(borderLeft(), borderTop(), size().width() - borderLeft() - borderRight(), size().height() - borderTop() - borderBottom());
            QPainterPath frame;
            frame.addRoundedRect(rect(), m_scaledCornerRadius, m_scaledCornerRadius);
            QPainterPath hole;
            hole.addRect(contents.adjusted(0, -borderTop(), 0, 0)); // (the title bar paints its own)
            painter->setClipPath(frame.subtracted(hole));
            if (!hideTitleBar()) {
                painter->setClipRect(QRectF(0, borderTop(), size().width(), size().height() - borderTop()), Qt::IntersectClip);
            }
            // (strip by strip: the lights are computed pixel by pixel, and the borders are a sliver of the window)
            const QRectF whole = rect();
            for (const QRectF &strip : {QRectF(whole.left(), whole.top(), contents.left() - whole.left(), whole.height()),
                                        QRectF(contents.right(), whole.top(), whole.right() - contents.right(), whole.height()),
                                        QRectF(contents.left(), contents.bottom(), contents.width(), whole.bottom() - contents.bottom())}) {
                if (!strip.isEmpty()) {
                    ngPaintAuroraLights(painter, strip, contents, true, ngFrameSheet);
                }
            }
            painter->restore();
        }
    }

    if (!hideTitleBar()) {
        paintTitleBar(painter, repaintRegion);
    }

    if (hasBorders() && !s->isAlphaChannelSupported()) {
        const QColor borderColor = borderOutline().color();
        if (borderColor.alphaF() > 0) {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing, false);
            painter->setBrush(Qt::NoBrush);
            painter->setPen(borderColor);
            painter->drawRect(rect().adjusted(0, 0, -1, -1));
            painter->restore();
        }
    }
}

//________________________________________________________________
void Decoration::ngPaintAuroraLights(QPainter *painter, const QRectF &rect, const QRectF &body, bool bottom, const QColor &under) const
{
    // the accent from the window's palette, which KWin updates when the scheme or the accent changes (KWin's own
    // application palette kept the accent of when it started: the title bar stayed in the old hue)
    const QColor highlight = ngHighlight();
    const qreal hue = highlight.hslHueF() < 0 ? 0.58 : highlight.hslHueF();
    const qreal saturation = (highlight.hslSaturationF() < 0.15 ? highlight.hslSaturationF() : qBound(0.60, highlight.hslSaturationF() * 1.4, 0.95));
    const QColor accent = QColor::fromHslF(hue, saturation, (titleBarColor().lightnessF() < 0.5) ? 0.62 : 0.76); // luminous, as in the widget style
    // (light schemes: 0.76 and 0.78, as Helper::renderAuroraLights since 2026-11-23: at 0.90 the title bar's lights were
    // nearly white, the wallpaper showed through in its own colours and the bar read apart from the tinted body)
    QColor second = QColor::fromHslF(std::fmod(hue + 0.17, 1.0), saturation, (titleBarColor().lightnessF() < 0.5) ? 0.64 : 0.78);
    if (m_ngAuroraSecond.isValid()) { // the user's own second light, as in the widget style
        second = QColor::fromHslF(m_ngAuroraSecond.hslHueF() < 0 ? hue : m_ngAuroraSecond.hslHueF(), (m_ngAuroraSecond.hslSaturationF() < 0.15 ? m_ngAuroraSecond.hslSaturationF() : qBound(0.60, m_ngAuroraSecond.hslSaturationF() * 1.4, 0.95)), (titleBarColor().lightnessF() < 0.5) ? 0.64 : 0.78);
    }
    const qreal strength = (titleBarColor().lightnessF() < 0.5 ? 1.0 : 0.95) * (ngSteady() ? 1.0 : 0.6 + 0.4 * m_ngLevel) * m_ngAuroraLights;
    const qreal radius = qBound(260.0, body.width() * 0.55, 620.0);
    // (computed pixel by pixel and dithered over the sheet that is under, as the widget style's: filled as gradients
    // the lights showed rings of different hues. See ng/auroralights.h)
    QList<QColor> washes;
    if (titleBarColor().lightnessF() >= 0.5) { // (as Helper::renderAuroraLights: the wash of the accent on light schemes)
        washes.append(QColor(255, 255, 255, qMin(120, 2 * ngBody(false)))); // (as the widget style: with the body's opacity)
        QColor wash = accent;
        wash.setAlphaF(qMin(1.0, 0.10 * strength)); // (as the widget style)
        washes.append(wash);
    }
    QList<BreezeNg::AuroraLight> lights;
    const QPointF leftCentre(body.left(), body.top()), rightCentre(body.right(), body.top());
    if (m_ngAuroraCornerLights && strength > 0.0) { // (off in Breeze NG's settings: no lights in the window either)
        lights.append({m_ngAuroraAccentRight ? rightCentre : leftCentre, radius, accent, 0.52 * m_ngAccentStrength * strength}); // (the corners the widget style uses)
        lights.append({m_ngAuroraAccentRight ? leftCentre : rightCentre, radius * 0.8, second, 0.36 * m_ngSecondStrength * strength});
        if (bottom) { // (the bloom at the bottom, as the widget style: only the side and bottom borders reach it)
            lights.append({m_ngAuroraAccentRight ? body.bottomLeft() : body.bottomRight(), radius * 0.9, accent, 0.32 * m_ngAccentStrength * strength});
        }
    }
    BreezeNg::paintAuroraLights(painter, rect, under, washes, lights, m_ngAuroraGrain);
    // the thickness of the glass (Breeze NG's settings): over the title bar and the borders, the whole window's frame;
    // the light of the top ends where the title bar does (the body goes on below it without)
    if (m_ngAuroraThickness > 0) {
        painter->save();
        painter->setClipRect(rect, Qt::IntersectClip);
        BreezeNg::paintAuroraThickness(painter, QRectF(QPointF(0, 0), QSizeF(size())), Qt::TopEdge | Qt::LeftEdge | Qt::RightEdge | Qt::BottomEdge, body.top(),
                                       m_ngAuroraThickness, titleBarColor().lightnessF() < 0.5, 1.0, ngHighlight(), m_ngAuroraSecond, isMaximized() ? 0 : 14);
        painter->restore();
    }
}

//________________________________________________________________
void Decoration::paintTitleBar(QPainter *painter, const QRectF &repaintRegion)
{
    QRectF rect(QPointF(0, 0), QSizeF(size().width(), borderTop()));
    QBrush frontBrush;
    QBrush backBrush(this->titleBarColor());

    if (!rect.intersects(repaintRegion)) {
        return;
    }

    painter->save();
    painter->setPen(Qt::NoPen);

    // Breeze NG: Soft is a flat tone; Glass is a translucent sheet the compositor blurs behind, with a lit top edge
    // NG Title Tone: the bar continues the top of the window instead, opaque, in the colours read there
    // (during a change: the look it comes from underneath, in full, and the row it goes to, or leaves, fading over it)
    const bool fading = ngToneFading() && !window()->isShaded();
    QImage baseTone = m_ngTitleTone ? m_ngTopTone : QImage(), topTone;
    qreal topOpacity = 0;
    if (fading && !m_ngTopTone.isNull()) {
        baseTone = m_ngToneFrom; // (null: the theme's bar)
        topTone = m_ngTopTone;
        topOpacity = m_ngToneShown;
    } else if (fading) {
        baseTone = QImage();
        topTone = m_ngToneFrom;
        topOpacity = 1.0 - m_ngToneShown;
    }
    const bool toned = baseTone.width() >= 2 && !window()->isShaded();
    const bool glass = m_ngGlass && !toned;
    // (under a row that fades in or out lies the theme's own bar, in the theme's colour: not the tone's mean, which
    // would change the whole bar at once before the fade)
    QColor sheet = toned ? titleBarColor() : ngThemeBarColor();
    if (glass) {
        sheet.setAlphaF(ngSheetAlpha(sheet));
        painter->setCompositionMode(QPainter::CompositionMode_Source);
    }
    backBrush = sheet;
    frontBrush = sheet;
    if (toned) {
        // the row of the content's colours drawn down the bar, over the window's width (stretched to it while the
        // window is being resized and the row is still the old width's)
        const qreal left = borderLeft(), width = qMax<qreal>(1, size().width() - borderLeft() - borderRight());
        QBrush across(baseTone);
        across.setTransform(QTransform::fromTranslate(left, 0).scale(width / baseTone.width(), 1));
        painter->setRenderHint(QPainter::SmoothPixmapTransform);
        if (m_ngGlass) {
            painter->setCompositionMode(QPainter::CompositionMode_Source); // (over what a glass bar left there)
        }
        backBrush = across;
        frontBrush = across;
    }
    painter->setBrush(sheet);

    if (isMaximized() || !settings()->isAlphaChannelSupported()) {
        painter->setBrush(backBrush);
        painter->drawRect(rect);

        painter->setBrush(frontBrush);
        painter->drawRect(rect);
    } else if (window()->isShaded()) {
        painter->setBrush(backBrush);
        painter->drawRoundedRect(rect, m_scaledCornerRadius, m_scaledCornerRadius);

        painter->setBrush(frontBrush);
        painter->drawRoundedRect(rect, m_scaledCornerRadius, m_scaledCornerRadius);

    } else {
        painter->setClipRect(rect, Qt::IntersectClip);

        auto drawThe = [this, painter](const QRectF &r) {
            painter->drawRoundedRect(r, m_scaledCornerRadius, m_scaledCornerRadius);
            // remove the rounding on the bottom
            painter->drawRect(QRectF(r.bottomLeft() - QPointF(0, m_scaledCornerRadius), r.bottomRight()));
        };

        painter->setBrush(backBrush);
        drawThe(rect);

        painter->setBrush(frontBrush);
        drawThe(rect);
    }

    painter->restore();

    if (m_ngAurora && !window()->isShaded() && !toned) {
        // Aurora: the lights behind the window start here. The same centres as in the widget style (the top corners
        // of the window's contents, that is the bottom corners of the title bar) and the same radii and colours, so
        // the lights run from the title bar into the window without a seam.
        painter->save();
        QPainterPath clip;
        if (isMaximized() || !settings()->isAlphaChannelSupported()) {
            clip.addRect(rect);
        } else {
            clip.addRoundedRect(rect, m_scaledCornerRadius, m_scaledCornerRadius);
            clip.addRect(QRectF(rect.left(), rect.bottom() - m_scaledCornerRadius, rect.width(), m_scaledCornerRadius));
            clip.setFillRule(Qt::WindingFill);
        }
        painter->setClipPath(clip.simplified());
        // the window's contents start at the bottom of the title bar
        ngPaintAuroraLights(painter, rect, QRectF(borderLeft(), rect.bottom() + 1, size().width() - borderLeft() - borderRight(), size().height() - rect.bottom() - 1 - borderBottom()), true, glass ? sheet : QColor());
        painter->restore();
    }

    // the lit top edge of Glass; not in Aurora, glass without rims (the line, stopping short of the round corners, read
    // as a stray light line across the top of every window)
    if (glass && !m_ngAurora) {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(QPen(QColor(255, 255, 255, ngActive() ? 46 : 26), 1));
        painter->drawLine(QPointF(rect.left() + m_scaledCornerRadius, rect.top() + 1.0), QPointF(rect.right() - m_scaledCornerRadius, rect.top() + 1.0));
        painter->restore();
    }

    if (topTone.width() >= 2 && topOpacity > 0.0) {
        painter->save();
        QPainterPath clip;
        if (isMaximized() || !settings()->isAlphaChannelSupported()) {
            clip.addRect(rect);
        } else {
            clip.addRoundedRect(rect, m_scaledCornerRadius, m_scaledCornerRadius);
            clip.addRect(QRectF(rect.left(), rect.bottom() - m_scaledCornerRadius, rect.width(), m_scaledCornerRadius));
            clip.setFillRule(Qt::WindingFill);
        }
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setRenderHint(QPainter::SmoothPixmapTransform);
        painter->setClipPath(clip.simplified());
        painter->setOpacity(topOpacity);
        const qreal left = borderLeft(), width = qMax<qreal>(1, size().width() - borderLeft() - borderRight());
        QBrush across(topTone);
        across.setTransform(QTransform::fromTranslate(left, 0).scale(width / topTone.width(), 1));
        painter->fillRect(rect, across);
        painter->restore();
    }

    // draw caption
    painter->setFont(settings()->font());
    painter->setPen(fontColor());
    const auto [captionRectangle, alignment] = captionRect();
    const QString caption = painter->fontMetrics().elidedText(window()->caption(), Qt::ElideMiddle, captionRectangle.width());
    painter->drawText(captionRectangle, alignment | Qt::TextSingleLine, caption);

    // draw all buttons
    m_leftButtons->paint(painter, repaintRegion);
    m_rightButtons->paint(painter, repaintRegion);
}

//________________________________________________________________
int Decoration::buttonSize() const
{
    const int baseSize = settings()->gridUnit();
    switch (m_internalSettings->buttonSize()) {
    case InternalSettings::ButtonTiny:
        return baseSize;
    case InternalSettings::ButtonSmall:
        return baseSize * 1.5;
    default:
    case InternalSettings::ButtonDefault:
        return baseSize * 2;
    case InternalSettings::ButtonLarge:
        return baseSize * 2.5;
    case InternalSettings::ButtonVeryLarge:
        return baseSize * 3.5;
    }
}

//________________________________________________________________
qreal Decoration::titleBarVerticalPadding() const
{
    // Breeze NG: configurable vertical padding per side, scaled with smallSpacing() (which is 2 on Wayland,
    // so the value is logical pixels there and scales proportionally if smallSpacing() differs, e.g. on X11)
    const int px = m_internalSettings ? qBound(2, m_internalSettings->titleBarPadding(), 16) : 9;
    return px * (settings()->smallSpacing() / 2.0);
}

//________________________________________________________________
qreal Decoration::captionHeight() const
{
    if (hideTitleBar()) {
        return borderTop();
    }
    const qreal vMargin = KDecoration3::snapToPixelGrid(titleBarVerticalPadding(), window()->scale());
    return borderTop() - 2 * vMargin;
}

//________________________________________________________________
QPair<QRectF, Qt::Alignment> Decoration::captionRect() const
{
    if (hideTitleBar()) {
        return qMakePair(QRectF(), Qt::AlignCenter);
    } else {
        const qreal leftOffset =
            KDecoration3::snapToPixelGrid(m_leftButtons->buttons().isEmpty() ? Metrics::TitleBar_SideMargin * settings()->smallSpacing()
                                                                             : m_leftButtons->geometry().x() + m_leftButtons->geometry().width()
                                                  + Metrics::TitleBar_SideMargin * settings()->smallSpacing(),
                                          window()->scale());

        const qreal rightOffset = KDecoration3::snapToPixelGrid(m_rightButtons->buttons().isEmpty() ? Metrics::TitleBar_SideMargin * settings()->smallSpacing()
                                                                                                    : size().width() - m_rightButtons->geometry().x()
                                                                        + Metrics::TitleBar_SideMargin * settings()->smallSpacing(),
                                                                window()->scale());

        const qreal yOffset = KDecoration3::snapToPixelGrid(titleBarVerticalPadding(), window()->scale());
        const QRectF maxRect(leftOffset, yOffset, size().width() - leftOffset - rightOffset, captionHeight());

        switch (m_internalSettings->titleAlignment()) {
        case InternalSettings::AlignLeft:
            return qMakePair(maxRect, Qt::AlignVCenter | Qt::AlignLeft);

        case InternalSettings::AlignRight:
            return qMakePair(maxRect, Qt::AlignVCenter | Qt::AlignRight);

        case InternalSettings::AlignCenter:
            return qMakePair(maxRect, Qt::AlignCenter);

        default:
        case InternalSettings::AlignCenterFullWidth: {
            // full caption rect
            const QRectF fullRect = QRect(0, yOffset, size().width(), captionHeight());
            QRectF boundingRect(settings()->fontMetrics().boundingRect(window()->caption()));

            // text bounding rect
            boundingRect.setTop(yOffset);
            boundingRect.setHeight(captionHeight());
            boundingRect.moveLeft((size().width() - boundingRect.width()) / 2);

            if (boundingRect.left() < leftOffset) {
                return qMakePair(maxRect, Qt::AlignVCenter | Qt::AlignLeft);
            } else if (boundingRect.right() > size().width() - rightOffset) {
                return qMakePair(maxRect, Qt::AlignVCenter | Qt::AlignRight);
            } else {
                return qMakePair(fullRect, Qt::AlignCenter);
            }
        }
        }
    }
}

//________________________________________________________________
void Decoration::updateShadow()
{
    auto s = settings();

    // Animated case, no cached shadow object
    if ((m_shadowAnimation->state() == QAbstractAnimation::Running) && (m_shadowOpacity != 0.0) && (m_shadowOpacity != 1.0)) {
        setShadow(createShadowObject(0.5 + m_shadowOpacity * 0.5));
        return;
    }

    if (g_shadowSizeEnum != m_internalSettings->shadowSize() || g_shadowStrength != m_internalSettings->shadowStrength()
        || g_shadowColor != ngShadowColor() || g_shadowTucked != ngShadowTucked()) {
        g_sShadow.reset();
        g_sShadowInactive.reset();
        g_shadowSizeEnum = m_internalSettings->shadowSize();
        g_shadowStrength = m_internalSettings->shadowStrength();
        g_shadowColor = ngShadowColor();
        g_shadowTucked = ngShadowTucked();
    }

    // (the shadow of the active window for whatever is drawn as active: a new window not told yet, NG Launch's
    // pre-screen, which never has the focus: its outline was the paler one, and darkened when the window took its place)
    auto &shadow = (m_ngActive || window()->isActive() || property("ngShowActive").toBool()) ? g_sShadow : g_sShadowInactive;
    if (!shadow) {
        g_sShadow = createShadowObject(1.0);
        g_sShadowInactive = createShadowObject(0.5);
    }
    setShadow(shadow);
}

//________________________________________________________________
bool Decoration::ngShadowTucked() const
{
    // Breeze NG glass: the shadow is pushed two pixels under the window only at a fractional scale. Under a
    // see-through window those pixels showed through the glass, a grey frame around every window
    const qreal scale = window()->nextScale();
    return !m_ngGlass || std::abs(scale - std::round(scale)) > 0.01;
}

//________________________________________________________________
QColor Decoration::ngShadowColor() const
{
    // the shadow of the accent, deep: a coloured window casts a coloured shade (black, the default, reads as a hole in
    // the desktop under the glass). A colour the user chose in the decoration's settings is kept, and a grey accent
    // gives black as before
    const QColor chosen = m_internalSettings->shadowColor();
    if (chosen != QColor(Qt::black)) {
        return chosen;
    }
    const QColor highlight = ngHighlight();
    if (highlight.hslSaturationF() < 0.15) {
        return chosen;
    }
    // (more of the accent, and lighter: at 0.16 it read as a black shadow with a hint of colour)
    // (2026-12-18: deep, 0.11 from 0.32: at 0.32, and lightened again below, it nearly vanished on glass over a
    // coloured desktop and the windows looked flat. Nearly black, with the accent's hue: the same as the widget style
    // gives a window that draws its own frame, ShadowHelper::ngShadowColor)
    return QColor::fromHslF(highlight.hslHueF(), qMin(0.85, highlight.hslSaturationF() * 1.15), 0.11);
}

//________________________________________________________________
std::shared_ptr<KDecoration3::DecorationShadow> Decoration::createShadowObject(const float strengthScale)
{
    CompositeShadowParams params = lookupShadowParams(m_internalSettings->shadowSize());
    if (params.isNone()) {
        // If shadows are disabled, return nothing
        return nullptr;
    }

    auto withOpacity = [](const QColor &color, qreal opacity) -> QColor {
        QColor c(color);
        c.setAlphaF(opacity);
        return c;
    };

    const QSize boxSize =
        BoxShadowRenderer::calculateMinimumBoxSize(params.shadow1.radius).expandedTo(BoxShadowRenderer::calculateMinimumBoxSize(params.shadow2.radius));

    BoxShadowRenderer shadowRenderer;
    shadowRenderer.setBorderRadius(m_scaledCornerRadius + 0.5);
    shadowRenderer.setBoxSize(boxSize);

    const QColor shadowColor = ngShadowColor();
    // (the accent's shadow is a glow of colour more than a shade: lighter than the black one)
    const bool tinted = m_internalSettings->shadowColor() == QColor(Qt::black) && shadowColor != QColor(Qt::black);
    Q_UNUSED(tinted)
    const qreal strength = m_internalSettings->shadowStrength() / 255.0 * strengthScale;
    // (over 100 %: denser, up to a full shade; laid twice it came out dark and hard at the foot)
    shadowRenderer.addShadow(params.shadow1.offset, params.shadow1.radius, withOpacity(shadowColor, qMin(1.0, params.shadow1.opacity * strength)));
    shadowRenderer.addShadow(params.shadow2.offset, params.shadow2.radius, withOpacity(shadowColor, qMin(1.0, params.shadow2.opacity * strength)));
    // a thin shade all round the edge: the window stands off the desktop instead of floating in a haze
    shadowRenderer.addShadow(QPoint(0, 0), 3, withOpacity(QColor(0, 0, 0), qMin(0.30, 0.14 * strength)));

    QImage shadowTexture = shadowRenderer.render();

    QPainter painter(&shadowTexture);
    painter.setRenderHint(QPainter::Antialiasing);

    const QRectF outerRect = shadowTexture.rect();

    QRectF boxRect(QPoint(0, 0), boxSize);
    boxRect.moveCenter(outerRect.center());

    // Mask out inner rect.
    const QMarginsF padding = QMarginsF(boxRect.left() - outerRect.left() - Metrics::Shadow_Overlap - params.offset.x(),
                                        boxRect.top() - outerRect.top() - Metrics::Shadow_Overlap - params.offset.y(),
                                        outerRect.right() - boxRect.right() - Metrics::Shadow_Overlap + params.offset.x(),
                                        outerRect.bottom() - boxRect.bottom() - Metrics::Shadow_Overlap + params.offset.y());
    QRectF innerRect = outerRect - padding;
    // Push the shadow slightly under the window, which helps avoiding glitches with fractional scaling
    // TODO fix this more properly
    // (Breeze NG glass: not at a whole scale. Under a see-through window those two pixels of shadow showed through the
    // glass, a grey frame around every window, the stronger towards the bottom where the shadow falls)
    if (ngShadowTucked()) {
        innerRect.adjust(2, 2, -2, -2);
    }

    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::black);
    painter.setCompositionMode(QPainter::CompositionMode_DestinationOut);
    painter.drawRoundedRect(innerRect, m_scaledCornerRadius + 0.5, m_scaledCornerRadius + 0.5);

    painter.end();

    auto ret = std::make_shared<KDecoration3::DecorationShadow>();
    ret->setPadding(padding);
    ret->setInnerShadowRect(QRectF(outerRect.center(), QSizeF(1, 1)));
    ret->setShadow(shadowTexture);
    return ret;
}

void Decoration::setScaledCornerRadius()
{
    // On X11, the smallSpacing value is used for scaling.
    // On Wayland, this value has constant factor of 2.
    // Removing it will break radius scaling on X11.
    m_scaledCornerRadius = KDecoration3::snapToPixelGrid(Metrics::Frame_FrameRadius * settings()->smallSpacing(), window()->nextScale());
}

void Decoration::updateScale()
{
    setScaledCornerRadius();
    recalculateBorders();
    updateShadow(); // (the shadow's mask depends on the scale: ngShadowTucked)
}
} // namespace

#include "breezedecoration.moc"
