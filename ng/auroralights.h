// SPDX-License-Identifier: LGPL-2.0-or-later
// Breeze NG Aurora: the lights in a window's corners, one way to paint them, shared by the widget style, the window
// decoration and the Kirigami plugin.
//
// The lights are faint: a few levels of alpha over hundreds of pixels. Filled as gradients over the window's sheet
// they showed rings, and rings of different hues (2026-12-03, seen in the user's screenshots with the contrast
// stretched): every step of the light's alpha is one level, and what is left of the sheet under it, (1 - alpha) x
// sheet, rounded to 8 bits, steps once every 14 to 18 levels of alpha, at different places for red, green and blue,
// since the sheet has a different amount of each. The grain laid over hid some of it and took nothing away (noise
// over a step leaves the step). Dithering the lights alone is not enough either, measured: the rounding happens
// after them, when they are laid on the sheet.
// So here every pixel is computed as a real number, the sheet, the washes, the lights and the grain one over the
// other, and brought to 8 bits with a dither; and when the caller says which flat colour is already painted under
// (the sheet), what is drawn is exactly what, laid over it by the painter, gives that dithered result.
#pragma once

#include <QCache>
#include <QColor>
#include <QImage>
#include <QLinearGradient>
#include <QPen>
#include <QList>
#include <QMutex>
#include <QMutexLocker>
#include <QPaintDevice>
#include <QPainter>
#include <QRadialGradient>
#include <QRgba64>
#include <algorithm>
#include <cmath>
#include <vector>

