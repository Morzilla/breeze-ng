/*
 * SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
 * SPDX-FileCopyrightText: 2018, 2020 Vlad Zahorodnii <vlad.zahorodnii@kde.org>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "breezeshadowhelper.h"

#include "breezeboxshadowrenderer.h"
#include "breezehelper.h"
#include "breezemetrics.h"
#include "breezepropertynames.h"
#include "breezestyleconfigdata.h"

#include <KWindowSystem>

#include <QApplication>
#include <QDockWidget>
#include <QEvent>
#include <QMenu>
#include <QPainter>
#include <QtMath>
#include <QPixmap>
#include <QPlatformSurfaceEvent>
#include <QTextStream>
#include <QToolBar>

namespace
{
using Breeze::CompositeShadowParams;
using Breeze::ShadowParams;

const CompositeShadowParams s_shadowParams[] = {
    // None
    CompositeShadowParams(),
    // Small
    CompositeShadowParams(QPoint(0, 3), ShadowParams(QPoint(0, 0), 12, 0.26), ShadowParams(QPoint(0, -2), 6, 0.16)),
    // Medium
    CompositeShadowParams(QPoint(0, 4), ShadowParams(QPoint(0, 0), 16, 0.24), ShadowParams(QPoint(0, -2), 8, 0.14)),
    // Large
    CompositeShadowParams(QPoint(0, 5), ShadowParams(QPoint(0, 0), 20, 0.22), ShadowParams(QPoint(0, -3), 10, 0.12)),
    // Very Large
    CompositeShadowParams(QPoint(0, 6), ShadowParams(QPoint(0, 0), 24, 0.2), ShadowParams(QPoint(0, -3), 12, 0.1))};

// Breeze NG: the shadow of a window that draws its own frame (Dolphin NG), the same as the decoration gives every other
// window (kdecoration/breezedecoration.cpp, s_shadowParams): with the menus' one above it was a short dark band at
// its foot (2026-12-18)
const CompositeShadowParams s_ngWindowShadowParams[] = {
    CompositeShadowParams(),
    CompositeShadowParams(QPoint(0, 1), ShadowParams(QPoint(0, 0), 28, 0.68), ShadowParams(QPoint(0, 0), 10, 0.26)),
    CompositeShadowParams(QPoint(0, 1), ShadowParams(QPoint(0, 0), 48, 0.60), ShadowParams(QPoint(0, 0), 18, 0.19)),
    CompositeShadowParams(QPoint(0, 1), ShadowParams(QPoint(0, 0), 68, 0.55), ShadowParams(QPoint(0, 0), 24, 0.15)),
    CompositeShadowParams(QPoint(0, 2), ShadowParams(QPoint(0, 0), 86, 0.50), ShadowParams(QPoint(0, 0), 30, 0.13))};
}

namespace Breeze
{
//_____________________________________________________
CompositeShadowParams ShadowHelper::lookupShadowParams(int shadowSizeEnum)
{
    switch (shadowSizeEnum) {
    case StyleConfigData::ShadowNone:
        return s_shadowParams[0];
    case StyleConfigData::ShadowSmall:
        return s_shadowParams[1];
    case StyleConfigData::ShadowMedium:
        return s_shadowParams[2];
    case StyleConfigData::ShadowLarge:
        return s_shadowParams[3];
    case StyleConfigData::ShadowVeryLarge:
        return s_shadowParams[4];
    default:
        // Fallback to the Large size.
        return s_shadowParams[3];
    }
}

//_____________________________________________________
ShadowHelper::ShadowHelper(const std::shared_ptr<Helper> &helper)
    : QObject()
    , _helper(helper)
{
    Q_ASSERT(helper);
}

//_______________________________________________________
ShadowHelper::~ShadowHelper()
{
    qDeleteAll(_shadows);
}

//______________________________________________
void ShadowHelper::reset()
{
    _tiles.clear();
    _shadowTiles = TileSet();
    _ngRadiusTiles.clear();
    _ngRadiusTileSets.clear();
    _ngCornerShades.clear();
}

//_______________________________________________________
bool ShadowHelper::registerWidget(QWidget *widget, bool force)
{
    // make sure widget is not already registered
    if (_widgets.contains(widget)) {
        return false;
    }

    // check if widget qualifies
    if (!(force || acceptWidget(widget))) {
        return false;
    }

    // try to create shadow directly
    installShadows(widget);
    _widgets.insert(widget);

    // install event filter
    widget->removeEventFilter(this);
    widget->installEventFilter(this);

    // connect destroy signal
    connect(widget, &QObject::destroyed, this, &ShadowHelper::widgetDeleted);

    return true;
}

//_______________________________________________________
void ShadowHelper::unregisterWidget(QWidget *widget)
{
    if (_widgets.remove(widget)) {
        // uninstall the event filter
        widget->removeEventFilter(this);

        // disconnect all signals
        disconnect(widget, nullptr, this, nullptr);

        // uninstall the shadow
        uninstallShadows(widget);
    }
}

//_______________________________________________________
void ShadowHelper::loadConfig()
{
    // reset
    reset();

    // update property for registered widgets
    for (QWidget *widget : _widgets) {
        installShadows(widget);
    }
}

//_______________________________________________________
bool ShadowHelper::eventFilter(QObject *object, QEvent *event)
{
    // Breeze NG: a window that rounds its own corners changed its radius (Dolphin NG: square when maximized)
    if (event->type() == QEvent::DynamicPropertyChange
        && static_cast<QDynamicPropertyChangeEvent *>(event)->propertyName() == QByteArrayLiteral("_breeze_ng_radius")) {
        installShadows(static_cast<QWidget *>(object));
        return false;
    }
    if (Helper::isX11()) {
        // check event type
        if (event->type() != QEvent::WinIdChange) {
            return false;
        }

        // cast widget
        QWidget *widget(static_cast<QWidget *>(object));

        // install shadows and update winId
        installShadows(widget);

    } else {
        if (event->type() != QEvent::PlatformSurface) {
            return false;
        }

        QWidget *widget(static_cast<QWidget *>(object));
        QPlatformSurfaceEvent *surfaceEvent(static_cast<QPlatformSurfaceEvent *>(event));

        switch (surfaceEvent->surfaceEventType()) {
        case QPlatformSurfaceEvent::SurfaceCreated:
            installShadows(widget);
            break;
        case QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed:
            // Don't care.
            break;
        }
    }

    return false;
}

//_______________________________________________________
TileSet ShadowHelper::shadowTiles(QWidget *widget)
{
    CompositeShadowParams params = lookupShadowParams(StyleConfigData::shadowSize());
    if (ngOwnRadius(widget) > 0 && !params.isNone()) {
        params = s_ngWindowShadowParams[qBound(0, int(StyleConfigData::shadowSize()), 4)];
    }

    if (params.isNone()) {
        return TileSet();
    }
    // Breeze NG: a window that rounds its own corners (Dolphin NG with its tabs in the title bar: 14 px) gets a shadow
    // cut to its radius. With the shared tiles, cut to the menus' radius, the corner of the hole was tighter than the
    // window's: between the two a crescent with no shadow at all, a light rim round each corner over the desktop
    // (2026-12-04)
    const int ownRadius = ngOwnRadius(widget);
    if (ownRadius > 0) {
        if (const auto known = _ngRadiusTileSets.constFind(ownRadius); known != _ngRadiusTileSets.constEnd()) {
            return *known;
        }
    } else if (_shadowTiles.isValid()) {
        return _shadowTiles;
    }

    const qreal dpr = devicePixelRatio(widget);
    params *= dpr;

    auto withOpacity = [](const QColor &color, qreal opacity) -> QColor {
        QColor c(color);
        c.setAlphaF(opacity);
        return c;
    };

    // Breeze NG: a window's shadow (one that draws its own frame) in the accent's deep tone, as the decoration gives the
    // others (Decoration::ngShadowColor); menus and tooltips keep the chosen colour
    QColor color = StyleConfigData::shadowColor();
    if (ownRadius > 0 && color == QColor(Qt::black)) {
        const QColor highlight = QApplication::palette().color(QPalette::Active, QPalette::Highlight);
        if (highlight.hslSaturationF() >= 0.15) {
            color = QColor::fromHslF(highlight.hslHueF(), qMin(0.85, highlight.hslSaturationF() * 1.15), 0.11);
        }
    }
    const qreal strength = static_cast<qreal>(StyleConfigData::shadowStrength()) / 255.0;

    const QSize boxSize =
        BoxShadowRenderer::calculateMinimumBoxSize(params.shadow1.radius).expandedTo(BoxShadowRenderer::calculateMinimumBoxSize(params.shadow2.radius));

    const qreal frameRadius = ownRadius > 0 ? ownRadius * dpr : _helper->frameRadius();

    BoxShadowRenderer shadowRenderer;
    shadowRenderer.setBorderRadius(frameRadius);
    shadowRenderer.setBoxSize(boxSize);

    // (over 100 %: denser, up to a full shade)
    shadowRenderer.addShadow(params.shadow1.offset, params.shadow1.radius, withOpacity(color, qMin(1.0, params.shadow1.opacity * strength)));
    shadowRenderer.addShadow(params.shadow2.offset, params.shadow2.radius, withOpacity(color, qMin(1.0, params.shadow2.opacity * strength)));
    // a thin shade all round the edge, as the decoration's (Breeze NG)
    shadowRenderer.addShadow(QPoint(0, 0), qRound(3 * dpr), withOpacity(QColor(0, 0, 0), qMin(0.30, 0.14 * strength)));

    QImage shadowTexture = shadowRenderer.render();

    const QRect outerRect(QPoint(0, 0), shadowTexture.size());

    QRect boxRect(QPoint(0, 0), boxSize);
    boxRect.moveCenter(outerRect.center());

    // (a window that rounds its own corners: how dark the shadow is at each pixel out from its side, the left one at its
    // middle, for the corners it cuts away; see _ngCornerShades)
    if (ownRadius > 0) {
        QVariantList shade{QVariant::fromValue(color)};
        const int edge = boxRect.left() - Metrics::Shadow_Overlap - params.offset.x();
        const int row = outerRect.center().y();
        const int count = qCeil(ownRadius * 0.45) + 2;
        for (int k = 0; k < count; ++k) {
            const int x = edge - 1 - qFloor((k + 0.5) * dpr);
            shade.append(x >= 0 ? qAlpha(shadowTexture.pixel(x, row)) / 255.0 : 0.0);
        }
        _ngCornerShades.insert(ownRadius, shade);
    }

    // Mask out inner rect.
    QPainter painter(&shadowTexture);
    painter.setRenderHint(QPainter::Antialiasing);

    const QMargins margins = QMargins(boxRect.left() - outerRect.left() - Metrics::Shadow_Overlap - params.offset.x(),
                                      boxRect.top() - outerRect.top() - Metrics::Shadow_Overlap - params.offset.y(),
                                      outerRect.right() - boxRect.right() - Metrics::Shadow_Overlap + params.offset.x(),
                                      outerRect.bottom() - boxRect.bottom() - Metrics::Shadow_Overlap + params.offset.y());

    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::black);
    painter.setCompositionMode(QPainter::CompositionMode_DestinationOut);
    painter.drawRoundedRect(outerRect - margins, frameRadius, frameRadius);

    // We're done.
    painter.end();

    const QPoint innerRectTopLeft = outerRect.center();
    TileSet made(QPixmap::fromImage(std::move(shadowTexture)), innerRectTopLeft.x(), innerRectTopLeft.y(), 1, 1);
    if (ownRadius > 0) {
        _ngRadiusTileSets.insert(ownRadius, made);
        return made;
    }
    _shadowTiles = made;

    return _shadowTiles;
}

//_______________________________________________________
void ShadowHelper::widgetDeleted(QObject *object)
{
    QWidget *widget(static_cast<QWidget *>(object));
    _widgets.remove(widget);
}

//_______________________________________________________
void ShadowHelper::windowDeleted(QObject *object)
{
    QWindow *window(static_cast<QWindow *>(object));
    _shadows.remove(window);
}

//_______________________________________________________
bool ShadowHelper::isMenu(QWidget *widget) const
{
    return qobject_cast<QMenu *>(widget);
}

//_______________________________________________________
bool ShadowHelper::isToolTip(QWidget *widget) const
{
    return widget->inherits("QTipLabel") || (widget->windowFlags() & Qt::WindowType_Mask) == Qt::ToolTip;
}

//_______________________________________________________
bool ShadowHelper::isDockWidget(QWidget *widget) const
{
    return qobject_cast<QDockWidget *>(widget);
}

//_______________________________________________________
bool ShadowHelper::isToolBar(QWidget *widget) const
{
    return qobject_cast<QToolBar *>(widget);
}

//_______________________________________________________
bool ShadowHelper::acceptWidget(QWidget *widget) const
{
    // flags
    if (widget->property(PropertyNames::netWMSkipShadow).toBool()) {
        return false;
    }
    if (widget->property(PropertyNames::netWMForceShadow).toBool()) {
        return true;
    }

    // menus
    if (isMenu(widget)) {
        return true;
    }

    // combobox dropdown lists
    if (widget->inherits("QComboBoxPrivateContainer")) {
        return true;
    }

    // tooltips
    if (isToolTip(widget) && !widget->inherits("Plasma::ToolTip")) {
        return true;
    }

    // detached widgets
    if (isDockWidget(widget) || isToolBar(widget)) {
        return true;
    }

    // reject
    return false;
}

//______________________________________________
const QVector<KWindowShadowTile::Ptr> &ShadowHelper::createShadowTiles()
{
    // make sure size is valid
    if (_tiles.isEmpty()) {
        _tiles = {createTile(_shadowTiles.pixmap(1)),
                  createTile(_shadowTiles.pixmap(2)),
                  createTile(_shadowTiles.pixmap(5)),
                  createTile(_shadowTiles.pixmap(8)),
                  createTile(_shadowTiles.pixmap(7)),
                  createTile(_shadowTiles.pixmap(6)),
                  createTile(_shadowTiles.pixmap(3)),
                  createTile(_shadowTiles.pixmap(0))};
    }

    // return relevant list of shadow tiles
    return _tiles;
}

//______________________________________________
int ShadowHelper::ngOwnRadius(const QWidget *widget)
{
    return widget && widget->isWindow() ? qMax(0, widget->property("_breeze_ng_radius").toInt()) : 0;
}

//______________________________________________
const QVector<KWindowShadowTile::Ptr> &ShadowHelper::createShadowTiles(QWidget *widget)
{
    const int ownRadius = ngOwnRadius(widget);
    if (ownRadius <= 0) {
        return createShadowTiles();
    }
    QVector<KWindowShadowTile::Ptr> &tiles = _ngRadiusTiles[ownRadius];
    if (tiles.isEmpty()) {
        const TileSet set = shadowTiles(widget);
        if (set.isValid()) {
            tiles = {createTile(set.pixmap(1)),
                     createTile(set.pixmap(2)),
                     createTile(set.pixmap(5)),
                     createTile(set.pixmap(8)),
                     createTile(set.pixmap(7)),
                     createTile(set.pixmap(6)),
                     createTile(set.pixmap(3)),
                     createTile(set.pixmap(0))};
        }
    }
    return tiles;
}

//______________________________________________
KWindowShadowTile::Ptr ShadowHelper::createTile(const QPixmap &source)
{
    KWindowShadowTile::Ptr tile = KWindowShadowTile::Ptr::create();
    tile->setImage(source.toImage());
    return tile;
}

//_______________________________________________________
// Breeze NG: the edges of a menu joined to the button it opens from (no shadow over that button)
static Qt::Edges ngSeamlessEdges(QWidget *widget)
{
    Qt::Edges seamless = widget->property("_breeze_menu_seamless_edges").value<Qt::Edges>();
    const QRect joinSpan = widget->property("_breeze_ng_join_span").toRect();
    if (joinSpan.isValid()) {
        seamless |= joinSpan.y() <= 0 ? Qt::TopEdge : Qt::BottomEdge;
    }
    return seamless;
}

// Breeze NG: a side of the shadow that fades in from the joined edge (the corner tile KWin lays along the first pixels
// of that side). It ends on what KWin draws right after it: `next` is that tile and `row` the row of it that comes
// first (the side's own tile on a tall menu; on a short one the far corner's tile, which starts lighter): so the fade
// meets it without a step. From nothing at the button to that row's strength `length` pixels away
static KWindowShadowTile::Ptr ngFadedSideTile(const KWindowShadowTile::Ptr &next, int row, int length, bool fromTop)
{
    const QImage source = next ? next->image() : QImage();
    if (source.isNull() || length <= 0) {
        return next;
    }
    const QImage line = source.copy(0, qBound(0, row, source.height() - 1), source.width(), 1);
    QImage out(source.width(), length, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter painter(&out);
    for (int y = 0; y < length; ++y) {
        painter.drawImage(0, y, line);
    }
    painter.setCompositionMode(QPainter::CompositionMode_DestinationIn);
    QLinearGradient ramp(0, 0, 0, length);
    // (eased: barely there by the button, most of the way at half the length)
    ramp.setColorAt(fromTop ? 0.0 : 1.0, QColor(0, 0, 0, 0));
    ramp.setColorAt(0.5, QColor(0, 0, 0, 150));
    ramp.setColorAt(fromTop ? 1.0 : 0.0, QColor(0, 0, 0, 255));
    painter.fillRect(out.rect(), ramp);
    painter.end();
    KWindowShadowTile::Ptr tile = KWindowShadowTile::Ptr::create();
    tile->setImage(out);
    return tile;
}

//_______________________________________________________
void ShadowHelper::installShadows(QWidget *widget)
{
    if (!widget) {
        return;
    }

    // only toplevel widgets can cast drop-shadows
    if (!widget->isWindow()) {
        return;
    }

    // widget must have valid native window
    if (!widget->testAttribute(Qt::WA_WState_Created)) {
        return;
    }

    // create shadow tiles if needed
    if (!shadowTiles(widget).isValid()) {
        // (no shadow: no shade in the corners either. Kept, the window went on painting the last one there; review)
        ngClearCornerShade(widget);
        return;
    }

    // create platform shadow tiles if needed
    const QVector<KWindowShadowTile::Ptr> &tiles = createShadowTiles(widget);
    if (tiles.count() != numTiles) {
        return;
    }

    // (the shade the window paints in the corners it cuts away: see _ngCornerShades)
    if (const int ownRadius = ngOwnRadius(widget); ownRadius > 0) {
        const QVariantList shade = _ngCornerShades.value(ownRadius);
        if (widget->property("_breeze_ng_corner_shade").toList() != shade) {
            widget->setProperty("_breeze_ng_corner_shade", shade);
            widget->update();
        }
    }

    // get the underlying window for the widget
    QWindow *window = widget->windowHandle();

    // find a shadow associated with the widget
    KWindowShadow *&shadow = _shadows[window];

    if (!shadow) {
        // if there is no shadow yet, create one
        shadow = new KWindowShadow(window);

        // connect destroy signal
        connect(window, &QWindow::destroyed, this, &ShadowHelper::windowDeleted);
    }

    if (shadow->isCreated()) {
        shadow->destroy();
    }

    // Breeze NG: on the side joined to its button a menu has no shadow margin, and KWin laid the corner tiles along
    // the first pixels of the left and right sides: the side shadow started there at full strength, cut flat. Its
    // corners become the sides fading in from the button
    QVector<KWindowShadowTile::Ptr> own = tiles;
    const Qt::Edges seamless = ngSeamlessEdges(widget);
    const qreal dpr = devicePixelRatio(widget);
    // (as long as the corner tile it replaces: KWin packs the tiles into one texture and expects the corners to agree;
    // a shorter one made it sample the wrong part of the shadow, a light stretch after the fade)
    const int fade = tiles[1] ? tiles[1]->image().height() : qRound(56 * dpr);
    const QMargins padding = shadowMargins(widget);
    const int height = qRound(widget->height() * dpr);
    // what KWin lays right after the fade along a side: the side's tile, or (a short menu) the far corner's, from the row
    // that falls there
    auto nextAfter = [&](const KWindowShadowTile::Ptr &side, const KWindowShadowTile::Ptr &farCorner, int farPadding, bool fromTop, int *row) {
        const int cornerHeight = farCorner ? farCorner->image().height() : 0;
        const int sideRoom = height + farPadding - cornerHeight - fade; // the side tile's length below the fade
        if (sideRoom > 0 || !farCorner) {
            *row = 0;
            return side;
        }
        // (the far corner begins at height + farPadding - cornerHeight from the joined edge: the fade ends `fade` in)
        const int intoCorner = fade - (height + farPadding - cornerHeight);
        *row = fromTop ? intoCorner : cornerHeight - 1 - intoCorner;
        return farCorner;
    };
    int row = 0;
    if (seamless & Qt::TopEdge) {
        KWindowShadowTile::Ptr next = nextAfter(tiles[2], tiles[3], padding.bottom(), true, &row);
        own[1] = ngFadedSideTile(next, row, fade, true); // top right: the right side, fading in downwards
        next = nextAfter(tiles[6], tiles[5], padding.bottom(), true, &row);
        own[7] = ngFadedSideTile(next, row, fade, true); // top left: the left side
    }
    if (seamless & Qt::BottomEdge) {
        KWindowShadowTile::Ptr next = nextAfter(tiles[2], tiles[1], padding.top(), false, &row);
        own[3] = ngFadedSideTile(next, row, fade, false); // bottom right: the right side, fading in upwards
        next = nextAfter(tiles[6], tiles[7], padding.top(), false, &row);
        own[5] = ngFadedSideTile(next, row, fade, false); // bottom left
    }

    shadow->setTopTile(own[0]);
    shadow->setTopRightTile(own[1]);
    shadow->setRightTile(own[2]);
    shadow->setBottomRightTile(own[3]);
    shadow->setBottomTile(own[4]);
    shadow->setBottomLeftTile(own[5]);
    shadow->setLeftTile(own[6]);
    shadow->setTopLeftTile(own[7]);
    shadow->setPadding(shadowMargins(widget));
    shadow->setWindow(window);
    shadow->create();
}

//_______________________________________________________
QMargins ShadowHelper::shadowMargins(QWidget *widget) const
{
    CompositeShadowParams params = lookupShadowParams(StyleConfigData::shadowSize());
    if (ngOwnRadius(widget) > 0 && !params.isNone()) {
        params = s_ngWindowShadowParams[qBound(0, int(StyleConfigData::shadowSize()), 4)]; // (as shadowTiles)
    }
    if (params.isNone()) {
        return QMargins();
    }
    qreal dpr = devicePixelRatio(widget);
    params *= dpr;

    const QSize boxSize =
        BoxShadowRenderer::calculateMinimumBoxSize(params.shadow1.radius).expandedTo(BoxShadowRenderer::calculateMinimumBoxSize(params.shadow2.radius));

    const QSizeF shadowSize = BoxShadowRenderer::calculateMinimumShadowTextureSize(boxSize, params.shadow1.radius, params.shadow1.offset)
                                  .expandedTo(BoxShadowRenderer::calculateMinimumShadowTextureSize(boxSize, params.shadow2.radius, params.shadow2.offset));

    const QRectF shadowRect(QPoint(0, 0), shadowSize);

    QRectF boxRect(QPoint(0, 0), boxSize);
    boxRect.moveCenter(shadowRect.center());

    QMarginsF margins(boxRect.left() - shadowRect.left() - Metrics::Shadow_Overlap - params.offset.x(),
                      boxRect.top() - shadowRect.top() - Metrics::Shadow_Overlap - params.offset.y(),
                      shadowRect.right() - boxRect.right() - Metrics::Shadow_Overlap + params.offset.x(),
                      shadowRect.bottom() - boxRect.bottom() - Metrics::Shadow_Overlap + params.offset.y());

    // Breeze NG: a menu joined to the button it opens from casts no shadow over that button
    {
        const Qt::Edges seamless = ngSeamlessEdges(widget);
        if (seamless & Qt::TopEdge) {
            margins.setTop(0);
        }
        if (seamless & Qt::BottomEdge) {
            margins.setBottom(0);
        }
        if (seamless & Qt::LeftEdge) {
            margins.setLeft(0);
        }
        if (seamless & Qt::RightEdge) {
            margins.setRight(0);
        }
    }

    if (widget->inherits("QBalloonTip")) {
        // Balloon tip needs special margins to deal with the arrow.
        int top = widget->contentsMargins().top();
        int bottom = widget->contentsMargins().bottom();

        // Need to decrement default size further due to extra hard coded round corner.
        margins -= 1;

        // Arrow can be either to the top or the bottom. Adjust margins accordingly.
        const int diff = qAbs(top - bottom);
        if (top > bottom) {
            margins.setTop(margins.top() - diff);
        } else {
            margins.setBottom(margins.bottom() - diff);
        }
    }

    return margins.toMargins();
}

//_______________________________________________________
void ShadowHelper::uninstallShadows(QWidget *widget)
{
    ngClearCornerShade(widget);
    delete _shadows.take(widget->windowHandle());
}

//_______________________________________________________
void ShadowHelper::ngClearCornerShade(QWidget *widget)
{
    // Breeze NG: the shade a window paints in the corners it cuts away (see _ngCornerShades), taken back
    if (widget && widget->property("_breeze_ng_corner_shade").isValid()) {
        widget->setProperty("_breeze_ng_corner_shade", QVariant());
        widget->update();
    }
}

//_______________________________________________________
qreal ShadowHelper::devicePixelRatio(QWidget *widget)
{
    // On Wayland, the compositor will upscale the shadow tiles if necessary.
    return Helper::isWayland() ? 1 : widget->devicePixelRatioF();
}

}
