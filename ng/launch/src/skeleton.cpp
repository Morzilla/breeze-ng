// SPDX-License-Identifier: LGPL-2.1-or-later
#include "skeleton.h"

#include "auroralights.h" // (ng/auroralights.h: the lights of a window computed and dithered)

#include <KWindowEffects>
#include <LayerShellQt/Window>

#include <QApplication>
#include <QDateTime>
#include <QFile>
#include <QGuiApplication>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QSettings>
#include <cmath>
#include <QStandardPaths>
#include <QTextStream>
#include <QVariantAnimation>
#include <QWindow>

namespace
{
constexpr qreal s_radius = 14.0;

// Name, Icon and Categories of a program's desktop file (the [Desktop Entry] group; the name in the user's language)
struct Entry {
    QString name, icon, windowClass, runs;
    QStringList categories;
};

Entry readEntry(const QString &program)
{
    Entry entry;
    QString path = QStandardPaths::locate(QStandardPaths::ApplicationsLocation, program + QStringLiteral(".desktop"));
    if (path.isEmpty()) {
        path = QStandardPaths::locate(QStandardPaths::ApplicationsLocation, QStringLiteral("kde6/") + program + QStringLiteral(".desktop"));
    }
    QFile file(path);
    if (path.isEmpty() || !file.open(QIODevice::ReadOnly)) {
        return entry;
    }
    const QString language = QLocale().name().section(QLatin1Char('_'), 0, 0);
    QString localName;
    bool main = false;
    QTextStream in(&file);
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.startsWith(QLatin1Char('['))) {
            main = line == QLatin1String("[Desktop Entry]");
            continue;
        }
        const qsizetype eq = line.indexOf(QLatin1Char('='));
        if (!main || eq <= 0) {
            continue;
        }
        const QString key = line.left(eq).trimmed(), value = line.mid(eq + 1).trimmed();
        if (key == QLatin1String("Name")) {
            entry.name = value;
        } else if (key == QStringLiteral("Name[%1]").arg(language)) {
            localName = value;
        } else if (key == QLatin1String("Icon")) {
            entry.icon = value;
        } else if (key == QLatin1String("StartupWMClass")) {
            entry.windowClass = value;
        } else if (key == QLatin1String("Exec")) {
            // (the file it runs, without its folder: "/usr/bin/brave-browser-stable %U" is "brave-browser-stable")
            entry.runs = value.section(QLatin1Char(' '), 0, 0).remove(QLatin1Char('"')).section(QLatin1Char('/'), -1);
        } else if (key == QLatin1String("Categories")) {
            entry.categories = value.split(QLatin1Char(';'), Qt::SkipEmptyParts);
        }
    }
    if (!localName.isEmpty()) {
        entry.name = localName;
    }
    return entry;
}
}

QStringList Skeleton::alsoKnownAs(const QString &program)
{
    const Entry entry = readEntry(program);
    QStringList names;
    for (const QString &name : {entry.windowClass, entry.runs}) {
        if (!name.isEmpty() && name != program && name != QLatin1String("env") && name != QLatin1String("flatpak") && !names.contains(name)) {
            names.append(name);
        }
    }
    return names;
}

Skeleton::Shape Skeleton::shapeOf(const QString &program, const QStringList &categories)
{
    const QString id = program.toLower();
    if (id.contains(QLatin1String("dolphin")) || categories.contains(QLatin1String("FileManager"))) {
        return SidebarRows;
    }
    if (id.contains(QLatin1String("systemsettings")) || categories.contains(QLatin1String("Settings"))) {
        return SidebarForm;
    }
    if (categories.contains(QLatin1String("WebBrowser"))) {
        return Browser;
    }
    if (id.contains(QLatin1String("discover")) || categories.contains(QLatin1String("PackageManager"))) {
        return Cards;
    }
    if (categories.contains(QLatin1String("TextEditor")) || categories.contains(QLatin1String("TerminalEmulator")) || categories.contains(QLatin1String("WordProcessor"))
        || categories.contains(QLatin1String("IDE"))) {
        return Editor;
    }
    return Generic;
}

