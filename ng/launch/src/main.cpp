// SPDX-License-Identifier: LGPL-2.1-or-later
//
// ng-launch: the pre-screen of a starting program, in place of the icon that bounces by the pointer.
//
// The compositor tells which program is starting and when its start is over (the protocol Plasma's task manager
// shows starting programs with: org_kde_plasma_activation_feedback). A moment after a start is told, a window of
// glass comes up where that program's window was last, with the shapes of its content (see Skeleton); it goes when
// the start is over. A program that is there within that moment shows nothing.
// Where each program's window is, the compositor's script tells (kwin/: a client cannot know on Wayland), over the
// session bus: org.ng.Launch, remember(program, x, y, width, height). preview(program) shows a pre-screen for three
// seconds, to try one.

#include "skeleton.h"

#include "qwayland-plasma-window-management.h"

#include <QApplication>
#include <QDBusConnection>
#include <QDateTime>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QHash>
#include <QPointer>
#include <QSettings>
#include <QSocketNotifier>
#include <QTimer>
#include <QtWaylandClient/QWaylandClientExtension>

#include <csignal>
#include <unistd.h>

static void bouncingIcon(bool on);

// A line in ~/.cache/ng-launch.log: when it started, on what, and why it ended. It is started with the session, with
// nobody to see what it prints: on one computer it was not running after a login and nothing told why (2026-12-09).
static void logLine(const QString &text)
{
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
    QDir().mkpath(folder);
    QFile file(folder + QStringLiteral("/ng-launch.log"));
    if (file.size() > 64 * 1024) {
        file.remove(); // (a few lines a session: started anew now and then)
    }
    if (file.open(QIODevice::WriteOnly | QIODevice::Append)) {
        file.write((QDateTime::currentDateTime().toString(Qt::ISODateWithMs) + QLatin1Char(' ') + text + QLatin1Char('\n')).toUtf8());
    }
}

class Activation : public QObject, public QtWayland::org_kde_plasma_activation
{
    Q_OBJECT

public:
    explicit Activation(struct ::org_kde_plasma_activation *object)
        : QtWayland::org_kde_plasma_activation(object)
    {
    }
    ~Activation() override
    {
        destroy();
    }

Q_SIGNALS:
    void program(const QString &id);
    void over();

protected:
    void org_kde_plasma_activation_app_id(const QString &id) override
    {
        Q_EMIT program(id);
    }
    void org_kde_plasma_activation_finished() override
    {
        Q_EMIT over();
    }
};

class Feedback : public QWaylandClientExtensionTemplate<Feedback>, public QtWayland::org_kde_plasma_activation_feedback
{
    Q_OBJECT

public:
    Feedback()
        : QWaylandClientExtensionTemplate<Feedback>(1)
    {
        initialize();
    }

Q_SIGNALS:
    void started(Activation *activation);

protected:
    void org_kde_plasma_activation_feedback_activation(struct ::org_kde_plasma_activation *object) override
    {
        Q_EMIT started(new Activation(object));
    }
};

class Launch : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ng.Launch")

