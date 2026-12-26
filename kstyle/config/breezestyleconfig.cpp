/*
 * SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
 * SPDX-FileCopyrightText: 2026 Morzilla
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "breezestyleconfig.h"

#include "../breeze.h"
#include "../config-breeze.h"
#include "breezestyleconfigdata.h"

#include <KConfig>
#include <KConfigGroup>
#include <KSharedConfig>

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLinearGradient>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QToolButton>
#include <QPainterPath>
#include <QPointer>
#include <QProcess>
#include <QProgressDialog>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScrollArea>
#include <QSlider>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#if HAVE_QTDBUS
#include <QDBusConnection>
#include <QDBusMessage>
#endif

extern "C" {
Q_DECL_EXPORT QWidget *allocate_kstyle_config(QWidget *parent)
{
    return new Breeze::StyleConfig(parent);
}
}

namespace Breeze
{
namespace
{
// the page is written in English and Italian (the language of the session picks)
QString ngText(const char *english, const char *italian)
{
    static const bool italianSession = QLocale::system().language() == QLocale::Italian || qEnvironmentVariable("LANGUAGE").startsWith(QLatin1String("it"));
    return QString::fromUtf8(italianSession ? italian : english);
}

// how long an animation lasts, from fast to slow: the speed slider picks one
const int animationDurations[] = {40, 70, 100, 160, 250};

QColor ngAccent(const QPalette &palette)
{
    return palette.color(QPalette::Highlight);
}

// the effects of KWin the look relies on, which are not part of this project
struct EffectInfo {
    const char *id;
    const char *name;
    const char *english;
    const char *italian;
    const char *site;
};
const EffectInfo blurEffect{"better_blur_dx",
                            "Better Blur DX",
                            "Blurs the desktop behind Glass windows and menus, and behind the sidebar of Dolphin NG.",
                            "La sfocatura del desktop dietro finestre e menu in Glass, e dietro la barra laterale di Dolphin NG.",
                            "https://github.com/xarblu/kwin-effects-better-blur-dx"};
const EffectInfo cornersEffect{"kwin4_effect_shapecorners",
                               "KDE Rounded Corners",
                               "Not needed with Breeze NG, which rounds the windows itself: with this effect on, the outline of the windows breaks at the corners. Better off.",
                               "Con Breeze NG non serve, le finestre le arrotonda già lui: con questo effetto attivo il bordo delle finestre si interrompe negli angoli. Meglio spento.",
                               "https://github.com/matinlotfali/KDE-Rounded-Corners"};

bool effectInstalled(const char *id)
{
    const QString file = QStringLiteral("/kwin/effects/plugins/%1.so").arg(QLatin1String(id));
    const QStringList paths = QCoreApplication::libraryPaths() + QStringList{QStringLiteral("/usr/lib64/qt6/plugins"), QStringLiteral("/usr/lib/qt6/plugins"),
                                                                             QStringLiteral("/usr/local/lib64/qt6/plugins"), QStringLiteral("/usr/local/lib/qt6/plugins"),
                                                                             QStringLiteral("/usr/lib/x86_64-linux-gnu/qt6/plugins")};
    for (const QString &path : paths) {
        if (QFile::exists(path + file)) {
            return true;
        }
    }
    return false;
}

bool effectEnabled(const char *id)
{
    return KSharedConfig::openConfig(QStringLiteral("kwinrc"), KConfig::NoGlobals)->group(QStringLiteral("Plugins")).readEntry(QStringLiteral("%1Enabled").arg(QLatin1String(id)), false);
}

// KWin's blur strength (1-15): one for the whole desktop, whichever blur effect is in use
const char *const blurGroups[] = {"Effect-better-blur-dx", "Effect-blurplus", "Effect-blur"};
int blurStrength()
{
    auto config = KSharedConfig::openConfig(QStringLiteral("kwinrc"), KConfig::NoGlobals);
    for (const char *group : blurGroups) {
        if (config->hasGroup(QLatin1String(group)) && config->group(QLatin1String(group)).hasKey("BlurStrength")) {
            return qBound(1, config->group(QLatin1String(group)).readEntry("BlurStrength", 15), 15);
        }
    }
    return 15; // KWin's default
}

void setBlurStrength(int strength)
{
    auto config = KSharedConfig::openConfig(QStringLiteral("kwinrc"), KConfig::NoGlobals);
    for (const char *group : blurGroups) {
        if (config->hasGroup(QLatin1String(group)) || qstrcmp(group, "Effect-blur") == 0) {
            config->group(QLatin1String(group)).writeEntry("BlurStrength", strength);
        }
    }
    config->sync();
#if HAVE_QTDBUS
    // each blur effect reads its settings again when told to (KWin's own reload does not reach every one of them)
    for (const char *effect : {"better_blur_dx", "blurplus", "blur"}) {
        QDBusMessage message = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/Effects"), QStringLiteral("org.kde.kwin.Effects"), QStringLiteral("reconfigureEffect"));
        message << QString::fromLatin1(effect);
        QDBusConnection::sessionBus().send(message);
    }
#endif
}

void reloadKWin()
{
#if HAVE_QTDBUS
    QDBusConnection::sessionBus().send(QDBusMessage::createSignal(QStringLiteral("/KWin"), QStringLiteral("org.kde.KWin"), QStringLiteral("reloadConfig")));
#endif
}

// The one-colour icon themes, Aurora Pieno and Aurora Velo, with a tinge of the accent. An icon theme has no colours
// to mix: every shape in the text colour is drawn once more over itself in the accent, at a third of its strength,
// which reads as the text colour tinged by the accent. The accent is written into the files as a colour.
// (make-aurora.py --accent of neoline-icons writes the copies with the class of the scheme's highlight instead,
// which the icon loader colours when it reads the file; that was here too at first, on 2026-12-03, and the user
// found the icons of the running desktop in the accent of before after a new one, also after the files were
// written again: the same text, the same pictures. With the colour in the files a new accent is a new text.)
// So the files are written again when the option is switched and when the accent is changed from this page: 600
// icons a theme, a moment's work, with a notice meanwhile.
const char *const monoIconThemes[] = {"Aurora-Pieno", "Aurora-Velo"};

QStringList ngMonoIconDirs()
{
    QStringList found; // (the user's copy before the system's)
    for (const char *theme : monoIconThemes) {
        const QString dir = QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("icons/") + QLatin1String(theme), QStandardPaths::LocateDirectory);
        if (!dir.isEmpty()) {
            found.append(dir);
        }
    }
    return found;
}

bool ngIconsTinged()
{
    for (const QString &dir : ngMonoIconDirs()) {
        QFile folder(dir + QStringLiteral("/scalable/places/folder.svg"));
        if (folder.open(QIODevice::ReadOnly)) {
            const QByteArray text = folder.readAll(); // (the marker, or the copies as make-aurora.py writes them)
            if (text.contains("data-ng-tinge") || text.contains("ColorScheme-Highlight")) {
                return true;
            }
        }
    }
    return false;
}

// the accent of now, from the colours' file (the application's own palette may still be the one of before)
QColor ngIconAccent()
{
    KConfig colours(QStringLiteral("kdeglobals"), KConfig::SimpleConfig);
    QColor accent = colours.group(QStringLiteral("General")).readEntry("AccentColor", QColor());
    if (!accent.isValid()) {
        accent = colours.group(QStringLiteral("Colors:Selection")).readEntry("BackgroundNormal", QColor());
    }
    return accent.isValid() ? accent : QGuiApplication::palette().color(QPalette::Active, QPalette::Highlight);
}

// the accent the user set (#rrggbb), empty when the colours are the scheme's own
QString ngSetAccent()
{
    KConfig colours(QStringLiteral("kdeglobals"), KConfig::SimpleConfig);
    const QColor accent = colours.group(QStringLiteral("General")).readEntry("AccentColor", QColor());
    return accent.isValid() ? accent.name() : QString();
}

// An accent picked in the page is shown at once, on the whole desktop: there is no other way to show it. It is a
// trial until Apply: leaving without applying puts back the accent of before. Done by a program of its own, with
// what ngApplyColours does after the tool (see there): the page, and the application, may be gone a moment later.
void ngPutAccentBack(const QString &accent)
{
    const QString scheme = KConfig(QStringLiteral("kdeglobals"), KConfig::SimpleConfig).group(QStringLiteral("General")).readEntry("ColorScheme", QStringLiteral("BreezeNG"));
    const QString apply = accent.isEmpty()
        ? QStringLiteral("kwriteconfig6 --file kdeglobals --group General --key AccentColor --delete; kwriteconfig6 --file kdeglobals --group General --key LastUsedCustomAccentColor --delete; "
                         "plasma-apply-colorscheme BreezeDark >/dev/null 2>&1; plasma-apply-colorscheme \"$0\"")
        : QStringLiteral("plasma-apply-colorscheme --accent-color \"$1\" \"$0\"");
    const QString after = QStringLiteral(" >/dev/null 2>&1; notice() { dbus-send --session --type=signal /KGlobalSettings org.kde.KGlobalSettings.notifyChange int32:0 int32:0; "
                                         "kwriteconfig6 --notify --file kdeglobals --group General --key BreezeNGColoursApplied 1; "
                                         "kwriteconfig6 --notify --file kdeglobals --group General --key BreezeNGColoursApplied --delete; }; "
                                         "dbus-send --session --type=signal /KWin org.kde.KWin.reloadConfig; notice; sleep 0.6; notice; sleep 1.5; notice");
    QProcess::startDetached(QStringLiteral("sh"), {QStringLiteral("-c"), apply + after, scheme, accent});
}

QString ngTingedIcon(QString svg, bool on, const QColor &accent)
{
    // (off first, always: on over on would tinge twice. The group is the last thing in the file; the one without
    // the marker is make-aurora.py's of before it had one)
    static const QRegularExpression tinge(QStringLiteral("<g opacity=\"0\\.35\"(?: data-ng-tinge=\"1\")?>(?:<(?:path|rect)\\b[^>]*/>)+</g>(?=\\s*</svg>)"));
    static const QRegularExpression shape(QStringLiteral("<(?:path|rect)\\b[^>]*class=\"ColorScheme-Text\"[^>]*/>"));
    svg.remove(tinge);
    svg.remove(QStringLiteral(" .ColorScheme-Highlight { color:#6ea8ff; }"));
    if (!on) {
        return svg;
    }
    QString copies;
    auto shapes = shape.globalMatch(svg);
    while (shapes.hasNext()) {
        copies += shapes.next().captured(0).remove(QLatin1String(" class=\"ColorScheme-Text\"")).replace(QLatin1String("currentColor"), accent.name());
    }
    const int end = svg.lastIndexOf(QLatin1String("</svg>"));
    if (copies.isEmpty() || end < 0) {
        return svg;
    }
    // (the copies in one group: tinged one by one, two shapes that overlap were tinged twice there)
    svg.insert(end, QStringLiteral("<g opacity=\"0.35\" data-ng-tinge=\"1\">") + copies + QStringLiteral("</g>"));
    return svg;
}

// writes the tinge into the themes' files, or takes it out; false if a file could not be written
bool ngTingeIcons(QWidget *parent, bool on)
{
    const QString own = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/icons/");
    const QColor accent = ngIconAccent();
    QStringList files;
    bool whole = true;
    for (QString dir : ngMonoIconDirs()) {
        if (!dir.startsWith(own)) {
            // a theme of the system's (a package): the user's own copy of it is the one written, and the one used
            const QString copy = own + QDir(dir).dirName();
            QDirIterator all(dir, QDir::Files, QDirIterator::Subdirectories);
            while (all.hasNext()) {
                const QString file = all.next(), target = copy + file.mid(dir.size());
                QDir().mkpath(QFileInfo(target).path());
                whole = (QFile::exists(target) || QFile::copy(file, target)) && whole;
            }
            dir = copy;
        }
        QDirIterator icons(dir + QStringLiteral("/scalable"), {QStringLiteral("*.svg")}, QDir::Files, QDirIterator::Subdirectories);
        while (icons.hasNext()) {
            files.append(icons.next());
        }
    }
    QProgressDialog wait(ngText("Colouring the icons again: a moment…", "Sto ricolorando le icone: un momento…"), QString(), 0, files.size(), parent);
    wait.setWindowTitle(ngText("Icons", "Icone"));
    wait.setWindowModality(Qt::WindowModal);
    wait.setMinimumDuration(0);
    wait.setValue(0);
    for (int i = 0; i < files.size(); ++i) {
        if (i % 20 == 0) {
            wait.setValue(i); // (lets the notice paint: the window is modal, nothing else is reached meanwhile)
        }
        QFile in(files.at(i));
        if (!in.open(QIODevice::ReadOnly)) {
            whole = false;
            continue;
        }
        const QString before = QString::fromUtf8(in.readAll());
        in.close();
        const QString after = ngTingedIcon(before, on, accent);
        if (after == before) {
            continue;
        }
        QSaveFile out(files.at(i)); // (beside and renamed: an application reading the icon never finds half a file)
        whole = out.open(QIODevice::WriteOnly) && out.write(after.toUtf8()) >= 0 && out.commit() && whole;
    }
    wait.setValue(files.size());
#if HAVE_QTDBUS
    // the applications that are open load their icons again
    QDBusMessage icons = QDBusMessage::createSignal(QStringLiteral("/KIconLoader"), QStringLiteral("org.kde.KIconLoader"), QStringLiteral("iconChanged"));
    icons << 0;
    QDBusConnection::sessionBus().send(icons);
    QDBusMessage message = QDBusMessage::createSignal(QStringLiteral("/KGlobalSettings"), QStringLiteral("org.kde.KGlobalSettings"), QStringLiteral("notifyChange"));
    message << 4 << 0; // (4: the icons changed)
    QDBusConnection::sessionBus().send(message);
#endif
    return whole;
}