Skeleton::Skeleton(const QString &program, const QRect &geometry, const QString &activeScreen)
    : QWidget(nullptr, Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_DeleteOnClose);
    const Entry entry = readEntry(program);
    m_name = entry.name.isEmpty() ? program : entry.name;
    m_icon = QIcon::fromTheme(entry.icon.isEmpty() ? program : entry.icon, QIcon::fromTheme(QStringLiteral("application-x-executable")));
    m_shape = shapeOf(program, entry.categories);
    // A layer surface, as a panel is, not a window: a window that came up took the focus, and the compositor then held
    // the program's start for over (the pre-screen went after 170 ms, and the program's own window would not have had
    // the focus either). A layer surface never has the focus.
    // It covers its whole screen and stays put; the sheet is drawn somewhere in it and takes the clicks (the rest lets
    // them through). Dragging moves the drawing, not the surface: a layer surface moved by its margins while the
    // pointer's motions were still told from where it stood before flew about, and one step at a time was jerky.
    QScreen *screen = geometry.isValid() ? QGuiApplication::screenAt(geometry.center()) : nullptr;
    if (!screen) {
        // (no place known, or one that is on no screen any more: the screen the user is working on)
        const auto screens = QGuiApplication::screens();
        for (QScreen *candidate : screens) {
            if (!activeScreen.isEmpty() && candidate->name() == activeScreen) {
                screen = candidate;
            }
        }
    }
    if (!screen) {
        screen = QGuiApplication::primaryScreen();
    }
    QRect place = geometry;
    if (!place.isValid() || !screen->geometry().intersects(place)) {
        // (not known: in the middle of what the panels leave of the screen)
        const QRect area = screen->availableGeometry();
        const QSize size(qMin(1000, int(area.width() * 0.6)), qMin(680, int(area.height() * 0.65)));
        place = QRect(area.center() - QPoint(size.width() / 2, size.height() / 2), size);
    }
    m_origin = screen->geometry().topLeft();
    m_sheet = place.translated(-m_origin);
    setFixedSize(screen->geometry().size());
    winId(); // (the window's handle, for the layer surface's settings: before it shows)
    windowHandle()->setScreen(screen);
    if (auto *layer = LayerShellQt::Window::get(windowHandle())) {
        layer->setScope(QStringLiteral("ng-launch"));
        layer->setLayer(LayerShellQt::Window::LayerTop);
        layer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityNone);
        layer->setActivateOnShow(false);
        layer->setAnchors(LayerShellQt::Window::Anchors(LayerShellQt::Window::AnchorTop | LayerShellQt::Window::AnchorLeft | LayerShellQt::Window::AnchorRight
                                                        | LayerShellQt::Window::AnchorBottom));
        layer->setExclusiveZone(-1); // (the whole screen, whatever room the panels keep)
        layer->setScreen(screen);
    }
    m_started = QDateTime::currentMSecsSinceEpoch();
    // Its own last word. What sends it away comes from outside (the compositor's script telling the window there, the
    // start told over): on a tester's system a pre-screen stood over the program's window for minutes (2026-12-09),
    // for a reason not found. Whatever is not told, and even while it is held by the pointer, it goes after this long.
    QTimer::singleShot(s_longest, this, [this] {
        if (!m_leaving) {
            Q_EMIT gaveUp(QStringLiteral("nothing sent it away"), (QDateTime::currentMSecsSinceEpoch() - m_started) / 1000.0);
            m_dragging = false;
            fadeOut();
        }
    });
    m_sweep.setInterval(33);
    connect(&m_sweep, &QTimer::timeout, this, [this] {
        update(m_sheet);
    });
}

