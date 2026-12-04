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
#include <QHash>
#include <QPointer>
#include <QSettings>
#include <QTimer>
#include <QtWaylandClient/QWaylandClientExtension>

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
                    qInfo("ng-launch: %s is starting", qPrintable(id));
                }
                connect(activation, &Activation::over, this, [id] {
                    if (s_tell) {
                        qInfo("ng-launch: %s: the start is over", qPrintable(id));
                    }
                });
                // (a program that is there within a moment shows nothing: no flash for the quick ones, nor for a
                // window that was only brought forward)
                auto *wait = new QTimer(activation);
                wait->setSingleShot(true);
                connect(wait, &QTimer::timeout, activation, [this, activation, id] {
                    QPointer<Skeleton> screen = show(id);
                    connect(activation, &QObject::destroyed, screen, [screen] {
                        if (screen) {
                            screen->closeWhenFree();
                        }
                    });
                });
                wait->start(s_delay);
            });
            connect(activation, &Activation::over, activation, &QObject::deleteLater);
            // (a start that is never told over: not for ever)
            QTimer::singleShot(15000, activation, &QObject::deleteLater);
        });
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
    /** Where the pre-screen that is up stands, "x,y,width,height" on the desktop (it may have been dragged); empty:
     *  none is up. The compositor's script asks, to put the program's window there. */
    QString place() const
    {
        if (!m_latest) {
            return {};
        }
        const QRect r = m_latest->place();
        return QStringLiteral("%1,%2,%3,%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height());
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
    Skeleton *show(const QString &program)
    {
        auto *screen = new Skeleton(program, m_places.value(program).toRect());
        screen->show();
        m_latest = screen;
        return screen;
    }

    static constexpr int s_delay = 150;
    static inline const bool s_tell = qEnvironmentVariableIsSet("NG_LAUNCH_DEBUG"); // (what the compositor tells, on stderr)
    Feedback m_feedback;
    QPointer<Skeleton> m_latest;
    QSettings m_places;
};

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("ng-launch"));
    QApplication::setApplicationVersion(QStringLiteral(NG_LAUNCH_VERSION));
    QGuiApplication::setDesktopFileName(QStringLiteral("ng-launch"));
    QApplication::setQuitOnLastWindowClosed(false);
    Launch launch;
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.registerService(QStringLiteral("org.ng.Launch"))) {
        qWarning("ng-launch: already running");
        return 1;
    }
    bus.registerObject(QStringLiteral("/Launch"), &launch, QDBusConnection::ExportAllSlots);
    // (told a moment later: the compositor announces its interfaces after the connection is made)
    QTimer::singleShot(1000, &launch, [&launch] {
        if (!launch.listening()) {
            qWarning("ng-launch: the compositor does not tell which programs start (org_kde_plasma_activation_feedback: is the desktop file installed?)");
        }
    });
    return app.exec();
}

#include "main.moc"