// an opacity as the page shows it: the setting, or the preset of the scheme of now when the setting is automatic (-1)
int ngOpacityShown(int set, int dark, int light)
{
    return set < 0 ? (QApplication::palette().color(QPalette::Window).lightnessF() < 0.5 ? dark : light) : set;
}

void notifyStyleChanged()
{
#if HAVE_QTDBUS
    // KGlobalSettings: 2 is "the widget style changed", for the applications that are open
    QDBusMessage message = QDBusMessage::createSignal(QStringLiteral("/KGlobalSettings"), QStringLiteral("org.kde.KGlobalSettings"), QStringLiteral("notifyChange"));
    message << 2 << 0;
    QDBusConnection::sessionBus().send(message);
#endif
}
}

//* one of the two looks, as a tile with a small window drawn in it
// The look in use: the style follows the window decoration's theme first (a global theme sets only that), then its
// own setting; the page has to show the same one.
// Runs the tool that applies a colour scheme or an accent, and then tells KWin. KWin rebuilds the palette it hands
// to the window decorations only on a change notification of the colour file (KConfigWatcher): seen without one
// after a new accent, the lights of every title bar stayed in the old hue (blue beside a window lit in orange) until
// the next login. A key written and removed again, both with a notification, is that notice.
static QProcess *ngApplyColours(QObject *parent, const QString &program, const QStringList &arguments)
{
    auto *process = new QProcess(parent);
    QObject::connect(process, &QProcess::finished, process, [process] {
        auto notice = [] {
            auto config = KSharedConfig::openConfig(QStringLiteral("kdeglobals"));
            config->reparseConfiguration();
            auto general = config->group(QStringLiteral("General"));
            general.writeEntry("BreezeNGColoursApplied", true, KConfig::Notify);
            config->sync();
            general.deleteEntry("BreezeNGColoursApplied", KConfig::Notify);
            config->sync();
        };
        // (KWin first reads its configuration again, then gets the notice, and once more a little later: with the
        // notice alone it rebuilt the palette from what it had read before, one colour behind, and a colour had to be
        // clicked twice to show in the title bars)
        reloadKWin();
        QTimer::singleShot(500, qApp, notice);
        QTimer::singleShot(2000, qApp, notice);
        // The applications. plasma-apply-colorscheme sends KGlobalSettings' "the palette changed" some ten
        // milliseconds BEFORE it writes the colours (measured: the signal at .3265, the file at .3364): every
        // application reads the file on that signal and gets the colours of before, one accent behind, the lights of
        // its windows with them (blue, green, violet: bodies lit in green under title bars in violet). The same
        // signal again, now that the file is written
        auto palette = [] {
#if HAVE_QTDBUS
            QDBusMessage message = QDBusMessage::createSignal(QStringLiteral("/KGlobalSettings"), QStringLiteral("org.kde.KGlobalSettings"), QStringLiteral("notifyChange"));
            message << 0 << 0;
            QDBusConnection::sessionBus().send(message);
#endif
        };
        palette();
        QTimer::singleShot(600, qApp, palette);
        process->deleteLater();
    });
    QObject::connect(process, &QProcess::errorOccurred, process, &QObject::deleteLater);
    process->start(program, arguments);
    return process;
}

static bool ngCurrentAuroraLight()
{
    return KSharedConfig::openConfig(QStringLiteral("kwinrc"))->group(QStringLiteral("org.kde.kdecoration2")).readEntry("theme", QString()).endsWith(QLatin1String("Aurora Light"), Qt::CaseInsensitive);
}

static int ngCurrentLook()
{
    const QString theme = KSharedConfig::openConfig(QStringLiteral("kwinrc"))->group(QStringLiteral("org.kde.kdecoration2")).readEntry("theme", QString());
    if (theme.startsWith(QLatin1String("Breeze NG Aurora"), Qt::CaseInsensitive)) {
        return Breeze::StyleConfigData::Aurora;
    } else if (theme.compare(QLatin1String("Breeze NG Glass"), Qt::CaseInsensitive) == 0) {
        return Breeze::StyleConfigData::Glass;
    } else if (theme.compare(QLatin1String("Breeze NG Soft"), Qt::CaseInsensitive) == 0) {
        return Breeze::StyleConfigData::Soft;
    }
    return Breeze::StyleConfigData::variant();
}

class NgLookTile : public QAbstractButton
{
public:
    NgLookTile(bool glass, const QString &title, const QString &description, QWidget *parent, bool aurora = false)
        : QAbstractButton(parent)
        , m_glass(glass)
        , m_aurora(aurora)
        , m_title(title)
        , m_description(description)
    {
        setCheckable(true);
        setAutoExclusive(true);
        setCursor(Qt::PointingHandCursor);
        setMinimumSize(220, 236);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }
    QSize sizeHint() const override
    {
        return {280, 236};
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QPalette pal = palette();
        const QColor accent = ngAccent(pal);
        const bool dark = pal.color(QPalette::Window).lightness() < 128;
        QRectF tile = QRectF(rect()).adjusted(5, 5, -5, -5);
        // the tile, ringed in the accent when chosen
        if (isChecked()) {
            p.setPen(QPen(accent, 2.5));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(tile.adjusted(-2.5, -2.5, 2.5, 2.5), 15, 15);
        }
        p.setPen(QPen(dark ? QColor(255, 255, 255, 22) : QColor(0, 0, 0, 22), 1));
        p.setBrush(dark ? QColor(255, 255, 255, underMouse() ? 16 : 9) : QColor(0, 0, 0, underMouse() ? 12 : 6));
        p.drawRoundedRect(tile, 13, 13);
        // the picture: a desktop and a small window on it
        const QRectF picture = tile.adjusted(10, 10, -10, -80);
        QPainterPath clip;
        clip.addRoundedRect(picture, 10, 10);
        p.save();
        p.setClipPath(clip);
        QLinearGradient desk(picture.topLeft(), picture.bottomRight());
        desk.setColorAt(0, QColor(45, 74, 134));
        desk.setColorAt(1, QColor(106, 58, 124));
        p.fillRect(picture, desk);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 210, 120, 120));
        p.drawEllipse(QPointF(picture.right() - picture.width() * 0.2, picture.top() + picture.height() * 0.3), picture.height() * 0.22, picture.height() * 0.22);
        const QRectF window(picture.left() + picture.width() * 0.14, picture.top() + picture.height() * 0.16, picture.width() * 0.72, picture.height() * 0.74);
        p.setBrush(m_aurora ? QColor(30, 33, 39, 96) : m_glass ? QColor(30, 33, 39, 140) : QColor(35, 38, 44));
        p.setPen(m_glass && !m_aurora ? QPen(QColor(255, 255, 255, 50), 1) : QPen(Qt::NoPen));
        p.drawRoundedRect(window, 9, 9);
        if (m_aurora) {
            // Aurora: lights of the accent behind the glass, no rims
            QPainterPath inside;
            inside.addRoundedRect(window, 9, 9);
            p.save();
            p.setClipPath(inside, Qt::IntersectClip);
            const QColor glow = QColor::fromHslF(accent.hslHueF() < 0 ? 0.58 : accent.hslHueF(), accent.hslSaturationF() < 0.15 ? accent.hslSaturationF() : 0.8, 0.62);
            for (const auto &[centre, alpha] : {std::pair<QPointF, qreal>{window.topLeft(), 0.55}, std::pair<QPointF, qreal>{window.bottomRight(), 0.38}}) {
                QRadialGradient light(centre, window.width() * 0.6);
                QColor c = glow;
                c.setAlphaF(alpha);
                light.setColorAt(0, c);
                c.setAlphaF(0);
                light.setColorAt(1, c);
                p.fillRect(window, light);
            }
            p.restore();
        }
        const QRectF side(window.left() + 6, window.top() + 6, window.width() * 0.28, window.height() - 12);
        p.setPen(Qt::NoPen);
        p.setBrush(m_glass ? QColor(255, 255, 255, 22) : QColor(43, 47, 54));
        p.drawRoundedRect(side, 7, 7);
        const qreal x = side.right() + 10, w = window.right() - 10 - x;
        p.setBrush(QColor(255, 255, 255, 58));
        p.drawRoundedRect(QRectF(x, window.top() + 12, w * 0.7, 6), 3, 3);
        p.drawRoundedRect(QRectF(x, window.top() + 24, w * 0.5, 6), 3, 3);
        p.setBrush(accent);
        p.drawRoundedRect(QRectF(x, window.top() + 38, w * 0.46, 14), 7, 7);
        p.setBrush(QColor(255, 255, 255, 58));
        p.drawRoundedRect(QRectF(x, window.top() + 60, w * 0.6, 6), 3, 3);
        p.restore();
        // the name and what it is
        QFont bold = font();
        bold.setWeight(QFont::DemiBold);
        p.setFont(bold);
        p.setPen(pal.color(QPalette::WindowText));
        p.drawText(QRectF(tile.left() + 12, picture.bottom() + 8, tile.width() - 24, 20), Qt::AlignLeft | Qt::AlignVCenter, m_title);
        QColor dim = pal.color(QPalette::WindowText);
        dim.setAlphaF(0.65);
        p.setFont(font());
        p.setPen(dim);
        p.drawText(QRectF(tile.left() + 12, picture.bottom() + 28, tile.width() - 24, tile.bottom() - picture.bottom() - 30), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                   m_description);
    }
    void enterEvent(QEnterEvent *) override
    {
        update();
    }
    void leaveEvent(QEvent *) override
    {
        update();
    }

private:
    bool m_glass;
    bool m_aurora = false;
    QString m_title;
    QString m_description;
};

//* a window and a menu over a colourful desktop, as see-through as the sliders say
class NgOpacityPreview : public QWidget
{
public:
    explicit NgOpacityPreview(QWidget *parent)
        : QWidget(parent)
    {
        setMinimumHeight(170);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }
    void setOpacities(int window, int menu, bool glass)
    {
        m_window = window;
        m_menu = menu;
        m_glass = glass;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF area = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        QPainterPath clip;
        clip.addRoundedRect(area, 12, 12);
        p.setClipPath(clip);
        QLinearGradient desk(area.topLeft(), area.topRight());
        desk.setColorAt(0, QColor(44, 111, 176));
        desk.setColorAt(0.55, QColor(143, 63, 143));
        desk.setColorAt(1, QColor(224, 138, 74));
        p.fillRect(area, desk);
        // a few shapes, so that the transparency shows
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 70));
        p.drawEllipse(QPointF(area.width() * 0.28, area.height() * 0.45), 34, 34);
        p.drawEllipse(QPointF(area.width() * 0.66, area.height() * 0.62), 22, 22);
        // the window (opaque in Soft)
        const qreal windowAlpha = m_glass ? m_window / 100.0 : 1.0;
        const QRectF window(area.left() + area.width() * 0.06, area.top() + area.height() * 0.14, area.width() * 0.54, area.height() * 0.72);
        p.setBrush(QColor(30, 33, 39, qRound(255 * windowAlpha)));
        p.setPen(QPen(QColor(255, 255, 255, 38), 1));
        p.drawRoundedRect(window, 10, 10);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 64));
        const qreal widths[] = {0.6, 0.8, 0.45, 0.7};
        for (int i = 0; i < 4; ++i) {
            p.drawRoundedRect(QRectF(window.left() + 14, window.top() + 16 + i * 18, (window.width() - 28) * widths[i], 7), 3.5, 3.5);
        }
        // the menu
        const QStringList items{ngText("Open", "Apri"), ngText("Copy", "Copia"), ngText("Rename", "Rinomina"), ngText("Properties", "Proprietà")};
        const QFontMetricsF fm(font());
        const qreal itemHeight = fm.height() + 8;
        const QRectF menu(area.left() + area.width() * 0.52, area.top() + area.height() * 0.24, area.width() * 0.34, itemHeight * items.count() + 10);
        p.setBrush(QColor(22, 24, 29, qRound(255 * m_menu / 100.0)));
        p.setPen(QPen(QColor(255, 255, 255, 30), 1));
        p.drawRoundedRect(menu, 10, 10);
        for (int i = 0; i < items.count(); ++i) {
            const QRectF item(menu.left() + 5, menu.top() + 5 + i * itemHeight, menu.width() - 10, itemHeight);
            if (i == 1) {
                p.setPen(Qt::NoPen);
                p.setBrush(ngAccent(palette()));
                p.drawRoundedRect(item, 6, 6);
            }
            p.setPen(i == 1 ? QColor(6, 18, 26) : QColor(235, 237, 240));
            p.drawText(item.adjusted(9, 0, -9, 0), Qt::AlignLeft | Qt::AlignVCenter, items.at(i));
        }
    }