void Skeleton::makeGlass()
{
    // The sheet of a Breeze NG Aurora window, with the look's own settings (breezengrc [Common], the defaults of
    // breeze.kcfg): the window colour as see-through as the windows are, the three lights of the accent in its
    // corners, the grain. As Helper::renderAuroraLightsNow paints it; the pre-screen is the program's window to the eye.
    // Another look, or no Breeze NG: a plain sheet (see paintEvent).
    QSettings look(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/breezengrc"), QSettings::IniFormat);
    look.beginGroup(QStringLiteral("Common"));
    if (look.value(QStringLiteral("Variant")).toString() != QLatin1String("Aurora")) {
        return;
    }
    const QPalette palette = QApplication::palette();
    const bool dark = palette.color(QPalette::Window).lightnessF() < 0.5;
    const int set = look.value(QStringLiteral("AuroraBodyOpacity"), -1).toInt();
    const int opacity = set < 0 ? (dark ? 60 : 40) : qBound(10, set, 100);
    QColor sheet = palette.color(QPalette::Window);
    sheet.setAlphaF(opacity / 100.0);
    const QColor highlight = palette.color(QPalette::Active, QPalette::Highlight);
    const qreal hue = highlight.hslHueF() < 0 ? 0.58 : highlight.hslHueF();
    const qreal saturation = highlight.hslSaturationF() < 0.15 ? highlight.hslSaturationF() : qBound(0.60, highlight.hslSaturationF() * 1.4, 0.95);
    const QColor accent = QColor::fromHslF(hue, saturation, dark ? 0.62 : 0.76);
    QColor second = QColor::fromHslF(std::fmod(hue + 0.17, 1.0), saturation, dark ? 0.64 : 0.78);
    const QString chosenName = look.value(QStringLiteral("AuroraSecondAccent")).toString();
    if (const QColor chosen(chosenName); chosen.isValid() && !chosenName.isEmpty()) {
        second = QColor::fromHslF(chosen.hslHueF() < 0 ? hue : chosen.hslHueF(), chosen.hslSaturationF() < 0.15 ? chosen.hslSaturationF() : qBound(0.60, chosen.hslSaturationF() * 1.4, 0.95), dark ? 0.64 : 0.78);
    }
    const qreal strength = (dark ? 1.0 : 0.95) * qBound(0, look.value(QStringLiteral("AuroraLights"), 100).toInt(), 180) / 100.0;
    // (at half the size, and stretched when painted: the lights are soft, and every pixel of them is computed. At the
    // full size of a large window that took long enough to keep the pre-screen from showing in time)
    const qreal ratio = 0.5;
    QImage image((QSizeF(m_sheet.size()) * ratio).toSize().expandedTo(QSize(1, 1)), QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(ratio);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    const QRectF window(QPointF(0, 0), QSizeF(m_sheet.size()));
    painter.fillRect(window, sheet);
    QList<QColor> washes;
    if (!dark) {
        washes.append(QColor(255, 255, 255, qMin(120, 2 * opacity)));
        QColor wash = accent;
        wash.setAlphaF(qMin(1.0, 0.10 * strength));
        washes.append(wash);
    }
    QList<BreezeNg::AuroraLight> lights;
    if (strength > 0 && look.value(QStringLiteral("AuroraCornerLights"), true).toBool()) {
        const bool right = look.value(QStringLiteral("AuroraAccentRight"), false).toBool();
        const qreal ofAccent = strength * qBound(0, look.value(QStringLiteral("AuroraAccentStrength"), 100).toInt(), 200) / 100.0;
        const qreal ofSecond = strength * qBound(0, look.value(QStringLiteral("AuroraSecondStrength"), 100).toInt(), 200) / 100.0;
        const qreal radius = qBound(260.0, window.width() * 0.55, 620.0);
        lights.append({right ? window.topRight() : window.topLeft(), radius, accent, 0.52 * ofAccent});
        lights.append({right ? window.topLeft() : window.topRight(), radius * 0.8, second, 0.36 * ofSecond});
        lights.append({right ? window.bottomLeft() : window.bottomRight(), radius * 0.9, accent, 0.32 * ofAccent});
    }
    BreezeNg::paintAuroraLights(&painter, window, sheet, washes, lights, qBound(0, look.value(QStringLiteral("AuroraGrain"), 30).toInt(), 100));
    painter.end();
    m_glass = image;
}

QRect Skeleton::place() const
{
    return m_sheet.translated(m_origin);
}

void Skeleton::mousePressEvent(QMouseEvent *event)
{
    m_pressed = event->position().toPoint();
    m_dragging = event->button() == Qt::LeftButton;
    m_moved = false;
}

void Skeleton::mouseReleaseEvent(QMouseEvent *event)
{
    const bool click = !m_moved && (m_dragging || event->button() != Qt::LeftButton);
    m_dragging = false;
    if (click && !m_leaving) {
        // A click on it (not a drag) sends it away at once: it is in the way of whoever clicks it, and nothing else
        // could be done about one that stayed (2026-12-09: "unskippable")
        Q_EMIT gaveUp(QStringLiteral("clicked"), (QDateTime::currentMSecsSinceEpoch() - m_started) / 1000.0);
        m_leaving = true;
        if (windowHandle()) {
            KWindowEffects::enableBlurBehind(windowHandle(), false);
        }
        fadeTo(0.0, 120, true);
    } else if (m_closeDue) {
        fadeOut();
    }
}

void Skeleton::closeWhenFree()
{
    // The program's window came while the pre-screen was being dragged: closing it then ended the drag under the
    // user's hand (2026-12-04). It stays until it is let go; the program's window follows it underneath meanwhile
    // (the compositor's script keeps asking where the sheet is).
    if (m_dragging) {
        m_closeDue = true;
    } else if (m_shown < 0.25 && !m_leaving) {
        // (a quick program: its window is there before the pre-screen has shown. Nothing to dissolve: it just goes,
        // rather than coming up over a window that is already there)
        close();
    } else {
        fadeOut();
    }
}

void Skeleton::fadeTo(qreal target, int milliseconds, bool thenClose)
{
    auto *fade = new QVariantAnimation(this);
    fade->setStartValue(m_shown);
    fade->setEndValue(target);
    fade->setDuration(milliseconds);
    fade->setEasingCurve(QEasingCurve::InOutCubic);
    connect(fade, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        m_shown = value.toReal();
        update(m_sheet);
    });
    if (thenClose) {
        connect(fade, &QVariantAnimation::finished, this, &QWidget::close);
    }
    fade->start(QAbstractAnimation::DeleteWhenStopped);
}

void Skeleton::fadeOut()
{
    // The pre-screen fades by its own hand and is closed once nothing of it shows. Left to the compositor (an
    // animation of the closed window, by NG Launch's effect), on one system the sheet was gone the instant it was
    // closed, while the program's window was still unseen for its first moment: a gap with neither (2026-12-04).
    // It stays whole for that moment (the compositor's script is moving the window under it), then the blur behind
    // it goes, so that the window shows sharp through it, and it fades away.
    if (m_leaving) {
        return;
    }
    m_leaving = true;
    QTimer::singleShot(190, this, [this] {
        if (windowHandle()) {
            KWindowEffects::enableBlurBehind(windowHandle(), false);
        }
        fadeTo(0.0, 240, true);
    });
}

void Skeleton::mouseMoveEvent(QMouseEvent *event)
{
    // dragged, anywhere on it: the sheet follows the pointer (the program's window will open where it is left)
    if (!(event->buttons() & Qt::LeftButton)) {
        return;
    }
    const QPoint at = event->position().toPoint();
    if (!m_moved && (at - m_pressed).manhattanLength() < 5) {
        return; // (a hand that trembles on a click)
    }
    m_moved = true;
    const QRect before = m_sheet;
    m_sheet.translate(at - m_pressed);
    m_pressed = at;
    // (never wholly off the screen: a strip of it stays to be caught)
    m_sheet.moveLeft(qBound(60 - m_sheet.width(), m_sheet.left(), width() - 60));
    m_sheet.moveTop(qBound(0, m_sheet.top(), height() - 40));
    sheetMoved();
    update(before.united(m_sheet).adjusted(-2, -2, 2, 2));
}

void Skeleton::sheetMoved()
{
    if (!windowHandle()) {
        return;
    }
    // the clicks are the sheet's, the rest of the surface lets them through; the blur is behind the sheet alone
    windowHandle()->setMask(QRegion(m_sheet));
    if (m_leaving) {
        return;
    }
    QPainterPath shape;
    shape.addRoundedRect(QRectF(m_sheet), s_radius, s_radius);
    KWindowEffects::enableBlurBehind(windowHandle(), true, QRegion(shape.toFillPolygon().toPolygon()));
}

void Skeleton::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    makeGlass();
    sheetMoved();
    // (again once the surface is really there: asked at the show alone, the blur was not taken, and the desktop
    // showed sharp through the sheet)
    QTimer::singleShot(0, this, &Skeleton::sheetMoved);
    QTimer::singleShot(60, this, &Skeleton::sheetMoved);
    m_sweep.start();
    fadeTo(1.0, 120, false);
}