namespace BreezeNg
{
// a light: full strength (alpha) at its centre, 46 % of it at 45 % of the radius, nothing at the radius
struct AuroraLight {
    QPointF centre;
    qreal radius = 0;
    QColor colour;
    qreal alpha = 0;
};

// The grain's values, -reach..reach, on a tile of 128 x 128: white above zero, black below, as levels of alpha (the
// sequence of the tile the style lays over its menus, ngGrainTile: a menu and a window have the same grain)
inline const qint8 *auroraGrainValues(int grain)
{
    static std::vector<qint8> values;
    static int valuesGrain = -1;
    if (valuesGrain != grain) {
        valuesGrain = grain;
        values.resize(128 * 128);
        const int reach = 2 + grain / 10;
        quint32 seed = 0x9e3779b9u;
        for (qint8 &value : values) {
            seed ^= seed << 13;
            seed ^= seed >> 17;
            seed ^= seed << 5;
            value = qint8(int(seed % quint32(2 * reach + 1)) - reach);
        }
    }
    return values.data();
}

// The quick way to paint one light, for the paints that cannot wait for the fine picture below: a window being
// resized has another size at every step. A light is a quarter of a disc in a corner of rect: kept as a small picture
// of its own, which depends on its radius and colour and not on the window's size, and copied into its corner. Filled
// as a gradient over the whole window at every step, the lights took most of the time of a resize (2026-12-10). It
// has the rings the fine way is there to avoid: for the moments of a resize only.
// alpha is the light's strength at its centre, as AuroraLight's. Pictures of images, and a lock: a Qt Quick item is
// painted on the thread that renders.
inline void paintAuroraLightQuick(QPainter *painter, const QRectF &rect, const QPointF &centre, qreal radius, QColor colour, qreal alpha)
{
    if (radius <= 0 || alpha <= 0) {
        return;
    }
    const qreal scale = (painter->device() ? painter->device()->devicePixelRatioF() : 1.0) * qMax(0.01, std::abs(painter->worldTransform().m11()));
    // (1536 at most, 9 MiB: a larger light is the same picture enlarged, and a gradient this soft does not show it.
    // Without the limit the three lights of one window outgrew the cache below on a very dense screen and threw each
    // other out at every paint, a review's finding)
    const int side = qBound(1, int(std::ceil(radius * scale)), 1536);
    const bool left = centre.x() <= rect.center().x(), top = centre.y() <= rect.center().y();
    const qreal full = qMin(1.0, alpha), half = qMin(1.0, alpha * 0.46);
    const QString key = QStringLiteral("%1 %2 %3 %4 %5 %6").arg(side).arg(colour.rgb(), 0, 16).arg(full).arg(half).arg(left ? 1 : 0).arg(top ? 1 : 0);
    static QMutex lock;
    static QCache<QString, QImage> quarters(64 * 1024); // (in KiB: the lights of two windows at the largest size, active and not)
    QImage quarter;
    {
        QMutexLocker locker(&lock);
        if (const QImage *kept = quarters.object(key)) {
            quarter = *kept; // (shares the pixels)
        }
    }
    if (quarter.isNull()) {
        quarter = QImage(side, side, QImage::Format_ARGB32_Premultiplied);
        quarter.fill(Qt::transparent);
        QRadialGradient gradient(QPointF(left ? 0 : side, top ? 0 : side), side);
        colour.setAlphaF(full);
        gradient.setColorAt(0.0, colour);
        colour.setAlphaF(half);
        gradient.setColorAt(0.45, colour);
        colour.setAlphaF(0.0);
        gradient.setColorAt(1.0, colour);
        QPainter own(&quarter);
        own.fillRect(quarter.rect(), gradient);
        own.end();
        QMutexLocker locker(&lock);
        quarters.insert(key, new QImage(quarter), qMax(1, side * side * 4 / 1024)); // (too large to keep: drawn all the same)
    }
    painter->drawImage(QRectF(left ? centre.x() : centre.x() - radius, top ? centre.y() : centre.y() - radius, radius, radius), quarter, QRectF(quarter.rect()));
}

// The grain as a tile to lay over a rectangle, for the quick way (the fine way computes it with the rest)
inline QImage auroraGrainImage(int grain)
{
    static QMutex lock;
    static QImage tile;
    static int tileGrain = -1;
    QMutexLocker locker(&lock);
    if (tile.isNull() || tileGrain != grain) {
        tileGrain = grain;
        const int reach = 2 + grain / 10;
        tile = QImage(128, 128, QImage::Format_ARGB32_Premultiplied);
        quint32 seed = 0x9e3779b9u; // (the sequence of auroraGrainValues)
        for (int y = 0; y < tile.height(); ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(tile.scanLine(y));
            for (int x = 0; x < tile.width(); ++x) {
                seed ^= seed << 13;
                seed ^= seed >> 17;
                seed ^= seed << 5;
                const int value = int(seed % quint32(2 * reach + 1)) - reach;
                line[x] = value >= 0 ? qPremultiply(qRgba(255, 255, 255, value)) : qPremultiply(qRgba(0, 0, 0, -value));
            }
        }
    }
    return tile;
}

// Breeze NG Aurora, the thickness of the glass (AuroraThickness, 0-100; 0: none): the edge of the glass catches the
// light. Mock-up "E, bordo di luce sfumato" (2026-12-18, chosen after the glow inside the edges read as a cushion,
// "bombato", beside the glossy Plasma panel): the outline itself is a line of light all round the window ("un
// cordone sempre presente lungo tutto il perimetro"), brighter along the top and a little at the foot, in the
// accent's gradient ("dei colori accent come gradiente"): from the accent on the left to the second colour on the
// right, across, so that the parts painted apart (the title bar by the decoration, the sides and the foot by the
// program) meet without a seam. Over the top edge, a line of light in its middle with a small bloom. No sheen and
// no glow inside. Laid over what is painted there, inside the painter's clip.
//   frame: the window's outline in the painter's coordinates; edges: which of its sides are an edge of the window in
//   the part painted (the body of a window under the decoration's title bar has no top edge of its own: the title
//   bar has it); light: unused since the sheen went (kept for the callers); dark: a dark scheme; line: how far the
//   line of light has come (0: none, 1: the whole of it, more: brighter, as it flares when the window takes the
//   focus); highlight: the palette's accent (invalid: white light); second: the second colour chosen in the settings
//   (invalid: the hue next to the accent's); radius: the window's corners
inline void auroraEdgeColours(const QColor &highlight, const QColor &second, bool dark, QColor *left, QColor *right)
{
    if (!highlight.isValid()) {
        *left = *right = QColor(255, 255, 255);
        return;
    }
    // (as the sliders' gradient: Breeze NG's Kirigami plugin, SliderGradient)
    const qreal hue = highlight.hslHueF() < 0 ? 0.58 : highlight.hslHueF();
    const qreal saturation = highlight.hslSaturationF() < 0.15 ? highlight.hslSaturationF() : std::clamp(highlight.hslSaturationF() * 1.3, 0.55, 0.90);
    const qreal lightness = dark ? 0.68 : 0.52;
    qreal other = std::fmod(hue + 0.17, 1.0);
    if (second.isValid() && second.hslHueF() >= 0) {
        const qreal apart = std::abs(second.hslHueF() - hue);
        if (std::min(apart, 1.0 - apart) > 0.05) {
            other = second.hslHueF();
        }
    }
    *left = QColor::fromHslF(hue, saturation, lightness);
    *right = QColor::fromHslF(other, saturation, lightness);
}

inline void paintAuroraThickness(QPainter *painter, const QRectF &frame, Qt::Edges edges, qreal light, int strength, bool dark, qreal line = 1.0,
                                 const QColor &highlight = QColor(), const QColor &second = QColor(), qreal radius = 14)
{
    // (radius: the window's corners, 0 for a maximised window, whose corners are square: the outline and its light
    // curved inside the screen's corners; review)
    Q_UNUSED(light)
    if (strength <= 0 || frame.width() < 2 || frame.height() < 2) {
        return;
    }
    const qreal k = 0.5 + 0.5 * std::clamp(strength, 0, 100) / 100.0; // (always there: the setting makes it stronger)
    QColor left;
    QColor right;
    auroraEdgeColours(highlight, second, dark, &left, &right);
    const auto lighter = [](const QColor &c, qreal t) {
        return QColor::fromRgbF(c.redF() + (1.0 - c.redF()) * t, c.greenF() + (1.0 - c.greenF()) * t, c.blueF() + (1.0 - c.blueF()) * t);
    };
    painter->save();
    painter->setCompositionMode(QPainter::CompositionMode_SourceOver);
    painter->setRenderHint(QPainter::Antialiasing, true);
    // the outline: a side that is no edge here is pushed out of the way, past the part painted
    const qreal far = 200;
    const QRectF outline = frame.adjusted(edges & Qt::LeftEdge ? 0.5 : -far, edges & Qt::TopEdge ? 0.5 : -far,
                                          edges & Qt::RightEdge ? -0.5 : far, edges & Qt::BottomEdge ? -0.5 : far);
    const auto across = [&](qreal towardsWhite) {
        QLinearGradient gradient(QPointF(frame.left(), 0), QPointF(frame.right(), 0));
        gradient.setColorAt(0, lighter(left, towardsWhite));
        gradient.setColorAt(1, lighter(right, towardsWhite));
        return QBrush(gradient);
    };
    const qreal base = painter->opacity();
    painter->setBrush(Qt::NoBrush);
    // all round, at the sides' strength
    painter->setOpacity(base * (dark ? 0.42 : 0.50) * k); // ("più sfumato": it was 0.50 / 0.60)
    painter->setPen(QPen(across(0.0), 1.0));
    painter->drawRoundedRect(outline, radius, radius);
    // brighter along the top, fading down over the first 36 px, and a little at the foot (in bands: the line is a
    // pixel wide, a step every 6 px does not show)
    const auto band = [&](qreal from, qreal to, qreal alpha, qreal white) {
        painter->save();
        painter->setClipRect(QRectF(frame.left() - 1, from, frame.width() + 2, to - from), Qt::IntersectClip);
        painter->setOpacity(base * alpha * k);
        painter->setPen(QPen(across(white), 1.0));
        painter->drawRoundedRect(outline, radius, radius);
        painter->restore();
    };
    if (edges & Qt::TopEdge) {
        for (int i = 0; i < 6; ++i) {
            band(frame.top() + i * 6, frame.top() + (i + 1) * 6, (dark ? 0.50 : 0.40) * (1.0 - i / 6.0), 0.35);
        }
    }
    if (edges & Qt::BottomEdge) {
        for (int i = 0; i < 3; ++i) {
            band(frame.bottom() - (i + 1) * 6, frame.bottom() - i * 6, (dark ? 0.25 : 0.20) * (1.0 - i / 3.0), 0.0);
        }
    }
    // a soft light inside the outline, 6 px, fading inwards, all round and round the corners too, at the same width
    // ("un filo fisso più spesso ai lati dx e sx", then "più sfumato, che stacchi meno con la finestra", then "negli
    // angoli è meno spesso rispetto al bordo dritto": a band down the straight sides only thinned out at the corners).
    // Rings a pixel apart, each round as the outline at its depth, in the outline's colours. A side that is no edge here
    // is pushed out of the way, as the outline's. (The line in the middle of the top, with its bloom, went before:
    // "togli il filo più spesso fisso sopra la finestra")
    {
        const int reach = 6;
        const qreal a = (dark ? 0.30 : 0.34) * k;
        QRectF ring = outline;
        for (int n = 0; n < reach; ++n) {
            const qreal t = 1.0 - n / qreal(reach);
            painter->setOpacity(base * a * t * t);
            painter->setPen(QPen(across(0.0), 1.0));
            const qreal r = std::max(0.0, radius - n);
            painter->drawRoundedRect(ring, r, r);
            ring.adjust(1, 1, -1, -1);
        }
        painter->setOpacity(base);
    }
    painter->setOpacity(base);
    Q_UNUSED(line)
    painter->restore();
}

// Over rect, in the painter's coordinates: the washes (flat colours with their alpha, the first at the bottom), the
// lights, the grain (0-100, 0 for none). under: the flat colour the caller has already painted there, with its alpha
// (the window's sheet), or an invalid colour when what is under is not known or not flat. The painter must be laying
// things over (SourceOver). Only the part inside the painter's clip is computed. The grain and the dither are tied to
// the pixel's place from rect's corner: a part painted again matches what is around it.
inline void paintAuroraLights(QPainter *painter, const QRectF &rect, const QColor &under, const QList<QColor> &washes, const QList<AuroraLight> &lights, int grain)
{
    // pixels to a unit of the painter: the device's ratio and the painter's own scale (a painted Qt Quick item's)
    const qreal scale = (painter->device() ? painter->device()->devicePixelRatioF() : 1.0) * qMax(0.01, std::abs(painter->worldTransform().m11()));
    QRectF part = rect;
    if (painter->hasClipping()) {
        part &= painter->clipBoundingRect();
    }
    if (part.isEmpty()) {
        return;
    }
    const int x0 = qMax(0, int(std::floor((part.left() - rect.left()) * scale))), y0 = qMax(0, int(std::floor((part.top() - rect.top()) * scale)));
    const int x1 = qMin(int(std::ceil(rect.width() * scale)), int(std::ceil((part.right() - rect.left()) * scale)));
    const int y1 = qMin(int(std::ceil(rect.height() * scale)), int(std::ceil((part.bottom() - rect.top()) * scale)));
    if (x1 <= x0 || y1 <= y0) {
        return;
    }
    // what is under, as the painter holds it: 8 bits, the colours multiplied by alpha
    const bool known = under.isValid();
    const QRgb held = known ? qPremultiply(under.rgba64()).toArgb32() : 0u; // (the way QPainter turns a colour into a pixel)
    const int heldOf[4] = {qRed(held), qGreen(held), qBlue(held), qAlpha(held)};
    // what the painter leaves of it under a pixel of alpha a (Qt's own rounding, BYTE_MUL)
    auto left = [](int value, int a) {
        const int t = value * (255 - a) + 0x80;
        return (t + (t >> 8)) >> 8;
    };
    // the washes: one flat layer over it (red, green, blue multiplied by alpha, and alpha: 0..1)
    float wash[4] = {0, 0, 0, 0};
    for (const QColor &colour : washes) {
        const float a = colour.alphaF(), k = 1.0f - a;
        wash[0] = float(colour.redF()) * a + k * wash[0];
        wash[1] = float(colour.greenF()) * a + k * wash[1];
        wash[2] = float(colour.blueF()) * a + k * wash[2];
        wash[3] = a + k * wash[3];
    }
    const bool bare = wash[3] <= 0.0f;
    struct Spot {
        float x, y, r2, perRadius, alpha, red, green, blue;
    };
    std::vector<Spot> spots;
    for (const AuroraLight &light : lights) {
        if (light.radius > 0 && light.alpha > 0) {
            spots.push_back({float(light.centre.x() - rect.left()), float(light.centre.y() - rect.top()), float(light.radius * light.radius), float(1.0 / light.radius),
                             float(light.alpha), float(light.colour.redF()), float(light.colour.greenF()), float(light.colour.blueF())});
        }
    }
    const qint8 *specks = grain > 0 ? auroraGrainValues(grain) : nullptr;
    const float perPixel = float(1.0 / scale);
    QImage image(x1 - x0, y1 - y0, QImage::Format_ARGB32_Premultiplied);
    for (int y = y0; y < y1; ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y - y0));
        const float fy = (y + 0.5f) * perPixel;
        const qint8 *row = specks ? specks + 128 * (int(y * perPixel) & 127) : nullptr;
        for (int x = x0; x < x1; ++x) {
            const float fx = (x + 0.5f) * perPixel;
            // the layer: washes, lights, grain (multiplied by alpha)
            float red = wash[0], green = wash[1], blue = wash[2], alpha = wash[3];
            bool empty = bare;
            for (const Spot &spot : spots) {
                const float dx = fx - spot.x, dy = fy - spot.y, d2 = dx * dx + dy * dy;
                if (d2 >= spot.r2) {
                    continue;
                }
                const float t = std::sqrt(d2) * spot.perRadius;
                // (capped after the falloff, as the stops of the gradient this replaces were: a light stronger than
                // full at its centre stays full further out, it is not the same light scaled down)
                const float a = std::min(1.0f, t < 0.45f ? spot.alpha * (1.0f - 1.2f * t) : spot.alpha * 0.46f * (1.0f - t) / 0.55f), k = 1.0f - a;
                red = spot.red * a + k * red;
                green = spot.green * a + k * green;
                blue = spot.blue * a + k * blue;
                alpha = a + k * alpha;
                empty = false;
            }
            const int speck = row ? row[int(x * perPixel) & 127] : 0;
            if (empty) { // (nothing but the grain there, over a flat colour: whole levels, nothing to dither)
                line[x - x0] = speck >= 0 ? qRgba(speck, speck, speck, speck) : qRgba(0, 0, 0, -speck);
                continue;
            }
            if (speck > 0) { // a speck of white over it
                const float a = speck / 255.0f, k = 1.0f - a;
                red = a + k * red;
                green = a + k * green;
                blue = a + k * blue;
                alpha = a + k * alpha;
            } else if (speck < 0) { // a speck of black
                const float a = -speck / 255.0f, k = 1.0f - a;
                red *= k;
                green *= k;
                blue *= k;
                alpha = a + k * alpha;
            }
            // the dither: a noise of one level either way, triangular (the sum of two even ones), the same for the
            // four channels of a pixel and always the same at the same place
            quint32 h = quint32(x) * 0x9e3779b1u ^ quint32(y) * 0x85ebca77u;
            h ^= h >> 16;
            h *= 0x7feb352du;
            h ^= h >> 15;
            h *= 0x846ca68bu;
            h ^= h >> 16;
            const float noise = ((h & 0xffffu) + (h >> 16)) * (1.0f / 65536.0f) - 0.5f;
            const int a8 = qBound(0, int(std::floor(alpha * 255.0f + noise)), 255);
            if (!known) {
                // (a colour never above its alpha: that is what "multiplied by alpha" promises to whoever reads it)
                line[x - x0] = qRgba(qBound(0, int(std::floor(red * 255.0f + noise)), a8), qBound(0, int(std::floor(green * 255.0f + noise)), a8),
                                     qBound(0, int(std::floor(blue * 255.0f + noise)), a8), a8);
                continue;
            }
            // over the colour that is under: the result as a real number, dithered, less what the painter will leave
            // of that colour under this pixel
            const float k = 1.0f - alpha;
            const float layer[3] = {red, green, blue};
            int out[3];
            for (int c = 0; c < 3; ++c) {
                const int wanted = int(std::floor(layer[c] * 255.0f + k * heldOf[c] + noise));
                out[c] = qBound(0, wanted - left(heldOf[c], a8), a8);
            }
            line[x - x0] = qRgba(out[0], out[1], out[2], a8);
        }
    }
    image.setDevicePixelRatio(scale);
    painter->drawImage(QPointF(rect.left() + x0 / scale, rect.top() + y0 / scale), image);
}
}