private:
    int m_window = 70;
    int m_menu = 100;
    bool m_glass = true;
};

//* one effect of KWin: whether it is there and on, what it does, where to get it
class NgEffectCard : public QFrame
{
public:
    NgEffectCard(const EffectInfo &info, QWidget *parent)
        : QFrame(parent)
        , m_info(info)
    {
        setFrameShape(QFrame::StyledPanel);
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(14, 12, 14, 12);
        layout->setSpacing(8);
        auto *head = new QHBoxLayout();
        auto *name = new QLabel(QStringLiteral("<b>%1</b>").arg(QLatin1String(info.name)), this);
        m_status = new QLabel(this);
        head->addWidget(name);
        head->addStretch();
        head->addWidget(m_status);
        layout->addLayout(head);
        auto *what = new QLabel(ngText(info.english, info.italian), this);
        what->setWordWrap(true);
        layout->addWidget(what);
        auto *buttons = new QHBoxLayout();
        m_effects = new QPushButton(QIcon::fromTheme(QStringLiteral("preferences-desktop-effects")), ngText("Desktop effects…", "Effetti del desktop…"), this);
        m_install = new QPushButton(QIcon::fromTheme(QStringLiteral("download")), ngText("How to install it", "Come installarlo"), this);
        auto *site = new QPushButton(QIcon::fromTheme(QStringLiteral("internet-services")), ngText("Project site", "Sito del progetto"), this);
        buttons->addWidget(m_effects);
        buttons->addWidget(m_install);
        buttons->addWidget(site);
        buttons->addStretch();
        layout->addLayout(buttons);
        connect(m_effects, &QPushButton::clicked, this, [] {
            QProcess::startDetached(QStringLiteral("systemsettings"), {QStringLiteral("kcm_kwin_effects")});
        });
        auto openSite = [this] {
            QDesktopServices::openUrl(QUrl(QString::fromLatin1(m_info.site)));
        };
        connect(m_install, &QPushButton::clicked, this, openSite);
        connect(site, &QPushButton::clicked, this, openSite);
        refresh();
    }
    void refresh()
    {
        const bool installed = effectInstalled(m_info.id);
        const bool enabled = installed && effectEnabled(m_info.id);
        const QString colour = enabled ? QStringLiteral("#4caf6a") : QStringLiteral("#e0a23d");
        const QString text = enabled ? ngText("On", "Attivo") : installed ? ngText("Installed, off", "Installato, spento") : ngText("Not installed", "Non installato");
        m_status->setText(QStringLiteral("<span style=\"color:%1;font-weight:600\">● %2</span>").arg(colour, text));
        m_install->setVisible(!installed);
        m_effects->setVisible(installed);
    }

private:
    EffectInfo m_info;
    QLabel *m_status = nullptr;
    QPushButton *m_effects = nullptr;
    QPushButton *m_install = nullptr;
};

namespace
{
QWidget *page(const QString &title, const QString &hint, QVBoxLayout **body)
{
    auto *widget = new QWidget();
    auto *layout = new QVBoxLayout(widget);
    layout->setContentsMargins(18, 12, 18, 12);
    layout->setSpacing(12);
    auto *heading = new QLabel(title, widget);
    QFont font = heading->font();
    font.setPointSizeF(font.pointSizeF() * 1.25);
    font.setWeight(QFont::DemiBold);
    heading->setFont(font);
    layout->addWidget(heading);
    if (!hint.isEmpty()) {
        auto *label = new QLabel(hint, widget);
        label->setWordWrap(true);
        label->setEnabled(false);
        layout->addWidget(label);
    }
    *body = layout;
    return widget;
}

QLabel *groupTitle(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    QFont font = label->font();
    font.setWeight(QFont::DemiBold);
    label->setFont(font);
    label->setContentsMargins(0, 8, 0, 0);
    return label;
}

QSlider *slider(int minimum, int maximum, QWidget *parent)
{
    auto *s = new QSlider(Qt::Horizontal, parent);
    s->setRange(minimum, maximum);
    return s;
}

QWidget *sliderRow(QSlider *s, QLabel *value, QWidget *parent)
{
    auto *row = new QWidget(parent);
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(s, 1);
    value->setMinimumWidth(80);
    value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    layout->addWidget(value);
    return row;
}
}

//__________________________________________________________________
StyleConfig::StyleConfig(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_nav = new QListWidget(this);
    m_nav->setFrameShape(QFrame::NoFrame);
    m_nav->setIconSize(QSize(22, 22));
    m_nav->setSpacing(2);
    m_nav->setFixedWidth(220);
    m_nav->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    m_nav->setMinimumHeight(7 * 40 + 12); // all the pages, never a scroll bar
    setMinimumSize(900, 560); // (the dialog scrolls the whole module: the pages need no scroll areas of their own)
    m_pages = new QStackedWidget(this);
    layout->addWidget(m_nav);
    layout->addWidget(m_pages, 1);

    auto add = [this](const QString &icon, const QString &name, QWidget *content) {
        auto *item = new QListWidgetItem(QIcon::fromTheme(icon), name, m_nav);
        item->setSizeHint(QSize(0, 36));
        m_pages->addWidget(content);
    };
    add(QStringLiteral("preferences-desktop-theme-global"), ngText("Look", "Aspetto"), pageLook());
    add(QStringLiteral("preferences-desktop-effects"), ngText("Transparency", "Trasparenza"), pageTransparency());
    add(QStringLiteral("preferences-desktop-color"), QStringLiteral("Aurora"), pageAurora());
    add(QStringLiteral("preferences-desktop"), ngText("Controls and animations", "Controlli e animazioni"), pageControls());
    add(QStringLiteral("window"), ngText("Windows", "Finestre"), pageWindows());
    add(QStringLiteral("kwin"), ngText("KWin effects", "Effetti di KWin"), pageEffects());
    add(QStringLiteral("help-about"), ngText("About", "Informazioni"), pageAbout());
    connect(m_nav, &QListWidget::currentRowChanged, m_pages, &QStackedWidget::setCurrentIndex);
    connect(m_nav, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row == 4) {
            refreshEffects(); // an effect may have been installed or switched on meanwhile
        }
    });
    // BREEZE_NG_SETTINGS_PAGE=0..5 opens on that page (screenshots, links from elsewhere)
    m_nav->setCurrentRow(qBound(0, qEnvironmentVariableIntValue("BREEZE_NG_SETTINGS_PAGE"), m_pages->count() - 1));
    // BREEZE_NG_SETTINGS_SWITCH=N: a moment after opening, go to page N, as a click would (to watch the selection move)
    if (qEnvironmentVariableIsSet("BREEZE_NG_SETTINGS_SWITCH")) {
        QTimer::singleShot(2500, this, [this] {
            m_nav->setCurrentRow(qBound(0, qEnvironmentVariableIntValue("BREEZE_NG_SETTINGS_SWITCH"), m_pages->count() - 1));
        });
    }

    load();
    // BREEZE_NG_SETTINGS_ICON_ACCENT=0 or 1: a moment after opening, the icons' tinge set so and applied (a check
    // without a click)
    if (qEnvironmentVariableIsSet("BREEZE_NG_SETTINGS_ICON_ACCENT")) {
        QTimer::singleShot(1500, this, [this] {
            m_iconAccent->setChecked(qEnvironmentVariableIntValue("BREEZE_NG_SETTINGS_ICON_ACCENT") != 0);
            save();
        });
    }
    // the first page is laid out before the dialog has its size: lay the whole module out again once it is shown
    QTimer::singleShot(0, this, [this] {
        m_nav->updateGeometry();
        if (this->layout()) {
            this->layout()->invalidate();
        }
    });
}

