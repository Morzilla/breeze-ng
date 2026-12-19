/*
 * SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
 * SPDX-FileCopyrightText: 2020 Vlad Zahorodnii <vlad.zahorodnii@kde.org>
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "breezehelper.h"
#include "breezetileset.h"

#include <KWindowShadow>

#include <QHash>
#include <QMap>
#include <QMargins>
#include <QObject>
#include <QPointer>
#include <QSet>

namespace Breeze
{

struct ShadowParams {
    ShadowParams() = default;

    ShadowParams(const QPoint &offset, int radius, qreal opacity)
        : offset(offset)
        , radius(radius)
        , opacity(opacity)
    {
    }

    QPoint offset;
    int radius = 0;
    qreal opacity = 0;

    void operator*=(qreal factor)
    {
        offset *= factor;
        radius = qRound(radius * factor);
    }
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

    void operator*=(qreal factor)
    {
        offset *= factor;
        shadow1 *= factor;
        shadow2 *= factor;
    }
};

//* handle shadow pixmaps passed to window manager via X property
class ShadowHelper : public QObject
{
    Q_OBJECT

public:
    //* constructor
    explicit ShadowHelper(const std::shared_ptr<Helper> &helper);

    //* destructor
    ~ShadowHelper() override;

    //* shadow params from size enum
    static CompositeShadowParams lookupShadowParams(int shadowSizeEnum);

    //* reset
    void reset();

    //* load config
    void loadConfig();

    //* register widget
    bool registerWidget(QWidget *, bool force = false);

    //* Breeze NG: re-applies the shadow of a window whose margins changed (a popup joined to its button)
    void updateShadows(QWidget *widget)
    {
        installShadows(widget);
    }

    //* unregister widget
    void unregisterWidget(QWidget *);

    //* event filter
    bool eventFilter(QObject *, QEvent *) override;

    //* shadow tiles
    /** is public because it is also needed for mdi windows */
    TileSet shadowTiles(QWidget *);

    //* return device pixel ratio for the window containing the widget
    static qreal devicePixelRatio(QWidget *);

protected Q_SLOTS:

    //* unregister widget
    void widgetDeleted(QObject *);

    //* unregister window
    void windowDeleted(QObject *);

protected:
    //* true if widget is a menu
    bool isMenu(QWidget *) const;

    //* true if widget is a tooltip
    bool isToolTip(QWidget *) const;

    //* dock widget
    bool isDockWidget(QWidget *) const;

    //* toolbar
    bool isToolBar(QWidget *) const;

    //* accept widget
    bool acceptWidget(QWidget *) const;

    // create shared shadow tiles from tileset
    const QVector<KWindowShadowTile::Ptr> &createShadowTiles();
    //* Breeze NG: the tiles for this widget: the shared ones, or those of a window that rounds its own corners with a
    //* radius of its own (property "_breeze_ng_radius")
    const QVector<KWindowShadowTile::Ptr> &createShadowTiles(QWidget *);
    //* the radius of the corners a window without a frame gives itself ("_breeze_ng_radius"), 0 for none
    static int ngOwnRadius(const QWidget *);

    // create shadow tile from pixmap
    KWindowShadowTile::Ptr createTile(const QPixmap &);

    //* installs shadow on given widget in a platform independent way
    void installShadows(QWidget *);

    //* uninstalls shadow on given widget in a platform independent way
    void uninstallShadows(QWidget *);

    //* Breeze NG: the corner shade published for a window that rounds its own corners, taken back
    void ngClearCornerShade(QWidget *widget);

    //* gets the shadow margins for the given widget
    QMargins shadowMargins(QWidget *) const;

private:
    //* helper
    std::shared_ptr<Helper> _helper;

    //* registered widgets
    QSet<QWidget *> _widgets;

    //* managed shadows
    QMap<QWindow *, KWindowShadow *> _shadows;

    //* tileset
    TileSet _shadowTiles;

    //* number of tiles
    enum { numTiles = 8 };

    //* shared shadow tiles
    QVector<KWindowShadowTile::Ptr> _tiles;

    //* Breeze NG: tile sets and tiles of windows with their own radius, by radius
    QHash<int, TileSet> _ngRadiusTileSets;
    // Breeze NG: how dark the shadow is next to a window that rounds its own corners, per radius: [colour, alpha at 0.5 px
    // from the edge, at 1.5 px, ...]. KWin lays a shadow only round the window's rectangle, never under it: in the corners
    // the window cuts away there was neither window nor shadow, a light crescent of desktop. The cut paints this instead
    // (Helper::cutCorners, and Dolphin NG's own), as the window's property "_breeze_ng_corner_shade"
    QHash<int, QVariantList> _ngCornerShades;
    QHash<int, QVector<KWindowShadowTile::Ptr>> _ngRadiusTiles;
};

}