public:
    explicit Launch(QObject *parent = nullptr)
        : QObject(parent)
        , m_places(QStringLiteral("ng-launch"), QStringLiteral("places"))
    {
        connect(&m_feedback, &Feedback::started, this, [this](Activation *activation) {
            activation->setParent(this);
            connect(activation, &Activation::program, this, [this, activation](const QString &id) {
                if (s_tell) {
                    qInfo("ng-launch: %lld %s is starting", static_cast<long long>(QDateTime::currentMSecsSinceEpoch()), qPrintable(id));
                }
                bouncingIcon(false);
                connect(activation, &Activation::over, this, [id] {
                    tell(QStringLiteral("%1: the start is told over").arg(id));
                });
                // (a program that is there within a moment shows nothing: no flash for the quick ones, nor for a
                // window that was only brought forward)
                auto *wait = new QTimer(activation);
                wait->setSingleShot(true);
                connect(wait, &QTimer::timeout, activation, [this, activation, id] {
                    QPointer<Skeleton> screen = show(id);
                    // The start told over is not the window being there: on some systems it is told when the program
                    // takes its token, and the window shows a moment later. The pre-screen went, and then the window
                    // opened by itself, with its animation (2026-12-04). So it goes when the compositor's script says
                    // that the program's window is there (arrived); the start told over only starts a last wait, for
                    // a start that brings no new window.
                    connect(activation, &QObject::destroyed, screen, [this, screen] {
                        Start *start = startOf(screen);
                        if (!start) {
                            return;
                        }
                        if (start->arrived) {
                            screen->closeWhenFree();
                            return;
                        }
                        start->over = true;
                        tell(QStringLiteral("%1: its window has not been told there, the pre-screen waits 2.5 s more").arg(start->program));
                        QTimer::singleShot(2500, screen, &Skeleton::closeWhenFree);
                    });
                });
                wait->start(s_delay);
            });
            connect(activation, &Activation::over, activation, &QObject::deleteLater);
            // (a start that is never told over: not for ever)
            QTimer::singleShot(15000, activation, &QObject::deleteLater);
        });
    }

    ~Launch() override
    {
        // The starts still open end here, while what their endings touch is still there: left to QObject's own
        // destructor they would be deleted after the members
        qDeleteAll(findChildren<Activation *>(QString(), Qt::FindDirectChildrenOnly));
    }

    bool listening() const
    {
        return m_feedback.isActive();
    }