QWidget *StyleConfig::pageLook()
{
    QVBoxLayout *body = nullptr;
    QWidget *w = page(ngText("Look", "Aspetto"),
                      ngText("The look goes with the window decoration and the colours: choosing it here applies all three, as the global theme does.",
                             "La variante va insieme alla decorazione delle finestre e ai colori: scegliendola qui si applicano tutti e tre, come col tema globale."),
                      &body);
    auto *tiles = new QHBoxLayout();
    tiles->setSpacing(14);
    m_soft = new NgLookTile(false, QStringLiteral("Soft"), ngText("Solid, soft surfaces, without separator lines.", "Superfici piene e morbide, senza linee di separazione."), w);
    m_glass = new NgLookTile(true,
                             QStringLiteral("Glass"),
                             ngText("See-through windows and menus, with the desktop blurred behind.", "Finestre e menu trasparenti con la sfocatura del desktop dietro."),
                             w);
    m_aurora = new NgLookTile(true,
                              QStringLiteral("Aurora"),
                              ngText("Glass without rims, with lights of the accent colour behind the windows.",
                                     "Vetro senza bordi, con le luci del colore d'accento dietro le finestre."),
                              w,
                              true);
    tiles->addWidget(m_soft);
    tiles->addWidget(m_glass);
    tiles->addWidget(m_aurora);
    body->addLayout(tiles);
    // the accent colour: KDE's own (System Settings > Colours), one click away. It tints the selection, the sliders
    // and, in Aurora, the lights behind the windows. Applied at once.
    body->addWidget(groupTitle(ngText("Accent colour", "Colore d'accento"), w));
    {
        auto *row = new QHBoxLayout();
        row->setSpacing(10);
        static const char *const colours[] = {"#6a9bcc", "#0078d4", "#3eb4a0", "#62b86a", "#9676e0", "#e06ca0", "#e8843c", "#e2b93b", "#d9534f", "#8b9099"}; // (#0078d4: VS Code's blue; the last: a neutral grey)
        for (const char *hex : colours) {
            auto *swatch = new QToolButton(w);
            swatch->setFixedSize(28, 28);
            swatch->setCursor(Qt::PointingHandCursor);
            swatch->setAutoRaise(true);
            swatch->setToolTip(QString::fromLatin1(hex));
            QPixmap dot(44, 44);
            dot.fill(Qt::transparent);
            {
                QPainter dp(&dot);
                dp.setRenderHint(QPainter::Antialiasing);
                dp.setPen(Qt::NoPen);
                dp.setBrush(QColor(QString::fromLatin1(hex)));
                dp.drawEllipse(QRectF(4, 4, 36, 36));
            }
            swatch->setIcon(QIcon(dot));
            swatch->setIconSize(QSize(22, 22));
            const QString colour = QString::fromLatin1(hex);
            connect(swatch, &QToolButton::clicked, this, [this, colour] {
                tryAccent(colour); // (shown at once, kept at Apply)
            });
            row->addWidget(swatch);
        }
        // any other colour, from the colour dialog (the ten above are only the quick ones)
        auto *other = new QPushButton(QIcon::fromTheme(QStringLiteral("color-picker")), ngText("Other…", "Altro…"), w);
        other->setToolTip(ngText("Choose any colour as the accent", "Scegli un colore qualsiasi come accento"));
        connect(other, &QPushButton::clicked, this, [this] {
            const QColor picked = QColorDialog::getColor(palette().color(QPalette::Highlight), this, ngText("Accent colour", "Colore d'accento"));
            if (picked.isValid()) {
                tryAccent(picked.name());
            }
        });
        row->addSpacing(8);
        row->addWidget(other);
        auto *own = new QPushButton(ngText("The colour scheme's own", "Quello dello schema di colori"), w);
        connect(own, &QPushButton::clicked, this, [this] {
            tryAccent(QString()); // (the scheme's own colours)
        });
        row->addSpacing(8);
        row->addWidget(own);
        row->addStretch();
        body->addLayout(row);
    }
    // the one-colour icon themes with a tinge of the accent: their files are written again when this is applied
    m_iconAccent = new QCheckBox(ngText("A tinge of the accent on the one-colour icons (Aurora Pieno, Aurora Velo)", "Una punta dell'accento sulle icone a un colore (Aurora Pieno, Aurora Velo)"), w);
    m_iconAccent->setToolTip(ngText("The icons of the two themes are written again when you apply, also after a new accent picked here, which takes a moment.",
                                    "Le icone dei due temi vengono riscritte quando applichi, anche dopo un nuovo accento scelto qui: ci vuole un momento."));
    connect(m_iconAccent, &QCheckBox::toggled, this, &StyleConfig::updateChanged);
    body->addWidget(m_iconAccent);
    // the second light: the accent lights the top left and the bottom right corner, a second colour the top right
    body->addWidget(groupTitle(ngText("Second accent colour", "Colore d'accento secondario"), w));
    {
        auto *row = new QHBoxLayout();
        row->setSpacing(10);
        auto pick = [this](const QString &colour) {
            m_auroraSecond = colour;
            for (QAbstractButton *b : std::as_const(m_auroraSecondButtons)) {
                b->setChecked(b->property("colour").toString() == colour);
            }
            // applied at once, as the accent colour above it (it showed only after Apply, the accent at the click)
            StyleConfigData::setAuroraSecondAccent(m_auroraSecond);
            StyleConfigData::self()->save();
#if HAVE_QTDBUS
            QDBusConnection::sessionBus().send(
                QDBusMessage::createSignal(QStringLiteral("/BreezeStyle"), QStringLiteral("org.kde.Breeze.Style"), QStringLiteral("reparseConfiguration")));
#endif
            reloadKWin();
            updateChanged();
        };
        static const char *const colours[] = {"#6a9bcc", "#0078d4", "#3eb4a0", "#62b86a", "#9676e0", "#e06ca0", "#e8843c", "#e2b93b", "#d9534f", "#8b9099"}; // (#0078d4: VS Code's blue; the last: a neutral grey)
        for (const char *hex : colours) {
            auto *swatch = new QToolButton(w);
            swatch->setFixedSize(30, 30);
            swatch->setCursor(Qt::PointingHandCursor);
            swatch->setCheckable(true);
            swatch->setAutoRaise(true);
            swatch->setProperty("colour", QString::fromLatin1(hex));
            QPixmap dot(44, 44);
            dot.fill(Qt::transparent);
            {
                QPainter dp(&dot);
                dp.setRenderHint(QPainter::Antialiasing);
                dp.setPen(Qt::NoPen);
                dp.setBrush(QColor(QString::fromLatin1(hex)));
                dp.drawEllipse(QRectF(4, 4, 36, 36));
            }
            swatch->setIcon(QIcon(dot));
            swatch->setIconSize(QSize(22, 22));
            const QString colour = QString::fromLatin1(hex);
            connect(swatch, &QToolButton::clicked, this, [pick, colour] {
                pick(colour);
            });
            m_auroraSecondButtons.append(swatch);
            row->addWidget(swatch);
        }
        // any other colour: the button stays down while that colour is the one in use
        auto *otherSecond = new QPushButton(QIcon::fromTheme(QStringLiteral("color-picker")), ngText("Other…", "Altro…"), w);
        otherSecond->setCheckable(true);
        otherSecond->setProperty("colour", QStringLiteral("-"));
        connect(otherSecond, &QPushButton::clicked, this, [this, pick, otherSecond] {
            const QColor picked = QColorDialog::getColor(m_auroraSecond.isEmpty() ? palette().color(QPalette::Highlight) : QColor(m_auroraSecond), this,
                                                         ngText("Second accent colour", "Colore d'accento secondario"));
            if (picked.isValid()) {
                otherSecond->setProperty("colour", picked.name());
                pick(picked.name());
            } else {
                otherSecond->setChecked(otherSecond->property("colour").toString() == m_auroraSecond);
            }
        });
        m_auroraSecondButtons.append(otherSecond);
        row->addSpacing(8);
        row->addWidget(otherSecond);
        auto *automatic = new QPushButton(ngText("Next to the accent", "Vicina all'accento"), w);
        automatic->setCheckable(true);
        automatic->setProperty("colour", QString());
        connect(automatic, &QPushButton::clicked, this, [pick] {
            pick(QString());
        });
        m_auroraSecondButtons.append(automatic);
        row->addSpacing(8);
        row->addWidget(automatic);
        auto *vscode = new QPushButton(QStringLiteral("VS Code"), w);
        vscode->setToolTip(ngText("Accent #0078d4, second colour a neutral grey", "Accento #0078d4, colore secondario un grigio neutro"));
        connect(vscode, &QPushButton::clicked, this, [this, pick] {
            pick(QStringLiteral("#8b9099"));
            m_auroraAccentRight->setChecked(true); // the blue on the right, the grey on the left
            tryAccent(QStringLiteral("#0078d4"));
        });
        row->addWidget(vscode);
        row->addStretch();
        body->addLayout(row);
        m_auroraAccentRight = new QCheckBox(ngText("The accent's light on the right, the second colour on the left", "La luce dell'accento a destra, il colore secondario a sinistra"), w);
        connect(m_auroraAccentRight, &QCheckBox::toggled, this, &StyleConfig::updateChanged);
        body->addWidget(m_auroraAccentRight);
        auto *secondNote = new QLabel(ngText("In Aurora, the light in the top corner opposite the accent's. “VS Code”: VS Code's blue on the right with a neutral grey on the left.",
                                             "In Aurora, la luce nell'angolo in alto opposto a quella dell'accento. «VS Code»: il blu di VS Code a destra con un grigio neutro a sinistra."),
                                      w);
        secondNote->setEnabled(false);
        secondNote->setWordWrap(true);
        body->addWidget(secondNote);
    }
    body->addWidget(groupTitle(ngText("Together with the look", "Insieme alla variante"), w));
    m_applyDecoration = new QCheckBox(ngText("Also apply the Breeze NG window decoration", "Applica anche la decorazione delle finestre Breeze NG"), w);
    m_applyColours = new QCheckBox(ngText("Also apply the BreezeNG colour scheme", "Applica anche lo schema di colori BreezeNG"), w);
    body->addWidget(m_applyDecoration);
    body->addWidget(m_applyColours);
    body->addStretch();
    for (QAbstractButton *b : {static_cast<QAbstractButton *>(m_soft), static_cast<QAbstractButton *>(m_glass), static_cast<QAbstractButton *>(m_aurora), static_cast<QAbstractButton *>(m_applyDecoration),
                               static_cast<QAbstractButton *>(m_applyColours)}) {
        connect(b, &QAbstractButton::toggled, this, &StyleConfig::updateChanged);
    }
    return w;
}

QWidget *StyleConfig::pageTransparency()
{
    QVBoxLayout *body = nullptr;
    QWidget *w = page(ngText("Transparency", "Trasparenza"),
                      ngText("How see-through windows and menus are, and how much the desktop behind them is blurred. Windows are see-through in the Glass and Aurora looks; in Soft they are solid. "
                             "Without a blur effect in KWin the see-through parts show the desktop sharp: see “KWin effects”.",
                             "Quanto sono trasparenti finestre e menu, e quanto è sfocato il desktop dietro. Le finestre sono trasparenti negli aspetti Glass e Aurora; in Soft sono piene. "
                             "Senza un effetto di sfocatura in KWin le parti trasparenti mostrano il desktop nitido: vedi «Effetti di KWin»."),
                      &body);
    m_preview = new NgOpacityPreview(w);
    body->addWidget(m_preview);
    auto *form = new QFormLayout();
    m_windowOpacity = slider(30, 100, w);
    m_menuOpacity = slider(30, 100, w);
    m_windowOpacityValue = new QLabel(w);
    m_menuOpacityValue = new QLabel(w);
    // the window's opacity is kept per look (Glass and Aurora have their own): the row of the look chosen is shown
    m_auroraBody = slider(20, 100, w);
    m_auroraBodyValue = new QLabel(w);
    m_auroraBody->setToolTip(ngText("How opaque the window's glass is. Aurora Airy, the airier glass, is 22 less on a dark scheme.", "Quanto è opaco il vetro della finestra. Aurora Airy, il vetro più arioso, ne toglie 22 su uno schema scuro."));
    m_blurStrength = slider(1, 15, w);
    m_blurStrengthValue = new QLabel(w);
    m_blurStrength->setToolTip(ngText("KWin's blur: one strength for the whole desktop.", "La sfocatura di KWin: una sola intensità per tutto il desktop."));
    form->addRow(ngText("Window opacity", "Opacità delle finestre"), sliderRow(m_windowOpacity, m_windowOpacityValue, w));
    form->addRow(ngText("Window opacity", "Opacità delle finestre"), sliderRow(m_auroraBody, m_auroraBodyValue, w));
    // Aurora: the sidebar's own glass (Dolphin NG and the file dialog)
    m_auroraSidebar = slider(0, 100, w);
    m_auroraSidebarValue = new QLabel(w);
    m_auroraSidebar->setToolTip(ngText("The glass of the sidebar in Dolphin NG and in the file dialog, apart from the window's.", "Il vetro della barra laterale in Dolphin NG e nella finestra Apri/Salva, a parte da quello della finestra."));
    form->addRow(ngText("Sidebar opacity", "Opacità della barra laterale"), sliderRow(m_auroraSidebar, m_auroraSidebarValue, w));
    form->addRow(ngText("Menu opacity", "Opacità dei menu"), sliderRow(m_menuOpacity, m_menuOpacityValue, w));
    form->addRow(ngText("Blur", "Sfocatura"), sliderRow(m_blurStrength, m_blurStrengthValue, w));
    // a soft shadow around text on glass, so that it reads over a light or dark window behind
    m_textShadow = new QComboBox(w);
    m_textShadow->addItem(ngText("Never", "Mai"));
    m_textShadow->addItem(ngText("When the contrast may be low", "Quando il contrasto può essere basso"));
    m_textShadow->addItem(ngText("Always", "Sempre"));
    m_textShadow->setToolTip(ngText("A soft shadow of the opposite tone around text on glass, as macOS does, so that it stays readable over a light or dark window behind. "
                                    "What is behind cannot be seen: \"when the contrast may be low\" puts it where a white (or black) window behind would leave the text hard to read, given the glass's opacity.",
                                    "Un'ombra morbida di tono opposto intorno al testo sul vetro, come fa macOS, perché resti leggibile sopra una finestra chiara o scura. "
                                    "Ciò che sta dietro non si può vedere: «quando il contrasto può essere basso» la mette dove una finestra bianca (o nera) dietro renderebbe il testo poco leggibile, data l'opacità del vetro."));
    form->addRow(ngText("Text shadow", "Ombra del testo"), m_textShadow);
    connect(m_textShadow, &QComboBox::currentIndexChanged, this, &StyleConfig::updateChanged);
    m_transparencyForm = form;
    body->addLayout(form);
    auto *note = new QLabel(ngText("Menus also cover drop-down lists and tooltips. 100 % is solid.", "I menu comprendono anche gli elenchi a tendina e i suggerimenti. 100 % è pieno."), w);
    note->setEnabled(false);
    note->setWordWrap(true);
    body->addWidget(note);
    body->addStretch();
    for (QSlider *s : {m_windowOpacity, m_menuOpacity, m_auroraBody, m_auroraSidebar, m_blurStrength}) {
        connect(s, &QSlider::valueChanged, this, &StyleConfig::updateChanged);
    }
    return w;
}

