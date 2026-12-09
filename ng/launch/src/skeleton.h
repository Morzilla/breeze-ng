// SPDX-License-Identifier: LGPL-2.1-or-later
#pragma once

#include <QIcon>
#include <QImage>
#include <QRect>
#include <QTimer>
#include <QWidget>

/**
 * The pre-screen of a starting program: a sheet of glass where its window will be, with its icon and name in a title
 * row and the grey shapes of what its window holds (a sidebar and rows for a file manager, a form for settings, lines
 * for an editor...), a light running over them. It goes when the program's own window is there.
 */
class Skeleton : public QWidget
{
    Q_OBJECT

public:
    enum Shape { Generic, SidebarRows, SidebarForm, Editor, Browser, Cards };

    /** @p geometry: where the program's window was last (an empty rectangle: not known, it is centred on the screen
     *  called @p activeScreen, the one the user is working on) */
    Skeleton(const QString &program, const QRect &geometry, const QString &activeScreen = QString());

    /** what a program's window looks like, from its desktop file (its name, then its categories) */
    static Shape shapeOf(const QString &program, const QStringList &categories);

    /** The other names a program's windows may carry, from its desktop file: its StartupWMClass and the name of the
     *  file it runs. A start is told by the desktop file's name ("com.brave.Browser"), while the compositor's script
     *  knows the window by its own ("brave-browser"): the place remembered under one was not found under the other,
     *  and the window was not known for the program's when it came (2026-12-09). */
    static QStringList alsoKnownAs(const QString &program);

    /** where the pre-screen stands now, on the desktop (it may have been dragged) */
    QRect place() const;
    /** the program's window is there: the pre-screen goes, once it is not being dragged (then when it is let go) */
    void closeWhenFree();

Q_SIGNALS:
    /** it went by itself, not because the program's window came: after @p seconds, for the reason told */
    void gaveUp(const QString &why, qreal seconds);

protected:
    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    void blur();

    QString m_name;
    QIcon m_icon;
    Shape m_shape = Generic;
    QTimer m_sweep;
    qint64 m_started = 0;
    // The surface is as large as the screen and stays put; the sheet is drawn in it, and it is the sheet that is
    // dragged (see the constructor)
    void sheetMoved();
    QRect m_sheet; // on the surface
    QPoint m_origin; // the screen's corner on the desktop
    QPoint m_pressed;
    bool m_dragging = false, m_closeDue = false;
    bool m_moved = false; // since the button went down: a press let go where it was is a click, and sends it away
    // However the start goes, a pre-screen is never up for longer than this (see the constructor)
    static constexpr int s_longest = 10000;
    // The pre-screen fades itself in and out (see fadeOut): how much of it shows, 0 to 1
    void fadeOut();
    void fadeTo(qreal target, int milliseconds, bool thenClose);
    qreal m_shown = 0.0;
    bool m_leaving = false;
    QImage m_glass; // the sheet as Breeze NG Aurora paints a window: made once, for the sheet's size
    void makeGlass();
};
