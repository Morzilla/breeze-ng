// SPDX-License-Identifier: LGPL-2.1-or-later
// ng-launch-try FILE.desktop COMMAND...: starts a program the way a launcher does (a window of its own that has the focus asks
// the compositor for an activation token naming the program), to try the pre-screen without clicking anything.
#include <KWaylandExtras>
#include <QApplication>
#include <QFileInfo>
#include <QLabel>
#include <QProcess>
#include <QTimer>
#include <QWindow>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    if (argc < 3) { // FILE.desktop COMMAND...
        return 2;
    }
    const QString file = QString::fromLocal8Bit(argv[1]);
    const QString id = QFileInfo(file).completeBaseName();
    QLabel window(QStringLiteral("ng-launch-try: ") + id);
    window.resize(260, 60);
    window.show();
    QObject::connect(KWaylandExtras::self(), &KWaylandExtras::xdgActivationTokenArrived, &app, [&](int, const QString &token) {
        qInfo("token: %s", qPrintable(token));
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("XDG_ACTIVATION_TOKEN"), token);
        QProcess process;
        // (the program itself, with the token: a helper such as kioclient is a Qt program too and would take the
        // token for itself, and the start would be told over at once)
        QStringList command = QCoreApplication::arguments().mid(2);
        process.setProgram(command.takeFirst());
        process.setArguments(command);
        process.setProcessEnvironment(env);
        process.startDetached();
        // (the window stays until the end: a launcher does not go away either, and the compositor may drop the token
        // of a window that closed)
    });
    QTimer::singleShot(1200, &app, [&] {
        QWindow *handle = window.windowHandle();
        KWaylandExtras::requestXdgActivationToken(handle, KWaylandExtras::lastInputSerial(handle), id);
    });
    QTimer::singleShot(6000, &app, &QApplication::quit);
    return app.exec();
}
