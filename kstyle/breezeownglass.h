/*
 * SPDX-FileCopyrightText: 2026 Morzilla
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <QDeadlineTimer>
#include <QImage>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QWidget>

#include <functional>

class QWindow;

namespace Breeze
{
/// Breeze NG Aurora with the system's Qt: a Qt Quick view inside a glass window paints its own piece of the glass.
///
/// Qt adds the opacity of a see-through view to the window's where it should blend it over
/// (QBackingStoreDefaultCompositor: alpha as + ad, not as + ad (1 - as)), so buttons, fields and selections of System
/// Settings' pages came out grey and solid. With nothing under the view, ad is 0 and the sum is right. So the view is not
/// stacked on top: Qt then leaves the window empty there and lays the view's texture first, and an item at the very
/// bottom of the view (GlassUnder in the Kirigami plugin) paints the picture handed over here: what the widgets under the
/// view would have painted in its place. It is made when something changes, outside of the view's frame.
///
/// This class keeps those views, watches what can change under them, and tells the item to ask for a new picture.
class OwnGlass : public QObject
{
    Q_OBJECT

public:
    /// active: whether a window counts as active for its lights (Helper::windowActive)
    explicit OwnGlass(std::function<bool(const QWidget *)> active);

    /// whether the look is Aurora: it can change under open windows, and with no picture any more the views go back on top
    void setOn(bool on);

    /// a view is being polished, before the style stacks it on top. Returns whether it is to be stacked: not when it
    /// paints its own glass already
    bool polish(QWidget *view);

    /// the view is as the program made it again
    void unpolish(QWidget *view);

    /// the view that draws in the given offscreen window has an item for the picture now: to be made as soon as may be
    void wanted(QObject *window);

    /// the picture, made before, for the view that draws in the given offscreen window; its offset() is its place in the view.
    /// Called while the view draws its frame: paints nothing itself.
    /// Empty when there is nothing to show yet. The window's property _breeze_ng_glass_right says whether the view paints
    /// its own glass (true) or stays stacked on top as before (false)
    QImage picture(QObject *window);

    /// the program paints under the view's scene itself (a video): the view goes back on top
    void refuse(QObject *window);

    /// what the widgets paint under the view has changed
    void changed(QWidget *view);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    /// all the picture depends on, but for what the widgets between the window and the view paint of their own
    struct Key {
        QSize window;
        QRect part; // the shown part of the view, in the window
        QPoint view;
        qreal dpr = 0;
        bool active = false;
        qint64 windowPalette = 0;
        qint64 parentPalette = 0;
        bool operator==(const Key &) const = default;
    };
    struct View {
        QPointer<QWidget> view;
        QPointer<QObject> window; // the offscreen one; set when the view is taken
        QList<QPointer<QWidget>> chain; // from its parent up to the window: watched
        QList<QPointer<QWidget>> under; // the widgets beside those that lie under it, and all in them: watched
        Key key;
        bool stackedByProgram = false;
        QImage picture;
        bool wanted = false; // a new picture is to be made
        bool made = false; // looked at since it was shown: picture and stays hold
        bool stays = false; // it is to be on top, as before
        bool held = false; // because of mustStack(), which may change
        bool own = false; // paints its own glass
        bool refused = false; // for good: see refuse()
        bool grabbed = false; // a program takes a picture of the window right now
    };

    View *find(const QObject *view);
    void watchChain(View &entry);
    void leaveChain(View &entry);
    void watchUnder(View &entry, const QList<QPointer<QWidget>> &under);
    void leave(const QList<QPointer<QWidget>> &before); // not watched any more, but for what another view watches
    void backOnTop(View &entry);
    Key keyOf(const QWidget *view) const;
    void want(View &entry); // a new picture, once the events at hand are done
    void makeWanted();
    void later(); // new pictures in a moment, with all that changes meanwhile
    void forgetGone(); // the views that were destroyed, and what they watched
    void make(QWidget *view); // decide and paint, now; never while a view draws its frame
    QImage paint(QWidget *view, const Key &key, QList<QPointer<QWidget>> &watched); // watched: what lies under the view beside its chain
    static void show(const View &entry); // the item is to fetch what was made
    static QRect shownPart(const QWidget *view);
    static QWidget *over(const QWidget *view, bool any); // a widget stacked over it: any, or only one that shows it through
    static bool mustStack(const View &entry); // right only on top of the window

    std::function<bool(const QWidget *)> _active;
    QList<View> _views;
    QTimer _soon;
    QTimer _late;
    QDeadlineTimer _rest{0}; // no late pictures before, see later()
    bool _painting = false;
    bool _on = true; // see setOn()
};
}
