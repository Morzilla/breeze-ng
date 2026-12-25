/*
 * SPDX-FileCopyrightText: 2026 Morzilla
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "breezeownglass.h"

#include <QBackingStore>
#include <QEvent>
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

static QObject *windowOf(const QWidget *view)
{
    const QuickWindow quickWindow = quickWindowOfViews();
    return quickWindow && view ? quickWindow(view) : nullptr;
}

static QObject *itemOf(const QObject *window)
{
    return window ? window->property("_breeze_ng_glass_item").value<QPointer<QObject>>().data() : nullptr;
}

OwnGlass::OwnGlass(std::function<bool(const QWidget *)> active)
    : _active(std::move(active))
{
    _late.setSingleShot(true);
    _late.setInterval(60);
    connect(&_late, &QTimer::timeout, this, [this] {
        for (const View &entry : std::as_const(_views)) {
            if (entry.own) {
                ask(entry);
            }
        }
    });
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
    _views.removeIf([](const View &entry) {
        return !entry.view;
    });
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
        QMetaObject::invokeMethod(item, "update", Qt::DirectConnection);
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
    const auto before = std::exchange(entry.chain, {});
    for (const QPointer<QWidget> &up : before) {
        if (!up) {
            continue;
        }
        // (two views of a window share the widgets over them)
        const bool still = std::any_of(_views.cbegin(), _views.cend(), [&up](const View &other) {
            return other.chain.contains(up);
        });
        if (!still) {
            up->removeEventFilter(this);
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

bool OwnGlass::covered(const QWidget *view)
{
    const QRect part = shownPart(view);
    const QObject *branch = view;
    for (const QWidget *up = view->parentWidget(); up; branch = up, up = up->parentWidget()) {
        const QRect there = part.translated(view->mapTo(up, QPoint()));
        // (the children are in the order they are stacked in: those after the branch lie over the view)
        const auto children = up->children();
        for (int i = children.indexOf(branch) + 1; i < children.size(); ++i) {
            const auto *over = children.at(i)->isWidgetType() ? static_cast<const QWidget *>(children.at(i)) : nullptr;
            if (over && !over->isWindow() && over->isVisible() && over->geometry().intersects(there)) {
                return true;
            }
        }
        if (up->isWindow()) {
            break;
        }
    }
    return false;
}

OwnGlass::Key OwnGlass::keyOf(const QWidget *view) const
{
    const QWidget *window = view->window();
    const QPoint at = view->mapTo(window, QPoint());
    return Key{window->size(), shownPart(view).translated(at), at, view->devicePixelRatioF(), _active(window), window->palette().cacheKey(),
               view->parentWidget() ? view->parentWidget()->palette().cacheKey() : 0};
}

void OwnGlass::ask(const View &entry)
{
    if (QObject *item = entry.view ? itemOf(entry.window ? entry.window.data() : windowOf(entry.view)) : nullptr) {
        QMetaObject::invokeMethod(item, "update", Qt::DirectConnection);
    }
}

void OwnGlass::check(View &entry)
{
    if (entry.own && entry.view->isVisible() && keyOf(entry.view) != entry.key) {
        ask(entry);
    }
}

void OwnGlass::changed(QWidget *view)
{
    if (const View *entry = find(view); entry && entry->own) {
        ask(*entry);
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
    QWidget *view = entry->view;
    if (!view->isVisible() || entry->grabbed) {
        return {}; // (its Show event asks again)
    }
    if (entry->refused || view->isWindow() || !view->window()->property("_breeze_ng_glass").toBool() || (entry->stackedByProgram && covered(view))) {
        // stays as it was: a view in a window that is not glass, or one the program itself put on top of other widgets.
        // (Asking to be on top is not enough: KCMUtils does so for every page of System Settings, to have it see-through)
        backOnTop(*entry);
        return {};
    }
    if (!entry->own) {
        entry->own = true;
        view->setAttribute(Qt::WA_AlwaysStackOnTop, false);
        view->window()->update();
        window->setProperty("_breeze_ng_glass_right", true);
    }
    if (entry->chain.isEmpty()) {
        watchChain(*entry);
    }
    const Key key = keyOf(view);
    entry->key = key;
    const QRect part = key.part.translated(-key.view); // (in the view)
    if (part.isEmpty()) {
        return {};
    }

    QImage picture((QSizeF(part.size()) * key.dpr).toSize(), QImage::Format_ARGB32_Premultiplied);
    picture.setDevicePixelRatio(key.dpr);
    picture.fill(Qt::transparent);

    // From the window down to the view's parent, each without its children; and, at each step, the widgets that lie under
    // the view beside the one it is in. (Rendered by Qt itself, so that whatever a widget, a style sheet or this style's
    // own cards paint there is in it. Rendering paints other widgets: the entry may move in the list, not used after)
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
        const QWidget *next = i + 1 < chain.size() ? chain.at(i + 1).data() : view;
        const auto children = up->children();
        for (QObject *child : children) {
            if (child == next) {
                break; // (the children are in the order they are stacked in: the rest lies over the view)
            }
            auto *under = child->isWidgetType() ? static_cast<QWidget *>(child) : nullptr;
            if (!under || under->isWindow() || !under->isVisible() || !under->geometry().intersects(there)) {
                continue;
            }
            // (another view would be read back from the graphics card, in the middle of this one's frame)
            const auto inside = under->findChildren<QWidget *>();
            if (under->inherits("QQuickWidget") || under->inherits("QOpenGLWidget") || under->inherits("QRhiWidget")
                || std::any_of(inside.cbegin(), inside.cend(), [](const QWidget *each) {
                       return each->inherits("QQuickWidget") || each->inherits("QOpenGLWidget") || each->inherits("QRhiWidget");
                   })) {
                continue;
            }
            const QRect shared = under->geometry() & there;
            under->render(&picture, shared.topLeft() - there.topLeft(), QRegion(shared.translated(-under->pos())), QWidget::DrawChildren);
        }
    }
    picture.setOffset(part.topLeft());
    return picture;
}

bool OwnGlass::eventFilter(QObject *watched, QEvent *event)
{
    if (_painting) {
        return false;
    }
    switch (event->type()) {
    case QEvent::Show:
    case QEvent::ParentChange:
        for (View &entry : _views) {
            if (entry.view && (entry.view == watched || entry.chain.contains(watched))) {
                // (moved into another window, a panel taken out of it: looked at anew)
                if (event->type() == QEvent::ParentChange) {
                    watchChain(entry);
                }
                ask(entry);
            }
        }
        break;
    case QEvent::Resize:
    case QEvent::Move:
    case QEvent::WindowActivate:
    case QEvent::WindowDeactivate:
    case QEvent::PaletteChange:
        for (View &entry : _views) {
            if (entry.view && (entry.view == watched || entry.chain.contains(watched))) {
                check(entry);
            }
        }
        break;
    case QEvent::Paint: {
        // What no event tells: the fine lights that come a moment after a resize, a card, a setting, a widget of the
        // program's that paints something new. A paint under the view with nothing else changed is looked at once it
        // is calm: at each step of a resize the picture is new already
        auto *widget = static_cast<QWidget *>(watched);
        const QRegion &region = static_cast<QPaintEvent *>(event)->region();
        int grabbed = -1;
        for (View &entry : _views) {
            if (!entry.own || !entry.view || !entry.view->isVisible() || !entry.chain.contains(watched)
                || !region.intersects(QRect(entry.view->mapTo(widget, QPoint()), entry.view->size()))) {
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
                    ask(entry);
                    QPointer<QWidget> view(entry.view);
                    QTimer::singleShot(0, this, [this, view] {
                        if (View *entry = find(view)) {
                            entry->grabbed = false;
                            ask(*entry);
                        }
                    });
                }
            } else if (keyOf(entry.view) != entry.key) {
                ask(entry);
            } else {
                _late.start();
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
