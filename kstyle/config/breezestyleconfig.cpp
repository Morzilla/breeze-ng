/*
 * SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
 * SPDX-FileCopyrightText: 2026 Morzilla
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "breezestyleconfig.h"

#include <cstdio>
#include "../../ng/ngcatalogue.h"

#include "../breeze.h"
#include "../config-breeze.h"
#include "breezesettings.h"
#include "breezestyleconfigdata.h"

#include <KCMultiDialog>

#include <KConfig>
#include <KConfigGroup>
#include <KPluginMetaData>
#include <KSharedConfig>
#if HAVE_KSERVICE
#include <KApplicationTrader>
#include <KService>
#endif

#include <QAbstractButton>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QColorDialog>
#include <QConicalGradient>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QFile>
#include <QFileInfo>
#include <QGraphicsOpacityEffect>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHash>
#include <QIcon>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QListWidget>
#include <QLockFile>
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
#include <QRadialGradient>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QComboBox>
#include <QEvent>
#include <QSlider>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <cmath>
#include <functional>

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
// The texts are written here in English and in Italian; the other languages are catalogues, po/<language>/breeze-ng.po
// (see ng/translations/README.md), looked up by the English text (NgCatalogue). Not KDE's i18n: that one wants its "%1"
// filled in by the same call, and these texts are used as they are, or filled in by QString::arg().
const NgCatalogue &ngCatalogue()
{
    static const NgCatalogue catalogue("breeze-ng", BREEZE_NG_LOCALEDIR);
    return catalogue;
}

// The texts must be written out in the call, or inside NG_TEXT where a table holds them: ng/translations/update.sh
// reads the source.
#define NG_TEXT(english) english
QString ngText(const char *english, const char *italian)
{
    return ngCatalogue().text(english, italian);
}

// the same, with a word on what it is about: for an English text that other languages say in two ways
QString ngTextc(const char *context, const char *english, const char *italian)
{
    return ngCatalogue().text(context, english, italian);
}

// a text that goes with a number, in the form that number asks for (a language may have more than two)
QString ngTextn(qint64 count, const char *one, const char *many, const char *oneItalian, const char *manyItalian)
{
    return ngCatalogue().text(count, one, many, oneItalian, manyItalian);
}

// the panels' look as the settings show it: 0 flat, 1 raised, 2 tinted ([Common] PanelLook, empty or unknown = flat)
int panelLookIndex(const QString &look)
{
    return look == QLatin1String("raised") ? 1 : look == QLatin1String("tinted") ? 2 : 0;
}

// how long an animation lasts, from fast to slow: the speed slider picks one
const int animationDurations[] = {40, 70, 100, 160, 250};

QColor ngAccent(const QPalette &palette)
{
    return palette.color(QPalette::Highlight);
}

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

void ngIconsChanged();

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
    ngIconsChanged();
    return whole;
}

// The outline icons in the accent, NeoLine Accent Light and NeoLine Accent Dark (make-accent.py of neoline-icons): the
// accent's hue, deeper than the accent in the theme for light looks, lighter in the one for dark looks. The colour is
// written in their files, the one of now in index.theme (X-NG-Accent): a new accent is that text put in the place of
// the old one. (An icon theme can ask for the scheme's highlight, but that is the colour under selected text: on the
// dark scheme a blue too dark for lines.)
const char *const accentIconThemes[] = {"NeoLine-Accent-Light", "NeoLine-Accent-Dark"};

// (the numbers of tones() in make-accent.py)
QColor ngIconTone(const QColor &accent, bool dark)
{
    const double saturation = accent.hslSaturationF();
    const double strength = saturation < 0.15 ? saturation : dark ? qBound(0.60, saturation * 1.6, 0.95) : qBound(0.45, saturation * 1.2, 0.80);
    return QColor::fromHslF(qMax(0.0f, accent.hslHueF()), strength, dark ? 0.87 : 0.35);
}

QString ngIconThemeDir(const char *theme)
{
    return QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("icons/") + QLatin1String(theme), QStandardPaths::LocateDirectory);
}

// The accent these icons go by: the one that was picked; with Breeze NG's own colours, its blue. (Not ngIconAccent's
// selection colour then: it is another blue in the light scheme than in the dark one, and the icons would have had to be
// written again at every change of look)
QColor ngOutlineAccent()
{
    // (a global theme writes the scheme's name in kdedefaults, a folder of its own: read with the rest of the cascade)
    const QString scheme = KConfig(QStringLiteral("kdeglobals"), KConfig::CascadeConfig).group(QStringLiteral("General")).readEntry("ColorScheme", QString());
    return ngSetAccent().isEmpty() && scheme.startsWith(QLatin1String("BreezeNG")) ? QColor(0x42, 0x80, 0xc0) : ngIconAccent();
}

// true when one of the two themes is here in another accent than this one
bool ngAccentIconsStale(const QColor &accent)
{
    for (const char *theme : accentIconThemes) {
        const QString dir = ngIconThemeDir(theme);
        if (dir.isEmpty()) {
            continue;
        }
        const QString now = KConfig(dir + QStringLiteral("/index.theme"), KConfig::SimpleConfig).group(QStringLiteral("Icon Theme")).readEntry("X-NG-Accent", QString());
        const QColor is(now), wanted = ngIconTone(accent, QLatin1String(theme).endsWith(QLatin1String("Dark")));
        // (a step or two apart is the script's rounding against this one's)
        if (!now.isEmpty() && is.isValid() && qMax(qAbs(is.red() - wanted.red()), qMax(qAbs(is.green() - wanted.green()), qAbs(is.blue() - wanted.blue()))) > 2) {
            return true;
        }
    }
    return false;
}

// the applications that are open load their icons again
void ngIconsChanged()
{
#if HAVE_QTDBUS
    QDBusMessage icons = QDBusMessage::createSignal(QStringLiteral("/KIconLoader"), QStringLiteral("org.kde.KIconLoader"), QStringLiteral("iconChanged"));
    icons << 0;
    QDBusConnection::sessionBus().send(icons);
    QDBusMessage message = QDBusMessage::createSignal(QStringLiteral("/KGlobalSettings"), QStringLiteral("org.kde.KGlobalSettings"), QStringLiteral("notifyChange"));
    message << 4 << 0; // (4: the icons changed)
    QDBusConnection::sessionBus().send(message);
#endif
}

// One theme to write again: where it is now, and what becomes of each file (its path in the theme, its text)
struct NgIconWork {
    QString name;
    QString from;
    std::function<QByteArray(const QString &, const QByteArray &)> change;
};

bool ngRemoveTheme(const QString &dir)
{
    return QFileInfo(dir).isSymLink() ? QFile::remove(dir) : !QFileInfo::exists(dir) || QDir(dir).removeRecursively();
}

// Writes themes again in the user's folder (one of the system's: the user's own copy of it is the one used from then on).
// Each is made whole beside, in a folder no program looks in, and takes the place of the old one only when every file of
// it is there: after a write that failed the theme is the one of before, and the next time does it all again.
// (no waiting for the disk, as QSaveFile does: that is a minute for these thousands of files)
bool ngRewriteThemes(QWidget *parent, const QString &notice, const QList<NgIconWork> &themes)
{
    const QString own = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/icons/");
    QList<QStringList> files;
    int count = 0;
    for (const NgIconWork &theme : themes) {
        QStringList inside;
        QDirIterator all(theme.from, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
        while (all.hasNext()) {
            inside.append(all.next().mid(theme.from.size() + 1));
        }
        count += inside.size();
        files.append(inside);
    }
    QProgressDialog wait(notice, QString(), 0, count, parent);
    wait.setWindowTitle(ngText("Icons", "Icone"));
    wait.setWindowModality(Qt::WindowModal);
    wait.setMinimumDuration(0);
    wait.setValue(0);
    bool whole = true;
    int done = 0;
    for (int i = 0; i < themes.size(); ++i) {
        const NgIconWork &theme = themes.at(i);
        const QString target = own + theme.name, fresh = own + QLatin1Char('.') + theme.name + QStringLiteral(".ng-new"), old = own + QLatin1Char('.') + theme.name + QStringLiteral(".ng-old");
        bool good = files.at(i).contains(QLatin1String("index.theme")) && ngRemoveTheme(fresh);
        for (const QString &file : files.at(i)) {
            if (done++ % 100 == 0) {
                wait.setValue(done);
            }
            if (!good) {
                continue;
            }
            QFile in(theme.from + QLatin1Char('/') + file);
            const QString to = fresh + QLatin1Char('/') + file;
            good = in.open(QIODevice::ReadOnly) && QDir().mkpath(QFileInfo(to).path());
            if (good) {
                const QByteArray before = in.readAll(), text = theme.change(file, before);
                QFile out(to);
                good = in.error() == QFileDevice::NoError && out.open(QIODevice::WriteOnly) && out.write(text) == text.size() && out.flush();
            }
        }
        // (the old one aside, then the new one in its place; if that fails the old one goes back)
        if (good && ngRemoveTheme(old)) {
            const QFileInfo now(target);
            const bool there = now.exists() || now.isSymLink();
            good = !there || QFile::rename(target, old);
            if (good && !QFile::rename(fresh, target)) {
                good = false;
                if (there) {
                    QFile::rename(old, target);
                }
            }
            if (good) {
                ngRemoveTheme(old);
            }
        } else {
            good = false;
        }
        if (!good) {
            ngRemoveTheme(fresh);
        }
        whole = whole && good;
    }
    wait.setValue(count);
    ngIconsChanged();
    return whole;
}

// One window of the settings at a time writes the themes: another one would put back what this one has just changed
bool ngLockIcons(QLockFile &lock)
{
    QDir().mkpath(QFileInfo(lock.fileName()).path());
    lock.setStaleLockTime(60000);
    return lock.tryLock(15000);
}

QString ngIconsLockName()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/icons/.breeze-ng.lock");
}

// writes the two themes in this accent; false if a file could not be written
bool ngAccentIcons(QWidget *parent, const QColor &accent)
{
    QLockFile lock(ngIconsLockName());
    if (!ngLockIcons(lock)) {
        return false;
    }
    QList<NgIconWork> themes;
    for (const char *theme : accentIconThemes) {
        const QString dir = ngIconThemeDir(theme);
        if (dir.isEmpty()) {
            continue;
        }
        const QByteArray before = KConfig(dir + QStringLiteral("/index.theme"), KConfig::SimpleConfig).group(QStringLiteral("Icon Theme")).readEntry("X-NG-Accent", QString()).toLatin1();
        const QByteArray after = ngIconTone(accent, QLatin1String(theme).endsWith(QLatin1String("Dark"))).name().toLatin1();
        if (before.size() != 7 || before == after) {
            continue;
        }
        themes.append({QLatin1String(theme), dir, [before, after](const QString &, const QByteArray &text) {
                           return QByteArray(text).replace(before, after);
                       }});
    }
    return themes.isEmpty() || ngRewriteThemes(parent, ngText("Colouring the icons again: a moment…", "Sto ricolorando le icone: un momento…"), themes);
}

// The corners of the NeoLine and Aurora icons: as drawn, or rounder in three steps. The themes carry a table, round.json
// (make-smooth.py of neoline-icons): each shape that changes, as drawn and at the three steps. A theme is taken to a step
// by putting one in the place of the other, from whichever step it is at; index.theme says which (X-NG-Round).
const char *const roundIconThemes[] = {"NeoLine", "NeoLine-White", "NeoLine-Yellow", "NeoLine-Accent-Light", "NeoLine-Accent-Dark",
                                       "Aurora-Filo", "Aurora-Vetro", "Aurora-Gemma", "Aurora-Pieno", "Aurora-Velo"};

// a theme's table, empty when it has none (icons of before it)
QString ngRoundTable(const char *theme)
{
    return QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("icons/") + QLatin1String(theme) + QStringLiteral("/round.json"));
}

int ngIconRound(const QString &dir)
{
    return qBound(0, KConfig(dir + QStringLiteral("/index.theme"), KConfig::SimpleConfig).group(QStringLiteral("Icon Theme")).readEntry("X-NG-Round", 0), 3);
}

// the step of the theme in use, or of the first one here when another theme is in use; -1 when none can be changed
int ngIconsRound()
{
    const QString used = KConfig(QStringLiteral("kdeglobals"), KConfig::CascadeConfig).group(QStringLiteral("Icons")).readEntry("Theme", QString());
    QString first;
    for (const char *theme : roundIconThemes) {
        if (!ngRoundTable(theme).isEmpty() && (first.isEmpty() || used == QLatin1String(theme))) {
            first = ngIconThemeDir(theme);
        }
    }
    return first.isEmpty() ? -1 : ngIconRound(first);
}

// each shape of a table, at any step, and what it is at this one
QHash<QByteArray, QByteArray> ngRoundShapes(const QString &file, int step)
{
    QHash<QByteArray, QByteArray> shapes;
    QFile table(file);
    if (!table.open(QIODevice::ReadOnly)) {
        return shapes;
    }
    const QJsonArray rows = QJsonDocument::fromJson(table.readAll()).array();
    for (const QJsonValue &value : rows) {
        const QJsonArray row = value.toArray();
        const QByteArray wanted = row.at(step).toString().toLatin1();
        if (row.size() != 4 || wanted.isEmpty()) {
            return {};
        }
        for (const QJsonValue &shape : row) {
            shapes.insert(shape.toString().toLatin1(), wanted);
        }
    }
    return shapes;
}

QByteArray ngRoundFile(const QString &file, const QByteArray &before, int step, const QHash<QByteArray, QByteArray> &shapes)
{
    if (file == QLatin1String("index.theme")) {
        static const QRegularExpression said(QStringLiteral("^X-NG-Round=.*\\n"), QRegularExpression::MultilineOption);
        QString text = QString::fromUtf8(before);
        text.remove(said);
        if (step > 0) {
            text.replace(QLatin1String("[Icon Theme]\n"), QStringLiteral("[Icon Theme]\nX-NG-Round=%1\n").arg(step));
        }
        return text.toUtf8();
    }
    if (!file.endsWith(QLatin1String(".svg"))) {
        return before;
    }
    QByteArray after;
    qsizetype done = 0;
    for (qsizetype at = before.indexOf(" d=\""); at >= 0; at = before.indexOf(" d=\"", at)) {
        at += 4;
        const qsizetype end = before.indexOf('"', at);
        if (end < 0) {
            break;
        }
        const auto shape = shapes.constFind(before.mid(at, end - at));
        if (shape != shapes.constEnd()) {
            after += before.mid(done, at - done) + shape.value();
            done = end;
        }
        at = end;
    }
    return after + before.mid(done);
}

// takes every one of these themes to a step; false if a file could not be written
bool ngRoundIcons(QWidget *parent, int step)
{
    QLockFile lock(ngIconsLockName());
    if (!ngLockIcons(lock)) {
        return false;
    }
    QList<NgIconWork> themes;
    for (const char *theme : roundIconThemes) {
        const QString dir = ngIconThemeDir(theme), table = ngRoundTable(theme);
        if (dir.isEmpty() || table.isEmpty() || ngIconRound(dir) == step) {
            continue;
        }
        const QHash<QByteArray, QByteArray> shapes = ngRoundShapes(table, step);
        if (shapes.isEmpty()) {
            return false;
        }
        themes.append({QLatin1String(theme), dir, [step, shapes](const QString &file, const QByteArray &text) {
                           return ngRoundFile(file, text, step, shapes);
                       }});
    }
    return themes.isEmpty() || ngRewriteThemes(parent, ngText("Drawing the corners of the icons again: a moment…", "Sto ridisegnando gli angoli delle icone: un momento…"), themes);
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

// Aurora Airy, the lighter glass. As the style, the decoration and the Kirigami plugin read it: from the name of the
// decoration's theme when that names a Breeze NG look ("Breeze NG Aurora Light"), otherwise from the settings
// (breezengrc [Common] AuroraAiry, beside Variant: another decoration is in use and its theme's name is not ours).
static bool ngCurrentAuroraLight()
{
    const QString theme = KSharedConfig::openConfig(QStringLiteral("kwinrc"))->group(QStringLiteral("org.kde.kdecoration2")).readEntry("theme", QString());
    if (theme.startsWith(QLatin1String("Breeze NG Aurora"), Qt::CaseInsensitive)) {
        return theme.endsWith(QLatin1String("Aurora Light"), Qt::CaseInsensitive);
    } else if (theme.compare(QLatin1String("Breeze NG Glass"), Qt::CaseInsensitive) == 0 || theme.compare(QLatin1String("Breeze NG Soft"), Qt::CaseInsensitive) == 0) {
        return false;
    }
    return Breeze::StyleConfigData::variant() == Breeze::StyleConfigData::Aurora && Breeze::StyleConfigData::auroraAiry();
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

//__________________________________________________________________
// What the pages are made of: sections with a title, rows with a label, a description and a control, switches,
// segmented choices, and tiles with a small picture for the choices that are better seen than read.
namespace
{
//* the text colour, as faint as said: lines, sheets and the shapes of the small pictures, on dark and light schemes
QColor ngInk(const QPalette &palette, qreal alpha)
{
    QColor colour = palette.color(QPalette::WindowText);
    colour.setAlphaF(alpha);
    return colour;
}

//* the colour of Aurora's lights for an accent (one with next to no colour stays as it is)
QColor ngGlow(const QColor &accent, qreal hueShift = 0)
{
    const qreal hue = accent.hslHueF() < 0 ? 0.58 : accent.hslHueF();
    return QColor::fromHslF(std::fmod(hue + hueShift, 1.0), accent.hslSaturationF() < 0.15 ? accent.hslSaturationF() : 0.8, 0.62);
}

//* the second light's colour: the one set, or the hue next to the accent's
QColor ngSecondGlow(const QColor &accent, const QString &second)
{
    return second.isEmpty() ? ngGlow(accent, 0.17) : QColor(second);
}

using NgPicture = std::function<void(QPainter &, const QRectF &, const QPalette &)>;

void ngPaintDesk(QPainter &p, const QRectF &area)
{
    QLinearGradient desk(area.topLeft(), area.bottomRight());
    desk.setColorAt(0, QColor(58, 90, 120));
    desk.setColorAt(0.6, QColor(122, 79, 109));
    desk.setColorAt(1, QColor(201, 138, 90));
    p.fillRect(area, desk);
}

//* a few lines of text, as bars
void ngPaintBars(QPainter &p, const QRectF &area, int count, const QColor &colour, qreal height = 5, qreal step = 10)
{
    static const qreal widths[] = {0.70, 0.52, 0.60, 0.40};
    p.setPen(Qt::NoPen);
    p.setBrush(colour);
    for (int i = 0; i < count; ++i) {
        p.drawRoundedRect(QRectF(area.left(), area.top() + i * step, area.width() * widths[i % 4], height), height / 2, height / 2);
    }
}

//* Aurora's lights in a small window: the accent's at the top on one side and at the bottom right, the second
//* colour's at the top on the other side
void ngPaintLights(QPainter &p, const QRectF &window, const QColor &accent, const QColor &second, qreal accentStrength, qreal secondStrength, bool accentRight)
{
    struct Light {
        QPointF centre;
        QColor colour;
        qreal alpha;
        qreal reach;
    };
    const QPointF accentCorner = accentRight ? window.topRight() : window.topLeft(), secondCorner = accentRight ? window.topLeft() : window.topRight();
    const Light lights[] = {{accentCorner, accent, 0.75 * accentStrength, 0.62}, {secondCorner, second, 0.60 * secondStrength, 0.55}, {window.bottomRight(), accent, 0.40 * accentStrength, 0.50}};
    for (const Light &light : lights) {
        QRadialGradient gradient(light.centre, window.width() * light.reach);
        QColor colour = light.colour;
        colour.setAlphaF(qBound(0.0, light.alpha, 1.0));
        gradient.setColorAt(0, colour);
        colour.setAlphaF(0);
        gradient.setColorAt(1, colour);
        p.fillRect(window, gradient);
    }
}

//* the three buttons of a small window, at the right of its top
void ngPaintWindowButtons(QPainter &p, const QRectF &window)
{
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 140));
    for (int i = 0; i < 3; ++i) {
        p.drawEllipse(QPointF(window.right() - 8 - i * 8, window.top() + 7), 2.5, 2.5);
    }
}

//* a look: a window over a desktop. 0 Soft, 1 Glass, 2 Aurora, 3 Aurora Airy
NgPicture ngLookPicture(int kind)
{
    return [kind](QPainter &p, const QRectF &area, const QPalette &palette) {
        ngPaintDesk(p, area);
        static const QColor sheets[] = {QColor(46, 50, 62), QColor(34, 38, 52, 140), QColor(24, 27, 40, 158), QColor(60, 66, 90, 102)};
        p.setPen(Qt::NoPen);
        p.setBrush(sheets[qBound(0, kind, 3)]);
        p.drawRect(area);
        if (kind >= 2) {
            const QColor accent = ngAccent(palette);
            ngPaintLights(p, area, ngGlow(accent), ngGlow(accent, 0.17), 1.0, 1.0, false);
        }
        ngPaintWindowButtons(p, area);
        ngPaintBars(p, area.adjusted(9, 20, -9, 0), 3, QColor(255, 255, 255, 77));
    };
}

//* a page title and a secondary one: 0 as the text, 1 in the accent, 2 the title in a gradient, 3 both
NgPicture ngTitlePicture(int kind)
{
    return [kind](QPainter &p, const QRectF &area, const QPalette &palette) {
        const QColor accent = ngAccent(palette);
        QLinearGradient gradient(area.left() + 12, 0, area.left() + 12 + qMin(area.width() - 24, 110.0), 0);
        gradient.setColorAt(0, accent);
        gradient.setColorAt(1, ngGlow(accent, 0.17));
        QFont title = p.font();
        title.setPointSizeF(title.pointSizeF() * 1.3);
        title.setWeight(QFont::DemiBold);
        QFont second = p.font();
        second.setPointSizeF(second.pointSizeF() * 0.85);
        second.setWeight(QFont::DemiBold);
        const QRectF text = area.adjusted(12, 0, -8, 0);
        const qreal middle = area.center().y();
        p.setFont(title);
        p.setPen(kind == 0 ? QPen(palette.color(QPalette::WindowText)) : kind == 1 ? QPen(accent) : QPen(QBrush(gradient), 1));
        p.drawText(QRectF(text.left(), area.top(), text.width(), middle - area.top() + 4), Qt::AlignLeft | Qt::AlignBottom, ngText("Title", "Titolo"));
        p.setFont(second);
        p.setPen(kind == 3 ? QPen(QBrush(gradient), 1) : QPen(ngInk(palette, 0.65)));
        p.drawText(QRectF(text.left(), middle + 6, text.width(), area.bottom() - middle - 6), Qt::AlignLeft | Qt::AlignTop, ngText("Subtitle", "Sottotitolo"));
    };
}

//* a ring: 0 plain, 1 gradient, 2 gradient with a glow, 3 ticks
NgPicture ngRingPicture(int kind)
{
    return [kind](QPainter &p, const QRectF &area, const QPalette &palette) {
        const QColor accent = ngAccent(palette), second = ngGlow(accent, 0.17);
        const qreal radius = qMin(area.height() / 2 - 14, 22.0);
        const QRectF ring(area.center().x() - radius, area.center().y() - radius, 2 * radius, 2 * radius);
        const int start = 225 * 16, span = -270 * 16; // from the bottom left, clockwise, three quarters round
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(ngInk(palette, 0.14), 6, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(ring, start, span);
        if (kind == 3) {
            p.setPen(QPen(accent, 2, Qt::SolidLine, Qt::RoundCap));
            for (int i = 0; i <= 12; ++i) {
                const qreal angle = qDegreesToRadians(225.0 - i * 200.0 / 12);
                const QPointF direction(std::cos(angle), -std::sin(angle));
                p.drawLine(ring.center() + direction * (radius - 3), ring.center() + direction * (radius + 3));
            }
            return;
        }
        QConicalGradient sweep(ring.center(), 225);
        sweep.setColorAt(0, accent);
        sweep.setColorAt(0.25, second); // (a conical gradient turns anticlockwise: the arc's end is a quarter turn on)
        sweep.setColorAt(0.45, second);
        sweep.setColorAt(1, accent);
        const QBrush stroke = kind == 0 ? QBrush(accent) : QBrush(sweep);
        if (kind == 2) {
            QColor glow = accent;
            glow.setAlphaF(0.30);
            p.setPen(QPen(glow, 12, Qt::SolidLine, Qt::RoundCap));
            p.drawArc(ring, start, -200 * 16);
        }
        p.setPen(QPen(stroke, 6, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(ring, start, -200 * 16);
    };
}

//* the field that has the focus: a glow inside it, or a thin outline
NgPicture ngFocusPicture(bool glow)
{
    return [glow](QPainter &p, const QRectF &area, const QPalette &palette) {
        const QColor accent = ngAccent(palette);
        const QRectF field(area.center().x() - area.width() * 0.35, area.center().y() - 14, area.width() * 0.7, 28);
        p.setPen(Qt::NoPen);
        p.setBrush(ngInk(palette, 0.07));
        p.drawRoundedRect(field, 14, 14);
        p.setBrush(Qt::NoBrush);
        if (glow) {
            for (int i = 0; i < 6; ++i) { // rings of the accent, fainter towards the middle
                QColor ring = accent;
                ring.setAlphaF(0.5 * (6 - i) / 6.0);
                p.setPen(QPen(ring, 1.5));
                p.drawRoundedRect(field.adjusted(i + 0.5, i + 0.5, -i - 0.5, -i - 0.5), 14 - i, 14 - i);
            }
        } else {
            p.setPen(QPen(accent, 2));
            p.drawRoundedRect(field.adjusted(1, 1, -1, -1), 13, 13);
        }
    };
}

//* a slider with a switch and a check box under it (SliderStyle: 0 full, 1 small, 2 slim sliders), as the style draws them
NgPicture ngControlsPicture(int style)
{
    return [style](QPainter &p, const QRectF &area, const QPalette &palette) {
        const bool slim = style == 2, small = style == 1;
        const QColor veil = ngInk(palette, 0.18), accent = ngAccent(palette);
        auto pill = [&](const QRectF &track, qreal at, qreal knob, qreal past) {
            p.setPen(Qt::NoPen);
            p.setBrush(veil);
            p.drawRoundedRect(track, track.height() / 2, track.height() / 2);
            p.setBrush(accent);
            p.drawRoundedRect(QRectF(track.left(), track.top(), at - track.left() + past, track.height()), track.height() / 2, track.height() / 2);
            p.setBrush(Qt::white);
            p.drawEllipse(QPointF(at, track.center().y()), knob / 2, knob / 2);
        };
        const qreal width = area.width() * 0.70, left = area.center().x() - width / 2;
        const qreal sliderHeight = slim ? 6 : small ? 16 : 24, above = area.center().y() - 17, below = area.center().y() + 17;
        pill(QRectF(left, above - sliderHeight / 2, width, sliderHeight), left + width * 0.6, slim ? 16 : small ? 12 : 18, slim ? 0 : sliderHeight / 2);
        const qreal height = small ? 16 : 24, length = small ? 30 : 44;
        pill(QRectF(left, below - height / 2, length, height), left + length - height / 2, small ? 12 : 18, height / 2);
        const qreal side = small ? 14 : 18;
        const QRectF box(left + 60, below - side / 2, side, side);
        p.setBrush(accent);
        p.drawRoundedRect(box, side / 3, side / 3);
        p.setPen(QPen(Qt::white, side / 9, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPolyline(QPolygonF{{box.left() + side * 0.28, box.center().y()}, {box.left() + side * 0.44, box.bottom() - side * 0.33}, {box.left() + side * 0.75, box.top() + side * 0.33}});
        p.setPen(Qt::NoPen);
        p.setBrush(accent);
        const QRectF round(box.right() + 10, box.top(), side, side);
        p.drawEllipse(round);
        p.setBrush(Qt::white);
        p.drawEllipse(round.center(), side * 0.2, side * 0.2);
    };
}

//* two NeoLine icons, a folder and a disk, with their corners as drawn (0) or at one of the three steps
NgPicture ngCornersPicture(int step)
{
    // (from round.json; M, L, Q and z only)
    static const char *const folder[] = {
        "M3 17.5L3 6.5Q3 5 4.5 5L8.5 5L10.5 7L19.5 7Q21 7 21 8.5L21 17.5Q21 19 19.5 19L4.5 19Q3 19 3 17.5z",
        "M3 16.4L3 7.6Q3 5 5.6 5L7.153 5Q8.5 5 9.452 5.952L9.548 6.048Q10.5 7 11.847 7L18.4 7Q21 7 21 9.6L21 16.4Q21 19 18.4 19L5.6 19Q3 19 3 16.4z",
        "M3 15.4L3 7.619Q3 5 5.619 5L7.153 5Q8.5 5 9.452 5.952L9.548 6.048Q10.5 7 11.847 7L17.4 7Q21 7 21 10.6L21 15.4Q21 19 17.4 19L6.6 19Q3 19 3 15.4z",
        "M3 14L3 7.619Q3 5 5.619 5L7.153 5Q8.5 5 9.452 5.952L9.548 6.048Q10.5 7 11.847 7L16 7Q21 7 21 12L21 14Q21 19 16 19L8 19Q3 19 3 14z"};
    static const char *const disk[] = {
        "M10.5 4.5L15 4.5Q16.5 4.5 17.561 5.561L18.439 6.439Q19.5 7.5 19.5 9L19.5 18Q19.5 19.5 18 19.5L6 19.5Q4.5 19.5 4.5 18L4.5 6Q4.5 4.5 6 4.5z"
        "M8 4.5L8 8Q8 9.5 9.5 9.5L13.5 9.5Q15 9.5 15 8L15 4.5M8 19.5L8 16Q8 14.5 9.5 14.5L14.5 14.5Q16 14.5 16 16L16 19.5",
        "M7.1 4.5L14.48 4.5Q16.5 4.5 17.929 5.929L18.071 6.071Q19.5 7.5 19.5 9.52L19.5 16.9Q19.5 19.5 16.9 19.5L7.1 19.5Q4.5 19.5 4.5 16.9L4.5 7.1Q4.5 4.5 7.1 4.5z"
        "M8 4.5L8 7.119Q8 9.5 10.381 9.5L12.619 9.5Q15 9.5 15 7.119L15 4.5M8 19.5L8 16.881Q8 14.5 10.381 14.5L13.619 14.5Q16 14.5 16 16.881L16 19.5",
        "M8.1 4.5L14.48 4.5Q16.5 4.5 17.929 5.929L18.071 6.071Q19.5 7.5 19.5 9.52L19.5 15.9Q19.5 19.5 15.9 19.5L8.1 19.5Q4.5 19.5 4.5 15.9L4.5 8.1Q4.5 4.5 8.1 4.5z"
        "M8 4.5L8 7.119Q8 9.5 10.381 9.5L12.619 9.5Q15 9.5 15 7.119L15 4.5M8 19.5L8 16.881Q8 14.5 10.381 14.5L13.619 14.5Q16 14.5 16 16.881L16 19.5",
        "M9.5 4.5L14.48 4.5Q16.5 4.5 17.929 5.929L18.071 6.071Q19.5 7.5 19.5 9.52L19.5 14.5Q19.5 19.5 14.5 19.5L9.5 19.5Q4.5 19.5 4.5 14.5L4.5 9.5Q4.5 4.5 9.5 4.5z"
        "M8 4.5L8 7.119Q8 9.5 10.381 9.5L12.619 9.5Q15 9.5 15 7.119L15 4.5M8 19.5L8 16.881Q8 14.5 10.381 14.5L13.619 14.5Q16 14.5 16 16.881L16 19.5"};
    auto shape = [](const char *text) {
        static const QRegularExpression part(QStringLiteral("([MLQz])([^MLQz]*)"));
        QPainterPath path;
        auto parts = part.globalMatch(QLatin1String(text));
        while (parts.hasNext()) {
            const auto found = parts.next();
            const QStringList n = found.captured(2).split(QLatin1Char(' '), Qt::SkipEmptyParts);
            switch (found.captured(1).at(0).toLatin1()) {
            case 'M':
                path.moveTo(n.at(0).toDouble(), n.at(1).toDouble());
                break;
            case 'L':
                path.lineTo(n.at(0).toDouble(), n.at(1).toDouble());
                break;
            case 'Q':
                path.quadTo(n.at(0).toDouble(), n.at(1).toDouble(), n.at(2).toDouble(), n.at(3).toDouble());
                break;
            default:
                path.closeSubpath();
            }
        }
        return path;
    };
    const QPainterPath paths[] = {shape(folder[qBound(0, step, 3)]), shape(disk[qBound(0, step, 3)])};
    return [paths](QPainter &p, const QRectF &area, const QPalette &palette) {
        const qreal side = qMin(area.height() - 16, (area.width() - 16) / 2), scale = side / 24;
        for (int i = 0; i < 2; ++i) {
            p.save();
            p.translate(area.center().x() + (i == 0 ? -side - 2 : 2), area.center().y() - side / 2);
            p.scale(scale, scale);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(palette.color(QPalette::WindowText), 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPath(paths[i]);
            p.restore();
        }
    };
}

//* a button and the menu it opened: one shape, or two
NgPicture ngMenuPicture(bool joined)
{
    return [joined](QPainter &p, const QRectF &area, const QPalette &palette) {
        const qreal width = area.width() * 0.6, left = area.center().x() - width / 2, gap = joined ? 0 : 6;
        const qreal top = area.center().y() - (22 + gap + 38) / 2;
        p.setPen(Qt::NoPen);
        if (joined) {
            p.setBrush(ngInk(palette, 0.18));
            p.drawRoundedRect(QRectF(left, top, width, 60), 8, 8);
            p.setBrush(ngInk(palette, 0.10));
            p.drawRect(QRectF(left + 8, top + 22, width - 16, 1));
        } else {
            p.setBrush(ngInk(palette, 0.18));
            p.drawRoundedRect(QRectF(left, top, width, 22), 8, 8);
            p.setBrush(ngInk(palette, 0.11));
            p.drawRoundedRect(QRectF(left, top + 22 + gap, width, 38), 8, 8);
        }
        ngPaintBars(p, QRectF(left + 10, top + 30 + gap, width - 20, 20), 2, ngInk(palette, 0.30), 4, 9);
    };
}

//* a window's sidebar: rows low or high, the panel as a card or against the edges
NgPicture ngSidebarPicture(bool compact, bool flush)
{
    return [compact, flush](QPainter &p, const QRectF &area, const QPalette &palette) {
        const qreal margin = flush ? 0 : 6;
        const QRectF panel(area.left() + margin, area.top() + margin, area.width() * 0.34, area.height() - 2 * margin);
        p.setPen(Qt::NoPen);
        p.setBrush(ngInk(palette, 0.11));
        p.drawRoundedRect(panel, flush ? 0 : 7, flush ? 0 : 7);
        p.setBrush(ngInk(palette, 0.30));
        const int rows = compact ? 6 : 4;
        const qreal height = compact ? 5 : 9;
        for (int i = 0; i < rows; ++i) {
            const QRectF line(panel.left() + 6, panel.top() + 7 + i * (height + 4), panel.width() - 12, height);
            if (line.bottom() < panel.bottom() - 2) {
                p.drawRoundedRect(line, 2.5, 2.5);
            }
        }
        ngPaintBars(p, QRectF(panel.right() + 12, area.top() + 14, area.right() - panel.right() - 22, 40), 3, ngInk(palette, 0.30));
    };
}

//* a dark program in its window: the title bar continues it, or keeps the theme's colour
NgPicture ngTitleTonePicture(bool continues)
{
    return [continues](QPainter &p, const QRectF &area, const QPalette &) {
        p.fillRect(area, QColor(18, 18, 20));
        if (!continues) {
            p.fillRect(QRectF(area.left(), area.top(), area.width(), 15), QColor(60, 72, 100));
        }
        ngPaintWindowButtons(p, area);
        ngPaintBars(p, area.adjusted(9, 24, -9, 0), 3, QColor(255, 255, 255, 56));
    };
}

//* NG Edge Light: a small window on the desk and the light round it, 0 none, 1 the still glow, 2 the glow and the light
//* running round; in the accent's gradient, or (windowColours) in the window's own colours, a blue bar over an orange
//* content
NgPicture ngEdgeLightPicture(int kind, bool windowColours)
{
    return [kind, windowColours](QPainter &p, const QRectF &area, const QPalette &palette) {
        ngPaintDesk(p, area);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QRectF window = area.adjusted(area.width() * 0.2, 14, -area.width() * 0.2, -12);
        const QColor accent = ngGlow(ngAccent(palette)), second = ngGlow(ngAccent(palette), 0.17);
        const QColor bar(110, 160, 255), content(255, 140, 70);
        QBrush light;
        if (windowColours) {
            QLinearGradient down(window.topLeft(), window.bottomLeft());
            down.setColorAt(0, bar);
            down.setColorAt(0.3, bar);
            down.setColorAt(0.6, content);
            down.setColorAt(1, content);
            light = QBrush(down);
        } else {
            QLinearGradient across(window.topLeft(), window.topRight());
            across.setColorAt(0, accent);
            across.setColorAt(1, second);
            light = QBrush(across);
        }
        if (kind > 0) {
            p.setBrush(Qt::NoBrush);
            for (int i = 1; i <= 8; ++i) {
                const qreal t = 1.0 - i / 9.0;
                p.setOpacity(0.55 * t * t);
                p.setPen(QPen(light, 1.0));
                p.drawRoundedRect(window.adjusted(-i, -i, i, i), 6 + i, 6 + i);
            }
            p.setOpacity(1.0);
        }
        QPainterPath shape;
        shape.addRoundedRect(window, 6, 6);
        p.fillPath(shape, QColor(24, 27, 34, 235));
        if (windowColours) {
            p.save();
            p.setClipPath(shape);
            p.fillRect(QRectF(window.left(), window.top(), window.width(), 14), QColor(60, 82, 135));
            p.fillRect(QRectF(window.left(), window.top() + window.height() * 0.45, window.width(), window.height() * 0.55), QColor(205, 98, 45));
            p.restore();
        }
        ngPaintWindowButtons(p, window);
        ngPaintBars(p, window.adjusted(8, 20, -8, 0), 2, QColor(255, 255, 255, 56));
        if (kind > 0) {
            p.setOpacity(0.8);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(light, 1.2));
            p.drawRoundedRect(window.adjusted(0.5, 0.5, -0.5, -0.5), 6, 6);
            p.setOpacity(1.0);
        }
        if (kind == 2) {
            // the light running round: a bright trail on the right side and the foot
            QPainterPath edge;
            edge.addRoundedRect(window.adjusted(0.5, 0.5, -0.5, -0.5), 6, 6);
            const qreal head = 0.42, tail = 0.26;
            for (int i = 1; i <= 48; ++i) {
                const qreal f = i / 48.0;
                const qreal from = std::fmod(head - tail + tail * (i - 1) / 48.0 + 1.0, 1.0), to = std::fmod(head - tail + tail * f + 1.0, 1.0);
                p.setPen(QPen(QColor(255, 255, 255, int(245 * f * f)), 2.6, Qt::SolidLine, Qt::FlatCap));
                p.drawLine(edge.pointAtPercent(from), edge.pointAtPercent(to));
            }
        }
    };
}

void ngPaintPointer(QPainter &p, const QPointF &tip, const QPalette &palette)
{
    QPainterPath arrow;
    arrow.moveTo(tip);
    arrow.lineTo(tip + QPointF(0, 17));
    arrow.lineTo(tip + QPointF(4.5, 13));
    arrow.lineTo(tip + QPointF(8, 20));
    arrow.lineTo(tip + QPointF(10.5, 18.5));
    arrow.lineTo(tip + QPointF(7.2, 12));
    arrow.lineTo(tip + QPointF(12.5, 12));
    arrow.closeSubpath();
    p.setPen(QPen(palette.color(QPalette::Window), 1));
    p.setBrush(palette.color(QPalette::WindowText));
    p.drawPath(arrow);
}

//* while a program starts: 0 the pre-screen, 1 the icon bouncing beside the pointer, 2 nothing
NgPicture ngLaunchPicture(int kind)
{
    return [kind](QPainter &p, const QRectF &area, const QPalette &palette) {
        const QColor accent = ngAccent(palette);
        if (kind == 0) {
            ngPaintDesk(p, area);
            p.fillRect(area, QColor(24, 27, 40, 158));
            ngPaintLights(p, area, ngGlow(accent), ngGlow(accent, 0.17), 1.0, 1.0, false);
            ngPaintWindowButtons(p, area);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, 56));
            p.drawRoundedRect(QRectF(area.left() + 9, area.top() + 20, area.width() * 0.4, 7), 3.5, 3.5);
            const QRectF block(area.left() + 9, area.top() + 33, area.width() - 18, area.height() - 42);
            QLinearGradient shimmer(block.topLeft(), block.topRight());
            shimmer.setColorAt(0.3, QColor(255, 255, 255, 20));
            shimmer.setColorAt(0.5, QColor(255, 255, 255, 60));
            shimmer.setColorAt(0.7, QColor(255, 255, 255, 20));
            p.setBrush(shimmer);
            p.drawRoundedRect(block, 6, 6);
            return;
        }
        const QPointF tip(area.center().x() - (kind == 1 ? 22 : 6), area.center().y() - 6);
        ngPaintPointer(p, tip, palette);
        if (kind == 1) {
            p.setPen(Qt::NoPen);
            p.setBrush(ngInk(palette, 0.12)); // (where the icon lands)
            p.drawEllipse(QPointF(tip.x() + 34, tip.y() + 26), 13, 3);
            p.setBrush(accent);
            p.drawRoundedRect(QRectF(tip.x() + 21, tip.y() - 12, 26, 26), 7, 7);
        }
    };
}

//* a glass window of NG Launch over the desktop, empty: the sheet and its lights (as strong as said)
void ngPaintGlassWindow(QPainter &p, const QRectF &window, const QPalette &palette, qreal lights = 1.0, qreal radius = 6)
{
    QPainterPath shape;
    shape.addRoundedRect(window, radius, radius);
    p.save();
    p.setClipPath(shape, Qt::IntersectClip);
    p.fillRect(window, QColor(24, 27, 40, 175));
    const QColor accent = ngAccent(palette);
    ngPaintLights(p, window, ngGlow(accent), ngGlow(accent, 0.17), lights, lights, false);
    p.restore();
}

//* the kind of pre-screen, on a piece of desktop: 0 skeleton, 1 the program's screen, 2 tile, 3 from the panel,
//* 4 outline, 5 discreet
NgPicture ngLaunchKindPicture(int kind)
{
    return [kind](QPainter &p, const QRectF &area, const QPalette &palette) {
        const QColor accent = ngAccent(palette);
        const QColor shapes(255, 255, 255, 60);
        ngPaintDesk(p, area);
        const QRectF window(area.left() + area.width() * 0.16, area.top() + 9, area.width() * 0.68, area.height() - 18);
        auto icon = [&p, &accent](const QPointF &centre, qreal size) {
            p.setPen(Qt::NoPen);
            p.setBrush(accent);
            p.drawRoundedRect(QRectF(centre.x() - size / 2, centre.y() - size / 2, size, size), size * 0.27, size * 0.27);
        };
        p.setPen(Qt::NoPen);
        switch (kind) {
        case 0: { // the window with the shape of its content: a sidebar and cards
            ngPaintGlassWindow(p, window, palette);
            ngPaintWindowButtons(p, window);
            p.setPen(Qt::NoPen);
            p.setBrush(shapes);
            const qreal top = window.top() + 15, height = window.bottom() - 6 - top;
            p.drawRoundedRect(QRectF(window.left() + 6, top, window.width() * 0.24, height), 3, 3);
            const qreal left = window.left() + 6 + window.width() * 0.24 + 5, width = (window.right() - 6 - left - 5) / 2, half = (height - 5) / 2;
            for (int i = 0; i < 4; ++i) {
                p.drawRoundedRect(QRectF(left + (i % 2) * (width + 5), top + (i / 2) * (half + 5), width, half), 3, 3);
            }
            break;
        }
        case 1: // a real window with only a large icon, the name and three dots
            ngPaintGlassWindow(p, window, palette);
            ngPaintWindowButtons(p, window);
            icon(QPointF(window.center().x(), window.center().y() - 6), 22);
            p.setBrush(QColor(255, 255, 255, 150));
            p.drawRoundedRect(QRectF(window.center().x() - 19, window.center().y() + 11, 38, 4), 2, 2);
            p.setBrush(QColor(255, 255, 255, 110));
            for (int i = -1; i <= 1; ++i) {
                p.drawEllipse(QPointF(window.center().x() + i * 7, window.center().y() + 22), 1.6, 1.6);
            }
            break;
        case 2: { // a small tile of glass in the middle of where the window will be
            p.setPen(QPen(QColor(255, 255, 255, 75), 1, Qt::DashLine));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(window, 6, 6);
            const QRectF tile(window.center().x() - 21, window.center().y() - 16, 42, 32);
            ngPaintGlassWindow(p, tile, palette, 1.0, 7);
            icon(tile.center(), 14);
            break;
        }
        case 3: { // the window grows from where the program was started, in the panel
            const QRectF panel(area.left() + area.width() * 0.08, area.bottom() - 11, area.width() * 0.84, 8);
            p.setBrush(QColor(20, 22, 32, 200));
            p.drawRoundedRect(panel, 4, 4);
            const QPointF from(panel.left() + 12, panel.center().y());
            const QRectF grown = window.adjusted(0, -3, 0, -12);
            for (int i = 1; i <= 3; ++i) { // three moments of it, the last one in its place
                const qreal t = i / 3.0;
                const QRectF step(from.x() + (grown.left() - from.x()) * t, from.y() + (grown.top() - from.y()) * t, grown.width() * t, grown.height() * t);
                if (i == 3) {
                    ngPaintGlassWindow(p, step, palette);
                    ngPaintWindowButtons(p, step);
                } else {
                    p.setPen(QPen(QColor(255, 255, 255, 50 + 40 * i), 1));
                    p.setBrush(QColor(24, 27, 40, 60));
                    p.drawRoundedRect(step, 4, 4);
                }
            }
            icon(from, 6);
            for (int i = 1; i <= 3; ++i) {
                p.setBrush(QColor(255, 255, 255, 110));
                p.drawEllipse(QPointF(from.x() + i * 11, from.y()), 2, 2);
            }
            break;
        }
        case 4: // only the border and a small icon: what is under it stays in sight
            p.setPen(QPen(QColor(255, 255, 255, 215), 1.5));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(window, 6, 6);
            icon(window.center(), 13);
            break;
        default: { // no window: a line at the top of the screen and a pill
            QLinearGradient line(area.topLeft(), area.topRight());
            QColor faint = accent;
            faint.setAlphaF(0);
            line.setColorAt(0, faint);
            line.setColorAt(0.45, ngGlow(accent).lighter(135)); // (lighter than the accent: the desktop under it is dark)
            line.setColorAt(0.75, faint);
            p.fillRect(QRectF(area.left(), area.top(), area.width(), 4), line);
            const QRectF pill(area.center().x() - 37, area.top() + 12, 74, 18);
            p.setBrush(QColor(20, 22, 32, 215));
            p.drawRoundedRect(pill, 9, 9);
            icon(QPointF(pill.left() + 11, pill.center().y()), 9);
            p.setBrush(QColor(255, 255, 255, 170));
            p.drawRoundedRect(QRectF(pill.left() + 21, pill.center().y() - 2, 42, 4), 2, 2);
            break;
        }
        }
    };
}

//* what moves on the pre-screen, as a still hint of it: 0 gleam, 1 breath, 2 build-up, 3 line, 4 wave, 5 living
//* Aurora, 6 still
NgPicture ngLaunchStylePicture(int style)
{
    return [style](QPainter &p, const QRectF &area, const QPalette &palette) {
        const QColor accent = ngAccent(palette);
        ngPaintDesk(p, area);
        ngPaintGlassWindow(p, area, palette, style == 5 ? 1.7 : 0.55, 0);
        // the shapes: a title and three blocks
        const QRectF title(area.left() + 9, area.top() + 9, area.width() * 0.38, 6);
        const qreal top = area.top() + 24, height = area.bottom() - 8 - top, width = (area.width() - 18 - 12) / 3;
        auto block = [&](int i) {
            return QRectF(area.left() + 9 + i * (width + 6), top, width, height);
        };
        auto white = [](int alpha) {
            return QColor(255, 255, 255, alpha);
        };
        static const int alphas[7][3] = {{50, 50, 50}, {105, 105, 105}, {105, 55, 0}, {50, 50, 50}, {40, 120, 40}, {38, 38, 38}, {50, 50, 50}};
        p.setPen(Qt::NoPen);
        p.setBrush(white(style == 1 ? 105 : 60));
        p.drawRoundedRect(title, 3, 3);
        for (int i = 0; i < 3; ++i) {
            const QRectF shape = block(i);
            if (style == 1) { // the shapes brighter, all of them, with a halo
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(white(26), 5));
                p.drawRoundedRect(shape, 4, 4);
                p.setPen(Qt::NoPen);
            }
            if (alphas[style][i] > 0) {
                p.setBrush(white(alphas[style][i]));
                p.drawRoundedRect(shape, 4, 4);
            } else { // (build-up: the one that has not come yet)
                p.setBrush(Qt::NoBrush);
                p.setPen(QPen(white(70), 1, Qt::DashLine));
                p.drawRoundedRect(shape.adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
                p.setPen(Qt::NoPen);
            }
        }
        if (style == 0) { // a band of light across the shapes, slanted
            QPainterPath shapes;
            shapes.addRoundedRect(title, 3, 3);
            for (int i = 0; i < 3; ++i) {
                shapes.addRoundedRect(block(i), 4, 4);
            }
            p.save();
            p.setClipPath(shapes, Qt::IntersectClip);
            QLinearGradient gleam(QPointF(area.left() + area.width() * 0.28, area.top()), QPointF(area.left() + area.width() * 0.66, area.top() + area.width() * 0.10));
            gleam.setColorAt(0, white(0));
            gleam.setColorAt(0.5, white(150));
            gleam.setColorAt(1, white(0));
            p.fillRect(area, gleam);
            p.restore();
        } else if (style == 3) { // a line of the accent under the title, on its way
            QLinearGradient line(QPointF(area.left() + 9, 0), QPointF(area.left() + area.width() * 0.72, 0));
            QColor faint = accent;
            faint.setAlphaF(0);
            line.setColorAt(0, faint);
            line.setColorAt(1, ngGlow(accent));
            p.setBrush(line);
            p.drawRoundedRect(QRectF(area.left() + 9, area.top() + 18, area.width() * 0.72 - 9, 2.5), 1.25, 1.25);
        }
    };
}

QLabel *groupTitle(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    QFont font = label->font();
    font.setWeight(QFont::DemiBold);
    label->setFont(font);
    return label;
}

//* a line of small, faint text: what a setting does
QLabel *ngNote(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    QFont font = label->font();
    font.setPointSizeF(font.pointSizeF() * 0.92);
    label->setFont(font);
    label->setWordWrap(true);
    label->setEnabled(false);
    return label;
}
}

//* a choice among a few: the index of the one chosen. Tiles and segments are two faces of it
class NgChoice : public QWidget
{
public:
    explicit NgChoice(QWidget *parent)
        : QWidget(parent)
        , m_group(new QButtonGroup(this))
    {
    }
    int currentIndex() const
    {
        return m_group->checkedId();
    }
    void setCurrentIndex(int index)
    {
        if (QAbstractButton *button = m_group->button(index)) {
            button->setChecked(true);
        }
    }
    QButtonGroup *group() const
    {
        return m_group;
    }

protected:
    QButtonGroup *m_group;
};

//* one choice as a tile: a small picture, a name and, for some, a line of description
class NgTile : public QAbstractButton
{
public:
    NgTile(const NgPicture &picture, const QString &title, const QString &description, int pictureHeight, QWidget *parent)
        : QAbstractButton(parent)
        , m_picture(picture)
        , m_title(title)
        , m_description(description)
        , m_pictureHeight(pictureHeight)
    {
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setAccessibleName(title);
        setAccessibleDescription(description);
        QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        policy.setHeightForWidth(true);
        setSizePolicy(policy);
    }
    bool hasHeightForWidth() const override
    {
        return true;
    }
    int heightForWidth(int width) const override
    {
        int height = 10 + m_pictureHeight + 8 + titleFontMetrics().height() + 10;
        if (!m_description.isEmpty()) {
            height += 3 + QFontMetrics(descriptionFont()).boundingRect(QRect(0, 0, qMax(40, width - 22), 1000), Qt::TextWordWrap, m_description).height();
        }
        return height;
    }
    QSize sizeHint() const override
    {
        return {170, heightForWidth(170)};
    }
    QSize minimumSizeHint() const override
    {
        return {112, heightForWidth(112)};
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if (!isEnabled()) {
            p.setOpacity(0.45);
        }
        const QPalette pal = palette();
        const QRectF tile = QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5);
        // the tile, ringed in the accent when chosen
        // (The chosen one must be seen at a glance: a ring of three pixels in the accent made bright enough for the
        // ground, a wash of it over the tile, and a tick in the corner, drawn last. A ring of two pixels in the
        // scheme's own highlight, a dark blue on a dark scheme, was all but lost on the glass, 2026-12-15.)
        QColor ring = ngAccent(pal);
        {
            const bool darkGround = pal.color(QPalette::Window).lightnessF() < 0.5;
            const qreal hue = ring.hslHueF() < 0 ? 0.58 : ring.hslHueF();
            ring = QColor::fromHslF(hue, ring.hslSaturationF() < 0.15 ? ring.hslSaturationF() : qMax(0.60, double(ring.hslSaturationF())), darkGround ? 0.70 : 0.46);
        }
        QColor wash = ring;
        wash.setAlphaF(0.20);
        p.setPen(isChecked() ? QPen(ring, 3) : hasFocus() ? QPen(ngInk(pal, 0.35), 1) : QPen(Qt::NoPen));
        p.setBrush(isChecked() ? QBrush(wash) : QBrush(ngInk(pal, underMouse() ? 0.07 : 0.04)));
        p.drawRoundedRect(isChecked() ? tile.adjusted(0.5, 0.5, -0.5, -0.5) : tile, 11, 11);
        const QColor ngTick = ring;
        const QRectF ngTickAt(tile.right() - 30, tile.top() + 12, 20, 20);
        // the picture, on a sheet of its own
        const QRectF picture(tile.left() + 8.5, tile.top() + 8.5, tile.width() - 17, m_pictureHeight);
        QPainterPath clip;
        clip.addRoundedRect(picture, 8, 8);
        p.save();
        p.setClipPath(clip);
        p.fillRect(picture, ngInk(pal, 0.05));
        if (m_picture) {
            m_picture(p, picture, pal);
        }
        p.restore();
        // the name and what it is
        QFont bold = font();
        bold.setWeight(QFont::DemiBold);
        p.setFont(bold);
        p.setPen(pal.color(QPalette::WindowText));
        const int titleHeight = titleFontMetrics().height();
        p.drawText(QRectF(tile.left() + 10, picture.bottom() + 7, tile.width() - 20, titleHeight), Qt::AlignLeft | Qt::AlignVCenter,
                   titleFontMetrics().elidedText(m_title, Qt::ElideRight, int(tile.width() - 20)));
        if (!m_description.isEmpty()) {
            p.setFont(descriptionFont());
            p.setPen(ngInk(pal, 0.65));
            p.drawText(QRectF(tile.left() + 10, picture.bottom() + 10 + titleHeight, tile.width() - 20, tile.bottom() - picture.bottom() - titleHeight - 12),
                       Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, m_description);
        }
        if (isChecked()) {
            // the tick, over the picture's corner
            p.setPen(Qt::NoPen);
            p.setBrush(ngTick);
            p.drawEllipse(ngTickAt);
            QPen mark(ngTick.lightnessF() > 0.6 ? QColor(20, 24, 32) : QColor(255, 255, 255), 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
            p.setPen(mark);
            QPainterPath tick;
            tick.moveTo(ngTickAt.left() + 5.5, ngTickAt.center().y() + 0.5);
            tick.lineTo(ngTickAt.left() + 8.8, ngTickAt.bottom() - 6.2);
            tick.lineTo(ngTickAt.right() - 5.2, ngTickAt.top() + 6.5);
            p.setBrush(Qt::NoBrush);
            p.drawPath(tick);
        }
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
    QFontMetrics titleFontMetrics() const
    {
        QFont bold = font();
        bold.setWeight(QFont::DemiBold);
        return QFontMetrics(bold);
    }
    QFont descriptionFont() const
    {
        QFont small = font();
        small.setPointSizeF(small.pointSizeF() * 0.9);
        return small;
    }
    NgPicture m_picture;
    QString m_title;
    QString m_description;
    int m_pictureHeight;
};

//* a row of tiles, one of them chosen
class NgTiles : public NgChoice
{
public:
    NgTiles(int columns, int pictureHeight, QWidget *parent)
        : NgChoice(parent)
        , m_columns(columns)
        , m_pictureHeight(pictureHeight)
    {
        m_grid = new QGridLayout(this);
        m_grid->setContentsMargins(0, 4, 0, 10);
        m_grid->setSpacing(10);
        for (int column = 0; column < columns; ++column) {
            m_grid->setColumnStretch(column, 1);
        }
    }
    NgTile *addTile(const NgPicture &picture, const QString &title, const QString &description = QString())
    {
        auto *tile = new NgTile(picture, title, description, m_pictureHeight, this);
        const int index = m_group->buttons().count();
        m_group->addButton(tile, index);
        m_grid->addWidget(tile, index / m_columns, index % m_columns);
        return tile;
    }

private:
    QGridLayout *m_grid;
    int m_columns;
    int m_pictureHeight;
};

// What is written on the full accent: white, or a dark ink where the accent is a light one. (Not the palette's text on a
// selection: in Breeze NG Aurora that is made for a pale sheet of the accent, a deep blue, and on the full one, the
// chosen segment of these pages, it was hardly read, 2026-12-16)
QColor ngOnAccent(const QPalette &palette)
{
    const QColor accent = ngAccent(palette);
    const qreal light = 0.2126 * accent.redF() * accent.redF() + 0.7152 * accent.greenF() * accent.greenF() + 0.0722 * accent.blueF() * accent.blueF();
    return light > 0.50 ? QColor(20, 28, 42) : QColor(255, 255, 255);
}

//* one choice of a segmented control
class NgSegmentButton : public QAbstractButton
{
public:
    NgSegmentButton(const QString &text, QWidget *parent)
        : QAbstractButton(parent)
    {
        setText(text);
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    }
    QSize sizeHint() const override
    {
        QFont bold = font();
        bold.setWeight(QFont::DemiBold);
        const QFontMetrics metrics(bold);
        // (System Settings gives every button a letter for the keyboard: "Pia&tti", the "&" is not written)
        return {metrics.size(Qt::TextShowMnemonic, text()).width() + 22, metrics.height() + 11};
    }
    QSize minimumSizeHint() const override
    {
        return sizeHint();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if (!isEnabled()) {
            p.setOpacity(0.45);
        }
        const QPalette pal = palette();
        const QRectF area = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        if (isChecked() || underMouse() || hasFocus()) {
            p.setPen(hasFocus() && !isChecked() ? QPen(ngInk(pal, 0.35), 1) : QPen(Qt::NoPen));
            p.setBrush(isChecked() ? QBrush(ngAccent(pal)) : underMouse() ? QBrush(ngInk(pal, 0.08)) : QBrush(Qt::NoBrush));
            p.drawRoundedRect(area, 7, 7);
        }
        QFont face = font();
        face.setWeight(isChecked() ? QFont::DemiBold : QFont::Normal);
        p.setFont(face);
        p.setPen(isChecked() ? ngOnAccent(pal) : pal.color(QPalette::WindowText));
        style()->drawItemText(&p, rect(), Qt::AlignCenter | Qt::TextShowMnemonic, pal, true, text());
    }
    void enterEvent(QEnterEvent *) override
    {
        update();
    }
    void leaveEvent(QEvent *) override
    {
        update();
    }
};

//* a few choices side by side, one of them chosen
class NgSegment : public NgChoice
{
public:
    NgSegment(const QStringList &options, QWidget *parent)
        : NgChoice(parent)
    {
        auto *layout = new QHBoxLayout(this);
        layout->setContentsMargins(3, 3, 3, 3);
        layout->setSpacing(2);
        for (int i = 0; i < options.count(); ++i) {
            auto *button = new NgSegmentButton(options.at(i), this);
            m_group->addButton(button, i);
            layout->addWidget(button);
        }
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(ngInk(palette(), isEnabled() ? 0.07 : 0.04));
        p.drawRoundedRect(rect(), 9, 9);
    }
};

//* on or off, as a switch (a check box in everything but its look)
class NgSwitch : public QCheckBox
{
public:
    explicit NgSwitch(QWidget *parent)
        : QCheckBox(parent)
    {
        setCursor(Qt::PointingHandCursor);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    }
    QSize sizeHint() const override
    {
        return {46, 26};
    }
    QSize minimumSizeHint() const override
    {
        return sizeHint();
    }

protected:
    bool hitButton(const QPoint &position) const override
    {
        return rect().contains(position);
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if (!isEnabled()) {
            p.setOpacity(0.45);
        }
        if (StyleConfigData::sliderStyle() == 1) { // (small controls: the same switch, at the same end of its row)
            p.translate(44, 13);
            p.scale(30.0 / 44.0, 30.0 / 44.0);
            p.translate(-44, -13);
        }
        const QRectF track(2, 2, 42, 22);
        if (hasFocus()) {
            p.setPen(QPen(ngInk(palette(), 0.40), 1));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(track.adjusted(-1.5, -1.5, 1.5, 1.5), 12.5, 12.5);
        }
        p.setPen(Qt::NoPen);
        p.setBrush(isChecked() ? ngAccent(palette()) : ngInk(palette(), 0.22));
        p.drawRoundedRect(track, 11, 11);
        p.setBrush(QColor(255, 255, 255));
        p.drawEllipse(QRectF(isChecked() ? track.right() - 20 : track.left() + 2, track.top() + 2, 18, 18));
    }
};

//* a group of settings: a sheet with a title, a hint and the rows
class NgSection : public QFrame
{
public:
    NgSection(const QString &title, const QString &hint, QWidget *parent)
        : QFrame(parent)
    {
        m_body = new QVBoxLayout(this);
        m_body->setContentsMargins(16, 12, 16, 6);
        m_body->setSpacing(0);
        auto *head = new QVBoxLayout();
        head->setContentsMargins(0, 0, 0, 8);
        head->setSpacing(2);
        head->addWidget(groupTitle(title, this));
        if (!hint.isEmpty()) {
            head->addWidget(ngNote(hint, this));
        }
        m_body->addLayout(head);
    }
    QVBoxLayout *body() const
    {
        return m_body;
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(ngInk(palette(), 0.09), 1));
        p.setBrush(ngInk(palette(), 0.045));
        p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 12, 12);
    }

private:
    QVBoxLayout *m_body;
};

//* one setting: its name and what it does on the left, its control on the right (or under them, when it is wide)
class NgRow : public QWidget
{
public:
    NgRow(const QString &label, const QString &description, QWidget *control, bool below, QWidget *parent)
        : QWidget(parent)
    {
        auto *layout = new QBoxLayout(below ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight, this);
        layout->setContentsMargins(0, 9, 0, 9);
        layout->setSpacing(below ? 7 : 16);
        auto *text = new QVBoxLayout();
        text->setContentsMargins(0, 0, 0, 0);
        text->setSpacing(2);
        if (!label.isEmpty()) {
            auto *name = new QLabel(label, this);
            name->setWordWrap(true);
            text->addWidget(name);
        }
        if (!description.isEmpty()) {
            text->addWidget(ngNote(description, this));
        }
        layout->addLayout(text, below ? 0 : 1);
        if (control) {
            control->setParent(this);
            if (!label.isEmpty() && control->accessibleName().isEmpty()) {
                control->setAccessibleName(label);
            }
            layout->addWidget(control, 0, below ? Qt::AlignLeft : Qt::AlignRight | Qt::AlignVCenter);
        }
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(QRectF(0, 0, width(), 1), ngInk(palette(), 0.09)); // the line between two rows
    }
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

//* a window over a desktop with Aurora's lights, as strong as the sliders say
class NgLightsPreview : public QWidget
{
public:
    explicit NgLightsPreview(QWidget *parent)
        : QWidget(parent)
    {
        setMinimumHeight(124);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }
    void setLights(bool corners, int all, int accent, int second, const QString &secondColour, bool accentRight, bool airy)
    {
        m_corners = corners;
        m_all = all;
        m_accent = accent;
        m_second = second;
        m_secondColour = secondColour;
        m_accentRight = accentRight;
        m_airy = airy;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if (!isEnabled()) {
            p.setOpacity(0.45);
        }
        const QRectF area = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -8.5);
        QPainterPath clip;
        clip.addRoundedRect(area, 10, 10);
        p.setClipPath(clip);
        ngPaintDesk(p, area);
        const QRectF window(area.center().x() - area.width() * 0.3, area.top() + 10, area.width() * 0.6, area.height() - 20);
        QPainterPath shape;
        shape.addRoundedRect(window, 9, 9);
        p.setClipPath(shape);
        p.fillRect(window, m_airy ? QColor(60, 66, 90, 102) : QColor(24, 27, 40, 158));
        if (m_corners) {
            const QColor accent = ngAccent(palette());
            ngPaintLights(p, window, ngGlow(accent), ngSecondGlow(accent, m_secondColour), m_all / 100.0 * m_accent / 100.0, m_all / 100.0 * m_second / 100.0, m_accentRight);
        }
        ngPaintWindowButtons(p, window);
        ngPaintBars(p, window.adjusted(12, 24, -12, 0), 4, QColor(255, 255, 255, 77));
    }

private:
    bool m_corners = true, m_accentRight = false, m_airy = false;
    int m_all = 100, m_accent = 100, m_second = 100;
    QString m_secondColour;
};

//__________________________________________________________________
// the effects of KWin the look relies on, or that get in its way
namespace
{
struct EffectInfo {
    const char *id;
    const char *name;
    const char *italianName;
    const char *english;
    const char *italian;
    const char *site;
    bool byDefault; // on when the settings of KWin do not say
    bool wanted; // the look is better with it (KDE Rounded Corners: without)
};
const EffectInfo ngEffects[] = {
    {"better_blur_dx", NG_TEXT("Better Blur DX"), "Better Blur DX",
     NG_TEXT("Blurs the desktop behind Glass windows and menus, and behind the sidebar of Dolphin NG. Another project's."),
     "La sfocatura del desktop dietro finestre e menu in Glass, e dietro la barra laterale di Dolphin NG. Di un altro progetto.",
     "https://github.com/xarblu/kwin-effects-better-blur-dx", false, true},
    {"ng_launch", NG_TEXT("NG Launch"), "NG Launch",
     NG_TEXT("The pre-screen while a program starts: see “Program start”."),
     "La pre-finestra mentre un programma si apre: vedi «Avvio dei programmi».",
     "https://github.com/Morzilla/kwin-ng", true, true},
    {"ng_titletone", NG_TEXT("NG Title Tone"), "NG Title Tone",
     NG_TEXT("The title bar continues the window: it takes the colour of the top of the program. See “Windows”."),
     "La barra del titolo continua la finestra: prende il colore della parte alta del programma. Vedi «Finestre».",
     "https://github.com/Morzilla/kwin-ng", true, true},
    {"ng_edgelight", NG_TEXT("NG Edge Light"), "NG Edge Light",
     NG_TEXT("Aurora: a glow round the window in front, and a light that runs round it. See “Windows”."),
     "Aurora: un bagliore intorno alla finestra in primo piano, e una luce che vi scorre intorno. Vedi «Finestre».",
     "https://github.com/Morzilla/kwin-ng", true, true},
    {"kwin4_effect_shapecorners", NG_TEXT("KDE Rounded Corners"), "Angoli arrotondati di KDE",
     NG_TEXT("Not needed with Breeze NG, which rounds the windows itself: with this effect on, the outline of the windows breaks at the corners. Better off. Another project's."),
     "Con Breeze NG non serve, le finestre le arrotonda già lui: con questo effetto attivo il bordo delle finestre si interrompe negli angoli. Meglio spento. Di un altro progetto.",
     "https://github.com/matinlotfali/KDE-Rounded-Corners", false, false},
};

//* whether KWin has the effect loaded: 1 or 0, -1 when KWin does not answer (another desktop, no session bus)
int effectLoaded(const char *id)
{
#if HAVE_QTDBUS
    QDBusMessage message = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/Effects"), QStringLiteral("org.kde.kwin.Effects"), QStringLiteral("isEffectLoaded"));
    message << QString::fromLatin1(id);
    const QDBusMessage reply = QDBusConnection::sessionBus().call(message, QDBus::Block, 400);
    if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
        return reply.arguments().constFirst().toBool() ? 1 : 0;
    }
#else
    Q_UNUSED(id)
#endif
    return -1;
}

//* on or off from now on (the settings of KWin) and at once (KWin told to load it or to let it go)
void setEffectEnabled(const char *id, bool on)
{
    auto config = KSharedConfig::openConfig(QStringLiteral("kwinrc"), KConfig::NoGlobals);
    config->group(QStringLiteral("Plugins")).writeEntry(QStringLiteral("%1Enabled").arg(QLatin1String(id)), on);
    config->sync();
#if HAVE_QTDBUS
    QDBusMessage message = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/Effects"), QStringLiteral("org.kde.kwin.Effects"),
                                                          on ? QStringLiteral("loadEffect") : QStringLiteral("unloadEffect"));
    message << QString::fromLatin1(id);
    QDBusConnection::sessionBus().call(message, QDBus::Block, 3000); // (waited for: the card shows the outcome)
#endif
}

//* an effect reads its settings again (KWin's own "reconfigure" does not reach the effects)
// AuroraPanelCorners: the Plasma style's panel with the corners chosen. make-plasma-style.py keeps the panel drawn for
// each radius in the style's ng/ folder; the one chosen goes in the place of the style's own file in the user's data
// folder (Plasma takes each file of a style from the first data folder that has it), and Plasma starts again: it reads
// its panel's corners only when it starts (a file changed under it, or the style set again, was not seen, 2026-12-19).
// Not while a copy started from the desktop is running: Plasma itself carries it out, and it would stop; Plasma then
// uses the corners the next time it starts.
void applyPanelCorners(int radius)
{
    const QString theme = QStringLiteral("plasma/desktoptheme/breeze-ng-aurora/");
    const QString source = QStandardPaths::locate(QStandardPaths::GenericDataLocation, theme + QStringLiteral("ng/panel-background-%1.svgz").arg(radius));
    if (source.isEmpty()) {
        return; // (a Plasma style from before the option)
    }
    const QString mine = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QLatin1Char('/') + theme;
    const QString target = mine + QStringLiteral("translucent/widgets/panel-background.svgz");
    // (a folder of the style in the user's data folder is taken as the style's own: without its plasmarc and its
    // metadata, Plasma used its default blur and contrast for the whole style, and the panel came out greyer and
    // denser than with the style's own corners, 2026-12-19. They go there with the panel)
    const bool ownStyle = QFileInfo::exists(mine + QStringLiteral("ng")); // (the style installed in the user's folder)
    const auto put = [](const QString &from, const QString &to) {
        QDir().mkpath(QFileInfo(to).absolutePath());
        const QString beside = to + QStringLiteral(".ngnew");
        QFile::remove(beside);
        if (!QFile::copy(from, beside) || std::rename(QFile::encodeName(beside).constData(), QFile::encodeName(to).constData()) != 0) {
            QFile::remove(beside);
            return false;
        }
        return true;
    };
    if (radius == 14 && !ownStyle) {
        // (the style installed for the whole system and its own corners chosen: the user's copies go, and the system's
        // files are used, with their updates)
        QFile::remove(target);
        QFile::remove(mine + QStringLiteral("plasmarc"));
        QFile::remove(mine + QStringLiteral("metadata.json"));
        QDir dir(mine);
        for (const QString &sub : {QStringLiteral("translucent/widgets"), QStringLiteral("translucent"), QString()}) {
            dir.rmdir(mine + sub); // (only when empty)
        }
    } else {
        if (!ownStyle) {
            for (const QString &file : {QStringLiteral("plasmarc"), QStringLiteral("metadata.json")}) {
                const QString theirs = QStandardPaths::locate(QStandardPaths::GenericDataLocation, theme + file);
                if (!theirs.isEmpty() && theirs != mine + file) {
                    put(theirs, mine + file);
                }
            }
        }
        if (!put(source, target)) {
            return;
        }
    }
    // a copy carried out by Plasma: a file worker whose parent is plasmashell
    const QStringList pids = QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &pid : pids) {
        bool number = false;
        pid.toInt(&number);
        if (!number) {
            continue;
        }
        QFile cmdline(QStringLiteral("/proc/%1/cmdline").arg(pid));
        if (!cmdline.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QByteArray command = cmdline.readAll();
        if (!command.contains("kioworker") || !(command.contains("/file.so") || command.contains("kio_file.so"))) {
            continue;
        }
        QFile status(QStringLiteral("/proc/%1/status").arg(pid));
        QString parent;
        if (status.open(QIODevice::ReadOnly)) {
            const QList<QByteArray> lines = status.readAll().split('\n');
            for (const QByteArray &line : lines) {
                if (line.startsWith("PPid:")) {
                    parent = QString::fromLatin1(line.mid(5).trimmed());
                }
            }
        }
        QFile parentName(QStringLiteral("/proc/%1/comm").arg(parent));
        if (!parent.isEmpty() && parentName.open(QIODevice::ReadOnly) && parentName.readAll().trimmed() == "plasmashell") {
            return;
        }
    }
    QProcess::startDetached(QStringLiteral("sh"),
                            {QStringLiteral("-c"),
                             QStringLiteral("if systemctl --user -q is-active plasma-plasmashell.service; then systemctl --user restart plasma-plasmashell.service; "
                                            "else kquitapp6 plasmashell; sleep 1; setsid kstart plasmashell; fi")});
}

void reconfigureEffect(const char *id)
{
#if HAVE_QTDBUS
    QDBusMessage message = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/Effects"), QStringLiteral("org.kde.kwin.Effects"), QStringLiteral("reconfigureEffect"));
    message << QString::fromLatin1(id);
    QDBusConnection::sessionBus().send(message);
#else
    Q_UNUSED(id)
#endif
}
}

//* one effect of KWin: whether it is there and on, a switch for it, what it does, where to get it
class NgEffectCard : public QWidget
{
public:
    NgEffectCard(const EffectInfo &info, QWidget *parent)
        : QWidget(parent)
        , m_info(info)
    {
        auto *layout = new QHBoxLayout(this);
        layout->setContentsMargins(0, 10, 0, 10);
        layout->setSpacing(14);
        auto *text = new QVBoxLayout();
        text->setSpacing(3);
        auto *head = new QHBoxLayout();
        head->setSpacing(10);
        auto *name = new QLabel(ngText(info.name, info.italianName), this);
        m_status = new QLabel(this);
        head->addWidget(name);
        head->addWidget(m_status);
        head->addStretch();
        text->addLayout(head);
        text->addWidget(ngNote(ngText(info.english, info.italian), this));
        auto *links = new QHBoxLayout();
        m_install = new QPushButton(QIcon::fromTheme(QStringLiteral("download")), ngText("How to install it", "Come installarlo"), this);
        auto *site = new QPushButton(QIcon::fromTheme(QStringLiteral("internet-services")), ngText("Project site", "Sito del progetto"), this);
        m_install->setFlat(true);
        site->setFlat(true);
        links->addWidget(m_install);
        links->addWidget(site);
        links->addStretch();
        text->addLayout(links);
        layout->addLayout(text, 1);
        m_switch = new NgSwitch(this);
        m_switch->setAccessibleName(ngText(info.name, info.italianName));
        layout->addWidget(m_switch, 0, Qt::AlignVCenter);
        auto openSite = [this] {
            QDesktopServices::openUrl(QUrl(QString::fromLatin1(m_info.site)));
        };
        connect(m_install, &QPushButton::clicked, this, openSite);
        connect(site, &QPushButton::clicked, this, openSite);
        // (clicked, not toggled: refresh() sets the switch too)
        connect(m_switch, &QCheckBox::clicked, this, [this](bool on) {
            setEffectEnabled(m_info.id, on);
            refresh();
        });
        refresh();
    }
    void refresh()
    {
        const bool installed = effectInstalled(m_info.id);
        const int loaded = installed ? effectLoaded(m_info.id) : 0;
        const bool enabled = installed
            && (loaded >= 0 ? loaded == 1
                            : KSharedConfig::openConfig(QStringLiteral("kwinrc"), KConfig::NoGlobals)->group(QStringLiteral("Plugins")).readEntry(QStringLiteral("%1Enabled").arg(QLatin1String(m_info.id)), m_info.byDefault));
        const QString colour = enabled == m_info.wanted ? QStringLiteral("#4caf6a") : QStringLiteral("#e0a23d");
        const QString text = enabled ? ngText("On", "Attivo") : installed ? ngText("Installed, off", "Installato, spento") : ngText("Not installed", "Non installato");
        m_status->setText(QStringLiteral("<span style=\"color:%1;font-weight:600\">● %2</span>").arg(colour, text));
        m_install->setVisible(!installed);
        m_switch->setEnabled(installed);
        m_switch->setChecked(enabled);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(QRectF(0, 0, width(), 1), ngInk(palette(), 0.09));
    }

private:
    EffectInfo m_info;
    QLabel *m_status = nullptr;
    QPushButton *m_install = nullptr;
    NgSwitch *m_switch = nullptr;
};

namespace
{
// A page's content. Its height is the one its width asks for: the scroll area takes the larger of that and the size
// hint's, and the hint is reckoned with the tiles and the wrapped texts at their narrow preferred width, taller by
// some 240 px on a page with long descriptions (seen as empty space at the end of the page, scrolled into view).
class NgPage : public QWidget
{
public:
    QSize sizeHint() const override
    {
        return fitted(QWidget::sizeHint());
    }
    QSize minimumSizeHint() const override
    {
        return fitted(QWidget::minimumSizeHint());
    }

private:
    QSize fitted(QSize hint) const
    {
        if (layout() && width() > hint.width()) {
            hint.setHeight(layout()->heightForWidth(width()));
        }
        return hint;
    }
};

QWidget *page(const QString &title, const QString &hint, QVBoxLayout **body)
{
    auto *widget = new NgPage();
    auto *layout = new QVBoxLayout(widget);
    layout->setContentsMargins(18, 12, 18, 16);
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

//* a section of a page; what is returned takes its rows
QVBoxLayout *section(QVBoxLayout *body, const QString &title, const QString &hint = QString())
{
    auto *sheet = new NgSection(title, hint, body->parentWidget());
    body->addWidget(sheet);
    return sheet->body();
}

// A page that scrolls fades out towards the edge beyond which there is more of it, over some 28 px, in place of
// content cut off sharply there: at the top once it is scrolled, at the bottom until its end is reached, at neither
// when the page fits. It is the opacity of the content that fades (an opacity effect on the viewport, with a mask),
// so what shows through is what is really behind: under Aurora the window's own glass, as the style paints it, not
// a band of a colour guessed for it.
class NgScrollFade : public QObject
{
public:
    explicit NgScrollFade(QAbstractScrollArea *area)
        : QObject(area)
        , m_area(area)
        , m_effect(new QGraphicsOpacityEffect(area->viewport()))
    {
        m_effect->setOpacity(1.0);
        m_effect->setEnabled(false);
        area->viewport()->setGraphicsEffect(m_effect);
        area->viewport()->installEventFilter(this);
        const QScrollBar *bar = area->verticalScrollBar();
        connect(bar, &QScrollBar::valueChanged, this, [this] {
            refresh();
            // (under an effect the viewport is not scrolled by moving its picture: all of it is painted again, or
            // the faded bands would travel with the content)
            m_area->viewport()->update();
        });
        connect(bar, &QScrollBar::rangeChanged, this, [this] {
            refresh();
        });
        refresh();
    }
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Resize) {
            refresh();
        }
        return QObject::eventFilter(watched, event);
    }

private:
    void refresh()
    {
        static const int reach = 28;
        const QScrollBar *bar = m_area->verticalScrollBar();
        const int height = m_area->viewport()->height();
        const bool top = bar->value() > bar->minimum(), bottom = bar->value() < bar->maximum();
        if ((!top && !bottom) || height < 3 * reach) {
            m_effect->setEnabled(false); // (the page fits, or is at neither edge's mercy: painted as without the effect)
            return;
        }
        if (!m_effect->isEnabled() || top != m_top || bottom != m_bottom || height != m_height) {
            m_top = top;
            m_bottom = bottom;
            m_height = height;
            QLinearGradient mask(0, 0, 0, height); // (in the viewport's coordinates)
            mask.setColorAt(0, QColor(0, 0, 0, top ? 0 : 255));
            mask.setColorAt(qreal(reach) / height, QColor(0, 0, 0, 255));
            mask.setColorAt(1.0 - qreal(reach) / height, QColor(0, 0, 0, 255));
            mask.setColorAt(1, QColor(0, 0, 0, bottom ? 0 : 255));
            m_effect->setOpacityMask(mask);
            m_effect->setEnabled(true);
        }
    }
    QAbstractScrollArea *m_area;
    QGraphicsOpacityEffect *m_effect;
    bool m_top = false, m_bottom = false;
    int m_height = 0;
};

//* the pages scroll each on its own: the list of them stays where it is
// The wheel over a slider, a combo box or a spin box scrolls the page, as it does everywhere else on it: those controls
// took the wheel for themselves and changed their value under the pointer while the user was only scrolling past them
// (reported 2026-12-15). One that has the focus still takes it.
class NgWheelPasses : public QObject
{
public:
    using QObject::QObject;
    static void on(QWidget *page)
    {
        auto *filter = new NgWheelPasses(page);
        const auto children = page->findChildren<QWidget *>();
        for (QWidget *child : children) {
            if (qobject_cast<QAbstractSlider *>(child) || qobject_cast<QComboBox *>(child) || qobject_cast<QAbstractSpinBox *>(child)) {
                if (!child->inherits("QScrollBar")) {
                    child->installEventFilter(filter);
                }
            }
        }
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        // (a control that has the focus, clicked or reached with the keyboard, keeps the wheel: the user chose it)
        const auto *control = qobject_cast<const QWidget *>(watched);
        if (event->type() == QEvent::Wheel && !(control && control->hasFocus())) {
            event->ignore(); // (not ours: it goes on to what is under the control, the page)
            return true;
        }
        return false;
    }
};

QWidget *scrolled(QWidget *content)
{
    auto *area = new QScrollArea();
    area->setFrameShape(QFrame::NoFrame);
    area->setWidgetResizable(true);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setWidget(content);
    // (after setWidget, which makes the page fill its background: on glass the window's own sheet has to show)
    content->setAutoFillBackground(false);
    area->viewport()->setAutoFillBackground(false);
    new NgScrollFade(area);
    return area;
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
    value->setMinimumWidth(64);
    value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    layout->addWidget(value);
    row->setFixedWidth(290);
    return row;
}

//* the row a control is in
QWidget *rowOf(QWidget *control)
{
    for (QWidget *widget = control; widget; widget = widget->parentWidget()) {
        if (dynamic_cast<NgRow *>(widget)) {
            return widget;
        }
    }
    return control;
}

//* a row of colours to pick from, as round buttons (the ten quick ones)
const char *const ngQuickColours[] = {"#6a9bcc", "#0078d4", "#3eb4a0", "#62b86a", "#9676e0", "#e06ca0", "#e8843c", "#e2b93b", "#d9534f", "#8b9099"}; // (#0078d4: VS Code's blue; the last: a neutral grey)

QToolButton *ngSwatch(const char *hex, QWidget *parent)
{
    auto *swatch = new QToolButton(parent);
    swatch->setFixedSize(30, 30);
    swatch->setCursor(Qt::PointingHandCursor);
    swatch->setAutoRaise(true);
    swatch->setToolTip(QString::fromLatin1(hex));
    swatch->setAccessibleName(QString::fromLatin1(hex));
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
    return swatch;
}

// What the page keeps outside the style's own settings (StyleConfigData), as a list of values in this order.
// breezengrc: [Common] DecorationBlur and TitleTone, [Launch] (NG Launch, the effect of KWin, reads it), and the
// window decoration's options, through the decoration's own settings class.
enum Extra {
    XDecorationBlur, // 0 frame, 1 full, 2 off
    XTitleTone,
    XToneFresh, // the programs whose title bar is always read anew, one a line
    XFeedback, // 0 prescreen, 1 bounce, 2 none
    XKind, // 0 skeleton, 1 splash, 2 tile, 3 grow, 4 outline, 5 discreet
    XStyle, // 0 shimmer, 1 pulse, 2 build, 3 line, 4 wave, 5 aurora, 6 still
    XDelay, // ms
    XDissolve, // 0 instant, 1 quick, 2 soft
    XRemember,
    XWait,
    XZoom, // the pre-screen grows out of the point where the program was started ([Launch] Entrance=zoom)
    XExclude, // the programs' ids, one a line
    XTitleAlignment,
    XButtonSize,
    XTitleBarPadding,
    XOutlineClose,
    XGradient,
    XOutline,
    XRounded,
    XBorderMaximized,
    XEdgeLight, // [Common] AuroraEdgeLight: NG Edge Light's glow round the window in front
    XEdgeLightAnimated, // [Common] AuroraEdgeLightAnimated: with its moving light (and the lap when a window opens)
    XEdgeLightPulse, // [Common] AuroraEdgeLightPulse: the glow breathes
    XEdgeLightStrength, // [Common] AuroraEdgeLightStrength: how strong the glow and the moving light are, 25-200 %
    XEdgeLightColours, // [Common] AuroraEdgeLightColours: 0 the accent's gradient ("accent"), 1 the window's own ("window")
    XEdgeLightSoftness, // [Common] AuroraEdgeLightSoftness: how far the glow spreads and how softly it fades, 0-100 %
    XPanelCorners, // [Common] AuroraPanelCorners: the corners of Aurora's Plasma panel, 0 18 px, 1 14 px, 2 9 px, 3 6 px
    XCount
};
const char *const decorationBlurs[] = {"frame", "full", "off"};
const int panelRadii[] = {18, 14, 9, 6}; // (make-plasma-style.py PANEL_RADII)
const char *const launchFeedbacks[] = {"prescreen", "bounce", "none"};
const char *const launchDissolves[] = {"instant", "quick", "soft"};
const char *const launchKinds[] = {"skeleton", "splash", "tile", "grow", "outline", "discreet"};
const char *const launchStyles[] = {"shimmer", "pulse", "build", "line", "wave", "aurora", "still"};

template<int count>
QString ngIndexOf(const char *const (&names)[count], const QString &value, int fallback)
{
    for (int i = 0; i < count; ++i) {
        if (value.compare(QLatin1String(names[i]), Qt::CaseInsensitive) == 0) {
            return QString::number(i);
        }
    }
    return QString::number(fallback);
}

QString ngFlag(bool on)
{
    return on ? QStringLiteral("1") : QStringLiteral("0");
}

//* as saved, or the defaults
QStringList extraSaved(bool defaults = false)
{
    auto config = KSharedConfig::openConfig(QStringLiteral("breezengrc"));
    const KConfigGroup common = config->group(QStringLiteral("Common")), launch = config->group(QStringLiteral("Launch"));
    auto flag = [defaults](const KConfigGroup &group, const char *key, bool byDefault) {
        return ngFlag(defaults ? byDefault : group.readEntry(key, byDefault));
    };
    InternalSettings decoration;
    if (defaults) {
        decoration.setDefaults();
    } else {
        decoration.load();
    }
    QStringList values;
    values.reserve(XCount);
    values << ngIndexOf(decorationBlurs, defaults ? QString() : common.readEntry("DecorationBlur", QString()), 0);
    values << flag(common, "TitleTone", true);
    // (as NG Title Tone has it without the entry)
    const QStringList toneFresh{QStringLiteral("org.kde.elisa")};
    values << (defaults ? toneFresh : common.readEntry("TitleToneFresh", toneFresh)).join(QLatin1Char('\n'));
    values << ngIndexOf(launchFeedbacks, defaults ? QString() : launch.readEntry("Feedback", QString()), 0);
    values << ngIndexOf(launchKinds, defaults ? QString() : launch.readEntry("Kind", QString()), 0);
    // (Style took the place of Shimmer, on or off: without a Style, a gleam switched off is "still")
    values << ngIndexOf(launchStyles, defaults ? QString() : launch.readEntry("Style", QString()), defaults || launch.readEntry("Shimmer", true) ? 0 : 6);
    values << QString::number(defaults ? 150 : qBound(0, launch.readEntry("Delay", 150), 500));
    values << ngIndexOf(launchDissolves, defaults ? QString() : launch.readEntry("Dissolve", QString()), 1);
    values << flag(launch, "RememberPlaces", true);
    values << flag(launch, "WaitForContent", true);
    values << ngFlag(!defaults && launch.readEntry("Entrance", QString()) == QLatin1String("zoom"));
    values << (defaults ? QString() : launch.readEntry("Exclude", QStringList()).join(QLatin1Char('\n')));
    values << QString::number(decoration.titleAlignment());
    values << QString::number(decoration.buttonSize());
    values << QString::number(qBound(2, decoration.titleBarPadding(), 16));
    values << ngFlag(decoration.outlineCloseButton());
    values << ngFlag(decoration.drawBackgroundGradient());
    values << ngFlag(decoration.outlineEnabled());
    values << ngFlag(decoration.roundedCorners());
    values << ngFlag(decoration.drawBorderOnMaximizedWindows());
    values << flag(common, "AuroraEdgeLight", true);
    values << flag(common, "AuroraEdgeLightAnimated", true);
    values << flag(common, "AuroraEdgeLightPulse", true);
    values << QString::number(defaults ? 100 : qBound(25, common.readEntry("AuroraEdgeLightStrength", 100), 200));
    values << QString::number(!defaults && common.readEntry("AuroraEdgeLightColours", QString()) == QLatin1String("window") ? 1 : 0);
    values << QString::number(defaults ? 50 : qBound(0, common.readEntry("AuroraEdgeLightSoftness", 50), 100));
    {
        const int corners = defaults ? 14 : common.readEntry("AuroraPanelCorners", 14);
        values << QString::number(corners <= 6 ? 3 : corners <= 9 ? 2 : corners <= 14 ? 1 : 0);
    }
    return values;
}

void extraSave(const QStringList &values)
{
    auto on = [&values](Extra which) {
        return values.at(which) == QLatin1String("1");
    };
    auto config = KSharedConfig::openConfig(QStringLiteral("breezengrc"));
    KConfigGroup common = config->group(QStringLiteral("Common")), launch = config->group(QStringLiteral("Launch"));
    common.writeEntry("DecorationBlur", decorationBlurs[qBound(0, values.at(XDecorationBlur).toInt(), 2)]);
    common.writeEntry("TitleTone", on(XTitleTone));
    common.writeEntry("TitleToneFresh", values.at(XToneFresh).split(QLatin1Char('\n'), Qt::SkipEmptyParts));
    common.writeEntry("AuroraEdgeLight", on(XEdgeLight));
    common.writeEntry("AuroraEdgeLightAnimated", on(XEdgeLightAnimated));
    common.writeEntry("AuroraEdgeLightPulse", on(XEdgeLightPulse));
    common.writeEntry("AuroraEdgeLightStrength", qBound(25, values.at(XEdgeLightStrength).toInt(), 200));
    common.writeEntry("AuroraEdgeLightColours", values.at(XEdgeLightColours).toInt() == 1 ? "window" : "accent");
    common.writeEntry("AuroraEdgeLightSoftness", qBound(0, values.at(XEdgeLightSoftness).toInt(), 100));
    common.writeEntry("AuroraPanelCorners", panelRadii[qBound(0, values.at(XPanelCorners).toInt(), 3)]);
    launch.writeEntry("Feedback", launchFeedbacks[qBound(0, values.at(XFeedback).toInt(), 2)]);
    launch.writeEntry("Kind", launchKinds[qBound(0, values.at(XKind).toInt(), 5)]);
    launch.writeEntry("Style", launchStyles[qBound(0, values.at(XStyle).toInt(), 6)]);
    launch.deleteEntry("Shimmer"); // (the older key, which Style replaces)
    launch.writeEntry("Delay", qBound(0, values.at(XDelay).toInt(), 500));
    launch.writeEntry("Dissolve", launchDissolves[qBound(0, values.at(XDissolve).toInt(), 2)]);
    launch.writeEntry("RememberPlaces", on(XRemember));
    launch.writeEntry("WaitForContent", on(XWait));
    launch.writeEntry("Entrance", on(XZoom) ? "zoom" : "fade");
    launch.writeEntry("Exclude", values.at(XExclude).split(QLatin1Char('\n'), Qt::SkipEmptyParts));
    config->sync();
    // (the decoration's settings class, as its own settings module does: read as they are now, the style's just saved)
    InternalSettings decoration;
    decoration.load();
    decoration.setTitleAlignment(values.at(XTitleAlignment).toInt());
    decoration.setButtonSize(values.at(XButtonSize).toInt());
    decoration.setTitleBarPadding(qBound(2, values.at(XTitleBarPadding).toInt(), 16));
    decoration.setOutlineCloseButton(on(XOutlineClose));
    decoration.setDrawBackgroundGradient(on(XGradient));
    decoration.setOutlineEnabled(on(XOutline));
    decoration.setRoundedCorners(on(XRounded));
    decoration.setDrawBorderOnMaximizedWindows(on(XBorderMaximized));
    decoration.save();
}

// NG Launch remembers where each program's window was, in ~/.config/ng-launch/places.conf: a rectangle under the
// program's id, and under Maximized/ and Bare/ whether it filled the screen and had no title bar. (Opaque/, what it
// learned about a program's window not being glass, is not a place and stays.)
int ngRememberedPlaces()
{
    return QSettings(QStringLiteral("ng-launch"), QStringLiteral("places")).childKeys().count();
}

void ngForgetPlaces()
{
    QSettings places(QStringLiteral("ng-launch"), QStringLiteral("places"));
    const QStringList programs = places.childKeys();
    for (const QString &program : programs) {
        places.remove(program);
    }
    places.remove(QStringLiteral("Maximized"));
    places.remove(QStringLiteral("Bare"));
    places.sync();
}

//* a program's name for its id (the id itself when the program is not known)
QString ngProgramName(const QString &id)
{
#if HAVE_KSERVICE
    if (const KService::Ptr service = KService::serviceByDesktopName(id)) {
        return QStringLiteral("%1  (%2)").arg(service->name(), id);
    }
#endif
    return id;
}

//* asks for a program: its id (the name of its .desktop file), empty when none was picked
QString ngPickProgram(QWidget *parent)
{
    QString picked;
#if HAVE_KSERVICE
    QDialog dialog(parent);
    dialog.setWindowTitle(ngText("Add a program", "Aggiungi un programma"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *filter = new QLineEdit(&dialog);
    filter->setClearButtonEnabled(true);
    filter->setPlaceholderText(ngText("Search, or type the id of a program (the name of its .desktop file)", "Cerca, o scrivi l'id di un programma (il nome del suo file .desktop)"));
    auto *list = new QListWidget(&dialog);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    layout->addWidget(filter);
    layout->addWidget(list, 1);
    layout->addWidget(buttons);
    KService::List programs = KApplicationTrader::query([](const KService::Ptr &service) {
        return !service->noDisplay();
    });
    std::sort(programs.begin(), programs.end(), [](const KService::Ptr &a, const KService::Ptr &b) {
        return a->name().localeAwareCompare(b->name()) < 0;
    });
    for (const KService::Ptr &program : std::as_const(programs)) {
        auto *item = new QListWidgetItem(QIcon::fromTheme(program->icon()), program->name(), list);
        item->setData(Qt::UserRole, program->desktopEntryName());
        item->setToolTip(program->desktopEntryName());
    }
    QObject::connect(filter, &QLineEdit::textChanged, list, [list](const QString &text) {
        for (int i = 0; i < list->count(); ++i) {
            QListWidgetItem *item = list->item(i);
            item->setHidden(!item->text().contains(text, Qt::CaseInsensitive) && !item->data(Qt::UserRole).toString().contains(text, Qt::CaseInsensitive));
        }
    });
    QObject::connect(list, &QListWidget::itemDoubleClicked, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    dialog.resize(420, 480);
    if (dialog.exec() != QDialog::Accepted) {
        return QString();
    }
    const QListWidgetItem *chosen = list->currentItem();
    picked = chosen && chosen->isSelected() && !chosen->isHidden() ? chosen->data(Qt::UserRole).toString() : filter->text();
#else
    picked = QInputDialog::getText(parent, ngText("Add a program", "Aggiungi un programma"),
                                   ngText("The id of the program (the name of its .desktop file, without .desktop):", "L'id del programma (il nome del suo file .desktop, senza .desktop):"));
#endif
    picked = picked.trimmed();
    if (picked.endsWith(QLatin1String(".desktop"))) {
        picked.chop(8);
    }
    return picked;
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
    m_nav->setSpacing(0); // (no gaps between the rows: the sliding selection is drawn by the rows it crosses, a gap cut it in two)
    m_nav->setFixedWidth(220);
    m_nav->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    m_nav->setMinimumHeight(9 * 40 + 12); // all the pages, never a scroll bar
    setMinimumSize(960, 600); // (the pages scroll each on its own, see scrolled())
    m_pages = new QStackedWidget(this);
    layout->addWidget(m_nav);
    layout->addWidget(m_pages, 1);

    auto add = [this](const QString &icon, const QString &name, QWidget *content) {
        auto *item = new QListWidgetItem(QIcon::fromTheme(icon), name, m_nav);
        item->setSizeHint(QSize(0, 38));
        return m_pages->addWidget(scrolled(content));
    };
    add(QStringLiteral("preferences-desktop-theme-global"), ngText("Look", "Aspetto"), pageLook());
    add(QStringLiteral("preferences-desktop-effects"), ngText("Glass", "Vetro"), pageGlass());
    add(QStringLiteral("preferences-desktop-color"), ngText("Lights and colour", "Luci e colore"), pageLights());
    add(QStringLiteral("preferences-desktop"), ngText("Controls", "Controlli"), pageControls());
    add(QStringLiteral("view-sidetree"), ngText("Sidebars and views", "Barre laterali e viste"), pageViews());
    add(QStringLiteral("window"), ngText("Windows", "Finestre"), pageWindows());
    add(QStringLiteral("system-run"), ngText("Program start", "Avvio dei programmi"), pageLaunch());
    m_desktopIndex = add(QStringLiteral("user-desktop"), ngText("Desktop", "Desktop"), pageDesktop());
    add(QStringLiteral("help-about"), ngText("About", "Informazioni"), pageAbout());
    m_built = true;
    NgWheelPasses::on(this);
    connect(m_nav, &QListWidget::currentRowChanged, m_pages, &QStackedWidget::setCurrentIndex);
    connect(m_nav, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row == m_desktopIndex) {
            refreshEffects(); // an effect may have been installed or switched on meanwhile
        }
        refreshPlaces(); // (and NG Launch may have learned a place)
    });
    // BREEZE_NG_SETTINGS_PAGE=0..8 opens on that page (screenshots, links from elsewhere)
    m_nav->setCurrentRow(qBound(0, qEnvironmentVariableIntValue("BREEZE_NG_SETTINGS_PAGE"), m_pages->count() - 1));
    if (qEnvironmentVariableIsSet("BREEZE_NG_SETTINGS_GEOMETRY")) { // debugging: where the pieces of the window are
        QTimer::singleShot(2500, this, [this] {
            auto *area = qobject_cast<QScrollArea *>(m_pages->currentWidget());
            qWarning("breeze-ng settings: window %dx%d, this %dx%d (parent %s %dx%d), nav %dx%d, pages %dx%d, area %dx%d viewport %dx%d content %dx%d", window()->width(), window()->height(),
                     width(), height(), parentWidget() ? parentWidget()->metaObject()->className() : "-", parentWidget() ? parentWidget()->width() : 0, parentWidget() ? parentWidget()->height() : 0,
                     m_nav->width(), m_nav->height(), m_pages->width(), m_pages->height(), area ? area->width() : 0, area ? area->height() : 0, area ? area->viewport()->width() : 0,
                     area ? area->viewport()->height() : 0, area && area->widget() ? area->widget()->width() : 0, area && area->widget() ? area->widget()->height() : 0);
            if (area) {
                qWarning("breeze-ng settings: page %s at %d,%d max %dx%d min %dx%d hint %dx%d, pages contents %dx%d, pages class %s", area->metaObject()->className(), area->x(), area->y(), area->maximumWidth(),
                         area->maximumHeight(), area->minimumWidth(), area->minimumHeight(), area->sizeHint().width(), area->sizeHint().height(), m_pages->contentsRect().width(),
                         m_pages->contentsRect().height(), m_pages->metaObject()->className());
            }
            for (QWidget *up = parentWidget(); up; up = up->parentWidget()) {
                qWarning("breeze-ng settings:   up %s %dx%d at %d,%d", up->metaObject()->className(), up->width(), up->height(), up->x(), up->y());
            }
        });
    }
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
    // BREEZE_NG_SETTINGS_ICON_ROUND=0..3: the same for the corners of the icons
    if (qEnvironmentVariableIsSet("BREEZE_NG_SETTINGS_ICON_ROUND")) {
        QTimer::singleShot(1500, this, [this] {
            m_iconRound->setCurrentIndex(qEnvironmentVariableIntValue("BREEZE_NG_SETTINGS_ICON_ROUND"));
            save();
        });
    }
    // BREEZE_NG_SETTINGS_SHOTS=folder: a moment after opening, a picture of every page, whole, is saved there
    // (impostazioni-breeze-<page>.png) and the program ends. BREEZE_NG_SETTINGS_SHOTS_LOOK=0..3 chooses a look in
    // the page first (not applied). BREEZE_NG_SETTINGS_SHOTS_SCROLL=1: the window as it opens, too low for most
    // pages, each scrolled to its middle (the fades at the two edges). For checks without a screen
    // (QT_QPA_PLATFORM=offscreen).
    if (qEnvironmentVariableIsSet("BREEZE_NG_SETTINGS_SHOTS")) {
        QTimer::singleShot(1200, this, [this] {
            static const char *const names[] = {"aspetto", "vetro", "luci", "controlli", "viste", "finestre", "avvio", "desktop", "informazioni"};
            const QString folder = qEnvironmentVariable("BREEZE_NG_SETTINGS_SHOTS");
            QDir().mkpath(folder);
            if (qEnvironmentVariableIsSet("BREEZE_NG_SETTINGS_SHOTS_LOOK")) {
                m_look->setCurrentIndex(qBound(0, qEnvironmentVariableIntValue("BREEZE_NG_SETTINGS_SHOTS_LOOK"), 3));
            }
            for (int i = 0; i < m_pages->count() && i < 9; ++i) {
                m_nav->setCurrentRow(i);
                auto *area = qobject_cast<QScrollArea *>(m_pages->widget(i));
                // (tall enough for the whole page: first by the page's height for its width, then by what the scroll
                // bar says is still out of sight, until nothing is)
                const bool scrolledShot = qEnvironmentVariableIntValue("BREEZE_NG_SETTINGS_SHOTS_SCROLL") != 0;
                if (scrolledShot && area) {
                    window()->resize(1040, 700);
                    QCoreApplication::processEvents();
                    area->verticalScrollBar()->setValue(area->verticalScrollBar()->maximum() / 2);
                }
                for (int pass = 0; pass < 5 && area && area->widget() && !scrolledShot; ++pass) {
                    QCoreApplication::processEvents();
                    const int missing = pass == 0 ? area->widget()->heightForWidth(area->viewport()->width()) - area->viewport()->height() : area->verticalScrollBar()->maximum();
                    if (pass > 0 && missing <= 0) {
                        break;
                    }
                    window()->resize(qMax(window()->width(), 1040), window()->height() + missing);
                }
                QCoreApplication::processEvents();
                window()->grab().save(folder + QStringLiteral("/impostazioni-breeze-%1.png").arg(QLatin1String(names[i])));
            }
            // BREEZE_NG_SETTINGS_SHOTS_DEFAULTS=1: then the defaults are shown, as the button would;
            // BREEZE_NG_SETTINGS_SHOTS_SAVE=1: then what the page shows is saved, as Apply would
            if (qEnvironmentVariableIntValue("BREEZE_NG_SETTINGS_SHOTS_DEFAULTS") != 0) {
                defaults();
            }
            if (qEnvironmentVariableIntValue("BREEZE_NG_SETTINGS_SHOTS_SAVE") != 0) {
                save();
            }
            QCoreApplication::quit();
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

//__________________________________________________________________
QWidget *StyleConfig::row(QVBoxLayout *section, const QString &label, const QString &description, QWidget *control, const QString &tip)
{
    // (a control too wide to stand beside its name goes under it)
    const bool below = control && control->sizeHint().width() > 330;
    auto *line = new NgRow(label, description, control, below, section->parentWidget());
    if (!tip.isEmpty()) {
        line->setToolTip(tip);
    }
    section->addWidget(line);
    return line;
}

QCheckBox *StyleConfig::toggle(QVBoxLayout *section, const QString &label, const QString &description, const QString &tip)
{
    auto *control = new NgSwitch(section->parentWidget());
    row(section, label, description, control, tip);
    watch(control);
    return control;
}

QSlider *StyleConfig::sliderIn(QVBoxLayout *section, const QString &label, const QString &description, int minimum, int maximum, QLabel **value, const QString &tip)
{
    QWidget *parent = section->parentWidget();
    QSlider *control = slider(minimum, maximum, parent);
    control->setAccessibleName(label);
    *value = new QLabel(parent);
    row(section, label, description, sliderRow(control, *value, parent), tip);
    watch(control);
    return control;
}

NgChoice *StyleConfig::segment(QVBoxLayout *section, const QString &label, const QString &description, const QStringList &options, const QString &tip)
{
    auto *control = new NgSegment(options, section->parentWidget());
    row(section, label, description, control, tip);
    watch(control);
    return control;
}

void StyleConfig::watch(QCheckBox *control)
{
    connect(control, &QCheckBox::toggled, this, &StyleConfig::updateChanged);
}

void StyleConfig::watch(QSlider *control)
{
    connect(control, &QSlider::valueChanged, this, &StyleConfig::updateChanged);
}

void StyleConfig::watch(NgChoice *control)
{
    // (toggled, not clicked: the arrow keys choose too)
    connect(control->group(), &QButtonGroup::idToggled, this, &StyleConfig::updateChanged);
}

int StyleConfig::chosenLook() const
{
    const int tile = m_look->currentIndex();
    return tile >= 2 ? StyleConfigData::Aurora : tile == 1 ? StyleConfigData::Glass : StyleConfigData::Soft;
}

bool StyleConfig::auroraChosen() const
{
    return m_look->currentIndex() >= 2;
}

bool StyleConfig::glassChosen() const
{
    return m_look->currentIndex() == 1;
}

//__________________________________________________________________
QWidget *StyleConfig::pageLook()
{
    QVBoxLayout *body = nullptr;
    QWidget *w = page(ngText("Look", "Aspetto"),
                      ngText("The starting point: choose the variant, then the colours. The other pages refine this choice.",
                             "Il punto di partenza: scegli la variante, poi i colori. Tutto il resto delle pagine affina questa scelta."),
                      &body);
    {
        QVBoxLayout *s = section(body, ngText("Variant", "Variante"),
                                 ngText("The variant goes with the window decoration and the colours: choosing it here applies all three, as the global theme does.",
                                        "La variante va insieme alla decorazione delle finestre e ai colori: scegliendola qui si applicano tutti e tre, come col tema globale."));
        auto *tiles = new NgTiles(4, 84, s->parentWidget());
        tiles->addTile(ngLookPicture(0), QStringLiteral("Soft"), ngText("Solid and soft, nothing see-through", "Opaca, morbida, senza trasparenze"));
        tiles->addTile(ngLookPicture(1), QStringLiteral("Glass"), ngText("Blurred glass in the whole window", "Vetro sfocato in tutta la finestra"));
        tiles->addTile(ngLookPicture(2), QStringLiteral("Aurora"), ngText("Dark glass with the lights of the accent", "Vetro scuro con le luci dell'accento"));
        tiles->addTile(ngLookPicture(3), QStringLiteral("Aurora Airy"), ngText("A lighter, airier glass", "Vetro più chiaro e leggero"));
        s->addWidget(tiles);
        m_look = tiles;
        watch(m_look);
    }
    // the accent colour: KDE's own (System Settings > Colours), one click away. It tints the selection, the sliders
    // and, in Aurora, the lights behind the windows. Applied at once.
    {
        QVBoxLayout *s = section(body, ngText("Accent colour", "Colore d'accento"), ngText("Tried at once on the desktop, kept with Apply.", "Provato subito sul desktop, tenuto con Applica."));
        QWidget *sw = s->parentWidget();
        auto *colours = new QHBoxLayout();
        colours->setSpacing(8);
        for (const char *hex : ngQuickColours) {
            QToolButton *swatch = ngSwatch(hex, sw);
            const QString colour = QString::fromLatin1(hex);
            connect(swatch, &QToolButton::clicked, this, [this, colour] {
                tryAccent(colour); // (shown at once, kept at Apply)
            });
            colours->addWidget(swatch);
        }
        colours->addStretch();
        s->addLayout(colours);
        auto *others = new QHBoxLayout();
        others->setContentsMargins(0, 8, 0, 10);
        // any other colour, from the colour dialog (the ten above are only the quick ones)
        auto *other = new QPushButton(QIcon::fromTheme(QStringLiteral("color-picker")), ngText("Other…", "Altro…"), sw);
        other->setToolTip(ngText("Choose any colour as the accent", "Scegli un colore qualsiasi come accento"));
        connect(other, &QPushButton::clicked, this, [this] {
            const QColor picked = QColorDialog::getColor(palette().color(QPalette::Highlight), this, ngText("Accent colour", "Colore d'accento"));
            if (picked.isValid()) {
                tryAccent(picked.name());
            }
        });
        auto *own = new QPushButton(ngText("The colour scheme's own", "Quello dello schema di colori"), sw);
        connect(own, &QPushButton::clicked, this, [this] {
            tryAccent(QString()); // (the scheme's own colours)
        });
        others->addWidget(other);
        others->addWidget(own);
        others->addStretch();
        s->addLayout(others);
    }
    // the second light: the accent lights the top left and the bottom right corner, a second colour the top right
    {
        QVBoxLayout *s = section(body, ngText("Second colour", "Secondo colore"),
                                 ngText("Aurora's second light, in the top corner opposite the accent's. Only in Aurora.",
                                        "La seconda luce di Aurora, nell'angolo in alto opposto a quella dell'accento. Solo in Aurora."));
        QWidget *sw = s->parentWidget();
        m_secondGroup = sw;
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
        auto *colours = new QHBoxLayout();
        colours->setSpacing(8);
        for (const char *hex : ngQuickColours) {
            QToolButton *swatch = ngSwatch(hex, sw);
            swatch->setCheckable(true);
            swatch->setProperty("colour", QString::fromLatin1(hex));
            const QString colour = QString::fromLatin1(hex);
            connect(swatch, &QToolButton::clicked, this, [pick, colour] {
                pick(colour);
            });
            m_auroraSecondButtons.append(swatch);
            colours->addWidget(swatch);
        }
        colours->addStretch();
        s->addLayout(colours);
        auto *others = new QHBoxLayout();
        others->setContentsMargins(0, 8, 0, 10);
        // any other colour: the button stays down while that colour is the one in use
        auto *otherSecond = new QPushButton(QIcon::fromTheme(QStringLiteral("color-picker")), ngText("Other…", "Altro…"), sw);
        otherSecond->setCheckable(true);
        otherSecond->setProperty("colour", QStringLiteral("-"));
        connect(otherSecond, &QPushButton::clicked, this, [this, pick, otherSecond] {
            const QColor picked = QColorDialog::getColor(m_auroraSecond.isEmpty() ? palette().color(QPalette::Highlight) : QColor(m_auroraSecond), this,
                                                         ngText("Second colour", "Secondo colore"));
            if (picked.isValid()) {
                otherSecond->setProperty("colour", picked.name());
                pick(picked.name());
            } else {
                otherSecond->setChecked(otherSecond->property("colour").toString() == m_auroraSecond);
            }
        });
        m_auroraSecondButtons.append(otherSecond);
        auto *automatic = new QPushButton(ngText("Next to the accent", "Vicino all'accento"), sw);
        automatic->setCheckable(true);
        automatic->setProperty("colour", QString());
        connect(automatic, &QPushButton::clicked, this, [pick] {
            pick(QString());
        });
        m_auroraSecondButtons.append(automatic);
        auto *vscode = new QPushButton(ngText("As VS Code", "Come VS Code"), sw);
        vscode->setToolTip(ngText("VS Code's blue (#0078d4) as the accent, on the right, with a neutral grey on the left",
                                  "Il blu di VS Code (#0078d4) come accento, a destra, con un grigio neutro a sinistra"));
        connect(vscode, &QPushButton::clicked, this, [this, pick] {
            pick(QStringLiteral("#8b9099"));
            m_auroraAccentRight->setCurrentIndex(1); // the blue on the right, the grey on the left
            tryAccent(QStringLiteral("#0078d4"));
        });
        others->addWidget(otherSecond);
        others->addWidget(automatic);
        others->addWidget(vscode);
        others->addStretch();
        s->addLayout(others);
        m_auroraAccentRight = segment(s, ngText("Position of the lights", "Posizione delle luci"),
                                      ngText("Which side the accent's light is on; the second colour's is on the other.", "Da che lato sta la luce dell'accento; quella del secondo colore sta dall'altro."),
                                      {ngText("Accent on the left", "Accento a sinistra"), ngText("Accent on the right", "Accento a destra")});
    }
    {
        QVBoxLayout *s = section(body, ngText("Corners of the icons", "Angoli delle icone"),
                                 ngText("The NeoLine and Aurora icons. Their files are written again when you apply, which takes a moment.",
                                        "Icone NeoLine e Aurora. I loro file vengono riscritti quando applichi: ci vuole un momento."));
        auto *tiles = new NgTiles(4, 74, s->parentWidget());
        tiles->addTile(ngCornersPicture(0), ngText("Original", "Originali"));
        tiles->addTile(ngCornersPicture(1), ngText("Smooth", "Smooth"));
        tiles->addTile(ngCornersPicture(2), ngText("Rounder", "Più tondi"));
        tiles->addTile(ngCornersPicture(3), ngText("Very round", "Molto tondi"));
        s->addWidget(tiles);
        m_iconRound = tiles;
        watch(m_iconRound);
        m_iconRoundNote = ngNote(ngText("Not available: the NeoLine icons are not installed, or are of an older version.", "Non disponibile: le icone NeoLine non sono installate, o sono di una versione precedente."), s->parentWidget());
        s->addWidget(m_iconRoundNote);
    }
    {
        QVBoxLayout *s = section(body, ngText("Together with the variant", "Insieme alla variante"), ngText("What else changes when you press Apply.", "Cos'altro viene cambiato quando premi Applica."));
        m_applyDecoration = toggle(s, ngText("The Breeze NG window decoration", "Decorazione delle finestre Breeze NG"),
                                   ngText("Title bar and borders in the same style.", "Barra del titolo e bordi nello stesso stile."));
        m_applyColours = toggle(s, ngText("The BreezeNG colour scheme", "Schema di colori BreezeNG"), ngText("When the variant changes.", "Quando cambia la variante."));
        // the one-colour icon themes with a tinge of the accent: their files are written again when this is applied
        m_iconAccent = toggle(s, ngText("A tinge of the accent on the one-colour icons", "Punta d'accento sulle icone a un colore"),
                              ngText("Aurora Pieno and Aurora Velo. Their icons are written again when you apply, also after a new accent picked here, which takes a moment.",
                                     "Aurora Pieno e Aurora Velo. Le loro icone vengono riscritte quando applichi, anche dopo un nuovo accento scelto qui: ci vuole un momento."));
    }
    body->addStretch();
    return w;
}

QWidget *StyleConfig::pageGlass()
{
    QVBoxLayout *body = nullptr;
    QWidget *w = page(ngText("Glass", "Vetro"),
                      ngText("How much shows through each surface, and how much the desktop behind is blurred. Windows are see-through in Glass and Aurora; in Soft they are solid. "
                             "Without a blur effect in KWin the see-through parts show the desktop sharp: see “Desktop”.",
                             "Quanto si vede attraverso ogni superficie, e quanto è sfocato il desktop dietro. Le finestre sono trasparenti in Glass e Aurora; in Soft sono piene. "
                             "Senza un effetto di sfocatura in KWin le parti trasparenti mostrano il desktop nitido: vedi «Desktop»."),
                      &body);
    {
        QVBoxLayout *s = section(body, ngText("Transparency", "Trasparenza"), ngText("100 % is solid.", "100 % è pieno."));
        QWidget *sw = s->parentWidget();
        m_preview = new NgOpacityPreview(sw);
        s->addWidget(m_preview);
        s->addSpacing(8);
        // the window's opacity is kept per look (Glass and Aurora have their own): one row, with the slider of the
        // look chosen
        m_windowOpacity = slider(30, 100, sw);
        m_auroraBody = slider(20, 100, sw);
        m_windowOpacityValue = new QLabel(sw);
        m_auroraBodyValue = new QLabel(sw);
        const QString windows = ngText("Windows", "Finestre");
        m_windowOpacity->setAccessibleName(windows);
        m_auroraBody->setAccessibleName(windows);
        auto *both = new QWidget(sw);
        auto *bothLayout = new QHBoxLayout(both);
        bothLayout->setContentsMargins(0, 0, 0, 0);
        bothLayout->setSpacing(0);
        bothLayout->addWidget(sliderRow(m_windowOpacity, m_windowOpacityValue, both));
        bothLayout->addWidget(sliderRow(m_auroraBody, m_auroraBodyValue, both));
        m_auroraBody->parentWidget()->hide(); // (one of the two at a time, also while the row is measured)
        m_glassOnly << row(s, windows,
                           ngText("Each look keeps its own. In Aurora the colour scheme's value is 60 (dark) or 40 (light); Aurora Airy takes 22 off it on a dark scheme.",
                                  "Ogni variante tiene la sua. In Aurora il valore dello schema è 60 (scuro) o 40 (chiaro); Aurora Airy ne toglie 22 su uno schema scuro."),
                           both);
        watch(m_windowOpacity);
        watch(m_auroraBody);
        // Aurora: the sidebar's own glass (Dolphin NG and the file dialog)
        m_auroraSidebar = sliderIn(s, ngText("Sidebar", "Barra laterale"),
                                   ngText("The sidebars of every application, apart from the window's glass. Aurora.", "Le barre laterali di ogni applicazione, a parte dal vetro della finestra. Aurora."), 0, 100,
                                   &m_auroraSidebarValue);
        m_auroraOnly << rowOf(m_auroraSidebar);
        m_menuOpacity = sliderIn(s, ngText("Menus and tooltips", "Menu e suggerimenti"), ngText("Drop-down lists too.", "Anche gli elenchi a tendina."), 30, 100, &m_menuOpacityValue);
        // (from the Plasma style's own panel sheet, about 41 %: under it the setting had no effect)
        m_auroraPlasmaPanel = sliderIn(s, ngText("Plasma panel", "Pannello di Plasma"),
                                       ngText("How dense the panel's sheet is: lower, more of the desktop shows through it, blurred. Aurora.",
                                              "Quanto è densa la maschera del pannello: più basso, più si vede il desktop attraverso, sfocato. Aurora."),
                                       40, 100, &m_auroraPlasmaPanelValue, ngText("Plasma follows as soon as the settings are applied.", "Plasma lo segue appena si applicano le impostazioni."));
        m_auroraOnly << rowOf(m_auroraPlasmaPanel);
    }
    {
        QVBoxLayout *s = section(body, ngText("Blur", "Sfocatura"), ngText("One strength for the whole desktop (it is a setting of KWin).", "Vale per tutto il desktop (è un'impostazione di KWin)."));
        m_blurStrength = sliderIn(s, ngText("Strength", "Intensità"), QString(), 1, 15, &m_blurStrengthValue);
        m_decorationBlur = segment(s, ngText("Blurred area behind the decoration", "Zona sfocata dietro la decorazione"),
                                   ngText("Only title bar and borders (the window asks for its own part), the whole window, or none.",
                                          "Solo barra e bordi (la finestra chiede da sé la sua parte), tutta la finestra, o niente."),
                                   {ngText("Bar and borders", "Barra e bordi"), ngText("Whole window", "Tutta la finestra"), ngText("None", "Nessuna")});
        m_glassOnly << rowOf(m_blurStrength) << rowOf(m_decorationBlur);
    }
    {
        QVBoxLayout *s = section(body, ngText("Readability", "Leggibilità"));
        // a soft shadow around text on glass, so that it reads over a light or dark window behind
        m_textShadow = segment(s, ngText("Text shadow on glass", "Ombra del testo sul vetro"),
                               ngText("A soft shadow of the opposite tone around the text, so that it stays readable over a light or dark window behind.",
                                      "Un'ombra morbida di tono opposto intorno al testo, perché resti leggibile sopra una finestra chiara o scura."),
                               {ngText("Never", "Mai"), ngText("If the contrast is low", "Se il contrasto è basso"), ngText("Always", "Sempre")},
                               ngText("What is behind cannot be seen: “if the contrast is low” puts it where a white (or black) window behind would leave the text hard to read, given the glass's opacity.",
                                      "Ciò che sta dietro non si può vedere: «se il contrasto è basso» la mette dove una finestra bianca (o nera) dietro renderebbe il testo poco leggibile, data l'opacità del vetro."));
        m_glassOnly << rowOf(m_textShadow);
        m_auroraPanel = sliderIn(s, ngText("Veil under sidebar, cards and lists", "Velo sotto barra laterale, schede ed elenchi"),
                                 ngText("How much the surfaces on the glass stand out. Aurora.", "Quanto risaltano le superfici sul vetro. Aurora."), 0, 25, &m_auroraPanelValue);
        m_auroraButton = sliderIn(s, ngText("Veil under buttons and fields", "Velo sotto pulsanti e campi"), ngText("Aurora.", "Aurora."), 0, 25, &m_auroraButtonValue);
        m_auroraOnly << rowOf(m_auroraPanel) << rowOf(m_auroraButton);
    }
    body->addStretch();
    return w;
}

QWidget *StyleConfig::pageLights()
{
    QVBoxLayout *body = nullptr;
    QWidget *w = page(ngText("Lights and colour", "Luci e colore"),
                      ngText("The lights in the corners of the window, and how much the accent colours the rest. The lights are Aurora's; the colours of the text apply in every variant.",
                             "Le luci negli angoli della finestra e quanto l'accento colora il resto. Le luci valgono solo in Aurora; i colori del testo in ogni variante."),
                      &body);
    {
        QVBoxLayout *s = section(body, ngText("Aurora's lights", "Luci di Aurora"), ngText("Only in Aurora.", "Solo in Aurora."));
        QWidget *sw = s->parentWidget();
        m_auroraGroup = sw;
        m_lightsPreview = new NgLightsPreview(sw);
        s->addWidget(m_lightsPreview);
        m_auroraCorners = toggle(s, ngText("Coloured lights in the corners", "Luci colorate negli angoli"), ngText("Off: an even sheet.", "Spento: un vetro uniforme."));
        m_auroraLights = sliderIn(s, ngText("Strength of all the lights", "Intensità di tutte le luci"), QString(), 0, 160, &m_auroraLightsValue);
        m_auroraAccentStrength = sliderIn(s, ngText("The accent's light", "Luce dell'accento"), QString(), 0, 200, &m_auroraAccentStrengthValue);
        m_auroraSecondStrength = sliderIn(s, ngText("The second colour's light", "Luce del secondo colore"), QString(), 0, 200, &m_auroraSecondStrengthValue);
        m_auroraGrain = sliderIn(s, ngText("Grain", "Grana"),
                                 ngText("A fine texture over the lights: it hides the bands that faint gradients show on some screens.",
                                        "Una trama fine sopra le luci: nasconde le bande che le sfumature tenui mostrano su certi schermi."),
                                 0, 100, &m_auroraGrainValue);
        m_auroraThickness = sliderIn(s, ngText("Thickness of the glass", "Spessore del vetro"),
                                     ngText("Lighter at the top and darker towards the bottom, with a glow inside the edges: windows look like a slab of glass more than a sheet. 0: off.",
                                            "Più chiaro in alto e più scuro verso il basso, con un alone dentro i bordi: le finestre sembrano una lastra di vetro più che un foglio. 0: spento."),
                                     0, 100, &m_auroraThicknessValue);
        m_auroraDim = toggle(s, ngText("Windows in the background dim their lights and title bar", "Le finestre in secondo piano abbassano luci e barra del titolo"));
        auto *defaults = new QPushButton(ngText("Aurora's defaults", "Valori predefiniti di Aurora"), sw);
        row(s, QString(),
            ngText("Puts back the glass of windows and sidebar, the veils, the lights, the grain, the accent in the menus, the rings and the Plasma panel.",
                   "Rimette il vetro di finestre e barra laterale, i veli, le luci, la grana, l'accento nei menu, gli anelli e il pannello di Plasma."),
            defaults);
        connect(defaults, &QPushButton::clicked, this, [this] {
            // (the presets of the scheme, and automatic again: they follow a change of scheme; the rest as the
            // settings' own defaults have them)
            auto preset = [](const char *name) {
                const KConfigSkeletonItem *item = StyleConfigData::self()->findItem(QLatin1String(name));
                return item ? item->getDefault().toInt() : 0;
            };
            const bool darkNow = QApplication::palette().color(QPalette::Window).lightnessF() < 0.5;
            m_auroraBody->setValue(darkNow ? 60 : 40);
            m_auroraSidebar->setValue(darkNow ? 50 : 40);
            m_bodyAuto = m_sidebarAuto = true;
            m_auroraPanel->setValue(preset("AuroraPanelVeil"));
            m_auroraButton->setValue(preset("AuroraButtonVeil"));
            m_auroraLights->setValue(preset("AuroraLights"));
            m_auroraAccentStrength->setValue(preset("AuroraAccentStrength"));
            m_auroraSecondStrength->setValue(preset("AuroraSecondStrength"));
            m_auroraMenuAccent->setValue(preset("AuroraMenuAccent"));
            m_auroraGrain->setValue(preset("AuroraGrain"));
            m_auroraThickness->setValue(preset("AuroraThickness"));
            m_auroraPlasmaPanel->setValue(preset("AuroraPlasmaPanel"));
            m_auroraFloatingPanel->setChecked(true);
            m_auroraRing->setCurrentIndex(preset("AuroraRing"));
            updateChanged();
        });
    }
    {
        QVBoxLayout *s = section(body, ngText("The accent in the interface", "Accento nell'interfaccia"));
        m_accentTint = toggle(s, ngText("Text and light surfaces tinged by the accent", "Testo e superfici chiare tinti dall'accento"),
                              ngText("In every variant. On dark schemes the text stays white.", "In ogni variante. Sugli schemi scuri il testo resta bianco."),
                              ngText("The text leans to the accent's colour, and fields, buttons and panels of the light looks take a tinge of it. Off: as the colour scheme has them.",
                                     "Il testo tende al colore d'accento, e campi, pulsanti e pannelli delle varianti chiare ne prendono una tinta. Spento: come li dà lo schema di colori."));
        m_auroraFull = toggle(s, ngText("Selections, the current tab and switched-on buttons in the full accent", "Selezioni, scheda corrente e pulsanti attivi in accento pieno"),
                              ngText("With white text. Off: a light sheet of the accent under the normal text. Aurora.", "Con testo bianco. Spento: un velo leggero d'accento sotto il testo normale. Aurora."));
        m_auroraMenuAccent = sliderIn(s, ngText("The accent in the menus", "Accento nei menu"), ngText("How much of it is in the menus' sheet. Aurora.", "Quanto ce n'è nel fondo dei menu. Aurora."), 0, 60,
                                      &m_auroraMenuAccentValue);
        m_auroraOnly << rowOf(m_auroraFull) << rowOf(m_auroraMenuAccent);
    }
    {
        QVBoxLayout *s = section(body, ngText("Page titles", "Titoli delle pagine"),
                                 ngText("The large titles at the top of pages, and the secondary ones (sections, list headers, notifications' titles). In every variant.",
                                        "I titoli grandi in cima alle pagine, e quelli secondari (sezioni, intestazioni delle liste, titoli delle notifiche). In ogni variante."));
        auto *tiles = new NgTiles(4, 70, s->parentWidget());
        tiles->addTile(ngTitlePicture(0), ngText("As the text", "Come il testo"));
        tiles->addTile(ngTitlePicture(1), ngText("In the accent", "In accento"));
        tiles->addTile(ngTitlePicture(2), ngText("Aurora gradient", "Sfumatura Aurora"));
        tiles->addTile(ngTitlePicture(3), ngText("Secondary titles too", "Anche i sottotitoli"));
        s->addWidget(tiles);
        m_accentText = tiles;
        watch(m_accentText);
    }
    {
        QVBoxLayout *s = section(body, ngText("Rings", "Anelli"), ngText("A dial's groove, System Monitor's gauges. Aurora.", "La corsa di una manopola, gli indicatori del Monitor di sistema. Aurora."));
        auto *tiles = new NgTiles(4, 70, s->parentWidget());
        tiles->addTile(ngRingPicture(0), ngText("Plain", "Semplice"));
        tiles->addTile(ngRingPicture(1), ngText("Gradient", "Sfumato"));
        tiles->addTile(ngRingPicture(2), ngText("With a glow", "Con alone"));
        tiles->addTile(ngRingPicture(3), ngText("Ticks", "A tacche"));
        s->addWidget(tiles);
        m_auroraRing = tiles;
        watch(m_auroraRing);
        m_auroraOnly << s->parentWidget();
    }
    body->addStretch();
    return w;
}

QWidget *StyleConfig::pageControls()
{
    QVBoxLayout *body = nullptr;
    QWidget *w = page(ngText("Controls", "Controlli"), ngText("How buttons, fields, menus and animations behave.", "Come si comportano pulsanti, campi, menu e animazioni."), &body);
    {
        QVBoxLayout *s = section(body, ngText("Focus", "Fuoco"), ngText("How the field or button in use is told apart.", "Come si riconosce il campo o il pulsante attivo."));
        auto *tiles = new NgTiles(2, 70, s->parentWidget());
        tiles->addTile(ngFocusPicture(true), ngText("A glow inside", "Bagliore interno"));
        tiles->addTile(ngFocusPicture(false), ngText("A thin outline", "Contorno sottile"));
        s->addWidget(tiles);
        m_focusGlow = tiles;
        watch(m_focusGlow);
        m_viewFocus = toggle(s, ngText("Focus indicator in lists", "Indicatore del fuoco negli elenchi"));
    }
    {
        QVBoxLayout *s = section(body, ngText("Sliders, switches and check boxes", "Cursori, interruttori e caselle"), ngText("In windows and in Plasma's popups.", "Nelle finestre e nei riquadri di Plasma."));
        auto *tiles = new NgTiles(3, 84, s->parentWidget());
        tiles->addTile(ngControlsPicture(0), ngText("Full", "Pieni"), ngText("The slider is a pill, as the switches", "Il cursore è una pillola, come gli interruttori"));
        tiles->addTile(ngControlsPicture(1), ngText("Small", "Piccoli"), ngText("The same, all of them smaller", "Uguali, ma tutti più piccoli"));
        tiles->addTile(ngControlsPicture(2), ngText("Slim sliders", "Cursori sottili"), ngText("A thin line with a knob", "Una linea sottile con il pomello"));
        s->addWidget(tiles);
        m_sliderStyle = tiles;
        watch(m_sliderStyle);
        m_auroraOnly << s->parentWidget();
    }
    {
        QVBoxLayout *s = section(body, ngText("Menus", "Menu"));
        auto *tiles = new NgTiles(2, 80, s->parentWidget());
        tiles->addTile(ngMenuPicture(true), ngText("Joined to the button", "Uniti al pulsante"), ngText("A menu and the button that opened it are one shape", "Il menu e il suo pulsante sono una forma sola"));
        tiles->addTile(ngMenuPicture(false), ngText("Apart", "Staccati"), ngText("As in Breeze", "Come in Breeze"));
        s->addWidget(tiles);
        m_menuJoin = tiles;
        watch(m_menuJoin);
        m_strongFocus = toggle(s, ngText("Strong highlight of the current item", "Evidenziazione forte della voce corrente"));
    }
    {
        QVBoxLayout *s = section(body, ngText("Animations", "Animazioni"));
        m_animations = toggle(s, ngText("Animate the controls", "Anima i controlli"), ngText("Buttons, switches, tabs.", "Pulsanti, interruttori, schede."));
        m_animationSpeed = segment(s, ngText("Speed", "Velocità"), QString(),
                                   {ngText("Very fast", "Molto rapida"), ngText("Fast", "Rapida"), ngText("Normal", "Normale"), ngText("Slow", "Lenta"), ngText("Very slow", "Molto lenta")});
        m_transitions = toggle(s, ngText("Transitions between pages", "Transizioni tra le pagine"));
    }
    {
        QVBoxLayout *s = section(body, ngText("Details", "Dettagli"));
        m_mnemonics = segment(s, ngText("Underlined letters of the keyboard shortcuts", "Lettere sottolineate delle scorciatoie"), QString(),
                              {ngText("Never", "Mai"), ngText("While Alt is held", "Con Alt premuto"), ngText("Always", "Sempre")});
        const QStringList arrows{ngText("None", "Nessuna"), ngText("One", "Una"), ngText("Two", "Due")};
        m_scrollTop = segment(s, ngText("Scroll bar arrows at the top", "Frecce in cima alla barra di scorrimento"), QString(), arrows);
        m_scrollBottom = segment(s, ngText("Scroll bar arrows at the bottom", "Frecce in fondo alla barra di scorrimento"), QString(), arrows);
        m_centeredTabs = toggle(s, ngText("Centred tabs", "Schede centrate"));
        m_tickMarks = toggle(s, ngText("Tick marks on sliders", "Tacche sui cursori"));
        m_toolbarSeparators = toggle(s, ngText("Separators between toolbar items", "Separatori tra gli elementi delle barre degli strumenti"));
    }
    body->addStretch();
    return w;
}

QWidget *StyleConfig::pageViews()
{
    QVBoxLayout *body = nullptr;
    QWidget *w = page(ngText("Sidebars and views", "Barre laterali e viste"), ngText("For every application, not only for Dolphin NG.", "Valgono per tutte le applicazioni, non solo per Dolphin NG."), &body);
    {
        QVBoxLayout *s = section(body, ngText("Sidebars", "Barre laterali"),
                                 ngText("The lists of pages of settings windows, System Settings, side panels. Dolphin NG has its own options for its panels.",
                                        "Gli elenchi di pagine delle finestre di impostazioni, Impostazioni di sistema, i pannelli laterali. Dolphin NG ha le sue opzioni per i suoi pannelli."));
        // (three of the four ways the two switches under them can stand, as pictures: a click sets both)
        auto *tiles = new NgTiles(3, 86, s->parentWidget());
        tiles->group()->setExclusive(false);
        tiles->addTile(ngSidebarPicture(true, false), ngText("Compact, as a card", "Compatte, a scheda"), ngText("Low rows, the panel a little inside the window's edges", "Righe basse, pannello staccato dai bordi"));
        tiles->addTile(ngSidebarPicture(false, false), ngText("Roomy, as a card", "Ampie, a scheda"), ngText("As each application has them", "Come le ha ogni applicazione"));
        tiles->addTile(ngSidebarPicture(true, true), ngText("Compact, flush", "Compatte, a filo"), ngText("The panel against the window's edges (Aurora)", "Pannello attaccato ai bordi della finestra (Aurora)"));
        s->addWidget(tiles);
        m_sidebarTiles = tiles;
        connect(tiles->group(), &QButtonGroup::idClicked, this, [this](int tile) {
            m_sidebarCompact->setChecked(tile != 1);
            m_sidebarFlush->setChecked(tile == 2);
            updateChanged();
        });
        m_sidebarCompact = toggle(s, ngText("Compact rows in the sidebars", "Righe compatte nelle barre laterali"),
                                  ngText("One line with a small icon, as the sidebar of Dolphin NG.", "Una riga con un'icona piccola, come la barra laterale di Dolphin NG."));
        m_sidebarFlush = toggle(s, ngText("Sidebars against the window's edges", "Barre laterali contro i bordi della finestra"),
                                ngText("Aurora: the card of a sidebar reaches the side and the foot of its window, instead of standing a little inside them.",
                                       "Aurora: la scheda di una barra laterale arriva al lato e al fondo della finestra, invece di stare un po' all'interno."));
        // (2026-12-19, the panels of Windows' Photos: sidebars and menus as cards over the window)
        m_panelLook = segment(s, ngText("Panels and menus", "Pannelli e menu"),
                              ngText("Aurora: sidebars and menus flat on the glass, or as cards over it with a soft shadow; tinted takes the second colour towards their foot. With sidebars against the window's edges the card runs to them, its shadow on the open side.",
                                     "Aurora: barre laterali e menu piatti sul vetro, oppure schede sopra di esso con un'ombra morbida; velati prendono il secondo colore verso il fondo. Con le barre contro i bordi della finestra la scheda arriva fino a loro, con l'ombra sul lato libero."),
                              {ngTextc("panels", "Flat", "Piatti"), ngTextc("panels", "Raised", "In rilievo"), ngTextc("panels", "Tinted", "Velati")});
    }
    {
        QVBoxLayout *s = section(body, ngText("Panels and views", "Pannelli e viste"));
        m_dockFrame = toggle(s, ngText("Frame around dockable panels", "Cornice attorno ai pannelli agganciabili"));
        m_sideFrame = toggle(s, ngText("Frame around side panels", "Cornice attorno ai pannelli laterali"));
        m_branchLines = toggle(s, ngText("Branch lines in folder trees", "Linee dei rami negli alberi di cartelle"));
        m_splitterProxy = toggle(s, ngText("Wider grab area for splitters", "Area di presa più larga per i divisori"));
    }
    body->addStretch();
    return w;
}

QWidget *StyleConfig::pageWindows()
{
    QVBoxLayout *body = nullptr;
    QWidget *w = page(ngText("Windows", "Finestre"), ngText("Title bar, borders, shadows and dragging.", "Barra del titolo, bordi, ombre e trascinamento."), &body);
    {
        QVBoxLayout *s = section(body, ngText("Title bar", "Barra del titolo"),
                                 ngText("“Continues the window” needs the NG Title Tone effect of KWin: see “Desktop”.", "«Continua la finestra» richiede l'effetto NG Title Tone di KWin: vedi «Desktop»."));
        auto *tiles = new NgTiles(2, 84, s->parentWidget());
        tiles->addTile(ngTitleTonePicture(true), ngText("Continues the window", "Continua la finestra"),
                       ngText("The bar takes the colour of the top of the program (Slack, VS Code, Elisa…)", "La barra prende il colore della parte alta del programma (Slack, VS Code, Elisa…)"));
        tiles->addTile(ngTitleTonePicture(false), ngText("Always the theme's", "Sempre del tema"), ngText("The colour of the look, whatever the program", "Il colore della variante, qualunque sia il programma"));
        s->addWidget(tiles);
        m_titleTone = tiles;
        watch(m_titleTone);
        QWidget *fresh = new QWidget(s->parentWidget());
        auto *freshLayout = new QVBoxLayout(fresh);
        freshLayout->setContentsMargins(0, 6, 0, 0);
        const QString freshName = ngText("Read anew at every start", "Rilette a ogni avvio");
        freshLayout->addWidget(new QLabel(freshName, fresh));
        auto *freshHint = new QLabel(ngText("A program's last colour is used again when it opens. Add here the ones that change each time.",
                                            "All'apertura si riusa l'ultimo colore del programma. Aggiungi qui quelli che cambiano ogni volta."), fresh);
        freshHint->setWordWrap(true);
        freshHint->setEnabled(false);
        freshLayout->addWidget(freshHint);
        m_toneFresh = programList(freshLayout, fresh, freshName, 84);
        s->addWidget(fresh);
        connect(tiles->group(), &QButtonGroup::idToggled, fresh, [fresh](int index, bool on) {
            if (on) {
                fresh->setVisible(index == 0);
            }
        });
        m_titleAlignment = segment(s, ngText("Title alignment", "Allineamento del titolo"), QString(),
                                   {ngText("Left", "Sinistra"), ngText("Centre", "Centro"), ngText("Centre (full width)", "Centro (tutta la larghezza)"), ngText("Right", "Destra")});
        m_buttonSize = segment(s, ngText("Button size", "Dimensione dei pulsanti"), QString(),
                               {ngText("Tiny", "Minuscoli"), ngTextc("size of the buttons", "Small", "Piccoli"), ngTextc("size of the buttons", "Medium", "Medi"), ngTextc("size of the buttons", "Large", "Grandi"), ngTextc("size of the buttons", "Very large", "Molto grandi")});
        m_titleBarPadding = sliderIn(s,
                                     ngText("Title bar vertical padding", "Spazio verticale nella barra del titolo"),
                                     ngText("Space above and below the title and buttons. Standard Breeze is 4 px; Breeze NG default is 9 px.",
                                            "Spazio sopra e sotto il titolo e i pulsanti. Breeze standard è 4 px; il valore predefinito di Breeze NG è 9 px."),
                                     2,
                                     16,
                                     &m_titleBarPaddingValue);
        m_outlineClose = toggle(s, ngText("A circle around the close button", "Cerchio attorno al pulsante di chiusura"));
        m_backgroundGradient = toggle(s, ngText("Background gradient in the title bar", "Sfumatura di sfondo nella barra"));
    }
    {
        QVBoxLayout *s = section(body, ngText("Borders and shadows", "Bordi e ombre"),
                                 ngText("One shadow for windows, menus and tooltips: the decoration and the style read the same setting.",
                                        "Una sola ombra per finestre, menu e suggerimenti: la decorazione e lo stile leggono la stessa impostazione."));
        m_shadowSize = segment(s, ngText("Shadow of windows, menus and tooltips", "Ombra di finestre, menu e suggerimenti"), QString(),
                               {ngText("None", "Nessuna"), ngTextc("size of the shadow", "Small", "Piccola"), ngTextc("size of the shadow", "Medium", "Media"), ngTextc("size of the shadow", "Large", "Grande"), ngTextc("size of the shadow", "Very large", "Molto grande")});
        m_shadowStrength = sliderIn(s, ngText("Shadow strength", "Intensità delle ombre"), QString(), 25, 510, &m_shadowStrengthValue);
        m_outline = toggle(s, ngText("Outline of the window", "Contorno della finestra"));
        m_roundedCorners = toggle(s, ngText("Round bottom corners on windows without borders", "Angoli bassi arrotondati nelle finestre senza bordi"));
        m_borderMaximized = toggle(s, ngText("Border on maximized and tiled windows", "Bordo sulle finestre massimizzate e affiancate"),
                                   ngText("Lets you resize from the edges that touch the screen's; scroll bars and close buttons no longer touch them.",
                                          "Permette di ridimensionare dai bordi che toccano quelli dello schermo; barre di scorrimento e pulsanti di chiusura non li toccano più."));
    }
    {
        // NG Edge Light, KWin's effect (2026-12-18, asked for: "due opzioni, una per abilitare solo il glow intorno alla
        // finestra e uno per animarlo")
        QVBoxLayout *s = section(body, ngText("Light round the window", "Luce intorno alla finestra"),
                                 ngText("Aurora only. Needs the NG Edge Light effect of KWin: see “Desktop”.",
                                        "Solo con Aurora. Richiede l'effetto NG Edge Light di KWin: vedi «Desktop»."));
        // (2026-12-18: "le impostazioni per il bagliore falle grafiche": tiles with a picture, as the title bar's)
        auto *kinds = new NgTiles(3, 84, s->parentWidget());
        kinds->addTile(ngEdgeLightPicture(0, false), ngText("Off", "Spento"));
        kinds->addTile(ngEdgeLightPicture(1, false), ngText("Still", "Fermo"), ngText("A soft light round the window in front", "Una luce morbida intorno alla finestra in primo piano"));
        kinds->addTile(ngEdgeLightPicture(2, false), ngText("Animated", "Animato"),
                       ngText("A lap when a window opens, then a light running slowly round", "Un giro quando una finestra si apre, poi una luce che scorre lenta"));
        s->addWidget(kinds);
        m_edgeLightKind = kinds;
        watch(m_edgeLightKind);
        auto *colours = new NgTiles(2, 84, s->parentWidget());
        colours->addTile(ngEdgeLightPicture(1, false), ngText("Accent", "Accento"), ngText("The accent's gradient, to the second colour", "Il gradiente dell'accento, verso il secondo colore"));
        colours->addTile(ngEdgeLightPicture(1, true), ngText("Window", "Finestra"),
                         ngText("The colours along its edges, livelier; silver where it is grey", "I colori lungo i suoi bordi, ravvivati; argento dove è grigia"));
        s->addWidget(colours);
        m_edgeLightColours = colours;
        watch(m_edgeLightColours);
        m_edgeLightPulse = toggle(s, ngText("Pulse", "Pulsazione"),
                                  ngText("The glow breathes gently, a breath every few seconds.", "Il bagliore respira piano, un respiro ogni pochi secondi."));
        m_edgeLightStrength = sliderIn(s, ngText("Strength of the glow", "Intensità del bagliore"), QString(), 25, 200, &m_edgeLightStrengthValue);
        m_edgeLightSoftness = sliderIn(s, ngText("Softness of the glow", "Sfumatura del bagliore"),
                                       ngText("How far it spreads out of the window and how softly it fades.", "Quanto si allarga fuori dalla finestra e quanto piano sfuma."), 0, 100,
                                       &m_edgeLightSoftnessValue);
        connect(m_edgeLightKind->group(), &QButtonGroup::idToggled, this, [this](int, bool) {
            const bool on = m_edgeLightKind->currentIndex() > 0;
            m_edgeLightColours->setEnabled(on);
            m_edgeLightPulse->setEnabled(on);
            m_edgeLightStrength->setEnabled(on);
            m_edgeLightSoftness->setEnabled(on);
        });
    }
    {
        QVBoxLayout *s = section(body, ngText("Dragging", "Trascinamento"));
        m_drag = segment(s, ngText("Drag windows from", "Trascina le finestre da"), QString(),
                         {ngText("The title bar only", "Solo barra del titolo"), ngText("Menu bar and toolbars too", "Anche menu e barre"), ngText("Any empty area", "Ogni zona vuota")});
        auto *open = new QPushButton(ngText("Open…", "Apri…"), s->parentWidget());
        row(s, ngText("Per-window exceptions and shadow colour", "Eccezioni per finestra e colore dell'ombra"),
            ngText("The window decoration's own settings: rules for single programs. Apply this page first: title bar, borders and shadows are shown as saved again when those settings close.",
                   "Le impostazioni della decorazione: regole per singoli programmi. Applica prima questa pagina: barra del titolo, bordi e ombre tornano come salvati quando quelle impostazioni si chiudono."),
            open);
        connect(open, &QPushButton::clicked, this, [this] {
            auto *dialog = new KCMultiDialog(this);
            dialog->setAttribute(Qt::WA_DeleteOnClose);
            dialog->setWindowModality(Qt::WindowModal);
            dialog->setWindowTitle(ngText("Window decoration", "Decorazione delle finestre"));
            dialog->addModule(KPluginMetaData(QStringLiteral("org.kde.kdecoration3.kcm/kcm_breezengdecoration.so")));
            // (it edits the same options as this page, and the shadow: show what it left)
            connect(dialog, &QDialog::finished, this, [this] {
                QStringList values = extraShown();
                const QStringList saved = extraSaved();
                for (int i = XTitleAlignment; i < XCount; ++i) {
                    values[i] = saved.at(i);
                }
                StyleConfigData::self()->load();
                m_loading = true;
                showExtra(values);
                m_shadowSize->setCurrentIndex(StyleConfigData::shadowSize());
                m_shadowStrength->setValue(StyleConfigData::shadowStrength());
                m_loading = false;
                updateChanged();
            });
            dialog->show();
        });
    }
    body->addStretch();
    return w;
}

QWidget *StyleConfig::pageLaunch()
{
    QVBoxLayout *body = nullptr;
    QWidget *w = page(ngText("Program start", "Avvio dei programmi"),
                      ngText("What shows while a program starts. The pre-screen is NG Launch, an effect of KWin: see “Desktop”.",
                             "Cosa si vede mentre un programma si apre. La pre-finestra è NG Launch, un effetto di KWin: vedi «Desktop»."),
                      &body);
    {
        QVBoxLayout *s = section(body, ngText("While a program starts", "Mentre un programma si apre"));
        auto *tiles = new NgTiles(3, 84, s->parentWidget());
        tiles->addTile(ngLaunchPicture(0), ngText("Pre-screen", "Pre-finestra"),
                       ngText("Where the window was last time and as large, then it dissolves into the real window", "Nel posto e nella misura dell'ultima volta, poi si dissolve nella finestra vera"));
        tiles->addTile(ngLaunchPicture(1), ngText("Bouncing icon", "Icona che rimbalza"), ngText("Plasma's classic sign, beside the pointer", "Il segnale classico di Plasma, accanto al puntatore"));
        tiles->addTile(ngLaunchPicture(2), ngText("Nothing", "Niente"), ngText("No sign until the window is there", "Nessun segnale finché la finestra non c'è"));
        s->addWidget(tiles);
        m_launchFeedback = tiles;
        watch(m_launchFeedback);
    }
    {
        QVBoxLayout *s = section(body, ngText("Kind of pre-screen", "Tipo di pre-finestra"), ngText("What appears where the window will be.", "Cosa compare dove sarà la finestra."));
        m_launchPrescreen << s->parentWidget();
        auto *tiles = new NgTiles(3, 84, s->parentWidget());
        tiles->addTile(ngLaunchKindPicture(0), ngText("Skeleton", "Scheletro"), ngText("The window with the shape of its content", "La finestra con la forma del suo contenuto"));
        tiles->addTile(ngLaunchKindPicture(1), ngText("Program's screen", "Schermata del programma"),
                       ngText("A real window in the right place, with only a large icon, the name and three dots in it", "Una finestra vera al posto giusto, con dentro solo icona grande, nome e tre puntini"));
        tiles->addTile(ngLaunchKindPicture(2), ngText("Tile", "Tessera"),
                       ngText("A small tile of glass in the middle of where the window will appear, which then widens into the window",
                              "Una tessera di vetro piccola al centro di dove comparirà la finestra, che poi si allarga nella finestra"));
        tiles->addTile(ngLaunchKindPicture(3), ngText("From the panel", "Dal pannello"),
                       ngText("The glass window grows from where you started the program to its place, and waits there",
                              "La finestra di vetro cresce dal punto da cui hai avviato il programma fino al suo posto, e lì aspetta"));
        tiles->addTile(ngLaunchKindPicture(4), ngText("Outline", "Contorno"),
                       ngText("Only the window's border with a small icon, without covering what is under it", "Solo il bordo della finestra con l'icona piccola, senza coprire quello che c'è sotto"));
        tiles->addTile(ngLaunchKindPicture(5), ngText("Discreet", "Discreto"),
                       ngText("No window: a line at the top of the screen and a pill “Opening …”", "Nessuna finestra: una linea in cima allo schermo e una pillola «Apro …»"));
        s->addWidget(tiles);
        m_launchKind = tiles;
        watch(m_launchKind);
    }
    {
        QVBoxLayout *s = section(body, ngText("What moves", "Cosa si muove"),
                                 ngText("On the shapes of the Skeleton; Line, Living Aurora and Still on every kind. Not with Discreet, which has no window.",
                                        "Sulle forme dello Scheletro; Linea, Aurora viva e Fermo su ogni tipo. Non con Discreto, che non ha una finestra."));
        m_launchStyleSection = s->parentWidget();
        auto *tiles = new NgTiles(4, 62, s->parentWidget());
        tiles->addTile(ngLaunchStylePicture(0), ngText("Gleam", "Riflesso"), ngText("A light runs across the shapes", "Una luce scorre sulle forme"));
        tiles->addTile(ngLaunchStylePicture(1), ngText("Breath", "Respiro"), ngText("The shapes brighten and fade together", "Le forme si schiariscono e si attenuano insieme"));
        tiles->addTile(ngLaunchStylePicture(2), ngText("Build-up", "Composizione"), ngText("The shapes arrive one after the other", "Le forme arrivano una dopo l'altra"));
        tiles->addTile(ngLaunchStylePicture(3), ngText("Line", "Linea"), ngText("A line of the accent runs under the title", "Una linea d'accento corre sotto il titolo"));
        tiles->addTile(ngLaunchStylePicture(4), ngText("Wave", "Onda"), ngText("The shapes light up in turn", "Le forme si accendono a turno"));
        tiles->addTile(ngLaunchStylePicture(5), ngText("Living Aurora", "Aurora viva"), ngText("The lights of the glass move slowly", "Si muovono piano le luci del vetro"));
        tiles->addTile(ngLaunchStylePicture(6), ngText("Still", "Fermo"), ngText("Nothing moves", "Niente si muove"));
        s->addWidget(tiles);
        m_launchStyle = tiles;
        watch(m_launchStyle);
    }
    {
        QVBoxLayout *s = section(body, ngText("Pre-screen", "Pre-finestra"));
        m_launchPrescreen << s->parentWidget();
        m_launchDelay = sliderIn(s, ngText("Shows after", "Compare dopo"),
                                 ngText("Programs quicker than this open without a pre-screen.", "I programmi più rapidi di così si aprono senza pre-finestra."), 0, 500, &m_launchDelayValue);
        m_launchDelay->setSingleStep(10);
        m_launchDelay->setPageStep(50);
        m_launchDissolve = segment(s, ngText("Dissolving into the real window", "Dissolvenza nella finestra vera"), QString(),
                                   {ngTextc("how the pre-screen gives way", "At once", "Immediata"), ngText("Quick", "Rapida"), ngText("Soft", "Morbida")});
        m_launchRemember = toggle(s, ngText("Remember where each program's window was, and how large", "Ricorda posizione e misura di ogni programma"));
        m_launchWait = toggle(s, ngText("Wait until the window has drawn its content", "Aspetta che la finestra abbia disegnato il contenuto"),
                              ngText("Avoids the flash of an empty window; costs a few tenths of a second.", "Evita il lampo di una finestra vuota; costa qualche decimo di secondo."));
        m_launchZoom = toggle(s, ngText("Grows out of where you clicked", "Esce in zoom dal punto in cui hai cliccato"),
                              ngText("The pre-screen grows from the icon you started the program with to its place, while it appears.",
                                     "La pre-finestra cresce dall'icona da cui hai avviato il programma fino al suo posto, mentre compare."));
    }
    {
        QVBoxLayout *s = section(body, ngText("Programs without a pre-screen", "Programmi senza pre-finestra"),
                                 ngText("No pre-screen for these: they open as they would without NG Launch.", "Per questi niente pre-finestra: si aprono come farebbero senza NG Launch."));
        QWidget *sw = s->parentWidget();
        m_launchPrescreen << sw;
        m_launchExclude = programList(s, sw, ngText("Programs without a pre-screen", "Programmi senza pre-finestra"), 120);
    }
    {
        QVBoxLayout *s = section(body, ngText("Remembered places", "Posizioni ricordate"));
        m_placesCount = new QLabel(s->parentWidget());
        m_placesForget = new QPushButton(QIcon::fromTheme(QStringLiteral("edit-clear-history")), ngText("Forget all remembered places", "Dimentica tutte le posizioni"), s->parentWidget());
        row(s, QString(), QString(), m_placesForget);
        // (the count where the row's name would be: it changes)
        static_cast<QBoxLayout *>(rowOf(m_placesForget)->layout())->insertWidget(0, m_placesCount, 1);
        connect(m_placesForget, &QPushButton::clicked, this, [this] {
            if (QMessageBox::question(this, ngText("Remembered places", "Posizioni ricordate"),
                                      ngText("Forget where the window of every program was? The next pre-screen of each will show in the middle of the screen, until its window has been seen once more. This is done at once.",
                                             "Dimenticare dov'era la finestra di ogni programma? La prossima pre-finestra di ciascuno comparirà al centro dello schermo, finché la sua finestra non sarà stata vista di nuovo. Viene fatto subito."))
                != QMessageBox::Yes) {
                return;
            }
            ngForgetPlaces();
            reconfigureEffect("ng_launch");
            refreshPlaces();
        });
    }
    body->addStretch();
    return w;
}

QWidget *StyleConfig::pageDesktop()
{
    QVBoxLayout *body = nullptr;
    QWidget *w = page(ngText("Desktop", "Desktop"),
                      ngText("What Breeze NG touches outside the windows: Plasma's panel and the effects of the compositor.",
                             "Quello che Breeze NG tocca fuori dalle finestre: il pannello di Plasma e gli effetti del compositore."),
                      &body);
    {
        QVBoxLayout *s = section(body, ngText("Plasma panel", "Pannello di Plasma"), ngText("Aurora. Plasma follows as soon as the settings are applied.", "Aurora. Plasma lo segue appena si applicano le impostazioni."));
        m_auroraOnly << s->parentWidget();
        m_auroraFloatingPanel = toggle(s, ngText("Floating panel", "Pannello galleggiante"),
                                       ngText("Apart from the screen edge, with round corners. A panel you then change in Plasma's own settings is left as you set it.",
                                              "Staccato dal bordo dello schermo, con gli angoli arrotondati. Un pannello che poi cambi dalle impostazioni di Plasma resta come lo hai messo."));
        // (issue #26: Plasma draws no panel thinner than its two corners)
        m_panelCorners = segment(s, ngText("Corners", "Angoli"),
                                 ngText("Smaller corners let the panel be thinner: Plasma will not make a panel thinner than its two corners. Plasma starts again to use them.",
                                        "Angoli più piccoli permettono un pannello più sottile: Plasma non fa un pannello più sottile dei suoi due angoli. Plasma si riavvia per usarli."),
                                 {ngText("Large (18 px)", "Ampi (18 px)"), ngText("Round (14 px)", "Arrotondati (14 px)"), ngText("Medium (9 px)", "Medi (9 px)"), ngText("Small (6 px)", "Piccoli (6 px)")});
        watch(m_panelCorners);
        // (the same setting as on the Glass page: the two sliders move together)
        m_plasmaPanelDesktop = slider(40, 100, s->parentWidget());
        m_plasmaPanelDesktopValue = new QLabel(s->parentWidget());
        m_plasmaPanelDesktop->setAccessibleName(ngText("Panel density", "Densità del pannello"));
        row(s, ngText("Panel density", "Densità del pannello"), ngText("The same setting as on the Glass page.", "La stessa regolazione della pagina Vetro."),
            sliderRow(m_plasmaPanelDesktop, m_plasmaPanelDesktopValue, s->parentWidget()));
        connect(m_plasmaPanelDesktop, &QSlider::valueChanged, m_auroraPlasmaPanel, &QSlider::setValue);
        connect(m_auroraPlasmaPanel, &QSlider::valueChanged, m_plasmaPanelDesktop, &QSlider::setValue);
    }
    {
        QVBoxLayout *s = section(body, ngText("KWin effects", "Effetti di KWin"),
                                 ngText("Whether each effect is there and on, and a switch for it: it acts at once, without Apply.",
                                        "Se ogni effetto c'è ed è attivo, e il suo interruttore: agisce subito, senza Applica."));
        for (const EffectInfo &effect : ngEffects) {
            auto *card = new NgEffectCard(effect, s->parentWidget());
            m_effectCards.append(card);
            s->addWidget(card);
        }
        auto *effects = new QPushButton(QIcon::fromTheme(QStringLiteral("preferences-desktop-effects")), ngText("Desktop effects…", "Effetti del desktop…"), s->parentWidget());
        row(s, QString(),
            ngText("Better Blur DX and KDE Rounded Corners are external projects: the Breeze NG installer installs Better Blur DX only if you ask. For problems with them, refer to their repositories.",
                   "Better Blur DX e KDE Rounded Corners sono progetti esterni: l'installer di Breeze NG installa Better Blur DX solo se lo chiedi. Per problemi con loro, vale il loro repository."),
            effects);
        connect(effects, &QPushButton::clicked, this, [] {
            QProcess::startDetached(QStringLiteral("systemsettings"), {QStringLiteral("kcm_kwin_effects")});
        });
    }
    {
        QVBoxLayout *s = section(body, ngText("Going back", "Ripristino"));
        auto *reset = new QPushButton(QIcon::fromTheme(QStringLiteral("edit-reset")), ngText("Restore", "Ripristina"), s->parentWidget());
        auto *back = new QPushButton(QIcon::fromTheme(QStringLiteral("edit-undo")), ngText("Back to Breeze", "Torna a Breeze"), s->parentWidget());
        row(s, ngText("Breeze NG's defaults", "Valori predefiniti di Breeze NG"),
            ngText("Every page shows its defaults, kept with Apply. The accent and the icons are left alone.", "Ogni pagina mostra i suoi valori predefiniti, tenuti con Applica. Lascia stare accento e icone."), reset);
        row(s, ngText("Back to Breeze", "Torna a Breeze"),
            ngText("KDE's application style and window decoration. Breeze NG stays installed.", "Stile delle applicazioni e decorazione delle finestre di KDE. Breeze NG resta installato."), back);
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
    }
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
    auto *note = new QLabel(ngText("“Breeze NG's defaults” and “Back to Breeze” are on the Desktop page.", "«Valori predefiniti di Breeze NG» e «Torna a Breeze» sono nella pagina Desktop."), w);
    note->setEnabled(false);
    note->setWordWrap(true);
    body->addWidget(note);
    body->addStretch();
    return w;
}

void StyleConfig::refreshEffects()
{
    for (NgEffectCard *card : std::as_const(m_effectCards)) {
        card->refresh();
    }
}

void StyleConfig::refreshPlaces()
{
    if (!m_placesCount) {
        return;
    }
    const int programs = ngRememberedPlaces();
    m_placesCount->setText(ngTextn(programs, "The place of %1 program is remembered.", "The places of %1 programs are remembered.",
                                  "È ricordata la posizione di %1 programma.", "Sono ricordate le posizioni di %1 programmi.")
                              .arg(programs));
    m_placesForget->setEnabled(programs > 0);
}

//* a list of programs with its two buttons, to add one and to take one away
QListWidget *StyleConfig::programList(QVBoxLayout *layout, QWidget *parent, const QString &name, int height)
{
    auto *list = new QListWidget(parent);
    list->setFixedHeight(height);
    list->setAccessibleName(name);
    layout->addWidget(list);
    auto *buttons = new QHBoxLayout();
    buttons->setContentsMargins(0, 8, 0, 10);
    auto *add = new QPushButton(QIcon::fromTheme(QStringLiteral("list-add")), ngText("Add a program…", "Aggiungi un programma…"), parent);
    auto *remove = new QPushButton(QIcon::fromTheme(QStringLiteral("list-remove")), ngText("Remove", "Togli"), parent);
    remove->setEnabled(false);
    buttons->addWidget(add);
    buttons->addWidget(remove);
    buttons->addStretch();
    layout->addLayout(buttons);
    connect(list, &QListWidget::itemSelectionChanged, remove, [list, remove] {
        remove->setEnabled(!list->selectedItems().isEmpty());
    });
    connect(add, &QPushButton::clicked, this, [this, list] {
        const QString program = ngPickProgram(this);
        if (!program.isEmpty()) {
            addProgram(list, program);
            updateChanged();
        }
    });
    connect(remove, &QPushButton::clicked, this, [this, list] {
        qDeleteAll(list->selectedItems());
        updateChanged();
    });
    return list;
}

void StyleConfig::addProgram(QListWidget *list, const QString &program)
{
    for (int i = 0; i < list->count(); ++i) {
        if (list->item(i)->data(Qt::UserRole).toString() == program) {
            return;
        }
    }
    auto *item = new QListWidgetItem(ngProgramName(program), list);
    item->setData(Qt::UserRole, program);
}

//* the ids of a list's programs, one a line
QString StyleConfig::programsOf(const QListWidget *list)
{
    QStringList programs;
    for (int i = 0; i < list->count(); ++i) {
        programs << list->item(i)->data(Qt::UserRole).toString();
    }
    return programs.join(QLatin1Char('\n'));
}

//* what is not among the style's own settings, as the page shows it (see the enumeration Extra)
QStringList StyleConfig::extraShown() const
{
    QStringList values;
    values.reserve(XCount);
    values << QString::number(m_decorationBlur->currentIndex());
    values << ngFlag(m_titleTone->currentIndex() == 0);
    values << programsOf(m_toneFresh);
    values << QString::number(m_launchFeedback->currentIndex());
    values << QString::number(m_launchKind->currentIndex());
    values << QString::number(m_launchStyle->currentIndex());
    values << QString::number(m_launchDelay->value());
    values << QString::number(m_launchDissolve->currentIndex());
    values << ngFlag(m_launchRemember->isChecked());
    values << ngFlag(m_launchWait->isChecked());
    values << ngFlag(m_launchZoom->isChecked());
    values << programsOf(m_launchExclude);
    values << QString::number(m_titleAlignment->currentIndex());
    values << QString::number(m_buttonSize->currentIndex());
    values << QString::number(m_titleBarPadding->value());
    values << ngFlag(m_outlineClose->isChecked());
    values << ngFlag(m_backgroundGradient->isChecked());
    values << ngFlag(m_outline->isChecked());
    values << ngFlag(m_roundedCorners->isChecked());
    values << ngFlag(m_borderMaximized->isChecked());
    // (the tiles: off, still, animated; off keeps the animation as it was, for when the glow comes back)
    const int kind = m_edgeLightKind->currentIndex();
    values << ngFlag(kind > 0);
    values << ngFlag(kind == 2 || (kind == 0 && m_edgeLightAnimatedKept));
    values << ngFlag(m_edgeLightPulse->isChecked());
    values << QString::number(m_edgeLightStrength->value());
    values << QString::number(m_edgeLightColours->currentIndex());
    values << QString::number(m_edgeLightSoftness->value());
    values << QString::number(m_panelCorners->currentIndex());
    return values;
}

void StyleConfig::showExtra(const QStringList &values)
{
    auto on = [&values](Extra which) {
        return values.at(which) == QLatin1String("1");
    };
    m_decorationBlur->setCurrentIndex(values.at(XDecorationBlur).toInt());
    m_titleTone->setCurrentIndex(on(XTitleTone) ? 0 : 1);
    m_launchFeedback->setCurrentIndex(values.at(XFeedback).toInt());
    m_launchKind->setCurrentIndex(values.at(XKind).toInt());
    m_launchStyle->setCurrentIndex(values.at(XStyle).toInt());
    m_launchDelay->setValue(values.at(XDelay).toInt());
    m_launchDissolve->setCurrentIndex(values.at(XDissolve).toInt());
    m_launchRemember->setChecked(on(XRemember));
    m_launchWait->setChecked(on(XWait));
    m_launchZoom->setChecked(on(XZoom));
    const auto showPrograms = [this, &values](QListWidget *list, Extra which) {
        list->clear();
        const QStringList programs = values.at(which).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        for (const QString &program : programs) {
            addProgram(list, program);
        }
    };
    showPrograms(m_launchExclude, XExclude);
    showPrograms(m_toneFresh, XToneFresh);
    m_titleAlignment->setCurrentIndex(values.at(XTitleAlignment).toInt());
    m_buttonSize->setCurrentIndex(values.at(XButtonSize).toInt());
    m_titleBarPadding->setValue(qBound(2, values.at(XTitleBarPadding).toInt(), 16));
    m_outlineClose->setChecked(on(XOutlineClose));
    m_backgroundGradient->setChecked(on(XGradient));
    m_outline->setChecked(on(XOutline));
    m_roundedCorners->setChecked(on(XRounded));
    m_borderMaximized->setChecked(on(XBorderMaximized));
    m_edgeLightKind->setCurrentIndex(!on(XEdgeLight) ? 0 : on(XEdgeLightAnimated) ? 2 : 1);
    m_edgeLightAnimatedKept = on(XEdgeLightAnimated);
    m_edgeLightPulse->setChecked(on(XEdgeLightPulse));
    m_edgeLightPulse->setEnabled(on(XEdgeLight));
    m_edgeLightStrength->setValue(values.at(XEdgeLightStrength).toInt());
    m_edgeLightStrength->setEnabled(on(XEdgeLight));
    m_edgeLightColours->setCurrentIndex(values.at(XEdgeLightColours).toInt());
    m_edgeLightColours->setEnabled(on(XEdgeLight));
    m_edgeLightSoftness->setValue(values.at(XEdgeLightSoftness).toInt());
    m_edgeLightSoftness->setEnabled(on(XEdgeLight));
    m_panelCorners->setCurrentIndex(values.at(XPanelCorners).toInt());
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
    const int look = chosenLook();
    const bool airy = m_look->currentIndex() == 3;
    const bool variantChanged = ngCurrentLook() != look;
    StyleConfigData::setVariant(look);
    // (Aurora Airy: here for when the decoration's theme does not name the look, see ngCurrentAuroraLight)
    StyleConfigData::setAuroraAiry(airy);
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
    StyleConfigData::setAuroraThickness(m_auroraThickness->value());
    StyleConfigData::setAuroraPlasmaPanel(m_auroraPlasmaPanel->value());
    StyleConfigData::setAuroraFloatingPanel(m_auroraFloatingPanel->isChecked());
    StyleConfigData::setAuroraRing(m_auroraRing->currentIndex());
    const bool accentRight = m_auroraAccentRight->currentIndex() == 1;
    const bool secondChanged = StyleConfigData::auroraSecondAccent() != m_auroraSecond || StyleConfigData::auroraDimInactive() != m_auroraDim->isChecked()
        || StyleConfigData::auroraAccentRight() != accentRight;
    StyleConfigData::setAuroraAccentRight(accentRight);
    StyleConfigData::setAuroraDimInactive(m_auroraDim->isChecked());
    StyleConfigData::setAuroraFullSelection(m_auroraFull->isChecked());
    StyleConfigData::setAuroraCornerLights(m_auroraCorners->isChecked());
    StyleConfigData::setAccentTint(m_accentTint->isChecked());
    StyleConfigData::setAccentText(m_accentText->currentIndex());
    StyleConfigData::setSidebarCompact(m_sidebarCompact->isChecked());
    StyleConfigData::setSidebarFlush(m_sidebarFlush->isChecked());
    StyleConfigData::setPanelLook(m_panelLook->currentIndex() == 1 ? QStringLiteral("raised") : m_panelLook->currentIndex() == 2 ? QStringLiteral("tinted") : QString());
    StyleConfigData::setAuroraSecondAccent(m_auroraSecond);
    const bool blurChanged = m_blurStrength->value() != blurStrength();
    if (blurChanged) {
        setBlurStrength(m_blurStrength->value());
    }
    // the window decoration draws the title bar with the same glass and lights
    bool decorationChanged = blurChanged || secondChanged || m_auroraBody->value() != m_savedAuroraBody || m_auroraLights->value() != m_savedAuroraLights || m_auroraAccentStrength->value() != m_savedAccentStrength
        || m_auroraSecondStrength->value() != m_savedSecondStrength || m_auroraGrain->value() != m_savedAuroraGrain
        || m_auroraThickness->value() != m_savedAuroraThickness;
    m_savedAuroraGrain = m_auroraGrain->value();
    m_savedAuroraThickness = m_auroraThickness->value();
    m_savedAuroraBody = m_auroraBody->value();
    m_savedAuroraLights = m_auroraLights->value();
    m_savedAccentStrength = m_auroraAccentStrength->value();
    m_savedSecondStrength = m_auroraSecondStrength->value();
    StyleConfigData::setAnimationsEnabled(m_animations->isChecked());
    StyleConfigData::setAnimationsDuration(animationDurations[qBound(0, m_animationSpeed->currentIndex(), 4)]);
    StyleConfigData::setStackedWidgetTransitionsEnabled(m_transitions->isChecked());
    StyleConfigData::setMnemonicsMode(m_mnemonics->currentIndex());
    StyleConfigData::setScrollBarSubLineButtons(m_scrollTop->currentIndex());
    StyleConfigData::setScrollBarAddLineButtons(m_scrollBottom->currentIndex());
    StyleConfigData::setTabBarDrawCenteredTabs(m_centeredTabs->isChecked());
    StyleConfigData::setSliderDrawTickMarks(m_tickMarks->isChecked());
    StyleConfigData::setSliderStyle(m_sliderStyle->currentIndex());
    StyleConfigData::setFocusGlow(m_focusGlow->currentIndex() == 0);
    StyleConfigData::setMenuJoin(m_menuJoin->currentIndex() == 0);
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

    // what is kept outside the style's settings: the decoration's blurred area and options, the title tone, NG Launch
    {
        const QStringList shown = extraShown(), saved = extraSaved();
        if (shown != saved) {
            extraSave(shown);
            // (the animation as now saved: the glow switched off later keeps this one, not the one the page opened with;
            // review)
            m_edgeLightAnimatedKept = shown.at(XEdgeLightAnimated) == QLatin1String("1");
            bool launchChanged = false, windowsChanged = false;
            for (int i = 0; i < XCount; ++i) {
                if (shown.at(i) != saved.at(i)) {
                    (i >= XFeedback && i <= XExclude ? launchChanged : windowsChanged) = true;
                }
            }
            if (launchChanged) {
                // (the effect itself is told: KWin's own reconfiguration does not reach the effects. It also reads
                // its settings at every program start, so nothing is lost when it is not there to hear)
                reconfigureEffect("ng_launch");
            }
            if (shown.at(XTitleTone) != saved.at(XTitleTone)) {
                reconfigureEffect("ng_titletone");
            }
            if (shown.at(XEdgeLight) != saved.at(XEdgeLight) || shown.at(XEdgeLightAnimated) != saved.at(XEdgeLightAnimated)
                || shown.at(XEdgeLightPulse) != saved.at(XEdgeLightPulse) || shown.at(XEdgeLightStrength) != saved.at(XEdgeLightStrength)
                || shown.at(XEdgeLightColours) != saved.at(XEdgeLightColours) || shown.at(XEdgeLightSoftness) != saved.at(XEdgeLightSoftness)) {
                reconfigureEffect("ng_edgelight");
            }
            if (shown.at(XPanelCorners) != saved.at(XPanelCorners)) {
                applyPanelCorners(panelRadii[qBound(0, shown.at(XPanelCorners).toInt(), 3)]);
            }
            if (windowsChanged) {
                decorationChanged = true;
#if HAVE_QTDBUS
                // (the decoration's shadows and options, as its own settings module tells of them)
                QDBusConnection::sessionBus().send(
                    QDBusMessage::createSignal(QStringLiteral("/BreezeDecoration"), QStringLiteral("org.kde.Breeze.Style"), QStringLiteral("reparseConfiguration")));
#endif
            }
        }
    }

    // the choices of what goes with the look, remembered for next time
    auto settings = KSharedConfig::openConfig(QStringLiteral("breezengrc"))->group(QStringLiteral("Settings"));
    settings.writeEntry("ApplyDecoration", m_applyDecoration->isChecked());
    settings.writeEntry("ApplyColours", m_applyColours->isChecked());
    settings.sync();

    const QString variant = look == StyleConfigData::Aurora ? (airy ? QStringLiteral("Aurora Light") : QStringLiteral("Aurora"))
        : look == StyleConfigData::Glass ? QStringLiteral("Glass")
                                         : QStringLiteral("Soft");
    {
        // The look follows the decoration theme KWin was given: set it, or the choice above would not hold. Also when
        // the decoration is not to be applied but is Breeze NG's already: its theme's name is where the style, the
        // decoration and the Kirigami plugin read the look from, Aurora Airy included (which was saved only with
        // "apply the decoration" ticked, and a look chosen without it did not hold). Another decoration's theme is
        // left alone: the look is then read from the settings saved above.
        auto kwin = KSharedConfig::openConfig(QStringLiteral("kwinrc"))->group(QStringLiteral("org.kde.kdecoration2"));
        const bool ours = kwin.readEntry("library") == QLatin1String("org.kde.breezeng");
        if ((m_applyDecoration->isChecked() || ours) && (!ours || kwin.readEntry("theme") != QStringLiteral("Breeze NG ") + variant)) {
            kwin.writeEntry("library", QStringLiteral("org.kde.breezeng"));
            kwin.writeEntry("theme", QStringLiteral("Breeze NG ") + variant);
            kwin.sync();
            reloadKWin();
        } else if (decorationChanged) {
            reloadKWin();
        }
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
    // (the outline icons in the accent: under any new accent, also one picked elsewhere since the last time)
    if (ngAccentIconsStale(ngOutlineAccent()) && !ngAccentIcons(this, ngOutlineAccent())) {
        QMessageBox::warning(this, ngText("Icons", "Icone"), ngText("Some icons could not be written. Apply again to retry.", "Alcune icone non si sono potute scrivere. Applica di nuovo per riprovare."));
    }
    if (m_iconRound->isEnabled() && (m_iconRound->currentIndex() != m_savedIconRound || m_roundStale)) {
        m_roundStale = !ngRoundIcons(this, m_iconRound->currentIndex());
        if (m_roundStale) {
            QMessageBox::warning(this, ngText("Icons", "Icone"), ngText("Some icons could not be written. Apply again to retry.", "Alcune icone non si sono potute scrivere. Applica di nuovo per riprovare."));
        }
        m_savedIconRound = m_iconRound->currentIndex();
    }
    updateChanged();
}

//__________________________________________________________________
void StyleConfig::defaults()
{
    // the page shows the defaults, while the settings in memory go back to what is saved: compared with the defaults
    // themselves, the page matched them, said "nothing changed", and OK saved nothing (the old settings came back)
    const int savedGrain = m_savedAuroraGrain, savedBody = m_savedAuroraBody, savedLights = m_savedAuroraLights;
    const int savedThickness = m_savedAuroraThickness; // (as the others: Apply then sees a change of the thickness alone; review)
    const int savedAccent = m_savedAccentStrength, savedSecond = m_savedSecondStrength;
    const bool tried = m_accentTried; // (an accent on trial stays one: load() takes what it finds for applied)
    const QString accentBefore = m_savedAccent, secondBefore = m_savedSecond;
    const int lookShown = m_look->currentIndex();
    StyleConfigData::self()->setDefaults();
    load();
    StyleConfigData::self()->load();
    m_accentTried = tried;
    m_savedAccent = accentBefore;
    m_savedSecond = secondBefore;
    m_savedAuroraGrain = savedGrain;
    m_savedAuroraThickness = savedThickness;
    m_savedAuroraBody = savedBody;
    m_savedAuroraLights = savedLights;
    m_savedAccentStrength = savedAccent;
    m_savedSecondStrength = savedSecond;
    // the look stays the one chosen (a global theme sets it); everything about it goes back to its defaults
    m_loading = true;
    m_look->setCurrentIndex(lookShown);
    m_blurStrength->setValue(15); // KWin's own default
    m_applyDecoration->setChecked(true);
    m_applyColours->setChecked(true);
    showExtra(extraSaved(true));
    m_loading = false;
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
    if (!m_built) {
        return;
    }
    // the labels and the previews follow the controls
    m_windowOpacityValue->setText(QStringLiteral("%1 %").arg(m_windowOpacity->value()));
    m_menuOpacityValue->setText(QStringLiteral("%1 %").arg(m_menuOpacity->value()));
    m_auroraBodyValue->setText(QStringLiteral("%1 %").arg(m_auroraBody->value()));
    m_auroraSidebarValue->setText(QStringLiteral("%1 %").arg(m_auroraSidebar->value()));
    m_auroraPanelValue->setText(QStringLiteral("%1 %").arg(m_auroraPanel->value()));
    m_edgeLightStrengthValue->setText(QStringLiteral("%1 %").arg(m_edgeLightStrength->value()));
    m_edgeLightSoftnessValue->setText(QStringLiteral("%1 %").arg(m_edgeLightSoftness->value()));
    m_auroraButtonValue->setText(QStringLiteral("%1 %").arg(m_auroraButton->value()));
    m_auroraLightsValue->setText(QStringLiteral("%1 %").arg(m_auroraLights->value()));
    m_auroraAccentStrengthValue->setText(QStringLiteral("%1 %").arg(m_auroraAccentStrength->value()));
    m_auroraSecondStrengthValue->setText(QStringLiteral("%1 %").arg(m_auroraSecondStrength->value()));
    m_auroraMenuAccentValue->setText(QStringLiteral("%1 %").arg(m_auroraMenuAccent->value()));
    m_auroraGrainValue->setText(QStringLiteral("%1 %").arg(m_auroraGrain->value()));
    m_auroraThicknessValue->setText(QStringLiteral("%1 %").arg(m_auroraThickness->value()));
    m_auroraPlasmaPanelValue->setText(QStringLiteral("%1 %").arg(m_auroraPlasmaPanel->value()));
    m_plasmaPanelDesktopValue->setText(QStringLiteral("%1 %").arg(m_plasmaPanelDesktop->value()));
    m_blurStrengthValue->setText(QString::number(m_blurStrength->value()));
    m_shadowStrengthValue->setText(QStringLiteral("%1 %").arg(qRound(m_shadowStrength->value() * 100.0 / 255.0)));
    m_titleBarPaddingValue->setText(QStringLiteral("%1 px").arg(m_titleBarPadding->value()));
    m_launchDelayValue->setText(m_launchDelay->value() == 0 ? ngText("At once", "Subito") : QStringLiteral("%1 ms").arg(m_launchDelay->value()));
    const bool aurora = auroraChosen(), glass = glassChosen();
    // what is Aurora's is there to be seen, but not to be set, in the other looks; so is the glass's in Soft
    m_auroraGroup->setEnabled(aurora);
    m_secondGroup->setEnabled(aurora);
    for (QWidget *widget : std::as_const(m_auroraOnly)) {
        widget->setEnabled(aurora);
    }
    for (QWidget *widget : std::as_const(m_glassOnly)) {
        widget->setEnabled(glass || aurora);
    }
    m_windowOpacity->parentWidget()->setVisible(!aurora);
    m_auroraBody->parentWidget()->setVisible(aurora);
    m_animationSpeed->setEnabled(m_animations->isChecked());
    for (QWidget *widget : std::as_const(m_launchPrescreen)) {
        widget->setEnabled(m_launchFeedback->currentIndex() == 0);
    }
    // (what moves, moves on a window: Discreet has none)
    m_launchStyleSection->setEnabled(m_launchFeedback->currentIndex() == 0 && m_launchKind->currentIndex() != 5);
    m_preview->setOpacities(aurora ? m_auroraBody->value() : m_windowOpacity->value(), m_menuOpacity->value(), glass || aurora);
    m_lightsPreview->setLights(m_auroraCorners->isChecked(), m_auroraLights->value(), m_auroraAccentStrength->value(), m_auroraSecondStrength->value(), m_auroraSecond,
                               m_auroraAccentRight->currentIndex() == 1, m_look->currentIndex() == 3);
    // the sidebars' tiles show how the two switches stand
    {
        const bool compact = m_sidebarCompact->isChecked(), flush = m_sidebarFlush->isChecked();
        const bool shown[] = {compact && !flush, !compact && !flush, compact && flush};
        for (int i = 0; i < 3; ++i) {
            m_sidebarTiles->group()->button(i)->setChecked(shown[i]);
        }
    }
    if (m_loading) {
        return;
    }

    const auto settings = KSharedConfig::openConfig(QStringLiteral("breezengrc"))->group(QStringLiteral("Settings"));
    const int lookSaved = ngCurrentLook() == StyleConfigData::Aurora ? (ngCurrentAuroraLight() ? 3 : 2) : ngCurrentLook() == StyleConfigData::Glass ? 1 : 0;
    const bool modified = m_look->currentIndex() != lookSaved
        || m_applyDecoration->isChecked() != settings.readEntry("ApplyDecoration", true) || m_applyColours->isChecked() != settings.readEntry("ApplyColours", true)
        || m_windowOpacity->value() != StyleConfigData::windowOpacity() || m_menuOpacity->value() != StyleConfigData::menuOpacity()
        || m_auroraBody->value() != ngOpacityShown(StyleConfigData::auroraBodyOpacity(), 60, 40)
        || m_auroraSidebar->value() != ngOpacityShown(StyleConfigData::auroraSidebarOpacity(), 50, 40) || m_auroraPanel->value() != StyleConfigData::auroraPanelVeil()
        || m_auroraButton->value() != StyleConfigData::auroraButtonVeil() || m_auroraLights->value() != StyleConfigData::auroraLights()
        || m_auroraAccentStrength->value() != StyleConfigData::auroraAccentStrength() || m_auroraSecondStrength->value() != StyleConfigData::auroraSecondStrength()
        || m_auroraMenuAccent->value() != StyleConfigData::auroraMenuAccent() || m_auroraGrain->value() != StyleConfigData::auroraGrain()
        || m_auroraThickness->value() != StyleConfigData::auroraThickness()
        || m_auroraPlasmaPanel->value() != StyleConfigData::auroraPlasmaPanel() || m_auroraFloatingPanel->isChecked() != StyleConfigData::auroraFloatingPanel()
        || m_auroraRing->currentIndex() != StyleConfigData::auroraRing() || m_auroraSecond != StyleConfigData::auroraSecondAccent()
        || m_auroraDim->isChecked() != StyleConfigData::auroraDimInactive() || (m_auroraAccentRight->currentIndex() == 1) != StyleConfigData::auroraAccentRight()
        || m_auroraFull->isChecked() != StyleConfigData::auroraFullSelection() || m_auroraCorners->isChecked() != StyleConfigData::auroraCornerLights()
        || m_accentTint->isChecked() != StyleConfigData::accentTint() || m_accentText->currentIndex() != StyleConfigData::accentText()
        || m_sidebarCompact->isChecked() != StyleConfigData::sidebarCompact() || m_sidebarFlush->isChecked() != StyleConfigData::sidebarFlush()
        || m_panelLook->currentIndex() != panelLookIndex(StyleConfigData::panelLook())
        || m_blurStrength->value() != blurStrength() || m_textShadow->currentIndex() != StyleConfigData::textShadow()
        || m_animations->isChecked() != StyleConfigData::animationsEnabled() || m_animationSpeed->currentIndex() != animationIndex()
        || m_transitions->isChecked() != StyleConfigData::stackedWidgetTransitionsEnabled() || m_mnemonics->currentIndex() != StyleConfigData::mnemonicsMode()
        || m_scrollTop->currentIndex() != StyleConfigData::scrollBarSubLineButtons() || m_scrollBottom->currentIndex() != StyleConfigData::scrollBarAddLineButtons()
        || m_centeredTabs->isChecked() != StyleConfigData::tabBarDrawCenteredTabs() || m_tickMarks->isChecked() != StyleConfigData::sliderDrawTickMarks()
        || m_sliderStyle->currentIndex() != StyleConfigData::sliderStyle()
        || (m_focusGlow->currentIndex() == 0) != StyleConfigData::focusGlow() || (m_menuJoin->currentIndex() == 0) != StyleConfigData::menuJoin()
        || m_viewFocus->isChecked() != StyleConfigData::viewDrawFocusIndicator() || m_toolbarSeparators->isChecked() != StyleConfigData::toolBarDrawItemSeparator()
        || m_drag->currentIndex() != StyleConfigData::windowDragMode() || m_shadowSize->currentIndex() != StyleConfigData::shadowSize()
        || m_shadowStrength->value() != StyleConfigData::shadowStrength() || m_dockFrame->isChecked() != StyleConfigData::dockWidgetDrawFrame()
        || m_sideFrame->isChecked() != StyleConfigData::sidePanelDrawFrame() || m_branchLines->isChecked() != StyleConfigData::viewDrawTreeBranchLines()
        || m_strongFocus->isChecked() != StyleConfigData::menuItemDrawStrongFocus() || m_splitterProxy->isChecked() != StyleConfigData::splitterProxyEnabled()
        || extraShown() != extraSaved()
        || (m_iconAccent->isEnabled() && m_iconAccent->isChecked() != m_savedIconAccent) || (m_iconRound->isEnabled() && m_iconRound->currentIndex() != m_savedIconRound) || m_roundStale || m_accentTried || m_iconsStale || m_auroraSecond != m_savedSecond;
    Q_EMIT changed(modified);
}

//__________________________________________________________________
void StyleConfig::load()
{
    m_loading = true;
    const int look = ngCurrentLook();
    m_look->setCurrentIndex(look == StyleConfigData::Aurora ? (ngCurrentAuroraLight() ? 3 : 2) : look == StyleConfigData::Glass ? 1 : 0);
    const auto settings = KSharedConfig::openConfig(QStringLiteral("breezengrc"))->group(QStringLiteral("Settings"));
    m_applyDecoration->setChecked(settings.readEntry("ApplyDecoration", true));
    m_applyColours->setChecked(settings.readEntry("ApplyColours", true));
    m_windowOpacity->setValue(StyleConfigData::windowOpacity());
    m_textShadow->setCurrentIndex(qBound(0, int(StyleConfigData::textShadow()), 2));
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
    m_auroraThickness->setValue(StyleConfigData::auroraThickness());
    m_auroraPlasmaPanel->setValue(StyleConfigData::auroraPlasmaPanel());
    m_auroraFloatingPanel->setChecked(StyleConfigData::auroraFloatingPanel());
    m_auroraRing->setCurrentIndex(qBound(0, StyleConfigData::auroraRing(), 3));
    m_auroraSecond = StyleConfigData::auroraSecondAccent();
    m_savedSecond = m_auroraSecond;
    m_savedAccent = ngSetAccent();
    m_accentTried = false;
    m_auroraDim->setChecked(StyleConfigData::auroraDimInactive());
    m_auroraAccentRight->setCurrentIndex(StyleConfigData::auroraAccentRight() ? 1 : 0);
    m_auroraFull->setChecked(StyleConfigData::auroraFullSelection());
    m_auroraCorners->setChecked(StyleConfigData::auroraCornerLights());
    m_accentTint->setChecked(StyleConfigData::accentTint());
    m_accentText->setCurrentIndex(qBound(0, StyleConfigData::accentText(), 3));
    m_sidebarCompact->setChecked(StyleConfigData::sidebarCompact());
    m_sidebarFlush->setChecked(StyleConfigData::sidebarFlush());
    m_panelLook->setCurrentIndex(panelLookIndex(StyleConfigData::panelLook()));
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
    m_savedAuroraThickness = m_auroraThickness->value();
    m_blurStrength->setValue(blurStrength());
    m_savedAuroraBody = m_auroraBody->value();
    m_savedAuroraLights = m_auroraLights->value();
    m_savedAccentStrength = m_auroraAccentStrength->value();
    m_savedSecondStrength = m_auroraSecondStrength->value();
    // (the icons' tinge is in the themes' files, not in the settings: read from there, and left alone by "Defaults")
    m_savedIconAccent = ngIconsTinged();
    m_iconAccent->setEnabled(!ngMonoIconDirs().isEmpty());
    m_iconAccent->setChecked(m_savedIconAccent);
    const int round = ngIconsRound();
    m_savedIconRound = qMax(0, round);
    m_iconRound->setEnabled(round >= 0);
    m_iconRoundNote->setVisible(!m_iconRound->isEnabled());
    m_iconRound->setCurrentIndex(m_savedIconRound);
    m_animations->setChecked(StyleConfigData::animationsEnabled());
    m_animationSpeed->setCurrentIndex(animationIndex());
    m_transitions->setChecked(StyleConfigData::stackedWidgetTransitionsEnabled());
    m_mnemonics->setCurrentIndex(qBound(0, int(StyleConfigData::mnemonicsMode()), 2));
    m_scrollTop->setCurrentIndex(qBound(0, StyleConfigData::scrollBarSubLineButtons(), 2));
    m_scrollBottom->setCurrentIndex(qBound(0, StyleConfigData::scrollBarAddLineButtons(), 2));
    m_centeredTabs->setChecked(StyleConfigData::tabBarDrawCenteredTabs());
    m_tickMarks->setChecked(StyleConfigData::sliderDrawTickMarks());
    m_sliderStyle->setCurrentIndex(StyleConfigData::sliderStyle());
    m_focusGlow->setCurrentIndex(StyleConfigData::focusGlow() ? 0 : 1);
    m_menuJoin->setCurrentIndex(StyleConfigData::menuJoin() ? 0 : 1);
    m_viewFocus->setChecked(StyleConfigData::viewDrawFocusIndicator());
    m_toolbarSeparators->setChecked(StyleConfigData::toolBarDrawItemSeparator());
    m_drag->setCurrentIndex(qBound(0, int(StyleConfigData::windowDragMode()), 2));
    m_shadowSize->setCurrentIndex(qBound(0, int(StyleConfigData::shadowSize()), 4));
    m_shadowStrength->setValue(StyleConfigData::shadowStrength());
    m_dockFrame->setChecked(StyleConfigData::dockWidgetDrawFrame());
    m_sideFrame->setChecked(StyleConfigData::sidePanelDrawFrame());
    m_branchLines->setChecked(StyleConfigData::viewDrawTreeBranchLines());
    m_strongFocus->setChecked(StyleConfigData::menuItemDrawStrongFocus());
    m_splitterProxy->setChecked(StyleConfigData::splitterProxyEnabled());
    showExtra(extraSaved());
    refreshPlaces();
    m_loading = false;
    updateChanged();
}

}