QWidget *StyleConfig::pageAurora()
{
    QVBoxLayout *body = nullptr;
    QWidget *w = page(QStringLiteral("Aurora"),
                      ngText("What shapes the Aurora look: how much the surfaces on the glass stand out, the lights, the grain, the colour of selections. "
                             "How see-through the glass is and the blur are on “Transparency”. They apply when Aurora is the look chosen in “Look”.",
                             "Ciò che dà forma ad Aurora: quanto risaltano le superfici sul vetro, le luci, la grana, il colore delle selezioni. "
                             "Trasparenza del vetro e sfocatura sono in «Trasparenza». Valgono quando Aurora è la variante scelta in «Aspetto»."),
                      &body);
    // Aurora has its own: the glass of the window, the veil of what lies on it, the lights behind
    m_auroraGroup = new QWidget(w);
    {
        auto *group = new QVBoxLayout(m_auroraGroup);
        group->setContentsMargins(0, 0, 0, 0);
        group->addWidget(groupTitle(ngText("Glass", "Vetro"), m_auroraGroup));
        m_auroraLight = new QCheckBox(ngText("Aurora Airy: a lighter, airier glass (off: dark tones)", "Aurora Airy: un vetro più chiaro e arioso (spento: toni scuri)"), m_auroraGroup);
        group->addWidget(m_auroraLight);
        connect(m_auroraLight, &QCheckBox::toggled, this, &StyleConfig::updateChanged);
        m_auroraDim = new QCheckBox(ngText("Windows in the background dim their lights and title bar", "Le finestre in secondo piano attenuano luci e barra del titolo"), m_auroraGroup);
        group->addWidget(m_auroraDim);
        connect(m_auroraDim, &QCheckBox::toggled, this, &StyleConfig::updateChanged);
        m_auroraFull = new QCheckBox(ngText("Selections, the current tab and switched-on buttons in the full accent colour, with white text", "Selezioni, scheda corrente e pulsanti attivi nel colore d'accento pieno, con testo bianco"), m_auroraGroup);
        m_auroraFull->setToolTip(ngText("Off: a light sheet of the accent under the normal text.", "Disattivato: un velo leggero d'accento sotto il testo normale."));
        group->addWidget(m_auroraFull);
        connect(m_auroraFull, &QCheckBox::toggled, this, &StyleConfig::updateChanged);
        m_auroraCorners = new QCheckBox(ngText("Coloured lights in the corners of the window", "Luci colorate negli angoli della finestra"), m_auroraGroup);
        m_auroraCorners->setToolTip(ngText("The accent's lights from the corners of the glass. Off: an even sheet.", "Le luci dell'accento dagli angoli del vetro. Spento: un vetro uniforme."));
        group->addWidget(m_auroraCorners);
        connect(m_auroraCorners, &QCheckBox::toggled, this, &StyleConfig::updateChanged);
        m_accentTint = new QCheckBox(ngText("Text and light surfaces tinged by the accent", "Testi e superfici chiare con la tinta dell'accento"), m_auroraGroup);
        m_accentTint->setToolTip(ngText("The text leans to the accent's colour, and fields, buttons and panels of the light looks take a tinge of it (every Breeze NG look). On dark schemes the text stays white. Off: as the colour scheme has them.",
                                        "Il testo tende al colore d'accento, e campi, pulsanti e pannelli delle varianti chiare ne prendono una tinta (in ogni variante di Breeze NG). Sugli schemi scuri il testo resta bianco. Spento: come li dà lo schema di colori."));
        group->addWidget(m_accentTint);
        connect(m_accentTint, &QCheckBox::toggled, this, &StyleConfig::updateChanged);
        {
            auto *row = new QHBoxLayout();
            row->addWidget(new QLabel(ngText("Page titles:", "Titoli delle pagine:"), m_auroraGroup));
            m_accentText = new QComboBox(m_auroraGroup);
            m_accentText->addItem(ngText("As the text", "Come il testo"));
            m_accentText->addItem(ngText("In the accent", "Nel colore d'accento"));
            m_accentText->addItem(ngText("In an Aurora gradient", "Sfumati Aurora"));
            m_accentText->addItem(ngText("Aurora gradient, secondary titles too", "Sfumati anche i secondari"));
            m_accentText->setToolTip(ngText("The titles of pages (the large ones at the top) in the accent, or in a gradient from the accent to Aurora's second light. The last choice gives the gradient to the secondary titles too (sections, list headers, notifications' titles). The rest of the text stays as it is.",
                                            "I titoli delle pagine (quelli grandi in alto) nel colore d'accento, oppure sfumati dall'accento alla seconda luce di Aurora. L'ultima scelta dà la sfumatura anche ai titoli secondari (sezioni, intestazioni delle liste, titoli delle notifiche). Il resto del testo resta com'è."));
            row->addWidget(m_accentText);
            row->addStretch(1);
            group->addLayout(row);
            connect(m_accentText, &QComboBox::currentIndexChanged, this, &StyleConfig::updateChanged);
        }
        auto *aurora = new QFormLayout();
        m_auroraPanel = slider(0, 25, m_auroraGroup);
        m_auroraButton = slider(0, 25, m_auroraGroup);
        m_auroraLights = slider(0, 160, m_auroraGroup);
        m_auroraAccentStrength = slider(0, 200, m_auroraGroup);
        m_auroraSecondStrength = slider(0, 200, m_auroraGroup);
        m_auroraAccentStrengthValue = new QLabel(m_auroraGroup);
        m_auroraSecondStrengthValue = new QLabel(m_auroraGroup);
        m_auroraMenuAccent = slider(0, 60, m_auroraGroup);
        m_auroraMenuAccentValue = new QLabel(m_auroraGroup);
        m_auroraGrain = slider(0, 100, m_auroraGroup);
        m_auroraGrainValue = new QLabel(m_auroraGroup);
        m_auroraPanelValue = new QLabel(m_auroraGroup);
        m_auroraButtonValue = new QLabel(m_auroraGroup);
        m_auroraLightsValue = new QLabel(m_auroraGroup);
        aurora->addRow(ngText("Sidebar, cards, lists", "Barra laterale, schede, liste"), sliderRow(m_auroraPanel, m_auroraPanelValue, m_auroraGroup));
        aurora->addRow(ngText("Buttons and fields", "Pulsanti e campi"), sliderRow(m_auroraButton, m_auroraButtonValue, m_auroraGroup));
        aurora->addRow(ngText("Lights", "Luci"), sliderRow(m_auroraLights, m_auroraLightsValue, m_auroraGroup));
        aurora->addRow(ngText("Accent colour's light", "Luce del colore d'accento"), sliderRow(m_auroraAccentStrength, m_auroraAccentStrengthValue, m_auroraGroup));
        aurora->addRow(ngText("Second colour's light", "Luce del colore secondario"), sliderRow(m_auroraSecondStrength, m_auroraSecondStrengthValue, m_auroraGroup));
        aurora->addRow(ngText("Accent in the menus", "Accento nei menu"), sliderRow(m_auroraMenuAccent, m_auroraMenuAccentValue, m_auroraGroup));
        aurora->addRow(ngText("Grain", "Grana"), sliderRow(m_auroraGrain, m_auroraGrainValue, m_auroraGroup));
        m_auroraRing = new QComboBox(m_auroraGroup);
        m_auroraRing->addItem(ngText("Plain", "Tinta unita"));
        m_auroraRing->addItem(ngText("Aurora gradient", "Sfumati Aurora"));
        m_auroraRing->addItem(ngText("Gradient with a glow", "Sfumati con alone"));
        m_auroraRing->addItem(ngText("Ticks", "A tacche"));
        m_auroraRing->setToolTip(ngText("How rings are drawn: a dial's groove, System Monitor's gauges.", "Come si disegnano gli anelli: la corsa di una manopola, gli indicatori del Monitor di sistema."));
        aurora->addRow(ngText("Rings", "Anelli"), m_auroraRing);
        connect(m_auroraRing, &QComboBox::currentIndexChanged, this, &StyleConfig::updateChanged);
        // (from the Plasma style's own panel sheet, about 41 %: under it the setting had no effect)
        m_auroraPlasmaPanel = slider(40, 100, m_auroraGroup);
        m_auroraPlasmaPanelValue = new QLabel(m_auroraGroup);
        m_auroraPlasmaPanel->setToolTip(ngText("How dense Plasma's panel is: lower, more of the desktop shows through it, blurred. Plasma follows as soon as the settings are applied.",
                                               "Quanto è denso il pannello di Plasma: più basso, più si vede il desktop attraverso, sfocato. Plasma lo segue appena si applicano le impostazioni."));
        aurora->addRow(ngText("Plasma panel", "Pannello di Plasma"), sliderRow(m_auroraPlasmaPanel, m_auroraPlasmaPanelValue, m_auroraGroup));
        m_auroraFloatingPanel = new QCheckBox(ngText("Floating Plasma panel", "Pannello di Plasma flottante"), m_auroraGroup);
        m_auroraFloatingPanel->setToolTip(ngText("Plasma's panels stand apart from the screen edge, with round corners. Plasma follows as soon as the settings are applied; a panel you then change in Plasma's own settings is left as you set it.",
                                                 "I pannelli di Plasma stanno staccati dal bordo dello schermo, con gli angoli arrotondati. Plasma lo segue appena si applicano le impostazioni; un pannello che poi cambi dalle impostazioni di Plasma resta come lo hai messo."));
        aurora->addRow(QString(), m_auroraFloatingPanel);
        connect(m_auroraFloatingPanel, &QCheckBox::toggled, this, &StyleConfig::updateChanged);
        group->addLayout(aurora);
        auto *auroraNote = new QLabel(ngText("The two veils are equal by default, so that sidebar, cards, buttons and fields have one intensity. The grain hides the bands that faint gradients show on some screens.",
                                             "I due veli sono uguali in partenza, così barra laterale, schede, pulsanti e campi hanno la stessa intensità. La grana nasconde le bande che le sfumature tenui mostrano su certi schermi."),
                                      m_auroraGroup);
        auroraNote->setEnabled(false);
        auroraNote->setWordWrap(true);
        group->addWidget(auroraNote);
    }
    body->addWidget(m_auroraGroup);
    auto *defaults = new QPushButton(ngText("Aurora's defaults", "Valori predefiniti di Aurora"), w);
    connect(defaults, &QPushButton::clicked, this, [this] {
        // (the presets of the scheme, and automatic again: they follow a change of scheme)
        const bool darkNow = QApplication::palette().color(QPalette::Window).lightnessF() < 0.5;
        m_auroraBody->setValue(darkNow ? 60 : 40);
        m_auroraSidebar->setValue(darkNow ? 50 : 40);
        m_bodyAuto = m_sidebarAuto = true;
        m_auroraPanel->setValue(7);
        m_auroraButton->setValue(7);
        m_auroraLights->setValue(100);
        m_auroraAccentStrength->setValue(100);
        m_auroraSecondStrength->setValue(100);
        m_auroraMenuAccent->setValue(20);
        m_auroraGrain->setValue(30);
        m_auroraPlasmaPanel->setValue(45);
        m_auroraFloatingPanel->setChecked(true);
        m_auroraRing->setCurrentIndex(1);
        updateChanged();
    });
    auto *row = new QHBoxLayout();
    row->addWidget(defaults);
    row->addStretch();
    body->addLayout(row);
    body->addStretch();
    for (QSlider *s : {m_auroraPanel, m_auroraButton, m_auroraLights, m_auroraAccentStrength, m_auroraSecondStrength, m_auroraMenuAccent, m_auroraGrain, m_auroraPlasmaPanel}) {
        connect(s, &QSlider::valueChanged, this, &StyleConfig::updateChanged);
    }
    return w;
}

QWidget *StyleConfig::pageControls()
{
    QVBoxLayout *body = nullptr;
    QWidget *w = page(ngText("Controls and animations", "Controlli e animazioni"), QString(), &body);
    body->addWidget(groupTitle(ngText("Animations", "Animazioni"), w));
    m_animations = new QCheckBox(ngText("Animate the controls (buttons, switches, tabs)", "Anima i controlli (pulsanti, interruttori, schede)"), w);
    body->addWidget(m_animations);
    auto *speedForm = new QFormLayout();
    m_animationSpeed = slider(0, 4, w);
    m_animationSpeed->setPageStep(1);
    m_animationSpeedValue = new QLabel(w);
    speedForm->addRow(ngText("Speed", "Velocità"), sliderRow(m_animationSpeed, m_animationSpeedValue, w));
    body->addLayout(speedForm);
    m_transitions = new QCheckBox(ngText("Transitions between pages", "Transizioni tra le pagine"), w);
    body->addWidget(m_transitions);

    body->addWidget(groupTitle(ngText("Controls", "Controlli"), w));
    auto *form = new QFormLayout();
    m_mnemonics = new QComboBox(w);
    m_mnemonics->addItems({ngText("Never", "Mai"), ngText("While Alt is held", "Visibili tenendo premuto Alt"), ngText("Always", "Sempre visibili")});
    m_scrollTop = new QComboBox(w);
    m_scrollBottom = new QComboBox(w);
    for (QComboBox *c : {m_scrollTop, m_scrollBottom}) {
        c->addItems({ngText("None", "Nessuna"), ngText("One", "Una"), ngText("Two", "Due")});
    }
    form->addRow(ngText("Keyboard shortcuts (underlined letters)", "Scorciatoie da tastiera (lettere sottolineate)"), m_mnemonics);
    form->addRow(ngText("Scroll bar arrows at the top", "Frecce in cima alla barra di scorrimento"), m_scrollTop);
    form->addRow(ngText("Scroll bar arrows at the bottom", "Frecce in fondo alla barra di scorrimento"), m_scrollBottom);
    body->addLayout(form);
    m_centeredTabs = new QCheckBox(ngText("Centred tabs", "Schede centrate"), w);
    m_tickMarks = new QCheckBox(ngText("Tick marks on sliders", "Tacche sui cursori"), w);
    m_focusGlow = new QCheckBox(ngText("A glow inside the field or button that has the focus (otherwise a thin outline)",
                                       "Alone dentro il campo o il pulsante che ha il fuoco (altrimenti un contorno sottile)"),
                                w);
    m_menuJoin = new QCheckBox(ngText("A menu opened from a button joins it into one shape", "Il menu aperto da un pulsante si unisce al pulsante"), w);
    m_viewFocus = new QCheckBox(ngText("Focus indicator in lists", "Indicatore del fuoco nelle liste"), w);
    m_toolbarSeparators = new QCheckBox(ngText("Separators between toolbar items", "Separatori tra gli elementi delle barre degli strumenti"), w);
    for (QCheckBox *c : {m_centeredTabs, m_tickMarks, m_focusGlow, m_menuJoin, m_viewFocus, m_toolbarSeparators}) {
        body->addWidget(c);
    }
    body->addStretch();
    for (QCheckBox *c : {m_animations, m_transitions, m_centeredTabs, m_tickMarks, m_focusGlow, m_menuJoin, m_viewFocus, m_toolbarSeparators}) {
        connect(c, &QCheckBox::toggled, this, &StyleConfig::updateChanged);
    }
    connect(m_animationSpeed, &QSlider::valueChanged, this, &StyleConfig::updateChanged);
    for (QComboBox *c : {m_mnemonics, m_scrollTop, m_scrollBottom}) {
        connect(c, &QComboBox::currentIndexChanged, this, &StyleConfig::updateChanged);
    }
    return w;
}