public Q_SLOTS:
    /** The window of @p program is there now (told by the compositor's script). */
    void remember(const QString &program, int x, int y, int width, int height)
    {
        if (program.isEmpty() || program.size() > 256 || program == QLatin1String("ng-launch") || width < 200 || height < 150) {
            return;
        }
        m_places.setValue(program, QRect(x, y, width, height));
    }
    /** Where the pre-screen of @p program stands, "x,y,width,height" on the desktop (it may have been dragged); empty:
     *  none of its own is up. The compositor's script asks, to put the program's window there: for each new window,
     *  and again while the window follows a pre-screen that is being dragged. A window of another program is told
     *  nothing: it was put where the pre-screen of the one starting stood (a review's finding, 2026-12-09). */
    QString place(const QString &program)
    {
        // (also after its window was told there: while the pre-screen is held by the pointer the window follows it)
        Start *start = find(program, true);
        if (!start) {
            return {};
        }
        const QRect r = start->screen->place();
        return QStringLiteral("%1,%2,%3,%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height());
    }
    /** (as the compositor's script asked before it told the program: one that is still loaded after an update) */
    QString place()
    {
        prune();
        if (m_starts.isEmpty()) {
            return {};
        }
        const QRect r = m_starts.constLast().screen->place();
        return QStringLiteral("%1,%2,%3,%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height());
    }
    /** A line for the debugging output (NG_LAUNCH_DEBUG): the compositor's script and effect say what they see through
     *  this, their own output being out of reach on some systems. */
    void note(const QString &text)
    {
        if (s_tell) {
            qInfo("ng-launch: %lld %s", static_cast<long long>(QDateTime::currentMSecsSinceEpoch()), qPrintable(text.left(300)));
        }
    }
    /** A window of @p program has just opened and is in its place (told by the compositor's script). */
    void arrived(const QString &program)
    {
        Start *start = find(program, false);
        if (!start) {
            prune();
            if (!m_starts.isEmpty()) {
                tell(QStringLiteral("a window of \"%1\" came, not taken for the one of a program that is starting").arg(program.left(100)));
            }
            return;
        }
        tell(QStringLiteral("%1: a window of \"%2\" is there, the pre-screen goes").arg(start->program, program.left(100)));
        start->arrived = true;
        if (!known(*start, program)) {
            start->names.append(program); // (taken for its own without the name: known by it from now)
        }
        start->screen->closeWhenFree();
    }
    /** A window of @p program was brought forward (a start that opens no new window: the one already there). */
    void activated(const QString &program)
    {
        prune();
        for (Start &start : m_starts) {
            if (start.over && known(start, program)) {
                start.screen->closeWhenFree();
            }
        }
    }
    /** The screen the user is working on, by its name (told by the compositor's script when a window is activated). */
    void screen(const QString &name)
    {
        if (name.size() <= 128) {
            m_screen = name;
        }
    }
    /** A pre-screen of @p program for three seconds. */
    void preview(const QString &program)
    {
        QPointer<Skeleton> screen = show(program);
        QTimer::singleShot(3000, this, [screen] {
            if (screen) {
                screen->close();
            }
        });
    }

private:
    // A start whose pre-screen is up. Each has its own names and state: with one state for the latest only, the
    // window of a program whose pre-screen had been followed by another's was not taken for its own
    struct Start {
        QPointer<Skeleton> screen;
        QString program; // as the start was told
        QStringList names; // all the names its windows may carry
        bool over = false, arrived = false; // its start was told over; its window was told there
    };

    Skeleton *show(const QString &program)
    {
        // The place its window had: remembered under the name the compositor's script knows the window by, which is
        // not always the one the start is told by
        Start start;
        start.program = program;
        start.names = QStringList(program) + Skeleton::alsoKnownAs(program);
        QRect place;
        const QStringList keys = m_places.childKeys();
        for (const QString &name : std::as_const(start.names)) {
            for (const QString &key : keys) {
                if (!place.isValid() && same(key, name)) {
                    place = m_places.value(key).toRect();
                }
            }
        }
        tell(QStringLiteral("%1 (also %2): pre-screen, place %3")
                 .arg(program, start.names.mid(1).join(QLatin1Char(' ')),
                      place.isValid() ? QStringLiteral("%1,%2 %3x%4").arg(place.x()).arg(place.y()).arg(place.width()).arg(place.height())
                                      : QStringLiteral("not remembered")));
        auto *screen = new Skeleton(program, place, m_screen);
        connect(screen, &Skeleton::gaveUp, this, [program](const QString &why, qreal seconds) {
            logLine(QStringLiteral("the pre-screen of %1 went after %2 s: %3").arg(program).arg(seconds, 0, 'f', 1).arg(why));
        });
        screen->show();
        start.screen = screen;
        prune();
        m_starts.append(start);
        return screen;
    }

    // (the starts whose pre-screen is gone are forgotten)
    void prune()
    {
        m_starts.removeIf([](const Start &start) {
            return !start.screen;
        });
    }
    Start *startOf(Skeleton *screen)
    {
        prune();
        for (Start &start : m_starts) {
            if (screen && start.screen == screen) {
                return &start;
            }
        }
        return nullptr;
    }
    // The start a window of @p program belongs to: the latest whose program it is; or, a program's window not always
    // carrying a name the start is known by, the oldest one that was told over and still waits for its window
    Start *find(const QString &program, bool alsoArrived)
    {
        prune();
        for (auto it = m_starts.rbegin(); it != m_starts.rend(); ++it) {
            if ((alsoArrived || !it->arrived) && known(*it, program)) {
                return &*it;
            }
        }
        for (Start &start : m_starts) {
            if (start.over && !start.arrived) {
                return &start;
            }
        }
        return nullptr;
    }
    static bool known(const Start &start, const QString &program)
    {
        for (const QString &name : start.names) {
            if (same(program, name)) {
                return true;
            }
        }
        return false;
    }

    // "org.kde.dolphin" and "dolphin", in any case, are one program
    static bool same(const QString &a, const QString &b)
    {
        const QString x = a.toLower(), y = b.toLower();
        if (x.isEmpty() || x == y) {
            return !x.isEmpty();
        }
        // (two full names that differ are two programs: "org.alpha.editor" is not "org.beta.editor")
        if (x.contains(QLatin1Char('.')) && y.contains(QLatin1Char('.'))) {
            return false;
        }
        return x.section(QLatin1Char('.'), -1) == y.section(QLatin1Char('.'), -1);
    }

    // what happens to each pre-screen, in the log (a few lines a start)
    static void tell(const QString &text)
    {
        logLine(text);
        if (s_tell) {
            qInfo("ng-launch: %lld %s", static_cast<long long>(QDateTime::currentMSecsSinceEpoch()), qPrintable(text));
        }
    }

    static constexpr int s_delay = 150;
    static inline const bool s_tell = qEnvironmentVariableIsSet("NG_LAUNCH_DEBUG"); // (what the compositor tells, on stderr)
    Feedback m_feedback;
    QList<Start> m_starts;
    QString m_screen;
    QSettings m_places;
};

// The icon that bounces by the pointer is KWin's effect "startupfeedback": unloaded while ng-launch runs, loaded again
// when it ends. Nothing is written to the user's settings: without ng-launch (not installed any more, an X11 session)
// the launch feedback is what it was. (KWin loads its effects again when its settings change: asked again before each
// pre-screen.)
static void bouncingIcon(bool on)
{
    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/Effects"), QStringLiteral("org.kde.kwin.Effects"),
                                                       on ? QStringLiteral("loadEffect") : QStringLiteral("unloadEffect"));
    call << QStringLiteral("startupfeedback");
    if (on) {
        QDBusConnection::sessionBus().call(call, QDBus::Block, 800); // (at the end: before the connection goes)
    } else {
        QDBusConnection::sessionBus().asyncCall(call, 800);
    }
}

