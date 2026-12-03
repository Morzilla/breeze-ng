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
#include <QDBusConnection>
#include <QCoreApplication>
#include <QProcess>
#include <QElapsedTimer>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <cmath>
#include <QtMath>
#include <QPainterPath>
#include <QTextStream>
#include <QTimer>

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
    CompositeShadowParams(QPoint(0, 4), ShadowParams(QPoint(0, 0), 16, 1), ShadowParams(QPoint(0, -2), 8, 0.4)),
    // Medium
    CompositeShadowParams(QPoint(0, 8), ShadowParams(QPoint(0, 0), 32, 0.9), ShadowParams(QPoint(0, -4), 16, 0.3)),
    // Large
    CompositeShadowParams(QPoint(0, 12), ShadowParams(QPoint(0, 0), 48, 0.8), ShadowParams(QPoint(0, -6), 24, 0.2)),
    // Very large
    CompositeShadowParams(QPoint(0, 16), ShadowParams(QPoint(0, 0), 64, 0.7), ShadowParams(QPoint(0, -8), 32, 0.1)),
};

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
void Decoration::setOpacity(qreal value)
{
    if (m_opacity == value) {
        return;
    }
    m_opacity = value;
    update();
}

//________________________________________________________________
QColor Decoration::titleBarColor() const
{
    if (hideTitleBar()) {
        return window()->color(ColorGroup::Inactive, ColorRole::TitleBar);
    } else if (m_animation->state() == QAbstractAnimation::Running && !ngSteady()) {
        return KColorUtils::mix(window()->color(ColorGroup::Inactive, ColorRole::TitleBar),
                                window()->color(ColorGroup::Active, ColorRole::TitleBar),
                                m_opacity);
    } else {
        return window()->color((window()->isActive() || ngSteady()) ? ColorGroup::Active : ColorGroup::Inactive, ColorRole::TitleBar);
    }
}

//________________________________________________________________
QColor Decoration::fontColor() const
{
    if (m_animation->state() == QAbstractAnimation::Running && !ngSteady()) {
        return KColorUtils::mix(window()->color(ColorGroup::Inactive, ColorRole::Foreground),
                                window()->color(ColorGroup::Active, ColorRole::Foreground),
                                m_opacity);
    } else {
        return window()->color((window()->isActive() || ngSteady()) ? ColorGroup::Active : ColorGroup::Inactive, ColorRole::Foreground);
    }
}