void Skeleton::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    // (in the sheet's own coordinates: where it is on the surface changes as it is dragged)
    painter.setOpacity(m_shown);
    painter.translate(m_sheet.topLeft());
    const QRect sheetRect(QPoint(0, 0), m_sheet.size());
    const int sheetWidth = m_sheet.width(), sheetHeight = m_sheet.height();
    const QPalette palette = QApplication::palette();
    const bool dark = palette.color(QPalette::Window).lightnessF() < 0.5;
    const QColor ink = dark ? QColor(255, 255, 255) : QColor(30, 42, 66);
    const auto faded = [&ink](qreal alpha) {
        QColor c = ink;
        c.setAlphaF(alpha);
        return c;
    };

    // the sheet: the window colour, see-through as an Aurora window, a hairline round it
    QColor sheet = palette.color(QPalette::Window);
    sheet.setAlphaF(dark ? 0.70 : 0.78);
    const QRectF frame = QRectF(sheetRect).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath clip;
    clip.addRoundedRect(frame, s_radius, s_radius);
    if (m_glass.isNull()) {
        painter.setPen(QPen(faded(dark ? 0.14 : 0.10), 1));
        painter.setBrush(sheet);
        painter.drawRoundedRect(frame, s_radius, s_radius);
    } else {
        // (the Aurora sheet, made once: within the rounded shape, then the hairline round it)
        painter.save();
        painter.setClipPath(clip);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter.drawImage(QRectF(sheetRect), m_glass, QRectF(m_glass.rect()));
        painter.restore();
        painter.setPen(QPen(faded(dark ? 0.14 : 0.10), 1));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(frame, s_radius, s_radius);
    }
    painter.setClipPath(clip);

    // the title row: the program's icon and name
    const int titleHeight = 38;
    m_icon.paint(&painter, QRect(12, (titleHeight - 20) / 2, 20, 20));
    QFont bold = font();
    bold.setWeight(QFont::DemiBold);
    painter.setFont(bold);
    painter.setPen(palette.color(QPalette::WindowText));
    painter.drawText(QRect(40, 0, sheetWidth - 120, titleHeight), Qt::AlignLeft | Qt::AlignVCenter, m_name);
    painter.setPen(Qt::NoPen);
    painter.setBrush(faded(0.20));
    for (int i = 0; i < 3; ++i) {
        painter.drawEllipse(QRectF(sheetWidth - 26 - i * 20, (titleHeight - 12) / 2.0, 12, 12));
    }

    // the shapes of the window's content
    QList<QPair<QRectF, qreal>> blocks; // rectangle, radius
    const QRectF body(10, titleHeight, sheetWidth - 20, sheetHeight - titleHeight - 10);
    const qreal gap = 10;
    const auto pill = [&blocks](const QRectF &r) {
        blocks.append({r, r.height() / 2});
    };
    switch (m_shape) {
    case SidebarRows: {
        const qreal side = qBound(150.0, body.width() * 0.22, 260.0);
        blocks.append({QRectF(body.left(), body.top(), side, body.height()), 10});
        const qreal x = body.left() + side + gap, w = body.right() - x;
        pill(QRectF(x, body.top(), w * 0.6, 32));
        for (qreal y = body.top() + 32 + gap; y + 34 <= body.bottom(); y += 34 + 6) {
            pill(QRectF(x, y, w, 34));
        }
        break;
    }
    case SidebarForm: {
        const qreal side = qBound(180.0, body.width() * 0.26, 280.0);
        blocks.append({QRectF(body.left(), body.top(), side, body.height()), 10});
        const qreal x = body.left() + side + 2 * gap, w = body.right() - x - gap;
        blocks.append({QRectF(x, body.top() + 6, w * 0.35, 20), 8});
        for (qreal y = body.top() + 50; y + 30 <= body.bottom() - 10; y += 30 + 16) {
            blocks.append({QRectF(x, y + 8, w * 0.24, 14), 7});
            pill(QRectF(x + w * 0.28, y, w * 0.5, 30));
        }
        break;
    }
    case Editor: {
        static const qreal widths[] = {0.62, 0.88, 0.74, 0.40, 0.81, 0.66, 0.90, 0.52, 0.70, 0.84, 0.30};
        int i = 0;
        for (qreal y = body.top() + 10; y + 12 <= body.bottom() - 6; y += 12 + 12, ++i) {
            blocks.append({QRectF(body.left() + 10, y, (body.width() - 20) * widths[i % 11], 12), 6});
        }
        break;
    }
    case Browser: {
        pill(QRectF(body.left(), body.top(), 180, 30));
        pill(QRectF(body.left() + 190, body.top(), 140, 30));
        pill(QRectF(body.left(), body.top() + 30 + gap, body.width(), 34));
        blocks.append({QRectF(body.left(), body.top() + 74 + gap, body.width(), body.height() - 74 - gap), 10});
        break;
    }
    case Cards: {
        const qreal side = qBound(160.0, body.width() * 0.22, 240.0);
        blocks.append({QRectF(body.left(), body.top(), side, body.height()), 10});
        const qreal x0 = body.left() + side + gap, w = body.right() - x0;
        const int columns = qMax(2, int(w / 240));
        const qreal cardW = (w - (columns - 1) * gap) / columns;
        for (qreal y = body.top(); y + 110 <= body.bottom(); y += 110 + gap) {
            for (int c = 0; c < columns; ++c) {
                blocks.append({QRectF(x0 + c * (cardW + gap), y, cardW, 110), 12});
            }
        }
        break;
    }
    case Generic:
        blocks.append({QRectF(body.left(), body.top(), body.width(), 36), 10});
        blocks.append({QRectF(body.left(), body.top() + 36 + gap, body.width(), body.height() - 36 - gap), 10});
        break;
    }
    painter.setBrush(faded(dark ? 0.09 : 0.07));
    QPainterPath shapes;
    for (const auto &block : std::as_const(blocks)) {
        painter.drawRoundedRect(block.first, block.second, block.second);
        shapes.addRoundedRect(block.first, block.second, block.second);
    }
    // a light running over the shapes, left to right, every 1.3 s
    const qreal phase = ((QDateTime::currentMSecsSinceEpoch() - m_started) % 1300) / 1300.0;
    const qreal band = sheetWidth * 0.45, x = -band + phase * (sheetWidth + band);
    QLinearGradient light(x, 0, x + band, 0);
    light.setColorAt(0.0, faded(0.0));
    light.setColorAt(0.5, faded(dark ? 0.10 : 0.08));
    light.setColorAt(1.0, faded(0.0));
    painter.setClipPath(shapes, Qt::IntersectClip);
    painter.fillRect(sheetRect, light);
}