// told to end (the session closing, a service manager stopping it): it ends as when asked to quit, so that the
// bouncing icon is given back. The signal writes a byte to a pipe; the event loop reads it
static int s_endPipe[2] = {-1, -1};
static void endSignal(int)
{
    const char byte = 1;
    [[maybe_unused]] const ssize_t written = ::write(s_endPipe[1], &byte, 1);
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("ng-launch"));
    QApplication::setApplicationVersion(QStringLiteral(NG_LAUNCH_VERSION));
    QGuiApplication::setDesktopFileName(QStringLiteral("ng-launch"));
    QApplication::setQuitOnLastWindowClosed(false);
    // (started with every session of the desktop: only a Wayland one has what it needs)
    logLine(QStringLiteral("started: version %1, platform %2, WAYLAND_DISPLAY=%3, pid %4")
                .arg(QStringLiteral(NG_LAUNCH_VERSION), QGuiApplication::platformName(), qEnvironmentVariable("WAYLAND_DISPLAY"))
                .arg(QCoreApplication::applicationPid()));
    if (QGuiApplication::platformName() != QLatin1String("wayland")) {
        logLine(QStringLiteral("ended: not a Wayland session"));
        return 0;
    }
    Launch launch;
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.registerService(QStringLiteral("org.ng.Launch"))) {
        qWarning("ng-launch: already running");
        logLine(QStringLiteral("ended: already running (org.ng.Launch is taken)"));
        return 1;
    }
    bus.registerObject(QStringLiteral("/Launch"), &launch, QDBusConnection::ExportAllSlots);
    QSocketNotifier *ending = nullptr;
    if (::pipe(s_endPipe) == 0) {
        ending = new QSocketNotifier(s_endPipe[0], QSocketNotifier::Read, &app);
        QObject::connect(ending, &QSocketNotifier::activated, &app, &QCoreApplication::quit);
        std::signal(SIGTERM, endSignal);
        std::signal(SIGINT, endSignal);
        // (the one who started it going away is not a reason to end: started with the session, it may get this
        // signal when the launcher of the session's programs has done its work)
        std::signal(SIGHUP, SIG_IGN);
    }
    bouncingIcon(false);
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &app, [] {
        logLine(QStringLiteral("ended: asked to quit"));
        bouncingIcon(true);
    });
    // (told a moment later: the compositor announces its interfaces after the connection is made)
    QTimer::singleShot(1000, &launch, [&launch] {
        logLine(launch.listening() ? QStringLiteral("listening to the compositor") : QStringLiteral("the compositor does not tell which programs start"));
        if (!launch.listening()) {
            qWarning("ng-launch: the compositor does not tell which programs start (org_kde_plasma_activation_feedback: is the desktop file installed?)");
        }
    });
    return app.exec();
}

#include "main.moc"