QWidget *StyleConfig::pageWindows()
{
    QVBoxLayout *body = nullptr;
    QWidget *w = page(ngText("Windows", "Finestre"), QString(), &body);
    auto *form = new QFormLayout();
    m_drag = new QComboBox(w);
    m_drag->addItems({ngText("The title bar only", "Solo la barra del titolo"), ngText("Title bar, menu bar and toolbars", "Barra del titolo, barra dei menu e strumenti"),
                      ngText("Any empty area", "Qualsiasi area vuota")});
    m_shadowSize = new QComboBox(w);
    m_shadowSize->addItems({ngText("None", "Nessuna"), ngText("Small", "Piccola"), ngText("Medium", "Media"), ngText("Large", "Grande"), ngText("Very large", "Molto grande")});
    m_shadowStrength = slider(25, 255, w);
    m_shadowStrengthValue = new QLabel(w);
    form->addRow(ngText("Drag windows from", "Trascina la finestra da"), m_drag);
    form->addRow(ngText("Shadow of menus and tooltips", "Ombra di menu e suggerimenti"), m_shadowSize);
    form->addRow(ngText("Shadow strength", "Intensità dell'ombra"), sliderRow(m_shadowStrength, m_shadowStrengthValue, w));
    body->addLayout(form);
    body->addWidget(groupTitle(ngText("Panels and views", "Pannelli e viste"), w));
    m_dockFrame = new QCheckBox(ngText("Frame around dockable panels", "Cornice attorno ai pannelli agganciabili"), w);
    m_sideFrame = new QCheckBox(ngText("Frame around side panels", "Cornice attorno ai pannelli laterali"), w);
    m_branchLines = new QCheckBox(ngText("Branch lines in folder trees", "Rami negli alberi delle cartelle"), w);
    m_strongFocus = new QCheckBox(ngText("Strong highlight of the current menu item", "Evidenziazione netta della voce di menu corrente"), w);
    m_splitterProxy = new QCheckBox(ngText("Wider grab area for splitters", "Area di presa più larga per i divisori"), w);
    // (here, not on the Aurora page: the compact rows apply in every look)
    m_sidebarCompact = new QCheckBox(ngText("Compact rows in the sidebars of every application", "Righe compatte nelle barre laterali di tutte le applicazioni"), w);
    m_sidebarCompact->setToolTip(ngText("One line with a small icon, as the sidebar of Dolphin NG (which has its own): the lists of pages of settings windows, System Settings, side panels. Off: as each application has them.",
                                            "Una riga con un'icona piccola, come la barra laterale di Dolphin NG (che ha la sua): elenchi di pagine delle finestre di impostazioni, Impostazioni di sistema, pannelli laterali. Spento: come li ha ogni applicazione."));
    m_sidebarFlush = new QCheckBox(ngText("Sidebars against the window's edges", "Barre laterali attaccate ai bordi della finestra"), w);
    m_sidebarFlush->setToolTip(ngText("Aurora: the card of a sidebar reaches the side and the foot of its window, instead of standing a little inside them. Dolphin NG has its own option for its panels.",
                                      "Aurora: la scheda di una barra laterale arriva al lato e al fondo della finestra, invece di stare un po' all'interno. Dolphin NG ha la sua opzione per i suoi pannelli."));
    for (QCheckBox *c : {m_dockFrame, m_sideFrame, m_sidebarCompact, m_sidebarFlush, m_branchLines, m_strongFocus, m_splitterProxy}) {
        body->addWidget(c);
        connect(c, &QCheckBox::toggled, this, &StyleConfig::updateChanged);
    }
    body->addStretch();
    for (QComboBox *c : {m_drag, m_shadowSize}) {
        connect(c, &QComboBox::currentIndexChanged, this, &StyleConfig::updateChanged);
    }
    connect(m_shadowStrength, &QSlider::valueChanged, this, &StyleConfig::updateChanged);
    return w;
}

QWidget *StyleConfig::pageEffects()
{
    QVBoxLayout *body = nullptr;
    QWidget *w = page(ngText("KWin effects", "Effetti di KWin"),
                      ngText("The blur behind the see-through parts is not part of Breeze NG: it comes from a KWin effect of another project. Here you see whether "
                             "it is there and on, and whether KDE Rounded Corners is: that one gets in the way of Breeze NG's own round corners.",
                             "La sfocatura dietro alle parti trasparenti non è di Breeze NG: viene da un effetto di KWin di un altro progetto. Qui vedi se c'è e se è "
                             "attivo, e se lo è KDE Rounded Corners: quello intralcia gli angoli arrotondati che Breeze NG fa da sé."),
                      &body);
    m_blurCard = new NgEffectCard(blurEffect, w);
    m_cornersCard = new NgEffectCard(cornersEffect, w);
    body->addWidget(m_blurCard);
    body->addWidget(m_cornersCard);
    auto *note = new QLabel(ngText("They are external projects: the Breeze NG installer installs Better Blur DX only if you ask. For problems with them, "
                                   "refer to their repositories.",
                                   "Sono progetti esterni: l'installer di Breeze NG installa Better Blur DX solo se lo chiedi. Per problemi con loro, vale il loro "
                                   "repository."),
                            w);
    note->setWordWrap(true);
    note->setEnabled(false);
    body->addWidget(note);
    body->addStretch();
    return w;
}

QWidget *StyleConfig::pageAbout()
{
    QVBoxLayout *body = nullptr;
    QWidget *w = page(ngText("About", "Informazioni"), QString(), &body);
    auto *head = new QHBoxLayout();
    auto *icon = new QLabel(w);
    icon->setPixmap(QIcon::fromTheme(QStringLiteral("preferences-desktop-theme-global")).pixmap(64, 64));
    auto *text = new QLabel(QStringLiteral("<b style=\"font-size:large\">Breeze NG</b><br>%1")
                                .arg(ngText("Application style and window decoration · GPL-2.0-or-later · based on Breeze",
                                            "Stile delle applicazioni e decorazione delle finestre · GPL-2.0-or-later · basato su Breeze")),
                            w);
    text->setWordWrap(true);
    head->addWidget(icon);
    head->addWidget(text, 1);
    body->addLayout(head);
    auto *links = new QLabel(QStringLiteral("<a href=\"https://github.com/Morzilla/breeze-ng\">github.com/Morzilla/breeze-ng</a><br>"
                                            "<a href=\"https://github.com/Morzilla/dolphin-ng\">Dolphin NG</a><br>"
                                            "<a href=\"https://store.kde.org/p/2381557/\">KDE Store</a>"),
                             w);
    links->setOpenExternalLinks(true);
    body->addWidget(links);
    body->addWidget(groupTitle(ngText("Maintenance", "Manutenzione"), w));
    auto *buttons = new QHBoxLayout();
    auto *back = new QPushButton(QIcon::fromTheme(QStringLiteral("edit-undo")), ngText("Back to Breeze", "Torna a Breeze"), w);
    auto *reset = new QPushButton(QIcon::fromTheme(QStringLiteral("edit-reset")), ngText("Restore the defaults", "Ripristina le impostazioni predefinite"), w);
    buttons->addWidget(back);
    buttons->addWidget(reset);
    buttons->addStretch();
    body->addLayout(buttons);
    body->addStretch();
    connect(reset, &QPushButton::clicked, this, &StyleConfig::defaults);
    connect(back, &QPushButton::clicked, this, [this] {
        if (QMessageBox::question(this,
                                  ngText("Back to Breeze", "Torna a Breeze"),
                                  ngText("Switch the application style and the window decoration back to Breeze? Breeze NG stays installed.",
                                         "Rimettere Breeze come stile delle applicazioni e decorazione delle finestre? Breeze NG resta installato."))
            != QMessageBox::Yes) {
            return;
        }
        KSharedConfig::openConfig(QStringLiteral("kdeglobals"))->group(QStringLiteral("KDE")).writeEntry("widgetStyle", QStringLiteral("Breeze"), KConfig::Notify);
        auto kwin = KSharedConfig::openConfig(QStringLiteral("kwinrc"))->group(QStringLiteral("org.kde.kdecoration2"));
        kwin.writeEntry("library", QStringLiteral("org.kde.breeze"));
        kwin.writeEntry("theme", QStringLiteral("Breeze"));
        kwin.sync();
        KSharedConfig::openConfig(QStringLiteral("kdeglobals"))->sync();
        reloadKWin();
        notifyStyleChanged();
    });
    return w;
}

void StyleConfig::refreshEffects()
{
    if (m_blurCard) {
        m_blurCard->refresh();
    }
    if (m_cornersCard) {
        m_cornersCard->refresh();
    }
}

int StyleConfig::animationIndex() const
{
    // the speed nearest to the duration in the settings
    const int duration = StyleConfigData::animationsDuration();
    int best = 2;
    for (int i = 0; i < 5; ++i) {
        if (qAbs(animationDurations[i] - duration) < qAbs(animationDurations[best] - duration)) {
            best = i;
        }
    }
    return best;
}