//________________________________________________________________
bool Decoration::init()
{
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
    connect(s.get(), &KDecoration3::DecorationSettings::reconfigured, this, &Decoration::reconfigure);
    connect(s.get(), &KDecoration3::DecorationSettings::reconfigured, SettingsProvider::self(), &SettingsProvider::reconfigure, Qt::UniqueConnection);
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
    connect(this, &KDecoration3::Decoration::bordersChanged, this, &Decoration::updateTitleBar);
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
void Decoration::updateTitleBar()
{
    // The titlebar rect has margins around it so the window can be resized by dragging a decoration edge.
    auto s = settings();
    const bool maximized = isMaximized();
    const qreal width = maximized ? window()->width() : window()->width() - 2 * s->smallSpacing() * Metrics::TitleBar_SideMargin;
    const qreal height = (maximized || isTopEdge()) ? borderTop() : borderTop() - s->smallSpacing() * Metrics::TitleBar_TopMargin;
    const qreal x = maximized ? 0 : s->smallSpacing() * Metrics::TitleBar_SideMargin;
    const qreal y = (maximized || isTopEdge()) ? 0 : s->smallSpacing() * Metrics::TitleBar_TopMargin;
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
    if (m_shadowAnimation->duration() > 0) {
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
    // (the accent as the colour file has it now; what follows repaints)
    m_ngHighlight = KConfig(QStringLiteral("kdeglobals"), KConfig::SimpleConfig).group(QStringLiteral("Colors:Selection")).readEntry("BackgroundNormal", QColor());
    m_internalSettings = SettingsProvider::self()->internalSettings(this);
    m_ngGlass = ngGlass();
    m_ngAurora = ngAurora();
    m_ngAuroraLight = KSharedConfig::openConfig(QStringLiteral("kwinrc"))->group(QStringLiteral("org.kde.kdecoration2")).readEntry("theme", QString()).endsWith(QLatin1String("Aurora Light"), Qt::CaseInsensitive);
    {
        // Aurora: the title bar is the same glass as the window's body, with the same lights (breezengrc, as the style)
        auto config = KSharedConfig::openConfig(QStringLiteral("breezengrc"));
        config->reparseConfiguration();
        const auto common = config->group(QStringLiteral("Common"));
        m_ngAuroraBody = common.readEntry("AuroraBodyOpacity", -1); // (-1: the scheme's preset, see ngBody)
        m_ngAuroraLights = qBound(0, common.readEntry("AuroraLights", 100), 180) / 100.0;
        m_ngAccentStrength = qBound(0, common.readEntry("AuroraAccentStrength", 100), 200) / 100.0;
        m_ngSecondStrength = qBound(0, common.readEntry("AuroraSecondStrength", 100), 200) / 100.0;
        m_ngAuroraGrain = qBound(0, common.readEntry("AuroraGrain", 30), 100);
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

        // padding below
        const int baseSize = settings()->smallSpacing();
        top += KDecoration3::snapToPixelGrid(baseSize * Metrics::TitleBar_BottomMargin, scale);

        // padding above
        top += KDecoration3::snapToPixelGrid(baseSize * Metrics::TitleBar_TopMargin, scale);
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
        const QColor frame = window()->color(window()->isActive() ? ColorGroup::Active : ColorGroup::Inactive, ColorRole::Frame);
        auto color = KColorUtils::mix(frame, window()->palette().text().color(), KColorScheme::frameContrast());
        if (m_ngGlass && frame.lightnessF() < 0.5) {
            // Breeze NG glass on a dark scheme: a faint hairline of light, as the edge of Aurora's dark cards. The frame's
            // colour, solid, was a near black line around every window, apart from the glass it bounds. (Solid: KWin
            // draws the outline without its alpha, a see-through white came out plain white)
            color = KColorUtils::mix(frame, QColor(255, 255, 255), window()->isActive() ? 0.16 : 0.10);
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
    const auto s = settings();

    // adjust button position
    const auto buttonList = m_leftButtons->buttons() + m_rightButtons->buttons();
    for (KDecoration3::DecorationButton *button : buttonList) {
        auto btn = static_cast<Button *>(button);

        const int verticalOffset = (isTopEdge() ? s->smallSpacing() * Metrics::TitleBar_TopMargin : 0);

        const QSizeF preferredSize = btn->preferredSize();
        const int bHeight = preferredSize.height() + verticalOffset;
        const int bWidth = preferredSize.width();

        btn->setGeometry(QRectF(QPoint(0, 0), QSizeF(bWidth, bHeight)));
        btn->setPadding(QMargins(0, verticalOffset, 0, 0));
    }

    // left buttons
    if (!m_leftButtons->buttons().isEmpty()) {
        // spacing
        m_leftButtons->setSpacing(s->smallSpacing() * Metrics::TitleBar_ButtonSpacing);

        // padding
        const int vPadding = isTopEdge() ? 0 : s->smallSpacing() * Metrics::TitleBar_TopMargin;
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
        const int vPadding = isTopEdge() ? 0 : s->smallSpacing() * Metrics::TitleBar_TopMargin;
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
        QColor frameColor = window()->color((window()->isActive() || ngSteady()) ? ColorGroup::Active : ColorGroup::Inactive, ColorRole::Frame);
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
    const qreal strength = (titleBarColor().lightnessF() < 0.5 ? 1.0 : 0.95) * ((window()->isActive() || ngSteady()) ? 1.0 : 0.6) * m_ngAuroraLights;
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
    const bool glass = m_ngGlass;
    QColor sheet = titleBarColor();
    if (glass) {
        sheet.setAlphaF(ngSheetAlpha(sheet));
        painter->setCompositionMode(QPainter::CompositionMode_Source);
    }
    backBrush = sheet;
    frontBrush = sheet;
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

    if (m_ngAurora && !window()->isShaded()) {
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
        painter->setPen(QPen(QColor(255, 255, 255, window()->isActive() ? 46 : 26), 1));
        painter->drawLine(QPointF(rect.left() + m_scaledCornerRadius, rect.top() + 1.0), QPointF(rect.right() - m_scaledCornerRadius, rect.top() + 1.0));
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
qreal Decoration::captionHeight() const
{
    return hideTitleBar() ? borderTop() : borderTop() - settings()->smallSpacing() * (Metrics::TitleBar_BottomMargin + Metrics::TitleBar_TopMargin);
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

        const qreal yOffset = KDecoration3::snapToPixelGrid(settings()->smallSpacing() * Metrics::TitleBar_TopMargin, window()->scale());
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

    auto &shadow = (window()->isActive()) ? g_sShadow : g_sShadowInactive;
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
    return QColor::fromHslF(highlight.hslHueF(), qMin(0.85, highlight.hslSaturationF() * 1.15), 0.32);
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
    const qreal strength = m_internalSettings->shadowStrength() / 255.0 * strengthScale * (tinted ? 0.70 : 1.0);
    shadowRenderer.addShadow(params.shadow1.offset, params.shadow1.radius, withOpacity(shadowColor, params.shadow1.opacity * strength));
    shadowRenderer.addShadow(params.shadow2.offset, params.shadow2.radius, withOpacity(shadowColor, params.shadow2.opacity * strength));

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
