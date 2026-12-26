/*
 * SPDX-FileCopyrightText: 2026 Morzilla
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "breezeownglass.h"

#include <QBackingStore>
#include <QElapsedTimer>
#include <QEvent>
#include <QGraphicsEffect>
#include <QPaintEngine>
#include <QPaintEvent>
#include <QPainter>
#include <QScopedValueRollback>
#include <QVariant>
#include <QWindow>

#include <algorithm>
#include <dlfcn.h>

namespace Breeze
{
// the offscreen window a view draws in. The style does not link Qt Quick Widgets: QQuickWidget::quickWindow() is looked up
// in the library the view itself comes from
using QuickWindow = QWindow *(*)(const QWidget *);
static QuickWindow quickWindowOfViews()
{
    static const QuickWindow quickWindow = [] {
        void *library = dlopen("libQt6QuickWidgets.so.6", RTLD_LAZY | RTLD_NOLOAD);
        return library ? reinterpret_cast<QuickWindow>(dlsym(library, "_ZNK12QQuickWidget11quickWindowEv")) : nullptr;
    }();
    return quickWindow;
}

static bool debugged()
{
    static const bool debug = qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_GLASSUNDER");
    return debug;
}

static QObject *windowOf(const QWidget *view)
{
    const QuickWindow quickWindow = quickWindowOfViews();
    return quickWindow && view ? quickWindow(view) : nullptr;
}

// it is, or has in it, one of the widgets Qt draws with the graphics card
static bool holdsView(const QWidget *widget)
{
    const auto drawn = [](const QWidget *each) {
        return each->inherits("QQuickWidget") || each->inherits("QOpenGLWidget") || each->inherits("QRhiWidget");
    };
    const auto inside = widget->findChildren<QWidget *>();
    return drawn(widget) || std::any_of(inside.cbegin(), inside.cend(), drawn);
}

static QObject *itemOf(const QObject *window)
{
    return window ? window->property("_breeze_ng_glass_item").value<QPointer<QObject>>().data() : nullptr;
}

OwnGlass::OwnGlass(std::function<bool(const QWidget *)> active)
    : _active(std::move(active))
{
    _soon.setSingleShot(true);
    _soon.setInterval(0);
    connect(&_soon, &QTimer::timeout, this, [this] {
        makeWanted();
    });
    _late.setSingleShot(true);
    connect(&_late, &QTimer::timeout, this, [this] {
        for (View &entry : _views) {
            entry.wanted |= entry.own;
        }
        QElapsedTimer clock;
        clock.start();
        makeWanted();
        // (something that moves under a view for ever, a busy bar: never more than a twentieth of the time goes into its pictures)
        _rest.setRemainingTime(std::min<qint64>(20 * clock.elapsed(), 1000));
    });
}

void OwnGlass::setOn(bool on)
{
    if (std::exchange(_on, on) == on) {
        return;
    }
    for (View &entry : _views) {
        if (entry.view) {
            want(entry);
        }
    }
}

void OwnGlass::later()
{
    // (not started anew: under something that paints again before the wait is over it would never end)
    if (!_late.isActive()) {
        _late.start(std::max<int>(60, _rest.remainingTime()));
    }
}

void OwnGlass::forgetGone()
{
    for (qsizetype i = _views.size() - 1; i >= 0; --i) {
        if (!_views.at(i).view) {
            const View gone = _views.takeAt(i);
            leave(gone.chain);
            leave(gone.under);
        }
    }
}

OwnGlass::View *OwnGlass::find(const QObject *view)
{
    for (View &entry : _views) {
        if (entry.view == view) {
            return &entry;
        }
    }
    return nullptr;
}

bool OwnGlass::polish(QWidget *view)
{
    forgetGone();
    if (View *entry = find(view)) {
        return !entry->own;
    }
    View entry;
    entry.view = view;
    entry.stackedByProgram = view->testAttribute(Qt::WA_AlwaysStackOnTop);
    _views.append(entry);
    view->installEventFilter(this);
    if (QObject *item = itemOf(windowOf(view))) {
        // (polished anew: the item is there from before)
        item->setProperty("visible", true);
        want(_views.last());
    }
    return true;
}

void OwnGlass::unpolish(QWidget *view)
{
    View *entry = find(view);
    if (!entry) {
        return;
    }
    if (entry->own) {
        view->setAttribute(Qt::WA_AlwaysStackOnTop, entry->stackedByProgram);
        if (entry->window) {
            entry->window->setProperty("_breeze_ng_glass_right", false);
        }
    }
    if (QObject *item = itemOf(windowOf(view))) {
        item->setProperty("visible", false);
    }
    leaveChain(*entry);
    leave(std::exchange(entry->under, {}));
    view->removeEventFilter(this);
    _views.removeIf([view](const View &each) {
        return each.view == view;
    });
}

void OwnGlass::watchChain(View &entry)
{
    leaveChain(entry);
    for (QWidget *up = entry.view->isWindow() ? nullptr : entry.view->parentWidget(); up; up = up->parentWidget()) {
        entry.chain.append(up);
        up->removeEventFilter(this);
        up->installEventFilter(this);
        if (up->isWindow()) {
            break;
        }
    }
}

void OwnGlass::leaveChain(View &entry)
{
    leave(std::exchange(entry.chain, {}));
}

void OwnGlass::leave(const QList<QPointer<QWidget>> &before)
{
    for (const QPointer<QWidget> &each : before) {
        if (!each) {
            continue;
        }
        // (two views of a window share the widgets around them)
        const bool still = std::any_of(_views.cbegin(), _views.cend(), [&each](const View &other) {
            return other.view == each || other.chain.contains(each) || other.under.contains(each);
        });
        if (!still) {
            each->removeEventFilter(this);
        }
    }
}

void OwnGlass::watchUnder(View &entry, const QList<QPointer<QWidget>> &under)
{
    if (under == entry.under) {
        return;
    }
    leave(std::exchange(entry.under, under));
    for (const QPointer<QWidget> &each : under) {
        if (each) {
            each->removeEventFilter(this);
            each->installEventFilter(this);
        }
    }
}

void OwnGlass::backOnTop(View &entry)
{
    if (entry.window) {
        entry.window->setProperty("_breeze_ng_glass_right", false);
    }
    if (entry.own) {
        entry.own = false;
        entry.view->setAttribute(Qt::WA_AlwaysStackOnTop);
        entry.view->window()->update();
    }
}

void OwnGlass::refuse(QObject *window)
{
    for (View &entry : _views) {
        if (entry.view && windowOf(entry.view) == window) {
            entry.window = window;
            entry.refused = true;
            backOnTop(entry);
            return;
        }
    }
    window->setProperty("_breeze_ng_glass_right", false);
}

QRect OwnGlass::shownPart(const QWidget *view)
{
    // (a tall view inside a scroll area: no picture of what is scrolled away)
    QRect part = view->rect();
    for (const QWidget *up = view->parentWidget(); up && !part.isEmpty(); up = up->parentWidget()) {
        part &= QRect(view->mapFrom(up, QPoint()), up->size());
        if (up->isWindow()) {
            break;
        }
    }
    return part;
}

QWidget *OwnGlass::over(const QWidget *view, bool any)
{
    const QRect part = shownPart(view);
    const QObject *branch = view;
    for (const QWidget *up = view->parentWidget(); up; branch = up, up = up->parentWidget()) {
        const QRect there = part.translated(view->mapTo(up, QPoint()));
        // (the children are in the order they are stacked in: those after the branch lie over the view)
        const auto children = up->children();
        for (int i = children.indexOf(branch) + 1; i < children.size(); ++i) {
            auto *each = children.at(i)->isWidgetType() ? static_cast<QWidget *>(children.at(i)) : nullptr;
            if (!each || each->isWindow() || !each->isVisible() || !each->geometry().intersects(there)) {
                continue;
            }
            if (any) {
                return each;
            }
            // (one that hides what is under it is right over any view. This style's own helpers, the wider handle of a
            // splitter among them, and Qt's thin frames come and go under the pointer: not worth a change of the page.
            // Another view in it would only come out wrong the other way round)
            const bool hides = each->testAttribute(Qt::WA_OpaquePaintEvent) || (each->autoFillBackground() && each->palette().brush(each->backgroundRole()).isOpaque());
            if (!hides && qstrncmp(each->metaObject()->className(), "Breeze::", 8) != 0 && !each->inherits("QSplitterHandle") && !each->inherits("QFocusFrame")
                && !each->inherits("QRubberBand") && !each->inherits("QSizeGrip") && !holdsView(each)) {
                return each;
            }
        }
        if (up->isWindow()) {
            break;
        }
    }
    return nullptr;
}

bool OwnGlass::mustStack(const View &entry)
{
    const QWidget *view = entry.view;
    // (a window of its own inside the window: nothing of the glass is behind it)
    if (view->internalWinId()) {
        return true;
    }
    // (an effect, a fade, paints the widgets into a picture of its own, the view over them)
    for (const QWidget *up = view; up; up = up->isWindow() ? nullptr : up->parentWidget()) {
        if (up->graphicsEffect() && up->graphicsEffect()->isEnabled()) {
            return true;
        }
    }
    // (a see-through widget over a view that is not on top has its opacity added to the view's in its turn: a button
    // came out as a dark box. Under a view on top it is right, as long as the view paints nothing there)
    return over(view, entry.stackedByProgram);
}

OwnGlass::Key OwnGlass::keyOf(const QWidget *view) const
{
    const QWidget *window = view->window();
    const QPoint at = view->mapTo(window, QPoint());
    return Key{window->size(), shownPart(view).translated(at), at, view->devicePixelRatioF(), _active(window), window->palette().cacheKey(),
               view->parentWidget() ? view->parentWidget()->palette().cacheKey() : 0};
}

void OwnGlass::show(const View &entry)
{
    if (QObject *item = entry.view ? itemOf(entry.window ? entry.window.data() : windowOf(entry.view)) : nullptr) {
        QMetaObject::invokeMethod(item, "update", Qt::DirectConnection);
    }
}

void OwnGlass::want(View &entry)
{
    entry.wanted = true;
    if (!_soon.isActive()) {
        _soon.start();
    }
}

void OwnGlass::wanted(QObject *window)
{
    for (View &entry : _views) {
        if (entry.view && windowOf(entry.view) == window) {
            want(entry);
        }
    }
}

void OwnGlass::changed(QWidget *view)
{
    if (View *entry = find(view); entry && entry->own) {
        want(*entry);
    }
}

void OwnGlass::makeWanted()
{
    // (making a picture may add views to the list, or take some out)
    QList<QPointer<QWidget>> views;
    for (View &entry : _views) {
        if (entry.wanted) {
            views.append(entry.view);
        }
    }
    for (const QPointer<QWidget> &view : std::as_const(views)) {
        if (view) {
            make(view);
        }
    }
}

QImage OwnGlass::picture(QObject *window)
{
    View *entry = nullptr;
    for (View &each : _views) {
        if (each.view && (each.window == window || windowOf(each.view) == window)) {
            entry = &each;
            break;
        }
    }
    if (!entry) {
        // (one not polished yet: polish() asks the item again. When Qt cannot be asked which view it is, all stays on top)
        if (!quickWindowOfViews()) {
            window->setProperty("_breeze_ng_glass_right", false);
        }
        return {};
    }
    entry->window = window;
    if (!entry->view->isVisible() || entry->grabbed) {
        return {}; // (its Show event asks again)
    }
    if (entry->refused || entry->stays) {
        backOnTop(*entry);
        return {};
    }
    if (entry->picture.isNull()) {
        if (!entry->made) {
            want(*entry);
        }
        return {};
    }
    if (debugged() && keyOf(entry->view).part != entry->key.part) {
        qWarning("breeze-ng glass under: STALE, the view is %dx%d", entry->view->width(), entry->view->height());
    }
    // (only now that the picture is there: the window is left empty under the view from here on)
    if (!entry->own) {
        entry->own = true;
        entry->view->setAttribute(Qt::WA_AlwaysStackOnTop, false);
        entry->view->window()->update();
        window->setProperty("_breeze_ng_glass_right", true);
    }
    return entry->picture;
}

void OwnGlass::make(QWidget *view)
{
    View *entry = find(view);
    if (!entry) {
        return;
    }
    if (_painting) {
        want(*entry); // (a widget resized while another view's picture is made)
        return;
    }
    entry->wanted = false;
    if (!view->isVisible() || entry->refused || !itemOf(windowOf(view))) {
        return; // (its Show event, or its item, asks again)
    }
    if (entry->chain.isEmpty()) {
        watchChain(*entry);
    }
    // stays as it was: a view in a window that is not glass, or not any more, or one that must be on top, see mustStack().
    // (Asking to be on top is not enough: KCMUtils does so for every page of System Settings, to have it see-through)
    entry->held = !view->isWindow() && mustStack(*entry);
    const bool stays = !_on || entry->held || view->isWindow() || !view->window()->property("_breeze_ng_glass").toBool();
    const bool other = stays != entry->stays || !entry->made;
    entry->made = true;
    entry->stays = stays;
    if (stays) {
        if (debugged() && other) {
            const QWidget *above = entry->held ? over(view, entry->stackedByProgram) : nullptr;
            qWarning("breeze-ng glass under: stays on top, %s", above ? above->metaObject()->className() : entry->held ? "effect or native" : "not glass");
        }
        entry->picture = {};
        if (other) {
            show(*entry);
        }
        return;
    }
    const Key key = keyOf(view);
    entry->key = key;
    QElapsedTimer clock;
    clock.start();
    QList<QPointer<QWidget>> under;
    QImage fresh = paint(view, key, under);
    if (debugged()) {
        qWarning("breeze-ng glass under: made %dx%d in %.2f ms", fresh.width(), fresh.height(), clock.nsecsElapsed() / 1e6);
    }
    entry = find(view); // (painting other widgets: the list may be another)
    if (!entry) {
        return;
    }
    watchUnder(*entry, under);
    if (keyOf(view) != key) {
        want(*entry); // (resized by it)
    }
    if (other || fresh != entry->picture || fresh.offset() != entry->picture.offset() || fresh.devicePixelRatio() != entry->picture.devicePixelRatio()) {
        entry->picture = fresh;
        show(*entry);
    }
}

QImage OwnGlass::paint(QWidget *view, const Key &key, QList<QPointer<QWidget>> &watched)
{
    const QRect shown = key.part.translated(-key.view); // (in the view)
    if (shown.isEmpty()) {
        return {};
    }
    // (cut by a scroll area: some more on the sides that are cut, or a step of scrolling uncovers a strip without glass)
    constexpr int more = 160;
    const QRect part = shown.adjusted(-more, -more, more, more) & view->rect();

    QImage picture((QSizeF(part.size()) * key.dpr).toSize(), QImage::Format_ARGB32_Premultiplied);
    picture.setDevicePixelRatio(key.dpr);
    picture.fill(Qt::transparent);

    // From the window down to the view's parent, each without its children; and, at each step, the widgets that lie under
    // the view beside the one it is in. (Rendered by Qt itself, so that whatever a widget, a style sheet or this style's
    // own cards paint there is in it. Never while a view draws its frame: before it paints, Qt sends every widget of the
    // window the resizes that wait, and another view would begin a frame inside the first)
    const QScopedValueRollback painting(_painting, true);
    QList<QPointer<QWidget>> chain;
    for (QWidget *up = view->parentWidget(); up; up = up->parentWidget()) {
        chain.prepend(up);
        if (up->isWindow()) {
            break;
        }
    }
    for (int i = 0; i < chain.size(); ++i) {
        QWidget *up = chain.at(i);
        const QRect there = part.translated(view->mapTo(up, QPoint()));
        up->render(&picture, QPoint(), QRegion(there), QWidget::RenderFlags());
        // (what is beside the shown part, a list's title over it, is not under it)
        const QRect beside = shown.translated(view->mapTo(up, QPoint()));
        const QWidget *next = i + 1 < chain.size() ? chain.at(i + 1).data() : view;
        const auto children = up->children();
        for (QObject *child : children) {
            if (child == next) {
                break; // (the children are in the order they are stacked in: the rest lies over the view)
            }
            auto *under = child->isWidgetType() ? static_cast<QWidget *>(child) : nullptr;
            // (another view would be read back from the graphics card, in the middle of this one's frame)
            if (!under || under->isWindow() || holdsView(under)) {
                continue;
            }
            watched.append(under); // (one that is hidden, or elsewhere, paints when it comes)
            if (!under->isVisible() || !under->geometry().intersects(beside)) {
                continue;
            }
            const auto inside = under->findChildren<QWidget *>();
            for (QWidget *each : inside) {
                if (each->window() == view->window()) {
                    watched.append(each);
                }
            }
            const QRect shared = under->geometry() & beside;
            under->render(&picture, shared.topLeft() - there.topLeft(), QRegion(shared.translated(-under->pos())), QWidget::DrawChildren);
        }
    }
    picture.setOffset(part.topLeft());
    return picture;
}

bool OwnGlass::eventFilter(QObject *watched, QEvent *event)
{
    if (_painting && event->type() == QEvent::Paint) {
        return false;
    }
    switch (event->type()) {
    case QEvent::Show:
    case QEvent::Resize:
        // (before the view sees it, and draws its frame with the event: with the picture that belongs to it. Not while the
        // window itself is still to come on screen: its own Show event is early enough, and Qt would first have every page that waits in it
        // draw a frame, a third more work for a start of System Settings)
        if (View *entry = find(watched); entry && entry->view->isVisible() && (event->type() == QEvent::Show || !entry->made || keyOf(entry->view) != entry->key)) {
            const QWindow *window = entry->view->window()->windowHandle();
            // (one that has its picture gets the new one with its new size at once: a strip of the view was bare otherwise)
            if (entry->made || (window && window->isExposed())) {
                make(entry->view);
            } else {
                if (entry->chain.isEmpty()) {
                    watchChain(*entry);
                }
                want(*entry);
            }
        } else if (event->type() == QEvent::Show && static_cast<QWidget *>(watched)->isWindow()) {
            // (all in it is shown, the window comes on screen next. Not left to the timer: a program may load for half a
            // second before it is back in its event loop)
            for (View &each : _views) {
                each.wanted |= each.view && each.chain.contains(watched);
            }
            makeWanted();
        }
        [[fallthrough]];
    case QEvent::ParentChange:
        for (View &entry : _views) {
            if (!entry.view || (entry.view != watched && !entry.chain.contains(watched))) {
                continue;
            }
            // (moved into another window, a panel taken out of it: looked at anew. The picture from the old place is gone
            // already, with the Hide that Qt sends before)
            if (event->type() == QEvent::ParentChange) {
                watchChain(entry);
                want(entry);
            } else if (entry.view != watched && (event->type() == QEvent::Show || (entry.view->isVisible() && keyOf(entry.view) != entry.key))) {
                want(entry);
            }
        }
        break;
    case QEvent::Hide:
        if (View *entry = find(watched)) {
            entry->picture = {};
            entry->made = false;
        }
        break;
    case QEvent::Move:
    case QEvent::WindowActivate:
    case QEvent::WindowDeactivate:
    case QEvent::PaletteChange:
        for (View &entry : _views) {
            if (entry.view && (entry.view == watched || entry.chain.contains(watched)) && entry.view->isVisible() && keyOf(entry.view) != entry.key) {
                want(entry);
            }
        }
        break;
    case QEvent::ChildAdded:
        // (a widget put under a view paints alone when it is opaque: it is to be found, and watched)
        if (static_cast<QChildEvent *>(event)->child()->isWidgetType()) {
            for (const View &entry : _views) {
                if (entry.own && (entry.chain.contains(watched) || entry.under.contains(watched))) {
                    later();
                    break;
                }
            }
        }
        break;
    case QEvent::Paint: {
        // What no event tells: the fine lights that come a moment after a resize, a card, a setting, a widget of the
        // program's that paints something new. A paint under the view with nothing else changed is looked at a moment
        // later, with all that came meanwhile: at each step of a resize the picture is new already
        auto *widget = static_cast<QWidget *>(watched);
        const QRegion &region = static_cast<QPaintEvent *>(event)->region();
        int grabbed = -1;
        for (View &entry : _views) {
            // (an opaque one under the view: Qt paints it alone, without the widgets it is in)
            if (!_late.isActive() && entry.own && entry.view && entry.under.contains(watched) && entry.view->isVisible()
                && region.boundingRect().translated(widget->mapTo(widget->window(), QPoint())).intersects(entry.key.part)) {
                later();
            }
            if ((!entry.own && !entry.held) || !entry.view || !entry.view->isVisible() || !entry.chain.contains(watched)
                || !region.intersects(QRect(entry.view->mapTo(widget, QPoint()), entry.view->size()))) {
                continue;
            }
            // (a widget has come over it, or gone, or an effect: Qt paints the widgets under it anew then)
            if (mustStack(entry) != entry.held) {
                want(entry);
                continue;
            }
            if (!entry.own) {
                continue;
            }
            if (grabbed < 0) {
                // A program takes a picture of its own window (QWidget::grab): Qt lays the view over the widgets there,
                // with nothing left out under it. The view's piece of glass would be in the picture twice
                const QPainter painter(widget);
                QBackingStore *store = widget->backingStore();
                const QPaintDevice *target = painter.paintEngine() ? painter.paintEngine()->paintDevice() : nullptr;
                grabbed = store && target && target != store->paintDevice();
            }
            if (grabbed) {
                if (!entry.grabbed) {
                    entry.grabbed = true;
                    show(entry);
                    QPointer<QWidget> view(entry.view);
                    QTimer::singleShot(0, this, [this, view] {
                        if (View *entry = find(view)) {
                            entry->grabbed = false;
                            show(*entry);
                        }
                    });
                }
            } else if (keyOf(entry.view) != entry.key) {
                want(entry);
            } else {
                later();
            }
        }
        break;
    }
    default:
        break;
    }
    return false;
}
}