//__________________________________________________________________
void StyleConfig::save()
{
    const int look = m_aurora->isChecked() ? StyleConfigData::Aurora : m_glass->isChecked() ? StyleConfigData::Glass : StyleConfigData::Soft;
    const bool variantChanged = ngCurrentLook() != look;
    StyleConfigData::setVariant(look);
    StyleConfigData::setWindowOpacity(m_windowOpacity->value());
    StyleConfigData::setTextShadow(m_textShadow->currentIndex());
    StyleConfigData::setMenuOpacity(m_menuOpacity->value());
    // (left where the scheme's preset puts them, they stay "automatic", -1, and follow a change of scheme; moved, they
    // are the user's)
    const bool darkNow = QApplication::palette().color(QPalette::Window).lightnessF() < 0.5;
    m_bodyAuto = m_bodyAuto && m_auroraBody->value() == (darkNow ? 60 : 40);
    m_sidebarAuto = m_sidebarAuto && m_auroraSidebar->value() == (darkNow ? 50 : 40);
    StyleConfigData::setAuroraBodyOpacity(m_bodyAuto ? -1 : m_auroraBody->value());
    StyleConfigData::setAuroraSidebarOpacity(m_sidebarAuto ? -1 : m_auroraSidebar->value());
    StyleConfigData::setAuroraPanelVeil(m_auroraPanel->value());
    StyleConfigData::setAuroraButtonVeil(m_auroraButton->value());
    StyleConfigData::setAuroraLights(m_auroraLights->value());
    StyleConfigData::setAuroraAccentStrength(m_auroraAccentStrength->value());
    StyleConfigData::setAuroraSecondStrength(m_auroraSecondStrength->value());
    StyleConfigData::setAuroraMenuAccent(m_auroraMenuAccent->value());
    StyleConfigData::setAuroraGrain(m_auroraGrain->value());
    StyleConfigData::setAuroraPlasmaPanel(m_auroraPlasmaPanel->value());
    StyleConfigData::setAuroraFloatingPanel(m_auroraFloatingPanel->isChecked());
    StyleConfigData::setAuroraRing(m_auroraRing->currentIndex());
    const bool secondChanged = StyleConfigData::auroraSecondAccent() != m_auroraSecond || StyleConfigData::auroraDimInactive() != m_auroraDim->isChecked()
        || StyleConfigData::auroraAccentRight() != m_auroraAccentRight->isChecked();
    StyleConfigData::setAuroraAccentRight(m_auroraAccentRight->isChecked());
    StyleConfigData::setAuroraDimInactive(m_auroraDim->isChecked());
    StyleConfigData::setAuroraFullSelection(m_auroraFull->isChecked());
    StyleConfigData::setAuroraCornerLights(m_auroraCorners->isChecked());
    StyleConfigData::setAccentTint(m_accentTint->isChecked());
    StyleConfigData::setAccentText(m_accentText->currentIndex());
    StyleConfigData::setSidebarCompact(m_sidebarCompact->isChecked());
    StyleConfigData::setSidebarFlush(m_sidebarFlush->isChecked());
    StyleConfigData::setAuroraSecondAccent(m_auroraSecond);
    const bool blurChanged = m_blurStrength->value() != blurStrength();
    if (blurChanged) {
        setBlurStrength(m_blurStrength->value());
    }
    // the window decoration draws the title bar with the same glass and lights
    const bool decorationChanged = blurChanged || secondChanged || m_auroraBody->value() != m_savedAuroraBody || m_auroraLights->value() != m_savedAuroraLights || m_auroraAccentStrength->value() != m_savedAccentStrength
        || m_auroraSecondStrength->value() != m_savedSecondStrength || m_auroraGrain->value() != m_savedAuroraGrain;
    m_savedAuroraGrain = m_auroraGrain->value();
    m_savedAuroraBody = m_auroraBody->value();
    m_savedAuroraLights = m_auroraLights->value();
    m_savedAccentStrength = m_auroraAccentStrength->value();
    m_savedSecondStrength = m_auroraSecondStrength->value();
    StyleConfigData::setAnimationsEnabled(m_animations->isChecked());
    StyleConfigData::setAnimationsDuration(animationDurations[qBound(0, m_animationSpeed->value(), 4)]);
    StyleConfigData::setStackedWidgetTransitionsEnabled(m_transitions->isChecked());
    StyleConfigData::setMnemonicsMode(m_mnemonics->currentIndex());
    StyleConfigData::setScrollBarSubLineButtons(m_scrollTop->currentIndex());
    StyleConfigData::setScrollBarAddLineButtons(m_scrollBottom->currentIndex());
    StyleConfigData::setTabBarDrawCenteredTabs(m_centeredTabs->isChecked());
    StyleConfigData::setSliderDrawTickMarks(m_tickMarks->isChecked());
    StyleConfigData::setFocusGlow(m_focusGlow->isChecked());
    StyleConfigData::setMenuJoin(m_menuJoin->isChecked());
    StyleConfigData::setViewDrawFocusIndicator(m_viewFocus->isChecked());
    StyleConfigData::setToolBarDrawItemSeparator(m_toolbarSeparators->isChecked());
    StyleConfigData::setWindowDragMode(m_drag->currentIndex());
    StyleConfigData::setShadowSize(m_shadowSize->currentIndex());
    StyleConfigData::setShadowStrength(m_shadowStrength->value());
    StyleConfigData::setDockWidgetDrawFrame(m_dockFrame->isChecked());
    StyleConfigData::setSidePanelDrawFrame(m_sideFrame->isChecked());
    StyleConfigData::setViewDrawTreeBranchLines(m_branchLines->isChecked());
    StyleConfigData::setMenuItemDrawStrongFocus(m_strongFocus->isChecked());
    StyleConfigData::setSplitterProxyEnabled(m_splitterProxy->isChecked());
    StyleConfigData::self()->save();

    // the choices of what goes with the look, remembered for next time
    auto settings = KSharedConfig::openConfig(QStringLiteral("breezengrc"))->group(QStringLiteral("Settings"));
    settings.writeEntry("ApplyDecoration", m_applyDecoration->isChecked());
    settings.writeEntry("ApplyColours", m_applyColours->isChecked());
    settings.sync();

    const QString variant = look == StyleConfigData::Aurora ? (m_auroraLight->isChecked() ? QStringLiteral("Aurora Light") : QStringLiteral("Aurora"))
        : look == StyleConfigData::Glass ? QStringLiteral("Glass")
                                         : QStringLiteral("Soft");
    if (m_applyDecoration->isChecked()) {
        // the look follows the decoration theme KWin was given: set it, or the choice above would not hold
        auto kwin = KSharedConfig::openConfig(QStringLiteral("kwinrc"))->group(QStringLiteral("org.kde.kdecoration2"));
        if (kwin.readEntry("library") != QLatin1String("org.kde.breezeng") || kwin.readEntry("theme") != QStringLiteral("Breeze NG ") + variant) {
            kwin.writeEntry("library", QStringLiteral("org.kde.breezeng"));
            kwin.writeEntry("theme", QStringLiteral("Breeze NG ") + variant);
            kwin.sync();
            reloadKWin();
        } else if (decorationChanged) {
            reloadKWin();
        }
    } else if (decorationChanged) {
        reloadKWin();
    }
    if (m_applyColours->isChecked() && variantChanged) {
        ngApplyColours(this, QStringLiteral("plasma-apply-colorscheme"), {QStringLiteral("BreezeNG")});
    }

#if HAVE_QTDBUS
    // emit dbus signal
    QDBusMessage message(
        QDBusMessage::createSignal(QStringLiteral("/BreezeStyle"), QStringLiteral("org.kde.Breeze.Style"), QStringLiteral("reparseConfiguration")));
    QDBusConnection::sessionBus().send(message);
#endif
    if (variantChanged) {
        notifyStyleChanged();
    }
    // the accent and the second colour tried in the page are kept from here on
    // (what was tried, not what the colours' file says at this moment: the tool that writes it may still be at work.
    // It is waited for, since the icons read the accent from that file)
    settleAccent();
    const bool newAccent = m_accentTried && m_triedAccent != m_savedAccent;
    if (m_accentTried) {
        m_savedAccent = m_triedAccent;
    }
    m_accentTried = false;
    m_savedSecond = m_auroraSecond;
    // (the icons: when the tick changed, when it stays on under a new accent, and when the last writing failed)
    if (m_iconAccent->isEnabled() && (m_iconAccent->isChecked() != m_savedIconAccent || ((newAccent || m_iconsStale) && m_savedIconAccent))) {
        m_iconsStale = !ngTingeIcons(this, m_iconAccent->isChecked());
        if (m_iconsStale) {
            QMessageBox::warning(this, ngText("Icons", "Icone"), ngText("Some icons could not be written. Apply again to retry.", "Alcune icone non si sono potute scrivere. Applica di nuovo per riprovare."));
        }
        m_savedIconAccent = ngIconsTinged();
        m_iconAccent->setChecked(m_savedIconAccent);
    }
    updateChanged();
}

//__________________________________________________________________
void StyleConfig::defaults()
{
    // the page shows the defaults, while the settings in memory go back to what is saved: compared with the defaults
    // themselves, the page matched them, said "nothing changed", and OK saved nothing (the old settings came back)
    const int savedGrain = m_savedAuroraGrain, savedBody = m_savedAuroraBody, savedLights = m_savedAuroraLights;
    const int savedAccent = m_savedAccentStrength, savedSecond = m_savedSecondStrength;
    const bool tried = m_accentTried; // (an accent on trial stays one: load() takes what it finds for applied)
    const QString accentBefore = m_savedAccent, secondBefore = m_savedSecond;
    StyleConfigData::self()->setDefaults();
    load();
    StyleConfigData::self()->load();
    m_accentTried = tried;
    m_savedAccent = accentBefore;
    m_savedSecond = secondBefore;
    m_savedAuroraGrain = savedGrain;
    m_savedAuroraBody = savedBody;
    m_savedAuroraLights = savedLights;
    m_savedAccentStrength = savedAccent;
    m_savedSecondStrength = savedSecond;
    // the look stays the one chosen (a global theme sets it); everything about it goes back to its defaults
    m_blurStrength->setValue(15); // KWin's own default
    m_applyDecoration->setChecked(true);
    m_applyColours->setChecked(true);
    updateChanged();
}

void StyleConfig::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    // System Settings' "Configure…" dialog (Application Style) has only OK, Cancel and Defaults: an Apply button saves
    // without closing it, as in the standalone settings
    if (m_applyButton || window() == this) {
        return;
    }
    const auto boxes = window()->findChildren<QDialogButtonBox *>();
    for (QDialogButtonBox *box : boxes) {
        if (box->button(QDialogButtonBox::Ok) && !box->button(QDialogButtonBox::Apply) && !isAncestorOf(box)) {
            m_applyButton = box->addButton(QDialogButtonBox::Apply);
            m_applyButton->setEnabled(false);
            connect(m_applyButton, &QAbstractButton::clicked, this, &StyleConfig::save);
            connect(this, &StyleConfig::changed, m_applyButton, &QWidget::setEnabled);
            updateChanged();
            break;
        }
    }
}

//__________________________________________________________________
// The tool that writes an accent, at work or done: the next step waits for it, so that two of them never write the
// colours in the wrong order (a restoration overtaken by the trial it undoes, a trial by a restoration)
void StyleConfig::settleAccent()
{
    if (m_accentProcess && m_accentProcess->state() != QProcess::NotRunning) {
        m_accentProcess->waitForFinished(5000);
    }
}

// accent: #rrggbb, or empty for the colour scheme's own colours
QProcess *StyleConfig::applyAccent(const QString &accent)
{
    settleAccent();
    auto config = KSharedConfig::openConfig(QStringLiteral("kdeglobals"));
    config->reparseConfiguration();
    auto general = config->group(QStringLiteral("General"));
    const QString scheme = general.readEntry("ColorScheme", QStringLiteral("BreezeNG"));
    if (accent.isEmpty()) {
        general.deleteEntry("AccentColor");
        general.deleteEntry("LastUsedCustomAccentColor");
        config->sync();
        // applying another scheme and then this one again makes Plasma rebuild the colours without the accent
        return ngApplyColours(this, QStringLiteral("sh"), {QStringLiteral("-c"), QStringLiteral("plasma-apply-colorscheme BreezeDark >/dev/null 2>&1; plasma-apply-colorscheme \"$0\""), scheme});
    }
    return ngApplyColours(this, QStringLiteral("plasma-apply-colorscheme"), {QStringLiteral("--accent-color"), accent, scheme});
}

// An accent picked in the page: shown at once on the whole desktop (there is no other way to show it), kept at Apply
void StyleConfig::tryAccent(const QString &accent)
{
    m_accentProcess = applyAccent(accent);
    m_triedAccent = accent;
    m_accentTried = true;
    updateChanged();
}

// An accent or a second colour tried and not applied: back to the ones of before (Reset, Cancel, the page left).
// leaving: the page is going, and the tool is started on its own (it would die with the page).
void StyleConfig::dropTrial(bool leaving)
{
    if (m_accentTried && m_triedAccent != m_savedAccent) {
        if (leaving) {
            settleAccent();
            ngPutAccentBack(m_savedAccent);
        } else {
            m_accentProcess = applyAccent(m_savedAccent);
        }
    }
    m_accentTried = false;
    if (StyleConfigData::auroraSecondAccent() != m_savedSecond) {
        StyleConfigData::setAuroraSecondAccent(m_savedSecond);
        StyleConfigData::self()->save();
#if HAVE_QTDBUS
        QDBusConnection::sessionBus().send(
            QDBusMessage::createSignal(QStringLiteral("/BreezeStyle"), QStringLiteral("org.kde.Breeze.Style"), QStringLiteral("reparseConfiguration")));
#endif
        reloadKWin();
    }
}

StyleConfig::~StyleConfig()
{
    dropTrial(true);
}

void StyleConfig::reset()
{
    // (the accent last applied stays the one to go back to: load() would take the colours' file as it is now, which
    // may still hold the accent that was on trial, the tool that puts the old one back being at work)
    const QString applied = m_savedAccent;
    dropTrial(false);
    // reparse configuration
    StyleConfigData::self()->load();

    load();
    m_savedAccent = applied;
}

//__________________________________________________________________
void StyleConfig::updateChanged()
{
    // the labels and the preview follow the controls
    m_windowOpacityValue->setText(QStringLiteral("%1 %").arg(m_windowOpacity->value()));
    m_menuOpacityValue->setText(QStringLiteral("%1 %").arg(m_menuOpacity->value()));
    m_auroraBodyValue->setText(QStringLiteral("%1 %").arg(m_auroraBody->value()));
    m_auroraPanelValue->setText(QStringLiteral("%1 %").arg(m_auroraPanel->value()));
    m_auroraButtonValue->setText(QStringLiteral("%1 %").arg(m_auroraButton->value()));
    m_auroraLightsValue->setText(QStringLiteral("%1 %").arg(m_auroraLights->value()));
    m_auroraAccentStrengthValue->setText(QStringLiteral("%1 %").arg(m_auroraAccentStrength->value()));
    m_auroraSecondStrengthValue->setText(QStringLiteral("%1 %").arg(m_auroraSecondStrength->value()));
    m_auroraMenuAccentValue->setText(QStringLiteral("%1 %").arg(m_auroraMenuAccent->value()));
    m_auroraGrainValue->setText(QStringLiteral("%1 %").arg(m_auroraGrain->value()));
    m_auroraPlasmaPanelValue->setText(QStringLiteral("%1 %").arg(m_auroraPlasmaPanel->value()));
    m_blurStrengthValue->setText(QString::number(m_blurStrength->value()));
    m_auroraGroup->setEnabled(m_aurora->isChecked());
    static const char *const speeds[][2] = {{"Very fast", "Molto veloce"}, {"Fast", "Veloce"}, {"Normal", "Normale"}, {"Slow", "Lenta"}, {"Very slow", "Molto lenta"}};
    const int speed = qBound(0, m_animationSpeed->value(), 4);
    m_animationSpeedValue->setText(ngText(speeds[speed][0], speeds[speed][1]));
    m_shadowStrengthValue->setText(QStringLiteral("%1 %").arg(qRound(m_shadowStrength->value() * 100.0 / 255.0)));
    m_animationSpeed->setEnabled(m_animations->isChecked());
    const bool aurora = m_aurora->isChecked(), glass = m_glass->isChecked() && !aurora;
    m_transparencyForm->setRowVisible(m_windowOpacity->parentWidget(), !aurora);
    m_transparencyForm->setRowVisible(m_auroraBody->parentWidget(), aurora);
    m_transparencyForm->setRowVisible(m_auroraSidebar->parentWidget(), aurora);
    m_auroraSidebarValue->setText(QStringLiteral("%1 %").arg(m_auroraSidebar->value()));
    m_windowOpacity->setEnabled(glass);
    m_blurStrength->setEnabled(glass || aurora);
    m_textShadow->setEnabled(glass || aurora);
    m_preview->setOpacities(aurora ? m_auroraBody->value() : m_windowOpacity->value(), m_menuOpacity->value(), glass || aurora);
    if (m_loading) {
        return;
    }

    const auto settings = KSharedConfig::openConfig(QStringLiteral("breezengrc"))->group(QStringLiteral("Settings"));
    const bool modified = (m_aurora->isChecked() ? StyleConfigData::Aurora : m_glass->isChecked() ? StyleConfigData::Glass : StyleConfigData::Soft) != ngCurrentLook()
        || m_applyDecoration->isChecked() != settings.readEntry("ApplyDecoration", true) || m_applyColours->isChecked() != settings.readEntry("ApplyColours", true)
        || m_windowOpacity->value() != StyleConfigData::windowOpacity() || m_menuOpacity->value() != StyleConfigData::menuOpacity()
        || m_auroraBody->value() != ngOpacityShown(StyleConfigData::auroraBodyOpacity(), 60, 40)
        || m_auroraSidebar->value() != ngOpacityShown(StyleConfigData::auroraSidebarOpacity(), 50, 40) || m_auroraPanel->value() != StyleConfigData::auroraPanelVeil()
        || m_auroraButton->value() != StyleConfigData::auroraButtonVeil() || m_auroraLights->value() != StyleConfigData::auroraLights()
        || m_auroraAccentStrength->value() != StyleConfigData::auroraAccentStrength() || m_auroraSecondStrength->value() != StyleConfigData::auroraSecondStrength()
        || m_auroraMenuAccent->value() != StyleConfigData::auroraMenuAccent()
        || m_auroraGrain->value() != StyleConfigData::auroraGrain() || m_auroraPlasmaPanel->value() != StyleConfigData::auroraPlasmaPanel() || m_auroraFloatingPanel->isChecked() != StyleConfigData::auroraFloatingPanel() || m_auroraRing->currentIndex() != StyleConfigData::auroraRing() || m_auroraSecond != StyleConfigData::auroraSecondAccent() || m_auroraDim->isChecked() != StyleConfigData::auroraDimInactive() || m_auroraAccentRight->isChecked() != StyleConfigData::auroraAccentRight() || m_auroraFull->isChecked() != StyleConfigData::auroraFullSelection() || m_auroraCorners->isChecked() != StyleConfigData::auroraCornerLights() || m_accentTint->isChecked() != StyleConfigData::accentTint() || m_accentText->currentIndex() != StyleConfigData::accentText() || m_sidebarCompact->isChecked() != StyleConfigData::sidebarCompact() || m_sidebarFlush->isChecked() != StyleConfigData::sidebarFlush() || (m_aurora->isChecked() && m_auroraLight->isChecked() != ngCurrentAuroraLight())
        || m_blurStrength->value() != blurStrength() || m_textShadow->currentIndex() != StyleConfigData::textShadow()
        || m_animations->isChecked() != StyleConfigData::animationsEnabled() || m_animationSpeed->value() != animationIndex()
        || m_transitions->isChecked() != StyleConfigData::stackedWidgetTransitionsEnabled() || m_mnemonics->currentIndex() != StyleConfigData::mnemonicsMode()
        || m_scrollTop->currentIndex() != StyleConfigData::scrollBarSubLineButtons() || m_scrollBottom->currentIndex() != StyleConfigData::scrollBarAddLineButtons()
        || m_centeredTabs->isChecked() != StyleConfigData::tabBarDrawCenteredTabs() || m_tickMarks->isChecked() != StyleConfigData::sliderDrawTickMarks()
        || m_focusGlow->isChecked() != StyleConfigData::focusGlow() || m_menuJoin->isChecked() != StyleConfigData::menuJoin()
        || m_viewFocus->isChecked() != StyleConfigData::viewDrawFocusIndicator() || m_toolbarSeparators->isChecked() != StyleConfigData::toolBarDrawItemSeparator()
        || m_drag->currentIndex() != StyleConfigData::windowDragMode() || m_shadowSize->currentIndex() != StyleConfigData::shadowSize()
        || m_shadowStrength->value() != StyleConfigData::shadowStrength() || m_dockFrame->isChecked() != StyleConfigData::dockWidgetDrawFrame()
        || m_sideFrame->isChecked() != StyleConfigData::sidePanelDrawFrame() || m_branchLines->isChecked() != StyleConfigData::viewDrawTreeBranchLines()
        || m_strongFocus->isChecked() != StyleConfigData::menuItemDrawStrongFocus() || m_splitterProxy->isChecked() != StyleConfigData::splitterProxyEnabled()
        || (m_iconAccent->isEnabled() && m_iconAccent->isChecked() != m_savedIconAccent) || m_accentTried || m_iconsStale || m_auroraSecond != m_savedSecond;
    Q_EMIT changed(modified);
}

//__________________________________________________________________
void StyleConfig::load()
{
    m_loading = true;
    const int look = ngCurrentLook();
    m_aurora->setChecked(look == StyleConfigData::Aurora);
    m_auroraLight->setChecked(ngCurrentAuroraLight());
    m_glass->setChecked(look == StyleConfigData::Glass);
    m_soft->setChecked(look == StyleConfigData::Soft);
    const auto settings = KSharedConfig::openConfig(QStringLiteral("breezengrc"))->group(QStringLiteral("Settings"));
    m_applyDecoration->setChecked(settings.readEntry("ApplyDecoration", true));
    m_applyColours->setChecked(settings.readEntry("ApplyColours", true));
    m_windowOpacity->setValue(StyleConfigData::windowOpacity());
    m_textShadow->setCurrentIndex(StyleConfigData::textShadow());
    m_menuOpacity->setValue(StyleConfigData::menuOpacity());
    m_bodyAuto = StyleConfigData::auroraBodyOpacity() < 0;
    m_sidebarAuto = StyleConfigData::auroraSidebarOpacity() < 0;
    m_auroraBody->setValue(ngOpacityShown(StyleConfigData::auroraBodyOpacity(), 60, 40));
    m_auroraSidebar->setValue(ngOpacityShown(StyleConfigData::auroraSidebarOpacity(), 50, 40));
    m_auroraPanel->setValue(StyleConfigData::auroraPanelVeil());
    m_auroraButton->setValue(StyleConfigData::auroraButtonVeil());
    m_auroraLights->setValue(StyleConfigData::auroraLights());
    m_auroraAccentStrength->setValue(StyleConfigData::auroraAccentStrength());
    m_auroraSecondStrength->setValue(StyleConfigData::auroraSecondStrength());
    m_auroraMenuAccent->setValue(StyleConfigData::auroraMenuAccent());
    m_auroraGrain->setValue(StyleConfigData::auroraGrain());
    m_auroraPlasmaPanel->setValue(StyleConfigData::auroraPlasmaPanel());
    m_auroraFloatingPanel->setChecked(StyleConfigData::auroraFloatingPanel());
    m_auroraRing->setCurrentIndex(qBound(0, StyleConfigData::auroraRing(), 3));
    m_auroraSecond = StyleConfigData::auroraSecondAccent();
    m_savedSecond = m_auroraSecond;
    m_savedAccent = ngSetAccent();
    m_accentTried = false;
    m_auroraDim->setChecked(StyleConfigData::auroraDimInactive());
    m_auroraAccentRight->setChecked(StyleConfigData::auroraAccentRight());
    m_auroraFull->setChecked(StyleConfigData::auroraFullSelection());
    m_auroraCorners->setChecked(StyleConfigData::auroraCornerLights());
    m_accentTint->setChecked(StyleConfigData::accentTint());
    m_accentText->setCurrentIndex(qBound(0, StyleConfigData::accentText(), 3));
    m_sidebarCompact->setChecked(StyleConfigData::sidebarCompact());
    m_sidebarFlush->setChecked(StyleConfigData::sidebarFlush());
    // (a colour of one's own, not among the quick ones: the "Other…" button stands for it)
    bool known = m_auroraSecond.isEmpty();
    for (QAbstractButton *b : std::as_const(m_auroraSecondButtons)) {
        known = known || (b->property("colour").toString() == m_auroraSecond && !qobject_cast<QPushButton *>(b));
    }
    for (QAbstractButton *b : std::as_const(m_auroraSecondButtons)) {
        if (!known && b->property("colour").toString() == QLatin1String("-")) {
            b->setProperty("colour", m_auroraSecond);
        }
    }
    for (QAbstractButton *b : std::as_const(m_auroraSecondButtons)) {
        b->setChecked(b->property("colour").toString() == m_auroraSecond);
    }
    m_savedAuroraGrain = m_auroraGrain->value();
    m_blurStrength->setValue(blurStrength());
    m_savedAuroraBody = m_auroraBody->value();
    m_savedAuroraLights = m_auroraLights->value();
    m_savedAccentStrength = m_auroraAccentStrength->value();
    m_savedSecondStrength = m_auroraSecondStrength->value();
    // (the icons' tinge is in the themes' files, not in the settings: read from there, and left alone by "Defaults")
    m_savedIconAccent = ngIconsTinged();
    m_iconAccent->setEnabled(!ngMonoIconDirs().isEmpty());
    m_iconAccent->setChecked(m_savedIconAccent);
    m_animations->setChecked(StyleConfigData::animationsEnabled());
    m_animationSpeed->setValue(animationIndex());
    m_transitions->setChecked(StyleConfigData::stackedWidgetTransitionsEnabled());
    m_mnemonics->setCurrentIndex(StyleConfigData::mnemonicsMode());
    m_scrollTop->setCurrentIndex(StyleConfigData::scrollBarSubLineButtons());
    m_scrollBottom->setCurrentIndex(StyleConfigData::scrollBarAddLineButtons());
    m_centeredTabs->setChecked(StyleConfigData::tabBarDrawCenteredTabs());
    m_tickMarks->setChecked(StyleConfigData::sliderDrawTickMarks());
    m_focusGlow->setChecked(StyleConfigData::focusGlow());
    m_menuJoin->setChecked(StyleConfigData::menuJoin());
    m_viewFocus->setChecked(StyleConfigData::viewDrawFocusIndicator());
    m_toolbarSeparators->setChecked(StyleConfigData::toolBarDrawItemSeparator());
    m_drag->setCurrentIndex(StyleConfigData::windowDragMode());
    m_shadowSize->setCurrentIndex(StyleConfigData::shadowSize());
    m_shadowStrength->setValue(StyleConfigData::shadowStrength());
    m_dockFrame->setChecked(StyleConfigData::dockWidgetDrawFrame());
    m_sideFrame->setChecked(StyleConfigData::sidePanelDrawFrame());
    m_branchLines->setChecked(StyleConfigData::viewDrawTreeBranchLines());
    m_strongFocus->setChecked(StyleConfigData::menuItemDrawStrongFocus());
    m_splitterProxy->setChecked(StyleConfigData::splitterProxyEnabled());
    m_loading = false;
    updateChanged();
}

}
