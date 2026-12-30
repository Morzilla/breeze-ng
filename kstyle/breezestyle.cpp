/* SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
 * SPDX-FileCopyrightText: 2016 The Qt Company Ltd.
 * SPDX-FileCopyrightText: 2021 Noah Davis <noahadvs@gmail.com>
 * SPDX-FileCopyrightText: 2023 ivan tkachenko <me@ratijas.tk>
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "../ng/iconink.h"
#include "breezestyle.h"

#include "breezeanimations.h"
#include "breezeblurhelper.h"
#include "breezeframeshadow.h"
#include "breezemdiwindowshadow.h"
#include "breezemetrics.h"
#include "breezemnemonics.h"
#include "breezeownglass.h"
#include "breezepropertynames.h"
#include "breezeshadowhelper.h"
#include "breezesplitterproxy.h"
#include "breezestyleconfigdata.h"
#include "breezetoolsareamanager.h"
#include "breezewidgetexplorer.h"
#include "breezewindowmanager.h"

#include <KColorUtils>
#include <KIconLoader>
#include <kguiaddons_version.h>

#include <QLabel>
#include <QRegularExpression>
#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QLibraryInfo>
#include <QWindow>
#include <QElapsedTimer>
#include <QMetaMethod>
#include <functional>
#include <QCache>
#include <QTimer>
#include <QSurfaceFormat>
#include <QBitmap>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QDial>
#include <QDialog>
#include <QDialogButtonBox>
#include <QProxyStyle>
#include <QFormLayout>
#include <dlfcn.h>
#ifdef Q_OS_LINUX
#include <link.h>
#endif
#include <cstring>
#include <QGridLayout>
#include <QGraphicsItem>
#include <QGraphicsProxyWidget>
#include <QGraphicsView>
#include "../ng/auroraring.h"
#include <QGroupBox>
#include <QItemDelegate>
#include <QLineEdit>
#include <QMainWindow>
#include <QMdiArea>
#include <QAbstractButton>
#include <QMenu>
#include <QPointer>
#include <QMenuBar>
#include <QMetaEnum>
#include <QPainter>
#include <QPixmapCache>
#include <QImage>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSplitter>
#include <QSplitterHandle>
#include <QStackedLayout>
#include <QTableView>
#include <QTextBrowser>
#include <QTextEdit>
#include <QToolBar>
#include <QToolBox>
#include <QToolButton>
#include <QTreeView>
#include <QWidgetAction>
#include <QListView>
#include <cmath>
#include <QEasingCurve>
#include <QTextCharFormat>
#include <QCalendarWidget>
#include <QPlainTextEdit>
#include <QStyledItemDelegate>
#include <QVariantAnimation>
#include <QPersistentModelIndex>

#if HAVE_QTDBUS
#include <QDBusConnection>
#endif

#include "breeze_logging.h"

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
constexpr auto HighlightColor = QPalette::Accent;
#else
constexpr auto HighlightColor = QPalette::Highlight;
#endif

namespace BreezePrivate
{

class PainterStateSaver
{
public:
    PainterStateSaver(QPainter *painter, bool bSaveRestore = true)
        : m_painter(painter)
        , m_bSaveRestore(bSaveRestore)
    {
        if (m_bSaveRestore) {
            m_painter->save();
        }
    }

    ~PainterStateSaver()
    {
        restore();
    }

    void restore()
    {
        if (m_bSaveRestore) {
            m_bSaveRestore = false;
            m_painter->restore();
        }
    }

private:
    QPainter *const m_painter;
    bool m_bSaveRestore;
};

// needed to keep track of tabbars when being dragged
class TabBarData : public QObject
{
public:
    //* constructor
    explicit TabBarData()
        : QObject()
    {
    }

    //* assign target tabBar
    void lock(const QWidget *widget)
    {
        _tabBar = widget;
    }

    //* true if tabbar is locked
    bool isLocked(const QWidget *widget) const
    {
        return _tabBar && _tabBar.data() == widget;
    }

    //* release
    void release()
    {
        _tabBar.clear();
    }

private:
    //* pointer to target tabBar
    Breeze::WeakPointer<const QWidget> _tabBar;
};

//* needed to have spacing added to items in combobox
class ComboBoxItemDelegate : public QItemDelegate
{
public:
    //* constructor
    explicit ComboBoxItemDelegate(QAbstractItemView *parent)
        : QItemDelegate(parent)
        , _proxy(parent->itemDelegate())
        , _itemMargin(Breeze::Metrics::ComboBox_ItemMarginWidth)
    {
    }

    //* paint
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        painter->setRenderHints(QPainter::Antialiasing);
        // if the app sets an item delegate that isn't the default, use its drawing...
        if (_proxy && _proxy->metaObject()->className() != QStringLiteral("QComboBoxDelegate")) {
            _proxy.data()->paint(painter, option, index);
            return;
        }

        // otherwise we draw the selected/highlighted background ourselves.
        if (option.showDecorationSelected && (option.state & QStyle::State_Selected)) {
            using namespace Breeze;

            // Breeze NG: as in menus, the current item sits on a solid accent block without outline
            const auto group = (option.state & QStyle::State_Enabled) ? QPalette::Normal : QPalette::Disabled;
            painter->setPen(Qt::NoPen);
            painter->setBrush(option.palette.brush(group, HighlightColor));
            const qreal radius = Metrics::Frame_FrameRadius - 2.0;
            painter->drawRoundedRect(QRectF(option.rect).adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
        }

        // and ask the base class to do everything else for us besides the selected/highlighted part which we just did
        auto opt = option;
        if (opt.showDecorationSelected && (opt.state & QStyle::State_Selected)) {
            opt.palette.setColor(QPalette::Text, option.palette.color(QPalette::HighlightedText));
        }
        opt.showDecorationSelected = false;
        opt.state &= ~QStyle::State_Selected;

        QItemDelegate::paint(painter, opt, index);
    }

    //* size hint for index
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        // get size from either proxy or parent class
        auto size(_proxy ? _proxy.data()->sizeHint(option, index) : QItemDelegate::sizeHint(option, index));

        // adjust and return
        if (size.isValid()) {
            size.rheight() += _itemMargin * 2;
        }
        return size;
    }

private:
    //* proxy
    Breeze::WeakPointer<QAbstractItemDelegate> _proxy;

    //* margin
    int _itemMargin;
};

//_______________________________________________________________
bool isProgressBarHorizontal(const QStyleOptionProgressBar *option)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return option && (option->state & QStyle::State_Horizontal);
#else
    return option && ((option->state & QStyle::State_Horizontal) || option->orientation == Qt::Horizontal);
#endif
}

enum class ToolButtonMenuArrowStyle {
    None,
    InlineLarge,
    InlineSmall,
    SubControl,
};

ToolButtonMenuArrowStyle toolButtonMenuArrowStyle(const QStyleOption *option)
{
    const auto toolButtonOption = qstyleoption_cast<const QStyleOptionToolButton *>(option);
    if (!toolButtonOption) {
        return ToolButtonMenuArrowStyle::None;
    }

    const bool hasPopupMenu(toolButtonOption->features & QStyleOptionToolButton::HasMenu
                            && toolButtonOption->features & QStyleOptionToolButton::MenuButtonPopup);
    const bool hasInlineIndicator(toolButtonOption->features & QStyleOptionToolButton::HasMenu && !hasPopupMenu);
    const bool hasDelayedMenu(hasInlineIndicator && toolButtonOption->features & QStyleOptionToolButton::PopupDelay);

    const bool hasIcon = !toolButtonOption->icon.isNull() || (toolButtonOption->features & QStyleOptionToolButton::Arrow);
    const bool iconOnly = toolButtonOption->toolButtonStyle == Qt::ToolButtonIconOnly || (toolButtonOption->text.isEmpty() && hasIcon);

    if (hasPopupMenu) {
        return ToolButtonMenuArrowStyle::SubControl;
    }

    if (hasDelayedMenu) {
        return ToolButtonMenuArrowStyle::InlineSmall;
    }

    if (hasInlineIndicator && !iconOnly) {
        return ToolButtonMenuArrowStyle::InlineLarge;
    }

    return ToolButtonMenuArrowStyle::None;
}

}

// (setViewportMargins and viewportMargins are protected in QAbstractScrollArea: reached through pointers to the members,
// taken in a class that derives from it and called on the area itself. Casting the area to that class, which it is not,
// was undefined behaviour; review)
namespace
{
struct NgScrollAreaMargins : public QAbstractScrollArea {
    static constexpr void (QAbstractScrollArea::*setter)(const QMargins &) = &NgScrollAreaMargins::setViewportMargins;
    static constexpr QMargins (QAbstractScrollArea::*getter)() const = &NgScrollAreaMargins::viewportMargins;
};
void ngSetViewportMargins(QAbstractScrollArea *area, const QMargins &margins)
{
    (area->*NgScrollAreaMargins::setter)(margins);
}
QMargins ngViewportMargins(QAbstractScrollArea *area)
{
    return (area->*NgScrollAreaMargins::getter)();
}
}

namespace Breeze
{
// A glass window that still tells the compositor it is opaque. The style has the window's native surface made again
// with an alpha channel when it polishes it (see polish()), and for most programs that is enough. Kontact's main
// window, drawn through OpenGL for the web views inside it, was made again and still declared itself opaque from
// edge to edge (seen in its talk with the compositor: wl_surface.set_opaque_region(0, 0, 943, 614), 2026-12-15): KWin
// then does not repaint what is behind it, and the blur under the glass shows stale pictures that change with every
// small repaint, a move of the pointer over the window was enough: the whole window flickered between see-through
// and solid. Once the window is shown, the opaque region is taken back the only way Qt Wayland allows: it is set
// from the window's mask while the format has no alpha, so for a moment the format has none and the mask is one
// pixel, which leaves an opaque region of one pixel; then both are put back. (As the Kirigami plugin does for
// Qt Quick windows, dropOpaqueRegion.)
class NgOpaqueRegionDrop : public QObject
{
public:
    static void watch(QWidget *window)
    {
        if (!QGuiApplication::platformName().startsWith(QLatin1String("wayland")) || window->property("_breeze_ng_opaque_watch").toBool()) {
            return;
        }
        window->setProperty("_breeze_ng_opaque_watch", true);
        window->installEventFilter(new NgOpaqueRegionDrop(window));
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        // (shown, or given another native window while it is shown: a moment later, when the surface is there)
        if (event->type() == QEvent::Show || event->type() == QEvent::WinIdChange) {
            QPointer<QWidget> window(qobject_cast<QWidget *>(watched));
            QTimer::singleShot(0, this, [window] {
                drop(window);
            });
            QTimer::singleShot(400, this, [window] {
                drop(window);
            });
        }
        return false;
    }

private:
    using QObject::QObject;
    static void drop(QWidget *window)
    {
        // (Breeze NG's Qt Wayland client takes it back by itself, and says so with a symbol of its own, looked for by
        // name: the Wayland client comes with the platform plugin, not in the global scope)
        static const bool qtFixed = [] {
            void *library = dlopen("libQt6WaylandClient.so.6", RTLD_LAZY | RTLD_NOLOAD);
            const bool found = library && dlsym(library, "ng_qt_wayland_opaque");
            if (library) {
                dlclose(library);
            }
            return found;
        }();
        if (qtFixed) {
            return;
        }
        QWindow *handle = window ? window->windowHandle() : nullptr;
        if (!handle || !handle->handle() || !handle->isVisible() || !window->property("_breeze_ng_glass").toBool() || !window->mask().isEmpty()) {
            return;
        }
        // (once for each native window: its address would do, but a window made again may get the same one)
        const quintptr native = quintptr(handle->handle());
        if (handle->property("_breeze_ng_opaque_dropped").toULongLong() == native) {
            return;
        }
        handle->setProperty("_breeze_ng_opaque_dropped", qulonglong(native));
        QSurfaceFormat format = handle->requestedFormat();
        format.setAlphaBufferSize(-1);
        handle->setFormat(format);
        handle->setMask(QRegion(0, 0, 1, 1));
        format.setAlphaBufferSize(8);
        handle->setFormat(format);
        handle->setMask(QRegion());
        handle->requestUpdate();
        if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_QUICK")) {
            qWarning("breeze-ng glass: opaque region taken back for %s", window->metaObject()->className());
        }
    }
};

//______________________________________________________________
// Breeze NG Aurora: the session names its Qt Quick style in a file (QT_QUICK_CONTROLS_CONF, see ng/breeze-ng env), which a
// Flatpak application cannot see: with QT_QUICK_CONTROLS_STYLE it was told of a style it has not, and did not start
// (issue 37). Some programs look at the variable alone, though, and take org.kde.desktop when it is empty: those that
// start with kirigami-addons' KirigamiAppDefaults (Discover, Elisa...) and the few named below. For them it is set while
// they start, and gone when their event loop runs. Never in the others: xdg-open starts a link's program before its loop
// runs, kded6 the welcome window, and the variable would go with it. One that came from outside all the same ends here.
static void controlsStyleVariable()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    static const char variable[] = "QT_QUICK_CONTROLS_STYLE";
    static const QByteArray aurora("org.kde.breezeng");
    const QByteArray given = qgetenv(variable);
    if (!qApp || (!given.isEmpty() && given != aurora)) {
        return; // (a style the user or the program chose)
    }
    const QString file = qEnvironmentVariable("QT_QUICK_CONTROLS_CONF");
    if (!file.endsWith(QLatin1String("/breeze-ng-controls.conf")) || !QFile::exists(file)) {
        return;
    }

    bool wanted = false;
#ifdef Q_OS_LINUX
    dl_iterate_phdr(
        [](dl_phdr_info *library, size_t, void *found) {
            if (library->dlpi_name && strstr(library->dlpi_name, "/libKirigamiApp.so")) {
                *static_cast<bool *>(found) = true;
                return 1;
            }
            return 0;
        },
        &wanted);
#endif
    if (!wanted) {
        static const QStringList names{QStringLiteral("filelight"),
                                       QStringLiteral("kdeconnect-app"),
                                       QStringLiteral("kdeconnect-sms"),
                                       QStringLiteral("kjournaldbrowser"),
                                       QStringLiteral("qrca"),
                                       QStringLiteral("accountwizard")};
        wanted = names.contains(QFileInfo(QCoreApplication::applicationFilePath()).fileName());
    }
    if (wanted) {
        // (only where the style is there to be found: with its name and without its files a program does not start)
        QStringList folders = qEnvironmentVariable("QML_IMPORT_PATH").split(QLatin1Char(':'), Qt::SkipEmptyParts);
        folders << QLibraryInfo::path(QLibraryInfo::QmlImportsPath);
        wanted = std::any_of(folders.cbegin(), folders.cend(), [](const QString &folder) {
            return QFile::exists(folder + QLatin1String("/org/kde/breezeng/qmldir"));
        });
    }
    if (!wanted) {
        if (!given.isEmpty()) {
            qunsetenv(variable);
        }
        return;
    }
    qputenv(variable, aurora);
    QTimer::singleShot(0, qApp, [] {
        if (qgetenv(variable) == aurora) {
            qunsetenv(variable);
        }
    });
#endif
}

Style::Style()
    : _helper(std::make_shared<Helper>(StyleConfigData::self()->sharedConfig()))
    , _shadowHelper(std::make_unique<ShadowHelper>(_helper))
    , _animations(std::make_unique<Animations>())
    , _mnemonics(std::make_unique<Mnemonics>())
    , _blurHelper(std::make_unique<BlurHelper>(_helper))
    , _ownGlass(std::make_unique<OwnGlass>([helper = _helper](const QWidget *window) {
        return helper->windowActive(window);
    }))
    , _windowManager(std::make_unique<WindowManager>())
    , _frameShadowFactory(std::make_unique<FrameShadowFactory>())
    , _mdiWindowShadowFactory(std::make_unique<MdiWindowShadowFactory>())
    , _splitterFactory(std::make_unique<SplitterFactory>())
    , _toolsAreaManager(std::make_unique<ToolsAreaManager>())
    , _widgetExplorer(std::make_unique<WidgetExplorer>())
    , _tabBarData(std::make_unique<BreezePrivate::TabBarData>())
#if BREEZE_HAVE_KSTYLE
    , SH_ArgbDndWindow(newStyleHint(QStringLiteral("SH_ArgbDndWindow")))
    , CE_CapacityBar(newControlElement(QStringLiteral("CE_CapacityBar")))
    , CE_IconButton(newControlElement(QStringLiteral("CE_IconButton")))
#endif
{
    controlsStyleVariable();
#if HAVE_QTDBUS
    // use DBus connection to update on breeze configuration change
    auto dbus = QDBusConnection::sessionBus();
    dbus.connect(QString(),
                 QStringLiteral("/BreezeStyle"),
                 QStringLiteral("org.kde.Breeze.Style"),
                 QStringLiteral("reparseConfiguration"),
                 this,
                 SLOT(configurationChanged()));

    dbus.connect(QString(),
                 QStringLiteral("/BreezeDecoration"),
                 QStringLiteral("org.kde.Breeze.Style"),
                 QStringLiteral("reparseConfiguration"),
                 this,
                 SLOT(configurationChanged()));

    dbus.connect(QString(),
                 QStringLiteral("/KGlobalSettings"),
                 QStringLiteral("org.kde.KGlobalSettings"),
                 QStringLiteral("notifyChange"),
                 this,
                 SLOT(configurationChanged()));

    dbus.connect(QString(), QStringLiteral("/KWin"), QStringLiteral("org.kde.KWin"), QStringLiteral("reloadConfig"), this, SLOT(configurationChanged()));
#endif

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    qApp->installEventFilter(this);
#else
    connect(qApp, &QApplication::paletteChanged, this, &Style::configurationChanged);
#endif

    // call the slot directly; this initial call will set up things that also
    // need to be reset when the system palette changes
    loadConfiguration();

    // (Breeze NG's Kirigami plugin finds the style through the application, see polish(QApplication *). An application
    // of Qt Quick that makes the style itself, for qqc2-desktop-style to draw with, never has it polish the
    // application: Discover's menus had no text colour for their selection and kept white on the light sheet, his
    // screenshot of 2026-12-21. Told here too, unless a style already is)
    if (qApp && !qApp->property("_breeze_ng_style").value<QObject *>()) {
        qApp->setProperty("_breeze_ng_style", QVariant::fromValue<QObject *>(this));
    }
}

//______________________________________________________________
Style::~Style()
{
    // (see unpolish(QApplication *): the application's pointer to this style does not outlive it)
    if (qApp && qApp->property("_breeze_ng_style").value<QObject *>() == this) {
        qApp->setProperty("_breeze_ng_style", QVariant());
    }
}

//______________________________________________________________
// Breeze NG AccentText: a label set in a larger font than the application's is a title (KTitleWidget's, the heading of
// a settings page, a welcome screen's): it takes the accent's title brush. Its palette is set, and given back when the
// style is unpolished or the option turned off
static void ngAccentTitle(QLabel *label, const Helper &helper)
{
    // KTitleWidget (the heading of every KPageDialog page: Kate's settings, Dolphin's) gives its label a style sheet
    // with the size and the colour of the title, which the palette cannot override: the colour is rewritten in that
    // sheet (a style sheet takes gradients too, in the text's own box). KTitleWidget writes its sheet again whenever its
    // palette or font change; the style is asked to polish the label every time, and lays the colour in again
    static const QString marker = QStringLiteral("/* breeze-ng accent */");
    if (label->parentWidget() && label->parentWidget()->inherits("KTitleWidget") && label->styleSheet().contains(QLatin1String("font-size"))) {
        const QString sheet = label->styleSheet();
        const int mode = helper.accentText(QApplication::palette());
        // (the sheet as KTitleWidget wrote it: kept aside the first time ours replaces it. KTitleWidget writing it
        // again drops the marker, and the new one is the original)
        const bool ours = sheet.contains(marker);
        const QString original = ours ? label->property("_breeze_ng_title_sheet").toString() : sheet;
        QPointer<QLabel> guard(label);
        // (a sheet queued here is dropped if the label is unpolished, or a newer one is queued, before it lands)
        const int seq = label->property("_breeze_ng_title_seq").toInt() + 1;
        if (mode == 0) {
            if (ours) {
                // (the original stays saved until it is given back: an unpolish meanwhile restores it from there)
                label->setProperty("_breeze_ng_title_seq", seq);
                QTimer::singleShot(0, label, [guard, original, seq, sheet] {
                    // (not over a sheet KTitleWidget wrote meanwhile)
                    if (guard && guard->property("_breeze_ng_title_seq").toInt() == seq && guard->styleSheet() == sheet) {
                        guard->setStyleSheet(original);
                        guard->setProperty("_breeze_ng_title_sheet", QVariant());
                    }
                });
            }
            return;
        }
        QString colour = helper.accentTitleColor(QApplication::palette()).name();
        const QBrush brush = helper.accentTitleBrush(QApplication::palette());
        // (rich text is laid out by a text document, which draws a gradient as black: the plain colour there)
        // (a label that wraps its words, or whose text can be selected, is laid out by a text document too)
        const bool richTitle = label->wordWrap() || (label->textInteractionFlags() & (Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard)) || label->textFormat() == Qt::RichText || label->textFormat() == Qt::MarkdownText || (label->textFormat() == Qt::AutoText && Qt::mightBeRichText(label->text()));
        if (!richTitle && brush.gradient() && brush.gradient()->stops().size() >= 2) {
            colour = QStringLiteral("qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 %1, stop:1 %2)")
                         .arg(brush.gradient()->stops().constFirst().second.name(), brush.gradient()->stops().constLast().second.name());
        }
        static const QRegularExpression colourRule(QStringLiteral("(^|[;{\\s])color\\s*:[^;}]*"));
        QString accented = original;
        if (accented.contains(colourRule)) {
            accented.replace(colourRule, QStringLiteral("\\1color: ") + colour);
        } else {
            accented += QStringLiteral(" QLabel { color: %1 }").arg(colour);
        }
        accented += QLatin1Char(' ') + marker;
        if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_TITLE")) {
            qWarning("breeze-ng title: ours %d sheet [%s] original [%s] accented [%s]", int(ours), qPrintable(sheet), qPrintable(original), qPrintable(accented));
        }
        if (accented == sheet) {
            return; // (already the sheet of this mode and these colours)
        }
        label->setProperty("_breeze_ng_title_sheet", original);
        label->setProperty("_breeze_ng_title_seq", seq);
        QTimer::singleShot(0, label, [guard, accented, seq, sheet] {
            if (guard && guard->property("_breeze_ng_title_seq").toInt() == seq && guard->styleSheet() == sheet) {
                guard->setStyleSheet(accented);
            }
        });
        return;
    }
    const bool was = label->property("_breeze_ng_title").toBool();
    const QFontInfo own(label->font()), app(QApplication::font());
    const bool title = helper.accentText(QApplication::palette()) > 0 && own.pixelSize() >= qRound(app.pixelSize() * 1.2) && !label->text().isEmpty()
        && !label->window()->inherits("QToolTip") && !qobject_cast<QMenu *>(label->window());
    if (!title) {
        if (was) {
            label->setPalette(QPalette());
            label->setProperty("_breeze_ng_title", QVariant());
        }
        return;
    }
    QPalette palette = label->palette();
    // (rich text is laid out by a text document, which takes a plain colour: the gradient's first colour there)
    const bool rich = label->wordWrap() || (label->textInteractionFlags() & (Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard)) || label->textFormat() == Qt::RichText || label->textFormat() == Qt::MarkdownText || (label->textFormat() == Qt::AutoText && Qt::mightBeRichText(label->text()));
    const QBrush brush = rich ? QBrush(helper.accentTitleColor(palette)) : helper.accentTitleBrush(palette);
    for (QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive}) {
        palette.setBrush(group, QPalette::WindowText, brush);
        palette.setBrush(group, QPalette::Text, brush);
    }
    label->setPalette(palette);
    label->setProperty("_breeze_ng_title", true);
}

void Style::polish(QWidget *widget)
{
    if (!widget) {
        return;
    }

    if (auto label = qobject_cast<QLabel *>(widget)) {
        ngAccentTitle(label, *_helper);
    }

    // Breeze NG Aurora: a display (KCalc's: a frame with its lines laid out inside, see drawFramePrimitive) is as wide
    // as the keys under it, not as the window: the field is drawn inside the margins the application gave the frame's
    // lines, which are the keys' own, and the lines get that much more room so that their text keeps its distance
    if (_helper->isAurora() && widget->layout() && qobject_cast<QFrame *>(widget) && !qobject_cast<QAbstractScrollArea *>(widget)
        && widget->property(PropertyNames::bordersSides).isValid() && !widget->property("_breeze_ng_display_inset").isValid()) {
        const QMargins m = widget->layout()->contentsMargins();
        // (the keys' drawn edge: 2 px inside their column on the left, at its end on the right)
        widget->setProperty("_breeze_ng_display_inset", QPoint(qMax(0, m.left() - 2), m.right()));
        widget->layout()->setContentsMargins(m.left() + 8, m.top(), m.right() + 8, m.bottom());
    }

    // register widget to animations
    _animations->registerWidget(widget);
    _windowManager->registerWidget(widget);
    _frameShadowFactory->registerWidget(widget, _helper);
    _mdiWindowShadowFactory->registerWidget(widget);
    _shadowHelper->registerWidget(widget);
    _splitterFactory->registerWidget(widget);
    _toolsAreaManager->registerWidget(widget);

    // enable mouse over effects for all necessary widgets
    if (qobject_cast<QAbstractItemView *>(widget) || qobject_cast<QAbstractSpinBox *>(widget) || qobject_cast<QCheckBox *>(widget)
        || qobject_cast<QComboBox *>(widget) || qobject_cast<QDial *>(widget) || qobject_cast<QLineEdit *>(widget) || qobject_cast<QPushButton *>(widget)
        || qobject_cast<QRadioButton *>(widget) || qobject_cast<QScrollBar *>(widget) || qobject_cast<QSlider *>(widget)
        || qobject_cast<QSplitterHandle *>(widget) || qobject_cast<QTabBar *>(widget) || qobject_cast<QTextEdit *>(widget)
        || qobject_cast<QToolButton *>(widget) || widget->inherits("KTextEditor::View")) {
        widget->setAttribute(Qt::WA_Hover);
    }
    if (qobject_cast<QPushButton *>(widget) || qobject_cast<QToolButton *>(widget)) {
        addEventFilter(widget); // Breeze NG Aurora: the pointer's moves inside a button, see eventFilter()
    }

    // Breeze NG Aurora: a page of widgets whose layout is a form, or holds forms (a settings page of widgets, a page
    // of a configuration dialog): its forms on cards, see ngFormCards
    if (_helper->isAurora() && !widget->isWindow() && widget->layout() && !qobject_cast<QGroupBox *>(widget) && !widget->property("_breeze_ng_form_host").toBool()) {
        widget->setProperty("_breeze_ng_form_host", true);
        addEventFilter(widget);
    }

    // Breeze NG: a spin box shows its value from the start while it is not being edited. Its field kept the cursor at
    // the end, where setting the value leaves it, and a value wider than the field lost its number ("repeats/s"
    // alone: his screenshot of the keyboard page, 2026-12-21; the Qt Quick spin box, ng/qqc2-style, is the same)
    // (not the date and time editors: there the cursor is in the section the arrows change, and at the start of the
    // field they changed the hours after the minutes had been typed)
    if (auto spin = qobject_cast<QAbstractSpinBox *>(widget); spin && !qobject_cast<QDateTimeEdit *>(widget) && !spin->property("_breeze_ng_spin_start").toBool()) {
        spin->setProperty("_breeze_ng_spin_start", true);
        if (QLineEdit *edit = spin->findChild<QLineEdit *>()) {
            QPointer<QLineEdit> field(edit);
            auto home = [field] {
                if (field && !field->hasFocus()) {
                    field->setCursorPosition(0);
                }
            };
            connect(edit, &QLineEdit::textChanged, edit, [field, home] {
                if (field) {
                    QTimer::singleShot(0, field.data(), home); // (after the spin box has placed the cursor itself)
                }
            });
            connect(edit, &QLineEdit::editingFinished, edit, home);
            QTimer::singleShot(0, edit, home);
        }
    }

    // enforce translucency for drag and drop window
    if (widget->testAttribute(Qt::WA_X11NetWmWindowTypeDND) && _helper->compositingActive()) {
        widget->setAttribute(Qt::WA_TranslucentBackground);
        widget->clearMask();
    }

    // Without the compositor's blur the glass was bare: the page behind a window read sharp through its panels.
    // Whether there is one is known only once the application runs (KWin announces it after the first turn of the
    // event loop, and asked now it says no): looked at a moment after the first window, once, in every application
    // (also where the window lays its own glass, as Dolphin NG's does: the application is told by a property). Without
    // blur the sheet of every glass window turns solid.
    if (_helper->isGlass() && widget->isWindow() && _helper->compositingActive()) {
        static bool blurChecked = false;
        if (!blurChecked) {
            blurChecked = true;
            if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_BLUR")) {
                qWarning("breeze-ng blur: check scheduled by %s", widget->metaObject()->className());
            }
            QTimer::singleShot(1500, this, [this] {
                if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_BLUR")) {
                    qWarning("breeze-ng blur: available %d", int(_helper->blurAvailable()));
                }
                if (_helper->blurAvailable()) {
                    return;
                }
                _helper->setBareGlass(true);
                qApp->setProperty("_breeze_ng_bare_glass", true);
                const auto windows = QApplication::topLevelWidgets();
                for (QWidget *window : windows) {
                    window->update();
                    const auto children = window->findChildren<QWidget *>();
                    for (QWidget *child : children) {
                        child->update();
                    }
                }
            });
        }
    }

    // Breeze NG Glass: main windows and dialogs become sheets of frosted glass (the compositor blurs behind them)
    // (not a window that never reaches the screen: a dialog standing in for the platform's own, as the colour and file
    // dialogs with KDE's integration, is "shown" off screen by Qt, which keeps painting it: its native surface was
    // destroyed under it and the application crashed, Spectacle's colour picker among them)
    if (_helper->isGlass() && widget->isWindow() && _helper->compositingActive() && !widget->testAttribute(Qt::WA_X11NetWmWindowTypeDND)
        && !widget->testAttribute(Qt::WA_DontShowOnScreen)
        && (qobject_cast<QMainWindow *>(widget) || qobject_cast<QDialog *>(widget))
        // (a main window that made itself translucent, as Konsole does for its terminal, is glass too: without the
        // sheet its tool bar stood on nothing, a black strip. Dolphin NG lays its own.)
        && (!widget->testAttribute(Qt::WA_TranslucentBackground)
            || (qobject_cast<QMainWindow *>(widget) && !widget->property("_breeze_ng_glass").isValid() && !widget->inherits("DolphinMainWindow")))) {
        setTranslucentBackground(widget);
        // The style is asked to polish a window when it is first shown, after Qt made its native window: without an
        // alpha channel, and (on Wayland) declared opaque from edge to edge. Qt does not change either afterwards, so
        // the compositor took the glass for a solid window: it did not repaint what lies behind it, and the blur under
        // it showed stale pictures (title bar and glass parts flashing at every small repaint). Not shown yet: drop
        // the native window, Qt makes it again at show, with the alpha channel and no opaque region.
        if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_QUICK")) {
            QWindow *h = widget->windowHandle();
            qWarning("breeze-ng glass: polish %s handle %d native %d visible %d alpha %d surface %d", widget->metaObject()->className(), h != nullptr, h && h->handle(), h && h->isVisible(), h ? h->format().alphaBufferSize() : -9, h ? int(h->surfaceType()) : -9);
        }
        // (whatever format Qt says it asked for: with a Qt Quick view inside, the window asked for alpha and was
        // still declared opaque)
        if (QWindow *handle = widget->windowHandle(); handle && handle->handle() && !handle->isVisible()) {
            if (handle->surfaceType() == QSurface::RasterSurface) {
                QSurfaceFormat format = handle->format();
                format.setAlphaBufferSize(8);
                handle->destroy();
                handle->setFormat(format);
            } else {
                // a window drawn through OpenGL (one with a Qt Quick view inside: System Settings, Info Centre): its
                // backing store kept the swap chain of the destroyed surface, and the window came up empty
                // ("eglSwapBuffers failed, surface 0x0", on AMD with Qt 6.10). Setting its flags again makes Qt build
                // the whole window anew, backing store included, with the alpha channel of the translucent widget
                // (Qt adds the alpha channel of a translucent widget only to windows that are not OpenGL surfaces: the
                // window made again still asked for none, and on Wayland it declared itself opaque from edge to edge.
                // System Settings looked whiter than the other windows, and KWin's blur behind it flashed with the
                // text cursor. Asked for first: the window made again starts from the format it requested)
                QSurfaceFormat format = handle->requestedFormat();
                format.setAlphaBufferSize(8);
                handle->setFormat(format);
                widget->setWindowFlags(widget->windowFlags());
                if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_QUICK")) {
                    QWindow *again = widget->windowHandle();
                    qWarning("breeze-ng glass: made again: handle %d native %d alpha %d", again != nullptr, again && again->handle(), again ? again->requestedFormat().alphaBufferSize() : -9);
                }
            }
        }
        widget->setProperty("_breeze_ng_glass", true);
        addEventFilter(widget); // paints the sheet, see eventFilter()
        _blurHelper->registerWidget(widget);
        NgOpaqueRegionDrop::watch(widget);
    }

    // Breeze NG Aurora: a Qt Quick view inside a window (System Settings, Info Centre: their pages are Kirigami) is an
    // opaque block of the scheme's colours. Let the window's glass show through it, see ngGlassQuick()
    if (_helper->isAurora() && widget->inherits("QQuickWidget") && !qEnvironmentVariableIsSet("BREEZE_NG_NO_QUICK")) {
        // (with the system's Qt the view is taken off the top again once the Kirigami plugin has it paint its own piece of
        // the glass, see OwnGlass; the style may polish it once more after that)
        if (_ownGlass->polish(widget)) {
            widget->setAttribute(Qt::WA_AlwaysStackOnTop);
        }
        widget->setAttribute(Qt::WA_TranslucentBackground);
        addEventFilter(widget);
        ngScheduleGlassQuick(true);
    }

    ngUnfill(widget);
    // (System Settings' header over a page of widgets, CustomTitle: it paints itself a band of the window's colour, solid
    // on Aurora's glass, a black bar on a dark scheme, 2026-12-04. Its paint is skipped: its title is a child of its own)
    if (_helper->isAurora() && widget->inherits("CustomTitle")) {
        addEventFilter(widget);
    }
    if (widget->inherits("KMessageWidget")) {
        addEventFilter(widget); // Breeze NG Aurora: messages are tinted glass, see eventFilter()
    }

    if (_helper->isAurora() && !widget->isWindow() && qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_FILL")) {
        QByteArray chain;
        for (const QWidget *up = widget; up && chain.size() < 300; up = up->parentWidget()) {
            chain += up->metaObject()->className();
            chain += " < ";
        }
        qWarning("breeze-ng fill: %s fill=%d role=%d setpal=%d sheet=%d opaque=%d nosys=%d brush=%d size=%dx%d %s", widget->metaObject()->className(), widget->autoFillBackground(), int(widget->backgroundRole()),
                 widget->testAttribute(Qt::WA_SetPalette), !widget->styleSheet().isEmpty(), widget->testAttribute(Qt::WA_OpaquePaintEvent), widget->testAttribute(Qt::WA_NoSystemBackground),
                 int(widget->palette().brush(widget->backgroundRole()).style()), widget->width(), widget->height(), chain.constData());
    }

    // scrollarea polishing is somewhat complex. It is moved to a dedicated method
    polishScrollArea(qobject_cast<QAbstractScrollArea *>(widget));

    if (auto itemView = qobject_cast<QAbstractItemView *>(widget)) {
        // enable mouse over effects in the viewport of the itemview
        itemView->viewport()->setAttribute(Qt::WA_Hover);

    } else if (auto groupBox = qobject_cast<QGroupBox *>(widget)) {
        // checkable group boxes
        if (groupBox->isCheckable()) {
            groupBox->setAttribute(Qt::WA_Hover);
        }

    } else if (qobject_cast<QAbstractButton *>(widget) && qobject_cast<QDockWidget *>(widget->parent())) {
        widget->setAttribute(Qt::WA_Hover);

    } else if (qobject_cast<QAbstractButton *>(widget) && qobject_cast<QToolBox *>(widget->parent())) {
        widget->setAttribute(Qt::WA_Hover);
#if KGUIADDONS_VERSION < QT_VERSION_CHECK(6, 4, 0)
    } else if (qobject_cast<QFrame *>(widget) && widget->parent() && widget->parent()->inherits("KTitleWidget")) {
        // Using available KGuiAddons version as reference, assuming KF6 modules all same version
        // With KWidgetsAddons >= 6.4 the child QFrame is gone and all children default to sutoFillBackground == false.
        widget->setAutoFillBackground(false);
#endif
    }

    if (qobject_cast<QScrollBar *>(widget)) {
        // remove opaque painting for scrollbars
        widget->setAttribute(Qt::WA_OpaquePaintEvent, false);

    } else if (widget->parent() && widget->parent()->inherits("QComboBoxListView")) {
        widget->setAutoFillBackground(false);

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    // (Qt 6 only: there the calendar's delegate asks the style for each cell's panel, where the disc is drawn. Qt 5's
    // paints the cell itself: with this palette its chosen day would be white on white, no mark)
    } else if (widget->objectName() == QLatin1String("qt_calendar_navigationbar") && _helper->isAurora()) {
        // the calendar's bar of month and year: on the glass, as the rest of the calendar (it filled itself solid),
        // its text the window's
        QPalette calendarPalette = widget->palette();
        calendarPalette.setColor(QPalette::Highlight, QColor(0, 0, 0, 0));
        calendarPalette.setColor(QPalette::HighlightedText, calendarPalette.color(QPalette::WindowText));
        widget->setPalette(calendarPalette);
        if (widget->autoFillBackground()) {
            widget->setAutoFillBackground(false);
            widget->setProperty("_breeze_ng_unfilled", true);
        }
    } else if ((widget->objectName() == QLatin1String("qt_calendar_calendarview") || widget->inherits("QCalendarWidget")) && _helper->isAurora()) {
        // the weekend's days: Qt's pure red read dark on the glass of a dark scheme, and loud on a light one
        if (auto *calendar = qobject_cast<QCalendarWidget *>(widget)) {
            for (Qt::DayOfWeek day : {Qt::Saturday, Qt::Sunday}) {
                QTextCharFormat format = calendar->weekdayTextFormat(day);
                if (format.foreground().color() == QColor(Qt::red)) {
                    format.setForeground(_helper->isDark(widget->palette()) ? QColor(240, 138, 126) : QColor(192, 57, 43));
                    calendar->setWeekdayTextFormat(day, format);
                }
            }
        }
        if (!widget->property("_breeze_ng_calendar_palette").isValid()) {
            widget->setProperty("_breeze_ng_calendar_palette", QVariant::fromValue(widget->palette()));
            widget->setProperty("_breeze_ng_calendar_own", widget->testAttribute(Qt::WA_SetPalette));
        }
        // (the calendar's model takes the chosen day's colours from the calendar widget's palette, not its view's)
        // the chosen day is a disc of the full accent (drawPanelItemViewItemPrimitive): its number white. The
        // calendar's own delegate fills the whole cell with the highlight first: the cell's own ground, the disc is ours
        QPalette palette = widget->palette();
        for (QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
            palette.setColor(group, QPalette::HighlightedText, QColor(255, 255, 255));
            // (and the cells clear, the chosen one included: the calendar stands on its card of the glass, as the
            // mockup of 2026-11-24; with opaque cells it was a solid block, black on a dark scheme)
            palette.setColor(group, QPalette::Highlight, QColor(0, 0, 0, 0));
            palette.setColor(group, QPalette::Base, QColor(0, 0, 0, 0));
            palette.setColor(group, QPalette::AlternateBase, QColor(0, 0, 0, 0));
            palette.setColor(group, QPalette::Window, QColor(0, 0, 0, 0)); // (the row of the days' names)
        }
        widget->setPalette(palette);
#endif

    } else if (widget->inherits("KDateTable") && _helper->isGlass()) {
        // Breeze NG Glass: KDE's own table of days (Date & Time) fills the row of the days' names with the window's
        // colour: an opaque band on the glass
        if (!widget->property("_breeze_ng_calendar_palette").isValid()) {
            widget->setProperty("_breeze_ng_calendar_palette", QVariant::fromValue(widget->palette()));
            widget->setProperty("_breeze_ng_calendar_own", widget->testAttribute(Qt::WA_SetPalette));
        }
        QPalette palette = widget->palette();
        for (QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
            palette.setColor(group, QPalette::Window, QColor(0, 0, 0, 0));
        }
        widget->setPalette(palette);

    } else if (_helper->isGlass() && (qobject_cast<QLineEdit *>(widget) || qobject_cast<QTextEdit *>(widget) || qobject_cast<QPlainTextEdit *>(widget))) {
        // Breeze NG Glass: text selected in a field or an editor sits on the scheme's full accent (Glass gives a
        // selection the normal text colour, made for the light sheet of the views): white on it
        QPalette palette = widget->palette();
        for (QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive}) {
            palette.setColor(group, QPalette::HighlightedText, QColor(255, 255, 255));
        }
        widget->setPalette(palette);

    } else if (widget->inherits("QComboBoxListView") && _helper->isGlass()) {
        // Breeze NG: the list of a combo box draws its rows with Qt's plain item delegate, which fills the current row
        // with the scheme's full accent whatever the view's palette says (dark text on blue, Glass giving a selection
        // the normal text colour). Qt's own delegate only (a combo box with its own delegate keeps it): the styled one,
        // so the row is drawn by the style, as every other list's, the light sheet of a selection
        // (Qt's own: a plain item delegate that QComboBox made as a child of its view. A delegate of the application's,
        // even a subclass without Q_OBJECT that reports the same class name, is made by the application and parented
        // to it or to the combo box)
        if (auto *view = qobject_cast<QAbstractItemView *>(widget); view && view->itemDelegate() && view->itemDelegate()->parent() == view
            && QByteArray(view->itemDelegate()->metaObject()->className()) == "QItemDelegate") {
            view->setItemDelegate(new QStyledItemDelegate(view));
        }

    } else if (widget->inherits("KTextEditor::View")) {
        addEventFilter(widget);

    } else if (auto toolButton = qobject_cast<QToolButton *>(widget)) {
        if (toolButton->autoRaise()) {
            // for flat toolbuttons, adjust foreground and background role accordingly
            widget->setBackgroundRole(QPalette::NoRole);
            widget->setForegroundRole(QPalette::WindowText);
        }

        if (widget->parentWidget() && widget->parentWidget()->parentWidget() && widget->parentWidget()->parentWidget()->inherits("Gwenview::SideBarGroup")) {
            widget->setProperty(PropertyNames::toolButtonAlignment, Qt::AlignLeft);
        }

    } else if (qobject_cast<QDockWidget *>(widget)) {
        // add event filter on dock widgets
        // and alter palette
        widget->setAutoFillBackground(false);
        widget->setContentsMargins({});
        addEventFilter(widget);

    } else if (qobject_cast<QMdiSubWindow *>(widget)) {
        widget->setAutoFillBackground(false);
        addEventFilter(widget);

    } else if (qobject_cast<QToolBox *>(widget)) {
        widget->setBackgroundRole(QPalette::NoRole);
        widget->setAutoFillBackground(false);

    } else if (widget->parentWidget() && widget->parentWidget()->parentWidget()
               && qobject_cast<QToolBox *>(widget->parentWidget()->parentWidget()->parentWidget())) {
        widget->setBackgroundRole(QPalette::NoRole);
        widget->setAutoFillBackground(false);
        widget->parentWidget()->setAutoFillBackground(false);

    } else if (qobject_cast<QMenu *>(widget)) {
        setTranslucentBackground(widget);
        addEventFilter(widget); // Breeze NG: joins the menu to the button it opens from

        if (_helper->hasAlphaChannel(widget) && (StyleConfigData::menuOpacity() < 100 || _helper->isGlass())) {
            _blurHelper->registerWidget(widget->window());
        }

    } else if (qobject_cast<QCommandLinkButton *>(widget)) {
        addEventFilter(widget);

    } else if (auto comboBox = qobject_cast<QComboBox *>(widget)) {
        if (!hasParent(widget, "QWebView")) {
            auto itemView(comboBox->view());
            if (itemView && itemView->itemDelegate() && itemView->itemDelegate()->inherits("QComboBoxDelegate")) {
                itemView->setItemDelegate(new BreezePrivate::ComboBoxItemDelegate(itemView));
            }
        }

    } else if (widget->inherits("QComboBoxPrivateContainer")) {
        addEventFilter(widget);
        setTranslucentBackground(widget);
        // Breeze NG: the list of a combo box is a menu: see-through like one, so blurred like one (without, the window
        // under it showed through sharp, its text mixed with the list's)
        if (_helper->hasAlphaChannel(widget) && (StyleConfigData::menuOpacity() < 100 || _helper->isGlass())) {
            _blurHelper->registerWidget(widget);
        }

    } else if (auto tabBar = qobject_cast<QTabBar *>(widget)) {
        addEventFilter(widget); // Breeze NG Glass: see eventFilter()
        // (Aurora: a tab widget's tabs as wide as their labels, see SH_TabBar_Alignment)
        // (a page's tabs only: not a bar of documents whose tabs close or move)
        if (_helper->isAurora() && qobject_cast<QTabWidget *>(tabBar->parentWidget()) && !tabBar->tabsClosable() && !tabBar->isMovable()) {
            tabBar->setExpanding(false);
        }

    } else if (widget->objectName() == QLatin1String("qt_calendar_navigationbar")) {
        // Breeze NG: Qt paints the month bar of a calendar as a block of the highlight colour; make it part of the sheet
        QPalette calendarPalette = widget->palette();
        calendarPalette.setColor(QPalette::Highlight, calendarPalette.color(QPalette::Window));
        calendarPalette.setColor(QPalette::HighlightedText, calendarPalette.color(QPalette::WindowText));
        widget->setPalette(calendarPalette);

    } else if (_helper->isAurora() && widget->metaObject() == &QWidget::staticMetaObject && widget->autoFillBackground()
               && std::any_of(widget->children().cbegin(), widget->children().cend(), [](const QObject *child) { return child->inherits("KUrlNavigator"); })) {
        // Breeze NG Aurora: the strip that holds a program's path (Gwenview's) filled itself: a dark band on the glass
        widget->setAutoFillBackground(false);
        widget->setProperty("_breeze_ng_unfilled", true);

    } else if (widget->inherits("QTipLabel")) {
        setTranslucentBackground(widget);

    } else if (widget->inherits("KMultiTabBar")) {
        enum class Position {
            Left,
            Right,
            Top,
            Bottom,
        };

        const Position position = static_cast<Position>(widget->property("position").toInt());
        const auto splitterWidth = Metrics::Splitter_SplitterWidth;

        int left = 0, right = 0;
        if ((position == Position::Left && widget->layoutDirection() == Qt::LeftToRight)
            || (position == Position::Right && widget->layoutDirection() == Qt::RightToLeft)) {
            right += splitterWidth;
        } else if ((position == Position::Right && widget->layoutDirection() == Qt::LeftToRight)
                   || (position == Position::Left && widget->layoutDirection() == Qt::RightToLeft)) {
            left += splitterWidth;
        }
        widget->setContentsMargins(left, splitterWidth, right, splitterWidth);

    } else if (qobject_cast<QMainWindow *>(widget)) {
        widget->setAttribute(Qt::WA_StyledBackground);
    } else if (qobject_cast<QDialogButtonBox *>(widget)) {
        addEventFilter(widget);
        ngFillSettingsPage(widget);
    } else if (qobject_cast<QDialog *>(widget)) {
        widget->setAttribute(Qt::WA_StyledBackground);
        if (widget->inherits("KPageDialog")) {
            // (polished before it has its pages, when the kind of its page view is not known yet: done when shown)
            addEventFilter(widget);
        }
    } else if (auto pushButton = qobject_cast<QPushButton *>(widget)) {
        QDialog *dialog = nullptr;
        auto p = pushButton->parentWidget();
        while (p && !p->isWindow()) {
            p = p->parentWidget();
            if (auto d = qobject_cast<QDialog *>(p)) {
                dialog = d;
            }
        }
        // Internally, QPushButton::autoDefault can be explicitly on,
        // explicitly off, or automatic (enabled if in a QDialog).
        // If autoDefault is explicitly on and not in a dialog,
        // or on/automatic in a dialog and has a QDialogButtonBox parent,
        // explicitly enable autoDefault, else explicitly disable autoDefault.
        bool autoDefaultNoDialog = pushButton->autoDefault() && !dialog;
        bool autoDefaultInDialog = pushButton->autoDefault() && dialog;
        auto dialogButtonBox = qobject_cast<QDialogButtonBox *>(pushButton->parent());
        pushButton->setAutoDefault(autoDefaultNoDialog || (autoDefaultInDialog && dialogButtonBox));
    }
    // (not in a glass window: the header colours made a solid band across the glass, nearly black with a dark header set)
    if (_toolsAreaManager->hasHeaderColors() && !_helper->isGlass()) {
        // style TitleWidget and Search KPageView to look the same as KDE System Settings
        if (widget->objectName() == QLatin1String("KPageView::TitleWidget")) {
            widget->setAutoFillBackground(true);
            widget->setPalette(_toolsAreaManager->palette());
            addEventFilter(widget);
        } else if (widget->objectName() == QLatin1String("KPageView::Search")) {
            widget->setBackgroundRole(QPalette::Window);
            widget->setPalette(_toolsAreaManager->palette());
            addEventFilter(widget);
        }
    }

    // base class polishing
    ParentStyleClass::polish(widget);
}

//______________________________________________________________
void Style::polish(QPalette &palette)
{
    ParentStyleClass::polish(palette);
    // Breeze NG: the text takes a tinge of the accent: near black (near white on a dark scheme) leaning to the accent's
    // hue, as the slate of Breeze NG's light scheme leans to its blue. A colour scheme carries one text colour, made
    // for its own accent: with another accent (orange) the slate stayed blue. Only text near grey is tinged (a scheme
    // with coloured text keeps it), and not with a grey accent. BREEZE_NG_TINTED_TEXT=0 leaves the text as it is
    // (with the titles in Aurora's gradient the accent is theirs: the rest of the text stays plain, white on a dark scheme)
    // A dark scheme is left as it is, its white text and its dimmed text alike: a tinged dimmed text in the palette came
    // out as near white secondary text in Kirigami (disabledTextColor, placeholders)
    const bool darkScheme = palette.color(QPalette::Active, QPalette::Window).lightnessF() < 0.5;
    if (StyleConfigData::accentTint() && !darkScheme && _helper->accentText(palette) < 2 && qEnvironmentVariable("BREEZE_NG_TINTED_TEXT") != QLatin1String("0")) {
        const QColor accent = palette.color(QPalette::Active, QPalette::Highlight);
        if (accent.hslSaturationF() >= 0.15) {
            const qreal hue = accent.hslHueF();
            for (QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
                for (QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::PlaceholderText}) {
                    const QColor text = palette.color(group, role);
                    if (text.hslSaturationF() > 0.35) {
                        continue;
                    }
                    const qreal lightness = text.lightnessF();
                    // (a dark text a clear tinge, as the slate. The light text of a dark scheme stays white: even a hint
                    // of colour read as tinted text there, the accent is left to the titles' option)
                    if (lightness >= 0.5) {
                        continue;
                    }
                    QColor tinted = QColor::fromHslF(hue, 0.24, lightness);
                    tinted.setAlphaF(text.alphaF());
                    palette.setColor(group, role, tinted);
                }
            }
        }
    }
    // Aurora on a light scheme: the glass takes the colour of what lies behind it (a lilac, a peach), a middle tone on
    // which the scheme's slate text was soft. A deeper ink: the same hue, darker
    if (_helper->isAurora() && !darkScheme) {
        for (QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive}) {
            for (QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) {
                const QColor text = palette.color(group, role);
                if (text.alpha() == 255 && text.lightnessF() > 0.16 && text.lightnessF() < 0.5) {
                    // (for a comparison: the lightness set outright, BREEZE_NG_TEXT_LIGHTNESS=0.17)
                    const QByteArray set = qgetenv("BREEZE_NG_TEXT_LIGHTNESS");
                    const qreal lightness = set.isEmpty() ? text.lightnessF() * 0.62 : qBound(0.0, set.toDouble(), 0.49);
                    palette.setColor(group, role, QColor::fromHslF(qMax<qreal>(0.0, text.hslHueF()), text.hslSaturationF(), lightness));
                }
            }
        }
    }
    if (_helper->isGlass()) {
        // the selection is translucent: selected text keeps the normal text colour
        // (Aurora with the full accent for selections: white on it)
        const bool full = _helper->isAurora() && _helper->auroraFullSelection();
        // (Aurora on a light scheme: the deep accent on the light sheet of a selection, as a switched-on button's label;
        // the plain text there read black on the blue sheet)
        const bool deep = _helper->isAurora() && !full && !_helper->isDark(palette);
        for (QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
            palette.setColor(group, QPalette::HighlightedText,
                             full ? QColor(255, 255, 255) : deep ? _helper->auroraSelectionText(palette) : palette.color(group, QPalette::Text));
        }
    }
}

//______________________________________________________________
void Style::polish(QApplication *application)
{
    // (Breeze NG's Kirigami plugin has no widgets library to ask for the style with: it finds it here, and calls
    // ngPaintSideCard through the meta object)
    application->setProperty("_breeze_ng_style", QVariant::fromValue<QObject *>(this));
    // Breeze NG Aurora: text without sub-pixel smoothing, on the glass of every window (orange and blue rims round the
    // letters over a ground the smoothing cannot see; the Kirigami plugin does the same for Qt Quick, greyText).
    // BREEZE_NG_SUBPIXEL_TEXT=1 leaves it as it was
    if (_helper->isAurora() && !qEnvironmentVariableIsSet("BREEZE_NG_SUBPIXEL_TEXT") && !application->property("_breeze_ng_grey_text").toBool()) {
        application->setProperty("_breeze_ng_grey_text", true);
        auto apply = [] {
            QFont font = QApplication::font();
            if (!(font.styleStrategy() & QFont::NoSubpixelAntialias)) {
                // (setting the application's font drops the fonts of single classes, the menus' and the tool bars' of
                // KDE's Fonts page among them: those that differ are set again after it. Qt has no list of them: these
                // are the classes the platform theme gives a font)
                QList<QPair<const char *, QFont>> own;
                for (const char *name : {"QMenu", "QMenuBar", "QMenuItem", "QMessageBox", "QMessageBoxLabel", "QTipLabel", "QStatusBar", "QTitleBar", "QMdiSubWindowTitleBar",
                                         "QDockWidgetTitle", "QPushButton", "QCheckBox", "QRadioButton", "QToolButton", "QAbstractItemView", "QListView", "QHeaderView", "QListBox",
                                         "QComboMenuItem", "QComboLineEdit", "QSmallFont", "QMiniFont"}) {
                    if (QFont other = QApplication::font(name); other != font) {
                        other.setStyleStrategy(QFont::StyleStrategy(other.styleStrategy() | QFont::NoSubpixelAntialias));
                        own.append({name, other});
                    }
                }
                font.setStyleStrategy(QFont::StyleStrategy(font.styleStrategy() | QFont::NoSubpixelAntialias));
                QApplication::setFont(font);
                for (const auto &[name, other] : std::as_const(own)) {
                    QApplication::setFont(other, name);
                }
            }
        };
        QTimer::singleShot(0, application, apply);
        connect(application, &QGuiApplication::fontChanged, application, apply, Qt::QueuedConnection);
    }
    _toolsAreaManager->registerApplication(application);
    _helper->installEventFilter(application);
}

void Style::unpolish(QApplication *application)
{
    _helper->removeEventFilter(application);
    // (the application keeps a pointer to this style for the Kirigami plugin, see polish: not past this style, which Qt
    // deletes when another is set. The plugin then asked a deleted object for the menus' colour)
    if (application->property("_breeze_ng_style").value<QObject *>() == this) {
        application->setProperty("_breeze_ng_style", QVariant());
    }
}

// Kirigami's theme objects (one attached to every item that asks for colours) take custom colours through their
// properties; set on each, they hold whatever colour set the item uses. The style reaches them by name, without
// linking Qt Quick or Kirigami: it only meets them inside applications that use both.
// whether Breeze NG's Kirigami plugin is in the plugin path: then the themes are born glass, and there is nothing to set
// on them from here
static bool ngKirigamiPluginThere()
{
    static const bool there = qEnvironmentVariable("QT_PLUGIN_PATH").contains(QLatin1String("breeze-ng-kirigami"));
    return there;
}

static void ngGlassQuickWalk(QObject *object, const QColor &ground, const QColor &veil, int depth, bool *changed = nullptr)
{
    if (!object || depth > 64) {
        return;
    }
    // (with the plugin there the walk has nothing to do, and it is not cheap: every object of the view, its class
    // name searched six times and its "children" property looked up by name, thirteen times over while a window
    // opens. Measured 2026-12-04, System Settings: 0.8 s of processor out of 1.5, all of it this walk)
    static const bool debugWalk = qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_QUICK");
    if (depth == 0 && ngKirigamiPluginThere() && !debugWalk) {
        return;
    }
    const QByteArray name = object->metaObject()->className();
    if (name.contains("Popup") || name.contains("Dialog") || name.contains("Drawer") || name.contains("Menu") || name.contains("ToolTip") || name.contains("Overlay")) {
        return; // what floats over the page keeps its solid sheet
    }
    static const bool debugItems = qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_QUICK");
    if (debugItems && object->inherits("QQuickItem") && object->property("width").toReal() > 120 && object->property("height").toReal() > 120) {
        const QVariant colour = object->property("color");
        if (colour.isValid() && colour.value<QColor>().alpha() > 0 && object->property("visible").toBool()) {
            qWarning("breeze-ng quick item: %s %dx%d color %s opacity %.2f parent %s", object->metaObject()->className(), object->property("width").toInt(), object->property("height").toInt(),
                     qPrintable(colour.value<QColor>().name(QColor::HexArgb)), object->property("opacity").toReal(), object->parent() ? object->parent()->metaObject()->className() : "-");
        }
    }
    // (1: lists stand on a veil, 2: on the bare glass, as in a sidebar, which has its card under it. A view may be
    // met before it has its final size and be taken for the other kind: set again when the kind changes)
    const int kind = veil.alpha() > 0 ? 1 : 2;
    const bool pluginThere = ngKirigamiPluginThere();
    // (with Breeze NG's Kirigami plugin in the plugin path the themes are born glass: nothing to do here)
    if (!pluginThere && object->inherits("Kirigami::Platform::PlatformTheme") && object->property("_breeze_ng_glass").toInt() != kind) {
        object->setProperty("_breeze_ng_glass", kind);
        if (changed) {
            *changed = true;
        }
        // the View set is what lists and fields stand on (a veil); every other set is the page itself (the glass)
        const bool view = object->property("colorSet").toInt() == 0;
        object->setProperty("backgroundColor", view ? veil : ground);
        object->setProperty("alternateBackgroundColor", view ? veil : ground);
    }
    const auto children = object->children();
    for (QObject *child : children) {
        ngGlassQuickWalk(child, ground, veil, depth + 1, changed);
    }
    // a Qt Quick item's visual children are not always its QObject children: read its "children" list property. The
    // style does not link Qt Qml: the value is a QQmlListProperty<QQuickItem>, whose first fields (the same since
    // Qt 6.0) are the object, a data pointer, then the append, count and at functions.
    if (object->inherits("QQuickItem")) {
        const QVariant list = object->property("children");
        if (list.isValid() && qstrncmp(list.typeName(), "QQmlListProperty<", 17) == 0) {
            struct ListProperty {
                QObject *object;
                void *data;
                void *append;
                qsizetype (*count)(ListProperty *);
                QObject *(*at)(ListProperty *, qsizetype);
            };
            ListProperty property = *static_cast<const ListProperty *>(list.constData());
            if (property.count && property.at) {
                const qsizetype count = qMin<qsizetype>(property.count(&property), 4096);
                for (qsizetype i = 0; i < count; ++i) {
                    QObject *child = property.at(&property, i);
                    if (child && child->parent() != object) { // (QObject children were walked above)
                        ngGlassQuickWalk(child, ground, veil, depth + 1, changed);
                    }
                }
            }
        }
    }
}

// Breeze NG Aurora, the general rule: inside a glass window nothing fills itself with the solid Base or Window
// colour. Any standard widget that does (a panel, a page, the viewport of a scroll area) stands on the glass
// instead; one that filled itself with the Base colour inside a framed scroll area gets the veil of every other
// surface (drawFramePrimitive). What has to stay solid to be read or to work is left alone: text being edited,
// terminals, web and graphics views, and anything with a style sheet or a brush of its own.
void Style::ngUnfill(QWidget *widget)
{
    if (!widget) {
        return;
    }
    if (_helper->isAurora() && !widget->isWindow() && widget->autoFillBackground() && widget->styleSheet().isEmpty()
        && (widget->backgroundRole() == QPalette::Base || widget->backgroundRole() == QPalette::Window || widget->backgroundRole() == QPalette::AlternateBase)
        && widget->palette().brush(widget->backgroundRole()).style() == Qt::SolidPattern && widget->window()->property("_breeze_ng_glass").toBool()) {
        QWidget *holder = widget->parentWidget();
        const auto scrollArea = qobject_cast<QAbstractScrollArea *>(holder);
        const bool viewport = scrollArea && scrollArea->viewport() == widget;
        const QWidget *subject = viewport ? static_cast<const QWidget *>(holder) : widget;
        const auto textEdit = qobject_cast<const QTextEdit *>(subject);
        // (a text editor of widgets keeps its solid page on a light scheme, white paper; on a dark one it is a field of
        // the glass, as the mockup of 2026-11-24 has it: a solid dark block in the middle of the glass looked like a hole)
        const bool darkScheme = _helper->isDark(QApplication::palette());
        bool keep = (!darkScheme && ((textEdit && !textEdit->isReadOnly()) || subject->inherits("QPlainTextEdit"))) || subject->inherits("QGraphicsView") || subject->inherits("QMdiArea")
            || subject->inherits("QQuickWidget") || subject->inherits("QOpenGLWidget") || subject->inherits("KItemListContainer") || subject->inherits("QLineEdit")
            || subject->inherits("QAbstractSpinBox") || subject->inherits("QComboBox");
        for (const QWidget *up = subject; up && !keep; up = up->parentWidget()) {
            const QByteArray name = up->metaObject()->className();
            keep = name.startsWith("Konsole::") || name.startsWith("KTextEditor::") || name.contains("WebEngine") || name.contains("Terminal") || !up->styleSheet().isEmpty()
                || up->inherits("QComboBoxPrivateContainer") || up->inherits("QMenu");
        }
        // (the role is kept apart: a palette set on the widget itself is a colour of the application's choosing)
        // (a palette set on the widget itself is the application's choice: left alone, unless it only puts one of the
        // scheme's own background colours in another role, as Kontact's summary does with the Base colour)
        const QColor filled = widget->palette().color(widget->backgroundRole());
        const QPalette scheme = QApplication::palette();
        const bool standard = !widget->testAttribute(Qt::WA_SetPalette) || filled == scheme.color(QPalette::Base) || filled == scheme.color(QPalette::Window)
            || filled == scheme.color(QPalette::AlternateBase);
        if (!keep && standard) {
            const bool base = widget->backgroundRole() == QPalette::Base;
            widget->setAutoFillBackground(false);
            widget->setProperty("_breeze_ng_unfilled", true);
            if (viewport && base && scrollArea->frameShape() != QFrame::NoFrame) {
                scrollArea->setProperty("_breeze_ng_veil", true);
            }
        }
    }
}

void Style::ngScheduleGlassQuick(bool opening)
{
    // a view loads its pages a little after it is made: look often at first (so that it is not seen opaque and
    // then turning to glass), then a few more times; not again while a round is already on its way
    static QElapsedTimer last;
    if (last.isValid() && last.elapsed() < (opening ? 400 : 150)) {
        return;
    }
    last.start();
    if (opening) {
        for (int delay : {0, 30, 60, 100, 150, 200, 300, 400, 600, 800, 1000, 1500, 2500}) {
            QTimer::singleShot(delay, this, &Style::ngGlassQuick);
        }
    } else {
        for (int delay : {120, 500, 1500}) {
            QTimer::singleShot(delay, this, &Style::ngGlassQuick);
        }
    }
}

void Style::ngGlassQuick()
{
    if (!_helper->isAurora()) {
        return;
    }
    const QPalette palette = QApplication::palette();
    QColor ground = palette.color(QPalette::Window); // nothing, in the window's own colour (see the Kirigami plugin)
    ground.setAlpha(0);
    const QColor veil = _helper->auroraVeilColor(palette, false);
    const auto windows = QGuiApplication::allWindows();
    static const bool debug = qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_QUICK");
    for (QWindow *window : windows) {
        if (debug) {
            int themes = 0, objects = 0;
            std::function<void(QObject *, int)> count = [&](QObject *o, int d) {
                ++objects;
                if (o->inherits("Kirigami::Platform::PlatformTheme")) {
                    ++themes;
                    if (themes <= 3) {
                        qWarning("breeze-ng quick:   theme %s set %d background %s", o->metaObject()->className(), o->property("colorSet").toInt(), qPrintable(o->property("backgroundColor").value<QColor>().name(QColor::HexArgb)));
                    }
                }
                if (d < 64) {
                    for (QObject *c : o->children()) {
                        count(c, d + 1);
                    }
                }
            };
            count(window, 0);
            qWarning("breeze-ng quick: window %s visible %d objects %d themes %d color %s", window->metaObject()->className(), window->isVisible(), objects, themes, qPrintable(window->property("color").value<QColor>().name(QColor::HexArgb)));
        }
        if (!window->inherits("QQuickWindow") || window->isVisible()) {
            continue; // (a Qt Quick window of its own is not handled here: only the views inside glass windows)
        }
        // which view is it? (the style does not link Qt Quick Widgets: the view whose size is the window's)
        QWidget *view = nullptr;
        const auto widgets = QApplication::allWidgets();
        for (QWidget *widget : widgets) {
            if (widget->inherits("QQuickWidget") && widget->isVisible() && widget->size() == window->size()) {
                view = widget;
                break;
            }
        }
        // a narrow view at the side of its window is a sidebar: a card on the glass, as the sidebar of Dolphin NG (the
        // card is painted under the view, see eventFilter; its list stands on it without a veil of its own)
        const bool side = view && view->window() != view && view->width() * 5 <= view->window()->width() * 2 && view->height() * 2 > view->window()->height();
        if (side) {
            window->setProperty("_breeze_ng_side", true); // (Breeze NG's Kirigami plugin reads it: no veil on the card)
        }
        if (view && side && !view->property("_breeze_ng_side_card").toBool() && view->parentWidget()) {
            view->setProperty("_breeze_ng_side_card", true);
            view->parentWidget()->setProperty("_breeze_ng_side_card_host", true);
            addEventFilter(view->parentWidget());
            view->parentWidget()->update();
            _ownGlass->changed(view);
        }
        if (debug && view) {
            for (const QWidget *w = view; w; w = w->parentWidget()) {
                qWarning("breeze-ng quick chain: %s name=%s fill=%d role=%d geo=%d,%d %dx%d sheet=%d side=%d veil=%d card=%d", w->metaObject()->className(), qPrintable(w->objectName()), w->autoFillBackground(), int(w->backgroundRole()),
                         w->x(), w->y(), w->width(), w->height(), !w->styleSheet().isEmpty(), w->property(PropertyNames::sidePanelView).toBool(), w->property("_breeze_ng_veil").toBool(), w->property("_breeze_ng_side_card_host").toBool());
            }
        }
        const QColor viewVeil = side ? ground : veil;
        bool changed = window->property("color").value<QColor>().alpha() != 0;
        window->setProperty("color", QColor(Qt::transparent));
        ngGlassQuickWalk(window, ground, viewVeil, 0, &changed);
        // the root item of the view is not a QObject child of the window: ask the content item for what lies at its
        // corner (QQuickItem::childAt, by name)
        if (QObject *content = window->property("contentItem").value<QObject *>()) {
            void *root = nullptr;
            root = content;
            if (root) {
                QObject *rootObject = static_cast<QObject *>(root);
                if (debug) {
                    qWarning("breeze-ng quick:   root %s children %d", rootObject->metaObject()->className(), int(rootObject->children().size()));
                }
                ngGlassQuickWalk(rootObject, ground, viewVeil, 0, &changed);
            } else if (debug) {
                qWarning("breeze-ng quick:   no root item (content %s)", content->metaObject()->className());
            }
        }
        if (changed) {
            // show it now (the view painted itself opaque before this, and stayed so until something else made it
            // paint again: a window that turned to glass only when moved)
            QMetaObject::invokeMethod(window, "update", Qt::QueuedConnection);
            if (view) {
                view->update();
                view->window()->update();
            }
        }
    }
}

namespace
{
// Breeze NG: in a list with one selection, the selection slides from the old entry to the new one. One of these
// lives in each such view (made at its first selected entry), holds where the selection is going and animates it.
class NgSelectionSlide : public QObject
{
public:
    explicit NgSelectionSlide(QAbstractItemView *view)
        : QObject(view)
        , m_view(view)
    {
        m_animation.setEasingCurve(QEasingCurve::OutCubic);
        QObject::connect(&m_animation, &QVariantAnimation::valueChanged, this, [this] {
            if (m_view->viewport()) {
                m_view->viewport()->update();
            }
        });
    }
    void moveTo(const QModelIndex &index, const QRect &rect, int scroll, int duration)
    {
        if (index == m_index) {
            if (rect != m_rect || scroll != m_scroll) {
                m_animation.stop(); // scrolled or resized: the selection stays on its entry
            }
            m_rect = rect;
            m_scroll = scroll;
            return;
        }
        const bool slide = m_index.isValid() && scroll == m_scroll && duration > 0 && m_view->isVisible() && !m_rect.isEmpty();
        const QRectF from = current();
        m_index = index;
        m_rect = rect;
        m_scroll = scroll;
        m_animation.stop();
        if (slide) {
            m_animation.setStartValue(from);
            m_animation.setEndValue(QRectF(rect));
            m_animation.setDuration(duration);
            m_animation.start();
        }
    }
    bool running() const
    {
        return m_animation.state() == QAbstractAnimation::Running;
    }
    QRectF current() const
    {
        return running() ? m_animation.currentValue().toRectF() : QRectF(m_rect);
    }

private:
    QAbstractItemView *m_view;
    QPersistentModelIndex m_index;
    QRect m_rect;
    int m_scroll = 0;
    QVariantAnimation m_animation;
};
}

// Breeze NG Aurora: the raised segment of a segmented tab bar glides from the old current tab to the new one
class NgSegmentSlide : public QObject
{
public:
    explicit NgSegmentSlide(QTabBar *bar)
        : QObject(bar)
        , m_bar(bar)
    {
        m_animation.setDuration(220);
        m_animation.setEasingCurve(QEasingCurve::OutCubic);
        QObject::connect(&m_animation, &QVariantAnimation::valueChanged, bar, [bar] {
            bar->update();
        });
        m_last = bar->currentIndex() >= 0 ? QRectF(bar->tabRect(bar->currentIndex())) : QRectF();
        QObject::connect(bar, &QTabBar::currentChanged, this, [this](int index) {
            const QRectF to = index >= 0 ? QRectF(m_bar->tabRect(index)) : QRectF();
            const QRectF from = running() ? m_animation.currentValue().toRectF() : m_last;
            m_last = to;
            if (from.isValid() && to.isValid() && StyleConfigData::animationsEnabled()) {
                m_animation.stop();
                m_animation.setStartValue(from);
                m_animation.setEndValue(to);
                m_animation.start();
            }
        });
    }
    bool running() const
    {
        return m_animation.state() == QAbstractAnimation::Running;
    }
    QRectF current() const
    {
        return running() ? m_animation.currentValue().toRectF() : QRectF();
    }

private:
    QTabBar *m_bar;
    QRectF m_last;
    QVariantAnimation m_animation;
};

// Breeze NG: the rows of a compact sidebar stand 12 px in from the list's sides, as those of Dolphin NG's sidebar from
// its card (the style draws their selection as a pill, see drawPanelItemViewItemPrimitive)
class NgSideRowDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QStyleOptionViewItem inset(option);
        inset.rect.adjust(12, 0, -12, 0);
        QStyledItemDelegate::paint(painter, inset, index);
    }
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        return QStyledItemDelegate::sizeHint(option, index) + QSize(24, 0);
    }
};

//______________________________________________________________
void Style::polishScrollArea(QAbstractScrollArea *scrollArea)
{
    // check argument
    if (!scrollArea) {
        return;
    }

    // enable mouse over effect in sunken scrollareas that support focus
    if (scrollArea->frameShadow() == QFrame::Sunken && scrollArea->focusPolicy() & Qt::StrongFocus) {
        scrollArea->setAttribute(Qt::WA_Hover);
    }

    if (scrollArea->viewport() && scrollArea->inherits("KItemListContainer") && scrollArea->frameShape() == QFrame::NoFrame) {
        scrollArea->viewport()->setBackgroundRole(QPalette::Window);
        scrollArea->viewport()->setForegroundRole(QPalette::WindowText);
    }

    // Breeze NG Aurora: a list is not a solid box of the Base colour but a veil on the window's glass, with the
    // intensity of every other panel (drawFramePrimitive lays it; a list without a frame stands on the glass itself)
    if (_helper->isAurora() && (qobject_cast<QAbstractItemView *>(scrollArea) || qobject_cast<QTextBrowser *>(scrollArea)) && scrollArea->viewport()
        && scrollArea->viewport()->autoFillBackground()
        && (scrollArea->viewport()->backgroundRole() == QPalette::Base || scrollArea->inherits("QHeaderView")) && scrollArea->styleSheet().isEmpty()
        && !(scrollArea->window()->windowFlags() & Qt::Popup & ~Qt::Window)) {
        scrollArea->viewport()->setAutoFillBackground(false);
        scrollArea->setProperty("_breeze_ng_veil", true);
    }

    // add event filter, to make sure proper background is rendered behind scrollbars
    addEventFilter(scrollArea);

    // force side panels as flat, on option
    if (scrollArea->inherits("KDEPrivate::KPageListView") || scrollArea->inherits("KDEPrivate::KPageTreeView")) {
        scrollArea->setProperty(PropertyNames::sidePanelView, true);
    }
    // Breeze NG: the Places view and any view living in a dock widget are side panels too
    if (!scrollArea->property(PropertyNames::sidePanelView).toBool()) {
        bool inDock = scrollArea->inherits("KFilePlacesView");
        for (const QWidget *parent = scrollArea->parentWidget(); parent && !inDock; parent = parent->parentWidget()) {
            inDock = qobject_cast<const QDockWidget *>(parent) != nullptr;
        }
        if (inDock) {
            scrollArea->setProperty(PropertyNames::sidePanelView, true);
        }
    }

    // Breeze NG Aurora: a side panel (the list of pages of a settings dialog, a sidebar) stands on the window's glass
    if (_helper->isAurora() && scrollArea->property(PropertyNames::sidePanelView).toBool() && scrollArea->viewport() && scrollArea->styleSheet().isEmpty()
        && !scrollArea->inherits("KFilePlacesView")) {
        if (scrollArea->viewport()->autoFillBackground()) {
            scrollArea->viewport()->setAutoFillBackground(false);
            scrollArea->setProperty("_breeze_ng_veil", true); // (put back in unpolish; with the side panel's frame there is no veil, only glass)
        }
        if (scrollArea->autoFillBackground()) {
            scrollArea->setAutoFillBackground(false); // (the list of pages of a settings dialog fills itself, not its viewport)
            scrollArea->setProperty("_breeze_ng_unfilled", true);
        }
        // a list in a docked panel (Places): its rows stand in from the sides, inside the card the dock lays under it
        // (eventFilterDockWidget), as Dolphin NG's sidebar. Only the view's own default delegate
        if (auto *list = qobject_cast<QListView *>(scrollArea); list && !list->property("_breeze_ng_rows").toBool() && list->itemDelegate()
            && list->itemDelegate()->parent() == list && QByteArray(list->itemDelegate()->metaObject()->className()) == "QStyledItemDelegate"
            && !scrollArea->inherits("KDEPrivate::KPageListView")) {
            bool inDock = false;
            for (const QWidget *up = scrollArea->parentWidget(); up && !inDock; up = up->parentWidget()) {
                inDock = qobject_cast<const QDockWidget *>(up) != nullptr;
            }
            if (inDock) {
                list->setProperty("_breeze_ng_rows", true);
                list->setProperty("_breeze_ng_rows_delegate", QVariant::fromValue(QPointer<QObject>(list->itemDelegate())));
                list->setProperty("_breeze_ng_rows_mode", int(list->viewMode()));
                list->setProperty("_breeze_ng_rows_wrap", list->wordWrap());
                list->setProperty("_breeze_ng_rows_frame", int(list->frameShape()));
                list->setProperty("_breeze_ng_rows_icon", list->iconSize());
                list->setProperty("_breeze_ng_rows_palette", QVariant::fromValue(list->palette()));
                list->setItemDelegate(new NgSideRowDelegate(list));
            }
        }
    }

    // Breeze NG: a sidebar with compact rows takes small icons (the lists of pages of settings dialogs had 32 px ones)
    if (ngCompactSide(scrollArea)) {
        if (auto *view = qobject_cast<QAbstractItemView *>(scrollArea); view && view->iconSize().height() > 16) {
            view->setProperty("_breeze_ng_icon_size", view->iconSize());
            view->setIconSize(QSize(16, 16));
        }
        // the list of pages of a settings window (KPageDialog, as Konsole's and Kate's) paints its rows itself, a large
        // icon over the name: the ordinary delegate instead, a small icon beside the name, painted by the style as
        // every other row
        if (auto *list = qobject_cast<QListView *>(scrollArea); list && scrollArea->inherits("KDEPrivate::KPageListView")
            && !list->property("_breeze_ng_rows").toBool()) {
            list->setProperty("_breeze_ng_rows", true);
            // (what it had, put back in unpolish: another style, or the option turned off, finds the list as it was)
            list->setProperty("_breeze_ng_rows_delegate", QVariant::fromValue(QPointer<QObject>(list->itemDelegate())));
            list->setProperty("_breeze_ng_rows_mode", int(list->viewMode()));
            list->setProperty("_breeze_ng_rows_wrap", list->wordWrap());
            list->setProperty("_breeze_ng_rows_frame", int(list->frameShape()));
            list->setProperty("_breeze_ng_rows_icon", list->iconSize());
            list->setProperty("_breeze_ng_rows_palette", QVariant::fromValue(list->palette()));
            list->setProperty("_breeze_ng_rows_margins", QVariant::fromValue(ngViewportMargins(list)));
            list->setItemDelegate(new NgSideRowDelegate(list));
            // the rows start a little under the card's top (the card is 5 px in from the list's top: the first row's
            // selection stood out above it, his screenshot of Konsole's settings, 2026-12-18). The viewport's margins
            // place the rows (the widget's own contents margins did not move them)
            {
                const QMargins margins = ngViewportMargins(list);
                ngSetViewportMargins(list, QMargins(margins.left(), margins.top() + 8, margins.right(), margins.bottom()));
            }
            // a card on the glass under it, as the other side panels (see drawFramePrimitive)
            list->setFrameShape(QFrame::StyledPanel);
            list->viewport()->setAutoFillBackground(false);
            list->setProperty("_breeze_ng_veil", true);
            // the name of the selected row in the deep accent on its light sheet, as in Dolphin NG's sidebar
            if (_helper->isAurora()) {
                QPalette palette = list->palette();
                for (QPalette::ColorGroup group : {QPalette::Active, QPalette::Inactive}) {
                    palette.setColor(group, QPalette::HighlightedText, _helper->auroraSelectionText(palette));
                }
                list->setPalette(palette);
            }
            list->setViewMode(QListView::ListMode);
            list->setWordWrap(false);
            list->setIconSize(QSize(16, 16));
        }
    }

    // for all side view panels, unbold font (design choice)
    if (scrollArea->property(PropertyNames::sidePanelView).toBool()) {
        // upbold list font
        auto font(scrollArea->font());
        font.setBold(false);
        scrollArea->setFont(font);
    }

    // disable autofill background for flat (== NoFrame) scrollareas, with QPalette::Window as a background
    // this fixes flat scrollareas placed in a tinted widget, such as groupboxes, tabwidgets or framed dock-widgets
    if (!(scrollArea->frameShape() == QFrame::NoFrame || scrollArea->backgroundRole() == QPalette::Window)) {
        return;
    }

    // get viewport and check background role
    auto viewport(scrollArea->viewport());
    if (!(viewport && viewport->backgroundRole() == QPalette::Window)) {
        return;
    }

    // change viewport autoFill background.
    // do the same for all children if the background role is QPalette::Window
    viewport->setAutoFillBackground(false);
    const QList<QWidget *> children(viewport->findChildren<QWidget *>());
    for (QWidget *child : children) {
        if (child->parent() == viewport && child->backgroundRole() == QPalette::Window) {
            child->setAutoFillBackground(false);
        }
    }

    /*
    QTreeView animates expanding/collapsing branches. It paints them into a
    temp pixmap whose background is unconditionally filled with the palette's
    *base* color which is usually different from the window's color
    cf. QTreeViewPrivate::renderTreeToPixmapForAnimation()
    */
    if (auto treeView = qobject_cast<QTreeView *>(scrollArea)) {
        if (treeView->isAnimated()) {
            QPalette pal(treeView->palette());
            pal.setColor(QPalette::Active, QPalette::Base, treeView->palette().color(treeView->backgroundRole()));
            treeView->setPalette(pal);
        }
    }
}

//_______________________________________________________________
void Style::unpolish(QWidget *widget)
{
    if (widget && widget->property("_breeze_ng_page_inset").toBool()) {
        // a settings or properties dialog: its margins and its buttons' as the program set them (see ngInsetPageDialog)
        if (const QVariant saved = widget->property("_breeze_ng_saved_margins"); saved.isValid() && widget->layout()) {
            widget->layout()->setContentsMargins(saved.value<QMargins>());
        }
        if (QWidget *buttons = widget->property("_breeze_ng_page_buttons").value<QPointer<QWidget>>()) {
            if (const QVariant saved = buttons->property("_breeze_ng_saved_margins"); saved.isValid()) {
                buttons->setContentsMargins(saved.value<QMargins>());
            }
            buttons->setProperty("_breeze_ng_saved_margins", QVariant());
        }
        for (const char *name : {"_breeze_ng_page_inset", "_breeze_ng_saved_margins", "_breeze_ng_page_buttons"}) {
            widget->setProperty(name, QVariant());
        }
        widget->removeEventFilter(this);
    }
    if (widget && widget->property("_breeze_ng_title").toBool()) {
        widget->setPalette(QPalette());
        widget->setProperty("_breeze_ng_title", QVariant());
    }
    if (auto label = qobject_cast<QLabel *>(widget)) {
        label->setProperty("_breeze_ng_title_seq", label->property("_breeze_ng_title_seq").toInt() + 1); // (a queued sheet is dropped)
    }
    if (auto label = qobject_cast<QLabel *>(widget); label && label->property("_breeze_ng_title_sheet").isValid()) {
        // (KTitleWidget's own sheet, as it was before the accent)
        label->setStyleSheet(label->property("_breeze_ng_title_sheet").toString());
        label->setProperty("_breeze_ng_title_sheet", QVariant());
    }
    // (Not while its menu is open. A widget is unpolished also when its own style sheet is set again, which Dolphin
    // NG does to its bar buttons when their opening animation ends: the button forgot the menu's sheet a moment
    // after the menu had opened, and showed a colour of its own under an open menu from then on. Found on
    // 2026-12-03 with a log of what the button was given; it was the cause of every "the button and its menu are
    // two colours again" before it.)
    auto menuOpenOn = [](const QWidget *button) {
        const auto windows = QApplication::topLevelWidgets();
        for (const QWidget *popup : windows) {
            if (popup->isVisible() && popup->property("_breeze_ng_joins").value<QPointer<QWidget>>() == button) {
                return true;
            }
        }
        return false;
    };
    if (widget && widget->property("_breeze_ng_joined").isValid() && !menuOpenOn(widget)) {
        // a button still joined to its menu (or fading out of it): let go now, and the next round makes a pending
        // fade's end do nothing
        widget->setProperty("_breeze_ng_join_round", widget->property("_breeze_ng_join_round").toInt() + 1);
        for (const char *name : {"_breeze_ng_joined", "_breeze_ng_joined_fade", "_breeze_ng_join_corner", "_breeze_ng_joined_bg", "_breeze_ng_joined_edge", "_breeze_ng_joined_item"}) {
            widget->setProperty(name, QVariant());
        }
    }

    // register widget to animations
    _animations->unregisterWidget(widget);
    _frameShadowFactory->unregisterWidget(widget);
    _mdiWindowShadowFactory->unregisterWidget(widget);
    _shadowHelper->unregisterWidget(widget);
    _windowManager->unregisterWidget(widget);
    _splitterFactory->unregisterWidget(widget);
    _blurHelper->unregisterWidget(widget);
    _ownGlass->unpolish(widget);
    _toolsAreaManager->unregisterWidget(widget);

    if (widget->property("_breeze_ng_calendar_palette").isValid()) {
        // the calendar's palette as it was before the chosen day became a disc (see polish)
        if (widget->property("_breeze_ng_calendar_own").toBool()) {
            widget->setPalette(widget->property("_breeze_ng_calendar_palette").value<QPalette>());
        } else {
            widget->setPalette(QPalette());
            widget->setAttribute(Qt::WA_SetPalette, false);
        }
        widget->setProperty("_breeze_ng_calendar_palette", QVariant());
        widget->setProperty("_breeze_ng_calendar_own", QVariant());
    }
    if (auto *list = qobject_cast<QListView *>(widget); list && list->property("_breeze_ng_rows").toBool()) {
        // the list of pages of a settings window as it was before the compact rows (see polishScrollArea)
        QAbstractItemDelegate *ours = list->itemDelegate();
        if (auto *before = qobject_cast<QAbstractItemDelegate *>(list->property("_breeze_ng_rows_delegate").value<QPointer<QObject>>().data())) {
            list->setItemDelegate(before);
        }
        if (ours && ours != list->itemDelegate()) {
            ours->deleteLater();
        }
        list->setViewMode(QListView::ViewMode(list->property("_breeze_ng_rows_mode").toInt()));
        list->setWordWrap(list->property("_breeze_ng_rows_wrap").toBool());
        list->setFrameShape(QFrame::Shape(list->property("_breeze_ng_rows_frame").toInt()));
        list->setIconSize(list->property("_breeze_ng_rows_icon").toSize());
        if (const QVariant margins = list->property("_breeze_ng_rows_margins"); margins.isValid()) {
            ngSetViewportMargins(list, margins.value<QMargins>());
        }
        list->setPalette(list->property("_breeze_ng_rows_palette").value<QPalette>());
        for (const char *name : {"_breeze_ng_rows", "_breeze_ng_rows_delegate", "_breeze_ng_rows_mode", "_breeze_ng_rows_wrap", "_breeze_ng_rows_frame",
                                 "_breeze_ng_rows_icon", "_breeze_ng_rows_palette", "_breeze_ng_rows_margins"}) {
            list->setProperty(name, QVariant());
        }
    }
    if (auto *view = qobject_cast<QAbstractItemView *>(widget); view && view->property("_breeze_ng_icon_size").isValid()) {
        view->setIconSize(view->property("_breeze_ng_icon_size").toSize());
        view->setProperty("_breeze_ng_icon_size", QVariant());
    }
    if (widget->property("_breeze_ng_unfilled").toBool()) {
        widget->setAutoFillBackground(true);
        widget->setProperty("_breeze_ng_unfilled", QVariant());
    }
    if (widget->property("_breeze_ng_page_filled").toBool()) {
        if (widget->parentWidget()) {
            widget->parentWidget()->setAutoFillBackground(false);
        }
        widget->setProperty("_breeze_ng_page_filled", QVariant());
    }
    if (widget->property("_breeze_ng_veil").toBool()) {
        if (auto scrollArea = qobject_cast<QAbstractScrollArea *>(widget); scrollArea && scrollArea->viewport() && !scrollArea->viewport()->property("_breeze_ng_unfilled").isValid()) {
            scrollArea->viewport()->setAutoFillBackground(true);
        }
        widget->setProperty("_breeze_ng_veil", QVariant());
    }

    // remove event filter
    if (qobject_cast<QAbstractScrollArea *>(widget) || qobject_cast<QDockWidget *>(widget) || qobject_cast<QMdiSubWindow *>(widget)
        || widget->inherits("QComboBoxPrivateContainer")) {
        widget->removeEventFilter(this);
    }

    ParentStyleClass::unpolish(widget);
}

/// Find direct parent layout as the parentWidget()->layout() might not be
/// the direct parent layout but just a parent layout.
QLayout *findParentLayout(const QWidget *widget)
{
    if (!widget->parentWidget()) {
        return nullptr;
    }

    auto layout = widget->parentWidget()->layout();
    if (!layout) {
        return nullptr;
    }

    if (layout->indexOf(const_cast<QWidget *>(widget)) > -1) {
        return layout;
    }

    QList<QObject *> children = layout->children();

    while (!children.isEmpty()) {
        layout = qobject_cast<QLayout *>(children.takeFirst());
        if (!layout) {
            continue;
        }

        if (layout->indexOf(const_cast<QWidget *>(widget)) > -1) {
            return layout;
        }
        children += layout->children();
    }

    return nullptr;
}

//______________________________________________________________
int Style::pixelMetric(PixelMetric metric, const QStyleOption *option, const QWidget *widget) const
{
    // handle special cases
    switch (metric) {
    case PM_MenuHMargin:
    case PM_MenuVMargin:
        return Metrics::MenuItem_HighlightGap;

    // small icon size
    case PM_SmallIconSize: {
        return ParentStyleClass::pixelMetric(metric, option, widget);
    }

    // frame width
    case PM_DefaultFrameWidth: {
        const auto isControl = isQtQuickControl(option, widget);
        if (!widget && !isControl) {
            return 0;
        }
        if (qobject_cast<const QMenu *>(widget) || (widget && widget->inherits("QComboBoxPrivateContainer"))) {
            return Metrics::Menu_FrameWidth; // Breeze NG: the list of a combo box is padded like a menu
        }
        if (qobject_cast<const QLineEdit *>(widget)) {
            return Metrics::LineEdit_FrameWidth;
        } else if (isControl) {
            const QString &elementType = option->styleObject->property("elementType").toString();
            if (elementType == QLatin1String("edit") || elementType == QLatin1String("spinbox")) {
                return Metrics::LineEdit_FrameWidth;

            } else if (elementType == QLatin1String("combobox")) {
                return Metrics::ComboBox_FrameWidth;
            }

            return Metrics::Frame_FrameWidth;
        }

        const auto forceFrame = widget->property(PropertyNames::forceFrame);
        if (forceFrame.isValid() && !forceFrame.toBool()) {
            return 0;
        }
        if ((forceFrame.isValid() && forceFrame.toBool()) || widget->property(PropertyNames::bordersSides).isValid()) {
            return Metrics::Frame_FrameWidth;
        }

        if (qobject_cast<const QAbstractScrollArea *>(widget)) {
            auto layout = findParentLayout(widget);

            if (!layout) {
                if (widget->parentWidget() && widget->parentWidget()->layout()) {
                    layout = widget->parentWidget()->layout();
                }
            }

            if (layout) {
                if (layout->inherits("QDockWidgetLayout") || layout->inherits("QMainWindowLayout") || qobject_cast<const QStackedLayout *>(layout)) {
                    return 0;
                }

                if (auto grid = qobject_cast<const QGridLayout *>(layout)) {
                    if (grid->horizontalSpacing() > 0 || grid->verticalSpacing() > 0) {
                        return Metrics::Frame_FrameWidth;
                    }
                }

                // Add frame when scroll area is in a layout with more than an item and the
                // layout has some spacing.
                if (layout->spacing() > 0 && layout->count() > 1) {
                    return Metrics::Frame_FrameWidth;
                }
            }
        }

        if (qobject_cast<const QTabWidget *>(widget) || qobject_cast<const QTextBrowser *>(widget)) {
            return Metrics::Frame_FrameWidth;
        }

        // fallback
        return 0;
    }

    case PM_ComboBoxFrameWidth: {
        const auto comboBoxOption(qstyleoption_cast<const QStyleOptionComboBox *>(option));
        return comboBoxOption && comboBoxOption->editable ? Metrics::LineEdit_FrameWidth : Metrics::ComboBox_FrameWidth;
    }

    case PM_SpinBoxFrameWidth:
        return Metrics::SpinBox_FrameWidth;
    case PM_ToolBarFrameWidth:
        return Metrics::ToolBar_FrameWidth;
    case PM_ToolTipLabelFrameWidth:
        return Metrics::ToolTip_FrameWidth;

    case PM_FocusFrameVMargin:
    case PM_FocusFrameHMargin:
        return 2;

    // layout
    case PM_LayoutLeftMargin:
    case PM_LayoutTopMargin:
    case PM_LayoutRightMargin:
    case PM_LayoutBottomMargin: {
        /*
         * use either Child margin or TopLevel margin,
         * depending on  widget type
         */
        if ((option && (option->state & QStyle::State_Window)) || (widget && widget->isWindow())) {
            return Metrics::Layout_TopLevelMarginWidth;

        } else if (widget && widget->inherits("KPageView")) {
            return 0;

        } else {
            return Metrics::Layout_ChildMarginWidth;
        }
    }

    case PM_LayoutHorizontalSpacing:
        return Metrics::Layout_DefaultSpacing;
    case PM_LayoutVerticalSpacing:
        return Metrics::Layout_DefaultSpacing;

    // buttons
    case PM_ButtonMargin: {
        // needs special case for kcalc buttons, to prevent the application to set too small margins
        if (widget && widget->inherits("KCalcButton")) {
            return Metrics::Button_MarginWidth + 4;
        } else {
            return Metrics::Button_MarginWidth;
        }
    }

    case PM_ButtonDefaultIndicator:
        return 0;
    case PM_ButtonShiftHorizontal:
        return 0;
    case PM_ButtonShiftVertical:
        return 0;

    // menubars
    case PM_MenuBarPanelWidth:
        return 0;
    case PM_MenuBarHMargin:
        return 0;
    case PM_MenuBarVMargin:
        return 0;
    case PM_MenuBarItemSpacing:
        return 0;
    case PM_MenuDesktopFrameWidth:
        return 0;

    // menu buttons
    case PM_MenuButtonIndicator:
        return Metrics::MenuButton_IndicatorWidth;

    // toolbars
    case PM_ToolBarHandleExtent:
        return Metrics::ToolBar_HandleExtent;
    case PM_ToolBarSeparatorExtent:
        return Metrics::ToolBar_SeparatorWidth;
    case PM_ToolBarExtensionExtent:
        return pixelMetric(PM_SmallIconSize, option, widget) + 2 * Metrics::ToolButton_MarginWidth;

    case PM_ToolBarItemMargin:
        return Metrics::ToolBar_ItemMargin;
    case PM_ToolBarItemSpacing:
        return Metrics::ToolBar_ItemSpacing;

    // tabbars
    case PM_TabBarTabShiftVertical:
        return 0;
    case PM_TabBarTabShiftHorizontal:
        return 0;
    case PM_TabBarTabOverlap:
        return Metrics::TabBar_TabOverlap;
    case PM_TabBarBaseOverlap:
        return Metrics::TabBar_BaseOverlap;
    case PM_TabBarTabHSpace:
        return 2 * Metrics::TabBar_TabMarginWidth;
    case PM_TabBarTabVSpace:
        return 2 * Metrics::TabBar_TabMarginHeight;
    case PM_TabCloseIndicatorWidth:
    case PM_TabCloseIndicatorHeight:
        return pixelMetric(PM_SmallIconSize, option, widget);

    // scrollbars
    case PM_ScrollBarExtent:
        return Metrics::ScrollBar_Extend;
    case PM_ScrollBarSliderMin:
        return Metrics::ScrollBar_MinSliderHeight;

    // title bar
    case PM_TitleBarHeight:
        return 2 * Metrics::TitleBar_MarginWidth + pixelMetric(PM_SmallIconSize, option, widget);

    // sliders
    case PM_SliderThickness:
        // (a small slider keeps the room of a full one across: lower than a line of text, the forms of Kirigami could
        // not centre the label beside it, which stood 2 px under it)
        return _helper->isAurora() ? Metrics::Slider_AuroraThickness : Metrics::Slider_ControlThickness;
    case PM_SliderControlThickness:
    case PM_SliderLength:
        return sliderThickness();

    // checkboxes and radio buttons
    case PM_IndicatorWidth:
    case PM_IndicatorHeight:
    case PM_ExclusiveIndicatorWidth:
    case PM_ExclusiveIndicatorHeight:
        return checkBoxSize();

    case PM_CheckBoxLabelSpacing:
    case PM_RadioButtonLabelSpacing:
        return Metrics::CheckBox_ItemSpacing;

    // list headers
    case PM_HeaderMarkSize:
        return Metrics::Header_ArrowSize;
    case PM_HeaderMargin:
        return Metrics::Header_MarginWidth;

    // dock widget
    // return 0 here, since frame is handled directly in polish
    case PM_DockWidgetFrameWidth:
        return 0;
    case PM_DockWidgetTitleMargin:
        // (Aurora: the title stands inside the panel's card, with room around it as a group's title has)
        return Metrics::Frame_FrameWidth + (_helper->isAurora() ? 8 : 0);
    case PM_DockWidgetTitleBarButtonMargin:
        return Metrics::ToolButton_MarginWidth;

    case PM_SplitterWidth:
        return Metrics::Splitter_SplitterWidth;
    case PM_DockWidgetSeparatorExtent:
        return Metrics::Splitter_SplitterWidth;

    // fallback
    default:
        return ParentStyleClass::pixelMetric(metric, option, widget);
    }
}

//______________________________________________________________
int Style::styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget, QStyleHintReturn *returnData) const
{
    switch (hint) {
    case SH_RubberBand_Mask: {
        if (auto mask = qstyleoption_cast<QStyleHintReturnMask *>(returnData)) {
            mask->region = option->rect;

            /*
             * need to check on widget before removing inner region
             * in order to still preserve rubberband in MainWindow and QGraphicsView
             * in QMainWindow because it looks better
             * in QGraphicsView because the painting fails completely otherwise
             */
            if (widget
                && (qobject_cast<const QAbstractItemView *>(widget->parent()) || qobject_cast<const QGraphicsView *>(widget->parent())
                    || qobject_cast<const QMainWindow *>(widget->parent()))) {
                return true;
            }

            // also check if widget's parent is some itemView viewport
            if (widget && widget->parent() && qobject_cast<const QAbstractItemView *>(widget->parent()->parent())
                && static_cast<const QAbstractItemView *>(widget->parent()->parent())->viewport() == widget->parent()) {
                return true;
            }

            // mask out center
            mask->region -= insideMargin(option->rect, 1);

            return true;
        }
        return false;
    }

    case SH_ComboBox_ListMouseTracking:
        return true;
    case SH_MenuBar_MouseTracking:
        return true;
    case SH_Menu_Scrollable:
        return true;
    case SH_Menu_MouseTracking:
        return true;
    case SH_Menu_SubMenuPopupDelay:
        return 150;
    case SH_Menu_SloppySubMenus:
        return true;

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    case SH_Widget_Animate:
        return StyleConfigData::animationsEnabled();
#endif
    case SH_Menu_SupportsSections:
        return true;
    case SH_Widget_Animation_Duration:
        return StyleConfigData::animationsEnabled() ? StyleConfigData::animationsDuration() : 0;

    case SH_DialogButtonBox_ButtonsHaveIcons:
        return true;

    case SH_GroupBox_TextLabelVerticalAlignment:
        return Qt::AlignVCenter;
    case SH_TabBar_Alignment:
        // Breeze NG Aurora: the tabs of a tab widget are a segmented control, as wide as their labels and in the
        // middle (stretched over the width, two tabs were two half-window pills, the current one a long white bar)
        if (_helper->isAurora() && qobject_cast<const QTabWidget *>(widget)) {
            return Qt::AlignCenter;
        }
        return StyleConfigData::tabBarDrawCenteredTabs() ? Qt::AlignCenter : Qt::AlignLeft;
    case SH_ToolBox_SelectedPageTitleBold:
        return false;
    case SH_ScrollBar_MiddleClickAbsolutePosition:
        return true;
    case SH_ScrollView_FrameOnlyAroundContents:
        return false;
    case SH_FormLayoutFormAlignment:
        return Qt::AlignLeft | Qt::AlignTop;
    case SH_FormLayoutLabelAlignment:
        return Qt::AlignRight;
    case SH_FormLayoutFieldGrowthPolicy:
        return QFormLayout::ExpandingFieldsGrow;
    case SH_FormLayoutWrapPolicy:
        return QFormLayout::DontWrapRows;
    case SH_MessageBox_TextInteractionFlags:
        return Qt::TextSelectableByMouse | Qt::LinksAccessibleByMouse;
    case SH_ProgressDialog_CenterCancelButton:
        return false;
    case SH_MessageBox_CenterButtons:
        return false;

    case SH_FocusFrame_AboveWidget:
        return true;
    case SH_FocusFrame_Mask:
        return false;

    case SH_RequestSoftwareInputPanel:
        return RSIP_OnMouseClick;
    case SH_TitleBar_NoBorder:
        return true;
    case SH_DockWidget_ButtonsHaveFrame:
        return false;
    default:
        return ParentStyleClass::styleHint(hint, option, widget, returnData);
    }
}

//______________________________________________________________
QRect Style::subElementRect(SubElement element, const QStyleOption *option, const QWidget *widget) const
{
    switch (element) {
    case SE_PushButtonContents:
        return pushButtonContentsRect(option, widget);
    case SE_CheckBoxContents:
        return checkBoxContentsRect(option, widget);
    case SE_RadioButtonContents:
        return checkBoxContentsRect(option, widget);
    case SE_LineEditContents:
        return lineEditContentsRect(option, widget);
    case SE_ProgressBarGroove:
        return progressBarGrooveRect(option, widget);
    case SE_ProgressBarContents:
        return progressBarContentsRect(option, widget);
    case SE_ProgressBarLabel:
        return progressBarLabelRect(option, widget);
    case SE_FrameContents:
        return frameContentsRect(option, widget);
    case SE_HeaderArrow:
        return headerArrowRect(option, widget);
    case SE_HeaderLabel:
        return headerLabelRect(option, widget);
    case SE_TabBarTabLeftButton:
        return tabBarTabLeftButtonRect(option, widget);
    case SE_TabBarTabRightButton:
        return tabBarTabRightButtonRect(option, widget);
    case SE_TabWidgetTabBar:
        return tabWidgetTabBarRect(option, widget);
    case SE_TabWidgetTabContents:
        return tabWidgetTabContentsRect(option, widget);
    case SE_TabWidgetTabPane:
        return tabWidgetTabPaneRect(option, widget);
    case SE_TabWidgetLeftCorner:
        return tabWidgetCornerRect(SE_TabWidgetLeftCorner, option, widget);
    case SE_TabWidgetRightCorner:
        return tabWidgetCornerRect(SE_TabWidgetRightCorner, option, widget);
    case SE_ToolBoxTabContents:
        return toolBoxTabContentsRect(option, widget);
    case SE_ItemViewItemCheckIndicator:
    case SE_ItemViewItemDecoration: {
        QRect baseRect = ParentStyleClass::subElementRect(element, option, widget);
        const auto viewOption = qstyleoption_cast<const QStyleOptionViewItem *>(option);
        const QMargins margins = _helper->itemViewItemMargins(viewOption);

        // This counteracts a quirk of QCommonStyle: when the view has a frame, it adds an hardcoded one pixel to the subelementrect x
        int marginAdjust = 0;
        const auto frame = viewOption ? qobject_cast<const QFrame *>(viewOption->widget) : nullptr;
        if (frame && frame->frameShape() == QFrame::StyledPanel) {
            marginAdjust = 1;
        }

        if (viewOption && (viewOption->decorationPosition == QStyleOptionViewItem::Left || viewOption->decorationPosition == QStyleOptionViewItem::Right)) {
            if ((option->direction == Qt::RightToLeft) != (viewOption->decorationPosition == QStyleOptionViewItem::Right)) {
                // Move from right to left either right aligned icons on ltr layouts or left aligned on rtl layouts
                const auto adjustment = baseRect.right() - margins.right() - Metrics::ItemView_ItemPaddingWidth + marginAdjust;
                if (viewOption->rect.width() > adjustment) {
                    baseRect.moveRight(adjustment);
                }

            } else {
                // Move from left to right either left aligned icons on ltr layouts or right aligned icons on rtl layouts
                const auto adjustment = baseRect.left() + margins.left() + Metrics::ItemView_ItemPaddingWidth - marginAdjust;
                if (viewOption->rect.width() > adjustment) {
                    baseRect.moveLeft(adjustment);
                }
            }
        }

        // This will move it down by the difference of margins.top - margin.bottom
        // Only the first item has a bigger top margin so will be moved down accordingly
        baseRect.moveTop(baseRect.top() + margins.top() - margins.bottom());

        return baseRect;
    }
    case SE_ItemViewItemText: {
        auto viewItem = qstyleoption_cast<const QStyleOptionViewItem *>(option);
        QRect rect = ParentStyleClass::subElementRect(element, option, widget);
        if (viewItem) {
            const QMargins margins = _helper->itemViewItemMargins(viewItem);
            const int leftInset = margins.left() + Metrics::ItemView_ItemPaddingWidth;
            const int rightInset = margins.right() + Metrics::ItemView_ItemPaddingWidth;

            // Use the font metrics to inset only as far as the text can spare,
            // so the inset itself cannot cause elision.
            const int textMargin = proxy()->pixelMetric(PM_FocusFrameHMargin, option, widget) + 1;
            const int available = rect.width() - 2 * textMargin; // viewItemDrawText() removes textMargin again
            const int required = viewItem->fontMetrics.horizontalAdvance(viewItem->text);
            const int inset = qBound(0, available - required, leftInset + rightInset);

            // Shrink both sides in proportion so the text stays where it was.
            const int total = leftInset + rightInset;
            const int right = total > 0 ? inset * rightInset / total : 0;
            rect.setRight(rect.right() - right);
            rect.setLeft(rect.left() + (inset - right));
            rect.moveTop(rect.top() + margins.top() - margins.bottom());
        }

        return rect;
    }

    // fallback
    default:
        return ParentStyleClass::subElementRect(element, option, widget);
    }
}

//______________________________________________________________
QRect Style::subControlRect(ComplexControl element, const QStyleOptionComplex *option, SubControl subControl, const QWidget *widget) const
{
    switch (element) {
    case CC_GroupBox:
        return groupBoxSubControlRect(option, subControl, widget);
    case CC_ToolButton:
        return toolButtonSubControlRect(option, subControl, widget);
    case CC_ComboBox:
        return comboBoxSubControlRect(option, subControl, widget);
    case CC_SpinBox:
        return spinBoxSubControlRect(option, subControl, widget);
    case CC_ScrollBar:
        return scrollBarSubControlRect(option, subControl, widget);
    case CC_Dial:
        return dialSubControlRect(option, subControl, widget);
    case CC_Slider:
        return sliderSubControlRect(option, subControl, widget);

    // fallback
    default:
        return ParentStyleClass::subControlRect(element, option, subControl, widget);
    }
}

//______________________________________________________________
QSize Style::sizeFromContents(ContentsType element, const QStyleOption *option, const QSize &size, const QWidget *widget) const
{
    switch (element) {
    case CT_CheckBox:
        return checkBoxSizeFromContents(option, size, widget);
    case CT_RadioButton:
        return checkBoxSizeFromContents(option, size, widget);
    case CT_LineEdit:
        return lineEditSizeFromContents(option, size, widget);
    case CT_ComboBox:
        return comboBoxSizeFromContents(option, size, widget);
    case CT_SpinBox:
        return spinBoxSizeFromContents(option, size, widget);
    case CT_Slider:
        return sliderSizeFromContents(option, size, widget);
    case CT_PushButton:
        return pushButtonSizeFromContents(option, size, widget);
    case CT_ToolButton:
        return toolButtonSizeFromContents(option, size, widget);
    case CT_MenuBar:
        return defaultSizeFromContents(option, size, widget);
    case CT_MenuBarItem:
        return menuBarItemSizeFromContents(option, size, widget);
    case CT_MenuItem:
        return menuItemSizeFromContents(option, size, widget);
    case CT_ProgressBar:
        return progressBarSizeFromContents(option, size, widget);
    case CT_TabWidget:
        return tabWidgetSizeFromContents(option, size, widget);
    case CT_TabBarTab:
        return tabBarTabSizeFromContents(option, size, widget);
    case CT_HeaderSection:
        return headerSectionSizeFromContents(option, size, widget);
    case CT_ItemViewItem:
        return itemViewItemSizeFromContents(option, size, widget);

    // fallback
    default:
        return ParentStyleClass::sizeFromContents(element, option, size, widget);
    }
}

//______________________________________________________________
QStyle::SubControl Style::hitTestComplexControl(ComplexControl control, const QStyleOptionComplex *option, const QPoint &point, const QWidget *widget) const
{
    switch (control) {
    case CC_ScrollBar: {
        auto grooveRect = subControlRect(CC_ScrollBar, option, SC_ScrollBarGroove, widget);
        if (grooveRect.contains(point)) {
            // Must be either page up/page down, or just click on the slider.
            auto sliderRect = subControlRect(CC_ScrollBar, option, SC_ScrollBarSlider, widget);

            if (sliderRect.contains(point)) {
                return SC_ScrollBarSlider;
            } else if (precedes(point, sliderRect, option)) {
                return SC_ScrollBarSubPage;
            } else {
                return SC_ScrollBarAddPage;
            }
        }

        // This is one of the up/down buttons. First, decide which one it is.
        if (precedes(point, grooveRect, option)) {
            if (_subLineButtons == DoubleButton) {
                auto buttonRect = scrollBarInternalSubControlRect(option, SC_ScrollBarSubLine);
                return scrollBarHitTest(buttonRect, point, option);

            } else {
                return SC_ScrollBarSubLine;
            }
        }

        if (_addLineButtons == DoubleButton) {
            auto buttonRect = scrollBarInternalSubControlRect(option, SC_ScrollBarAddLine);
            return scrollBarHitTest(buttonRect, point, option);

        } else {
            return SC_ScrollBarAddLine;
        }
    }

    // fallback
    default:
        return ParentStyleClass::hitTestComplexControl(control, option, point, widget);
    }
}

//______________________________________________________________
// Breeze NG: a disabled control of a QML program (Discover's "Update all") gets here with a palette whose normal
// text colour is already the faded one: the QML style's theme switches the whole item to the disabled colours. The
// style then dimmed it once more (Aurora: the text at 0.42; an icon: its disabled look), and the label was all but
// gone on the glass (2026-12-10). While such a control is drawn its palette has the application's own text colours
// again, as a widget's has, and is dimmed once. Only where the control stands on the tone of the application's
// window: one on a ground of its own (a selection, a dark band in a light program) keeps what it was given.
namespace
{
class NgQmlDisabledInk
{
public:
    NgQmlDisabledInk(const QStyleOption *option, const QPainter *painter, const QWidget *widget)
    {
        if (widget || !option || (option->state & QStyle::State_Enabled) || !painter || !painter->device()
            || painter->device()->devType() == QInternal::Widget) {
            return;
        }
        const QPalette own = QApplication::palette();
        if ((own.color(QPalette::Active, QPalette::Window).lightnessF() >= 0.5) != (option->palette.color(QPalette::Active, QPalette::Window).lightnessF() >= 0.5)) {
            return;
        }
        _option = const_cast<QStyleOption *>(option);
        _saved = option->palette;
        for (QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) {
            _option->palette.setColor(QPalette::Active, role, own.color(QPalette::Active, role));
            _option->palette.setColor(QPalette::Inactive, role, own.color(QPalette::Inactive, role));
            _option->palette.setColor(QPalette::Disabled, role, own.color(QPalette::Disabled, role));
        }
    }
    ~NgQmlDisabledInk()
    {
        if (_option) {
            _option->palette = _saved;
        }
    }

private:
    QStyleOption *_option = nullptr;
    QPalette _saved;
};
}

void Style::drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    const NgQmlDisabledInk ngInk(option, painter, widget);
    StylePrimitive fcn;
    switch (element) {
    case PE_PanelButtonCommand:
        fcn = &Style::drawPanelButtonCommandPrimitive;
        break;
    case PE_PanelButtonTool:
        fcn = &Style::drawPanelButtonToolPrimitive;
        break;
    case PE_PanelScrollAreaCorner:
        fcn = &Style::drawPanelScrollAreaCornerPrimitive;
        break;
    case PE_PanelMenu:
        fcn = &Style::drawPanelMenuPrimitive;
        break;
    case PE_PanelTipLabel:
        fcn = &Style::drawPanelTipLabelPrimitive;
        break;
    case PE_PanelItemViewItem:
        fcn = &Style::drawPanelItemViewItemPrimitive;
        break;
    case PE_IndicatorCheckBox:
        fcn = &Style::drawIndicatorCheckBoxPrimitive;
        break;
    case PE_IndicatorRadioButton:
        fcn = &Style::drawIndicatorRadioButtonPrimitive;
        break;
    case PE_IndicatorButtonDropDown:
        fcn = &Style::drawIndicatorButtonDropDownPrimitive;
        break;
    case PE_IndicatorTabClose:
        fcn = &Style::drawIndicatorTabClosePrimitive;
        break;
    case PE_IndicatorTabTear:
        fcn = &Style::drawIndicatorTabTearPrimitive;
        break;
    case PE_IndicatorArrowUp:
        fcn = &Style::drawIndicatorArrowUpPrimitive;
        break;
    case PE_IndicatorArrowDown:
        fcn = &Style::drawIndicatorArrowDownPrimitive;
        break;
    case PE_IndicatorArrowLeft:
        fcn = &Style::drawIndicatorArrowLeftPrimitive;
        break;
    case PE_IndicatorArrowRight:
        fcn = &Style::drawIndicatorArrowRightPrimitive;
        break;
    case PE_IndicatorHeaderArrow:
        fcn = &Style::drawIndicatorHeaderArrowPrimitive;
        break;
    case PE_IndicatorToolBarHandle:
        fcn = &Style::drawIndicatorToolBarHandlePrimitive;
        break;
    case PE_IndicatorToolBarSeparator:
        fcn = &Style::drawIndicatorToolBarSeparatorPrimitive;
        break;
    case PE_IndicatorBranch:
        fcn = &Style::drawIndicatorBranchPrimitive;
        break;
    case PE_FrameStatusBarItem:
        fcn = &Style::emptyPrimitive;
        break;
    case PE_Frame:
        fcn = &Style::drawFramePrimitive;
        break;
    case PE_FrameLineEdit:
        fcn = &Style::drawFrameLineEditPrimitive;
        break;
    case PE_FrameMenu:
        fcn = &Style::drawFrameMenuPrimitive;
        break;
    case PE_FrameGroupBox:
        fcn = &Style::drawFrameGroupBoxPrimitive;
        break;
    case PE_FrameTabWidget:
        fcn = &Style::drawFrameTabWidgetPrimitive;
        break;
    case PE_FrameTabBarBase:
        fcn = &Style::drawFrameTabBarBasePrimitive;
        break;
    case PE_FrameWindow:
        fcn = &Style::drawFrameWindowPrimitive;
        break;
    case PE_FrameFocusRect:
        fcn = _frameFocusPrimitive;
        break;
    case PE_IndicatorDockWidgetResizeHandle:
        fcn = &Style::drawDockWidgetResizeHandlePrimitive;
        break;
    case PE_PanelStatusBar:
        fcn = &Style::drawPanelStatusBarPrimitive;
        break;
    case PE_Widget:
        fcn = &Style::drawWidgetPrimitive;
        break;

    // fallback
    default:
        break;
    }

    painter->save();

    // Breeze NG Aurora: the other row of a view with alternating rows, in a glass window, is a breath of ink on the
    // glass (the stock row filled it with the scheme's solid AlternateBase: black or white bars across the glass)
    if (element == PE_PanelItemViewRow && _helper->isAurora() && widget && widget->window()->property("_breeze_ng_glass").toBool()) {
        const auto row = qstyleoption_cast<const QStyleOptionViewItem *>(option);
        // (a selected row too: its selection is the item's own pill, drawn over this. Left to the stock row, an
        // alternate row that was selected filled its branch area, left of the pill, with the solid AlternateBase:
        // a white block in a tree)
        if (row && (row->features & QStyleOptionViewItem::Alternate)) {
            painter->fillRect(row->rect, _helper->auroraVeilColor(row->palette, false, 0.5));
            painter->restore();
            return;
        }
        if (row && (row->state & State_Selected)) {
            painter->restore();
            return; // (nothing: the stock row filled the branch area with the highlight's solid colour)
        }
    }

    // Breeze NG: the panel of a field is its frame, which lays the field's background; the stock panel filled the
    // inside with the Base colour first (a solid box inside the glass field). A panel that is a field by itself (the
    // location bar, painted as a panel since KIO 6.32) is a rounded field in every look: Soft drew a square block
    if (element == PE_PanelLineEdit || element == PE_FrameLineEdit) {
        static const bool debugFields = qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_FIELDS");
        if (debugFields) {
            const auto frame = qstyleoption_cast<const QStyleOptionFrame *>(option);
            qWarning("breeze-ng field: %s %s %s rect %dx%d lineWidth %d state %x bg %s", element == PE_PanelLineEdit ? "panel" : "frame",
                     widget ? widget->metaObject()->className() : "-", widget && widget->parentWidget() ? widget->parentWidget()->metaObject()->className() : "-",
                     option->rect.width(), option->rect.height(), frame ? frame->lineWidth : -1, int(option->state),
                     qPrintable(_helper->inputBackground(option->palette).name(QColor::HexArgb)));
        }
    }
    if (element == PE_PanelLineEdit) {
        if (const auto panel = qstyleoption_cast<const QStyleOptionFrame *>(option)) {
            const QWidget *holder = widget ? widget->parentWidget() : nullptr;
            if (panel->lineWidth > 0) {
                drawFrameLineEditPrimitive(option, painter, widget);
            } else if (!(holder && (holder->inherits("QAbstractSpinBox") || holder->inherits("QComboBox")))) {
                // (inside a spin box or a combo box: theirs)
                // (Aurora: a part of a display, which is one field as a whole: see drawFramePrimitive)
                const bool inDisplay = _helper->isAurora() && holder && !qobject_cast<const QAbstractScrollArea *>(holder)
                    && holder->property(PropertyNames::bordersSides).isValid() && holder->window()->property("_breeze_ng_glass").toBool();
                if (inDisplay) {
                    // nothing: the display behind it is the field
                } else if (widget && !qobject_cast<const QLineEdit *>(widget) && option->rect.height() >= 24) {
                    // a panel that is a whole field by itself (a location bar): a field like every other one, its
                    // corners and its resting edge (Glass: the faint rim the search field beside it has)
                    // (Aurora: by the code of every other field, its hairline, the shade inside its top edge, its
                    // states. Drawn here it was a plain block of the field's colour beside the search field: this is
                    // the path the location bar takes with KIO 6.32, and the one that was never the same as the search)
                    if (_helper->isAurora()) {
                        drawFrameLineEditPrimitive(option, painter, widget);
                    } else {
                        _helper->renderFrame(painter, option->rect, _helper->inputBackground(option->palette),
                                             _helper->frameOutlineColor(option->palette, false, false, 1.0, AnimationNone));
                    }
                } else {
                    // a field without a frame (KCalc's input line): still a field, with a field's corners, and not a
                    // square block. Not the editor of a cell in a list or a table, which fills its cell
                    bool inCell = false;
                    for (const QWidget *up = holder; up && !inCell && !up->isWindow(); up = up->parentWidget()) {
                        inCell = qobject_cast<const QAbstractItemView *>(up);
                    }
                    if (widget && !inCell && option->rect.height() >= 16) {
                        const qreal radius = qMin(qreal(6), option->rect.height() / 2.0);
                        painter->setRenderHint(QPainter::Antialiasing, true);
                        painter->setPen(Qt::NoPen);
                        painter->setBrush(_helper->inputBackground(option->palette));
                        painter->drawRoundedRect(QRectF(option->rect), radius, radius);
                    } else {
                        painter->fillRect(option->rect, _helper->inputBackground(option->palette));
                    }
                }
            }
            painter->restore();
            return;
        }
    }

    // call function if implemented
    if (!(fcn && fcn(*this, option, painter, widget))) {
        ParentStyleClass::drawPrimitive(element, option, painter, widget);
    }

    painter->restore();
}

bool Style::drawWidgetPrimitive(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    Q_UNUSED(option)
    const auto drawBackground = _toolsAreaManager->hasHeaderColors() && _helper->shouldDrawToolsArea(widget);

    // Breeze NG Glass: the window itself is a translucent sheet
    const bool glassWindow = widget && widget->property("_breeze_ng_glass").toBool();
    if (glassWindow) {
        painter->save();
        painter->setCompositionMode(QPainter::CompositionMode_Source);
        painter->fillRect(widget->rect(), _helper->alphaColor(widget->palette().color(QPalette::Window), _helper->windowSheetAlpha()));
        if (_helper->isAurora()) {
            painter->setCompositionMode(QPainter::CompositionMode_SourceOver);
            _helper->renderAuroraLights(painter, widget->rect(), widget->palette(), _helper->windowActive(widget), _helper->alphaColor(widget->palette().color(QPalette::Window), _helper->windowSheetAlpha()));
        }
        painter->restore();
        _helper->cutCorners(painter, widget);
    }

    auto mw = qobject_cast<const QMainWindow *>(widget);
    if (mw && mw == mw->window()) {
        painter->save();

        auto rect = _toolsAreaManager->toolsAreaRect(*mw);

        if (rect.height() == 0) {
            if (mw->property(PropertyNames::noSeparator).toBool() || mw->isFullScreen()) {
                painter->restore();
                return true;
            }
            painter->setPen(QPen(_helper->separatorColor(_toolsAreaManager->palette()), PenWidth::Frame * widget->devicePixelRatio()));
            painter->drawLine(widget->rect().topLeft(), widget->rect().topRight());
            painter->restore();
            return true;
        }

        auto color = _toolsAreaManager->palette().brush(mw->isActiveWindow() ? QPalette::Active : QPalette::Inactive, QPalette::Window);
        if (glassWindow) {
            color = QBrush(_helper->alphaColor(color.color(), _helper->windowSheetAlpha()));
        }

        // Breeze NG Glass: the window already painted its sheet under the tools area; a second translucent layer
        // here would make the area more opaque than the rest, and the controls on it (cleared to one sheet) darker boxes
        if (drawBackground && !glassWindow) {
            painter->setPen(Qt::transparent);
            painter->setBrush(color);
            painter->drawRect(rect);
        }

        painter->setPen(_helper->separatorColor(_toolsAreaManager->palette()));
        painter->drawLine(rect.bottomLeft(), rect.bottomRight());

        painter->restore();
    } else if (auto dialog = qobject_cast<const QDialog *>(widget)) {
        if (dialog->isFullScreen()) {
            return true;
        }
        if (auto vLayout = qobject_cast<QVBoxLayout *>(widget->layout())) {
            QRect rect(0, 0, widget->width(), 0);
            const auto color = _toolsAreaManager->palette().brush(widget->isActiveWindow() ? QPalette::Active : QPalette::Inactive, QPalette::Window);

            if (vLayout->menuBar()) {
                rect.setHeight(rect.height() + vLayout->menuBar()->rect().height());
            }

            for (int i = 0, count = vLayout->count(); i < count; i++) {
                const auto layoutItem = vLayout->itemAt(i);
                if (layoutItem->widget() && qobject_cast<QToolBar *>(layoutItem->widget())) {
                    rect.setHeight(rect.height() + layoutItem->widget()->rect().height() + vLayout->spacing());
                } else {
                    break;
                }
            }

            if (rect.height() > 0) {
                // We found either a QMenuBar or a QToolBar

                // Add contentsMargins + separator
                rect.setHeight(rect.height() + widget->devicePixelRatio() + vLayout->contentsMargins().top());

                if (drawBackground) {
                    painter->setPen(Qt::transparent);
                    painter->setBrush(color);
                    painter->drawRect(rect);
                }

                painter->setPen(QPen(_helper->separatorColor(_toolsAreaManager->palette()), widget->devicePixelRatio()));
                painter->drawLine(rect.bottomLeft(), rect.bottomRight());

                return true;
            }
        }

        painter->setPen(QPen(_helper->separatorColor(_toolsAreaManager->palette()), PenWidth::Frame * widget->devicePixelRatio()));
        painter->drawLine(widget->rect().topLeft(), widget->rect().topRight());
    } else if (widget && widget->inherits("KMultiTabBar")) {
        enum class Position {
            Left,
            Right,
            Top,
            Bottom,
        };

        const Position position = static_cast<Position>(widget->property("position").toInt());
        const auto splitterWidth = Metrics::Splitter_SplitterWidth;
        QRect rect = option->rect;

        if (position == Position::Top || position == Position::Bottom) {
            return true;
        }

        if ((position == Position::Left && widget->layoutDirection() == Qt::LeftToRight)
            || (position == Position::Right && widget->layoutDirection() == Qt::RightToLeft)) {
            rect.setX(rect.width() - splitterWidth);
        }

        rect.setWidth(splitterWidth);

        const auto color(_helper->separatorColor(option->palette));
        _helper->renderSeparator(painter, rect, color, true);
    }
    return true;
}

//______________________________________________________________
void Style::drawControl(ControlElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    const NgQmlDisabledInk ngInk(option, painter, widget);
    StyleControl fcn;

#if BREEZE_HAVE_KSTYLE
    if (element == CE_CapacityBar) {
        fcn = &Style::drawProgressBarControl;
    } else if (element == CE_IconButton) {
        fcn = &Style::drawIconButtonControl;

    } else
#endif
    {
        switch (element) {
        case CE_PushButtonBevel:
            fcn = &Style::drawPanelButtonCommandPrimitive;
            break;
        case CE_PushButtonLabel:
            fcn = &Style::drawPushButtonLabelControl;
            break;
        case CE_CheckBoxLabel:
            fcn = &Style::drawCheckBoxLabelControl;
            break;
        case CE_RadioButtonLabel:
            fcn = &Style::drawCheckBoxLabelControl;
            break;
        case CE_ToolButtonLabel:
            fcn = &Style::drawToolButtonLabelControl;
            break;
        case CE_ComboBoxLabel:
            fcn = &Style::drawComboBoxLabelControl;
            break;
        case CE_MenuBarEmptyArea:
            fcn = &Style::emptyControl;
            break;
        case CE_MenuBarItem:
            fcn = &Style::drawMenuBarItemControl;
            break;
        case CE_MenuItem:
            fcn = &Style::drawMenuItemControl;
            break;
        case CE_ToolBar:
            fcn = &Style::emptyControl;
            break;
        case CE_ProgressBar:
            fcn = &Style::drawProgressBarControl;
            break;
        case CE_ProgressBarContents:
            fcn = &Style::drawProgressBarContentsControl;
            break;
        case CE_ProgressBarGroove:
            fcn = &Style::drawProgressBarGrooveControl;
            break;
        case CE_ProgressBarLabel:
            fcn = &Style::drawProgressBarLabelControl;
            break;
        case CE_ScrollBarSlider:
            fcn = &Style::drawScrollBarSliderControl;
            break;
        case CE_ScrollBarAddLine:
            fcn = &Style::drawScrollBarAddLineControl;
            break;
        case CE_ScrollBarSubLine:
            fcn = &Style::drawScrollBarSubLineControl;
            break;
        case CE_ScrollBarAddPage:
            fcn = &Style::emptyControl;
            break;
        case CE_ScrollBarSubPage:
            fcn = &Style::emptyControl;
            break;
        case CE_ShapedFrame:
            fcn = &Style::drawShapedFrameControl;
            break;
        case CE_FocusFrame:
            fcn = &Style::drawFocusFrame;
            break;
        case CE_RubberBand:
            fcn = &Style::drawRubberBandControl;
            break;
        case CE_SizeGrip:
            fcn = &Style::emptyControl;
            break;
        case CE_HeaderSection:
            fcn = &Style::drawHeaderSectionControl;
            break;
        case CE_HeaderEmptyArea:
            fcn = &Style::drawHeaderEmptyAreaControl;
            break;
        case CE_TabBarTabLabel:
            fcn = &Style::drawTabBarTabLabelControl;
            break;
        case CE_TabBarTabShape:
            fcn = &Style::drawTabBarTabShapeControl;
            break;
        case CE_ToolBoxTabLabel:
            fcn = &Style::drawToolBoxTabLabelControl;
            break;
        case CE_ToolBoxTabShape:
            fcn = &Style::drawToolBoxTabShapeControl;
            break;
        case CE_DockWidgetTitle:
            fcn = &Style::drawDockWidgetTitleControl;
            break;
        case QStyle::CE_Splitter:
            fcn = &Style::drawSplitterControl;
            break;

        // fallback
        default:
            break;
        }
    }

    painter->save();

    // call function if implemented
    if (!(fcn && fcn(*this, option, painter, widget))) {
        ParentStyleClass::drawControl(element, option, painter, widget);
    }

    painter->restore();
}

//______________________________________________________________
void Style::drawComplexControl(ComplexControl element, const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget) const
{
    const NgQmlDisabledInk ngInk(option, painter, widget);
    StyleComplexControl fcn;
    switch (element) {
    case CC_GroupBox:
        fcn = &Style::drawGroupBoxComplexControl;
        break;
    case CC_ToolButton:
        fcn = &Style::drawToolButtonComplexControl;
        break;
    case CC_ComboBox:
        fcn = &Style::drawComboBoxComplexControl;
        break;
    case CC_SpinBox:
        fcn = &Style::drawSpinBoxComplexControl;
        break;
    case CC_Slider:
        fcn = &Style::drawSliderComplexControl;
        break;
    case CC_Dial:
        fcn = &Style::drawDialComplexControl;
        break;
    case CC_ScrollBar:
        fcn = &Style::drawScrollBarComplexControl;
        break;
    case CC_TitleBar:
        fcn = &Style::drawTitleBarComplexControl;
        break;

    // fallback
    default:
        break;
    }

    painter->save();

    // call function if implemented
    if (!(fcn && fcn(*this, option, painter, widget))) {
        ParentStyleClass::drawComplexControl(element, option, painter, widget);
    }

    painter->restore();
}

//___________________________________________________________________________________
void Style::drawItemPixmap(QPainter *painter, const QRect &rect, int alignment, const QPixmap &pixmap) const
{
    // Breeze NG: on glass an icon gets the shadow of the text beside it (TextShadow): its own shape in the opposite tone
    // of the window's text, mostly below it. The shapes are kept, an icon is drawn again at every repaint
    QColor shadow;
    const QWidget *widget = painter->device() && painter->device()->devType() == QInternal::Widget ? static_cast<const QWidget *>(painter->device()) : nullptr;
    if (!pixmap.isNull() && widget && !_ngNoGlassShadow && _helper->textShadow(painter->device(), widget->palette().color(QPalette::WindowText), &shadow)) {
        static QCache<QString, QPixmap> shapes(200);
        const QString key = QStringLiteral("%1-%2").arg(pixmap.cacheKey()).arg(shadow.rgba());
        QPixmap *shape = shapes.object(key);
        if (!shape) {
            QImage image = pixmap.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
            QPainter tint(&image);
            tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
            tint.fillRect(image.rect(), shadow);
            tint.end();
            shape = new QPixmap(QPixmap::fromImage(image));
            shape->setDevicePixelRatio(pixmap.devicePixelRatio());
            shapes.insert(key, shape);
        }
        static const struct {
            int dx, dy;
            qreal alpha;
        } spots[] = {{0, 1, 0.50}, {-1, 1, 0.20}, {1, 1, 0.20}, {0, 2, 0.20}};
        const qreal opacity = painter->opacity();
        for (const auto &spot : spots) {
            painter->setOpacity(opacity * spot.alpha);
            ParentStyleClass::drawItemPixmap(painter, rect.translated(spot.dx, spot.dy), alignment, *shape);
        }
        painter->setOpacity(opacity);
    }
    ParentStyleClass::drawItemPixmap(painter, rect, alignment, pixmap);
}

void Style::drawItemText(QPainter *painter,
                         const QRect &rect,
                         int flags,
                         const QPalette &palette,
                         bool enabled,
                         const QString &text,
                         QPalette::ColorRole textRole) const
{
    // hide mnemonics if requested
    if (!_mnemonics->enabled() && (flags & Qt::TextShowMnemonic) && !(flags & Qt::TextHideMnemonic)) {
        flags &= ~Qt::TextShowMnemonic;
        flags |= Qt::TextHideMnemonic;
    }

    // make sure vertical alignment is defined
    // fallback on Align::VCenter if not
    if (!(flags & Qt::AlignVertical_Mask)) {
        flags |= Qt::AlignVCenter;
    }

    if (_animations->widgetEnabilityEngine().enabled()) {
        /*
         * check if painter engine is registered to WidgetEnabilityEngine, and animated
         * if yes, merge the palettes. Note: void * is used here because we only care
         * about the pointer value which is used as a key to look up a value in a map.
         */
        const void *key = painter->device();
        if (_animations->widgetEnabilityEngine().isAnimated(key, AnimationEnable)) {
            const QPalette copy(_helper->disabledPalette(palette, _animations->widgetEnabilityEngine().opacity(key, AnimationEnable)));
            return ParentStyleClass::drawItemText(painter, rect, flags, copy, enabled, text, textRole);
        }
    }

    // Breeze NG: on glass, a soft shadow of the opposite tone around the text (TextShadow, as macOS does), so that it
    // reads over a light or dark window behind; not under text that stands on a selection (its own solid fill), nor
    // under dimmed text (the notes of a settings page, a disabled control): faint and thin, the shadow smudged it
    if (enabled && !_ngNoGlassShadow && textRole != QPalette::NoRole && textRole != QPalette::HighlightedText && !text.isEmpty()) {
        QColor shadow;
        const QBrush inkBrush = palette.brush(enabled ? QPalette::Active : QPalette::Disabled, textRole);
        // (a title in a gradient: the tone of its first colour)
        const QColor ink = (inkBrush.gradient() && !inkBrush.gradient()->stops().isEmpty()) ? inkBrush.gradient()->stops().constFirst().second : inkBrush.color();
        if (_helper->textShadow(painter->device(), ink, &shadow)) {
            const qreal strength = 1.0;
            // (one line of the opposite tone right under the strokes, as the etched text of macOS: it lifts the
            // letters off the glass and leaves their edges sharp. Six spots round the strokes, a soft halo, read as
            // text out of focus at these sizes)
            static const struct {
                qreal dx, dy, alpha;
            } spots[] = {{0, 1, 0.60}};
            for (const auto &spot : spots) {
                QPalette ghost(palette);
                QColor c = shadow;
                c.setAlphaF(spot.alpha * strength);
                ghost.setColor(QPalette::Active, textRole, c);
                ghost.setColor(QPalette::Inactive, textRole, c);
                ghost.setColor(QPalette::Disabled, textRole, c);
                ParentStyleClass::drawItemText(painter, rect.translated(qRound(spot.dx), qRound(spot.dy)), flags, ghost, enabled, text, textRole);
            }
        }
    }

    if (!enabled && _helper->isAurora() && textRole != QPalette::NoRole) {
        // Aurora: the scheme's disabled text, a dark grey, is lost on glass: the normal text colour, fainter
        QPalette copy(palette);
        QColor dim = palette.color(QPalette::Active, textRole);
        dim.setAlphaF(0.42);
        copy.setColor(QPalette::Disabled, textRole, dim);
        copy.setCurrentColorGroup(QPalette::Disabled);
        return ParentStyleClass::drawItemText(painter, rect, flags, copy, enabled, text, textRole);
    }

    // fallback
    return ParentStyleClass::drawItemText(painter, rect, flags, palette, enabled, text, textRole);
}

bool Style::event(QEvent *e)
{
    // Adapted from QMacStyle::event()
    if (e->type() == QEvent::FocusIn) {
        QWidget *target = nullptr;
        auto focusWidget = QApplication::focusWidget();
        if (auto graphicsView = qobject_cast<QGraphicsView *>(focusWidget)) {
            QGraphicsItem *focusItem = graphicsView->scene() ? graphicsView->scene()->focusItem() : nullptr;
            if (focusItem && focusItem->type() == QGraphicsProxyWidget::Type) {
                auto proxy = static_cast<QGraphicsProxyWidget *>(focusItem);
                if (proxy->widget()) {
                    focusWidget = proxy->widget()->focusWidget();
                }
            }
        }

        if (focusWidget) {
            auto focusEvent = static_cast<QFocusEvent *>(e);
            auto focusReason = focusEvent->reason();
            bool hasKeyboardFocusReason = focusReason == Qt::TabFocusReason || focusReason == Qt::BacktabFocusReason || focusReason == Qt::ShortcutFocusReason;
            if (hasKeyboardFocusReason) {
                auto focusProxy = focusWidget->focusProxy();
                while (focusProxy != nullptr) {
                    focusWidget = focusProxy;
                    focusProxy = focusWidget->focusProxy();
                }
                // by default we want to draw a focus frame only for the following widgets
                if (focusWidget->inherits("QLineEdit") || focusWidget->inherits("QTextEdit") || focusWidget->inherits("QAbstractSpinBox")
                    || focusWidget->inherits("QComboBox") || focusWidget->inherits("QPushButton") || focusWidget->inherits("QToolButton")
                    || focusWidget->inherits("QCheckBox") || focusWidget->inherits("QRadioButton") || focusWidget->inherits("QSlider")
                    || focusWidget->inherits("QDial") || focusWidget->inherits("QGroupBox")) {
                    target = focusWidget;
                }
            }
        }

        if (_focusFrame) {
            // sets to nullptr or a widget
            _focusFrame->setWidget(target);
        } else if (target) { // only create if there is a widget
            _focusFrame = new QFocusFrame(target);
            _focusFrame->setWidget(target);
        }
    } else if (e->type() == QEvent::FocusOut) {
        if (_focusFrame) {
            _focusFrame->setWidget(nullptr);
        }
    }
    return ParentStyleClass::event(e);
}

//_____________________________________________________________________
bool Style::eventFilter(QObject *object, QEvent *event)
{
    // (a settings or properties dialog: its margins once it has its pages, see ngInsetPageDialog)
    // (only a dialog drawn by this style: the filter is the application's too, and a dialog in another style was given
    // Breeze NG's margins; review)
    if (event->type() == QEvent::Show && object->inherits("KPageDialog") && ngDrawnByThis(static_cast<QWidget *>(object))) {
        ngInsetPageDialog(static_cast<QWidget *>(object));
    }
    // Breeze NG Aurora: the light inside a button follows the pointer
    if (event->type() == QEvent::HoverMove && _helper->isAurora()) {
        if (auto button = qobject_cast<QAbstractButton *>(object)) {
            button->update();
        }
    }
    if (qobject_cast<QMenu *>(object) || object->inherits("QComboBoxPrivateContainer")) {
        eventFilterNgPopup(static_cast<QWidget *>(object), event);
    }
    if (auto tabBar = qobject_cast<QTabBar *>(object)) {
        // Breeze NG Glass: a tab bar in a translucent window is not cleared between paints, so the old tongue and
        // the labels would pile up when the current tab changes. Lay a fresh sheet first.
        const bool glassBar = tabBar->window() && tabBar->window()->property("_breeze_ng_glass").toBool();
        const bool segmented = _helper->isAurora() && !tabBar->documentMode() && tabBar->count() > 0 && !tabBar->property("_breeze_ng_pill_tabs").toBool()
            && (tabBar->shape() == QTabBar::RoundedNorth || tabBar->shape() == QTabBar::RoundedSouth || tabBar->shape() == QTabBar::TriangularNorth
                || tabBar->shape() == QTabBar::TriangularSouth);
        if (event->type() == QEvent::Paint && (glassBar || segmented)) {
            QPainter painter(tabBar);
            painter.setClipRegion(static_cast<QPaintEvent *>(event)->region());
            if (glassBar) {
                _helper->clearUnder(&painter, tabBar->rect());
            }
            // Aurora, the controls of 2026-11-24: the track of a segmented control, once across all the tabs, before
            // they paint (the tabs draw only the raised segment of the current one, see drawTabBarTabShapeControl),
            // in any window, opaque or glass
            if (segmented) {
                QRect bar = tabBar->tabRect(0);
                for (int i = 1; i < tabBar->count(); ++i) {
                    bar = bar.united(tabBar->tabRect(i));
                }
                _helper->renderSegmentTrack(&painter, QRectF(bar), tabBar->palette());
                // the raised segment of the current tab, here under the labels, gliding when the current tab changes
                auto *slide = static_cast<NgSegmentSlide *>(tabBar->property("_breeze_ng_segment_slide").value<QObject *>());
                if (!slide) {
                    slide = new NgSegmentSlide(tabBar);
                    tabBar->setProperty("_breeze_ng_segment_slide", QVariant::fromValue<QObject *>(slide));
                }
                const int current = tabBar->currentIndex();
                if (current >= 0) {
                    QRectF at = slide->running() ? slide->current() : QRectF(tabBar->tabRect(current));
                    const bool first = at.left() <= bar.left() + 1, last = at.right() >= bar.right() - 1;
                    _helper->renderSegmentTab(&painter, at, tabBar->palette(), true, first, last);
                }
            }
        }
        return false;
    }
    if (auto menuBar = qobject_cast<QMenuBar *>(object)) {
        static bool repainting = false; // the style filters the bar and the whole application: guard the re-sent event
        if (repainting) {
            return false;
        }
        if (event->type() == QEvent::Paint && menuBar->property("_breeze_ng_joined").isValid()) {
            repainting = true;
            // Breeze NG: the bar paints itself (each title clipped to its rectangle), then the strip between the
            // open title and the bottom edge of the bar is filled so that the title reaches its menu
            QCoreApplication::sendEvent(menuBar, event);
            repainting = false;
            const QRect item = menuBar->property("_breeze_ng_joined_item").toRect();
            const QColor sheet = menuBar->property("_breeze_ng_joined_bg").value<QColor>();
            const QColor edge = menuBar->property("_breeze_ng_joined_edge").value<QColor>();
            if (item.isValid() && sheet.isValid() && item.bottom() < menuBar->rect().bottom()) {
                QPainter painter(menuBar);
                const QRect strip(item.left(), item.bottom() + 1, item.width(), menuBar->rect().bottom() - item.bottom());
                if (_helper->joinedGlass()) {
                    QPainterPath stripPath;
                    stripPath.addRect(strip);
                    painter.setRenderHint(QPainter::Antialiasing, false);
                    _helper->joinedFill(&painter, stripPath, sheet);
                } else {
                    painter.fillRect(strip, sheet);
                }
                const QColor line = sheet.alpha() < 255 ? edge : KColorUtils::overlayColors(sheet, edge);
                painter.fillRect(QRect(strip.left(), strip.top(), 1, strip.height()), line);
                painter.fillRect(QRect(strip.right(), strip.top(), 1, strip.height()), line);
            }
            return true;
        }
        return false;
    }
    if (auto dockWidget = qobject_cast<QDockWidget *>(object)) {
        return eventFilterDockWidget(dockWidget, event);
    } else if (auto subWindow = qobject_cast<QMdiSubWindow *>(object)) {
        return eventFilterMdiSubWindow(subWindow, event);
    } else if (auto commandLinkButton = qobject_cast<QCommandLinkButton *>(object)) {
        return eventFilterCommandLinkButton(commandLinkButton, event);
    }
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    else if (object == qApp && event->type() == QEvent::ApplicationPaletteChange) {
        configurationChanged();
    }
#endif

    if (object->isWidgetType()) {
        QWidget *widget = static_cast<QWidget *>(object);

        if (event->type() == QEvent::Paint && _helper->isAurora() && widget->inherits("KMessageWidget") && widget->window()->property("_breeze_ng_glass").toBool()) {
            // Breeze NG Aurora: an inline message (KMessageWidget: "codec not found", "file changed on disk") is a
            // sheet of glass tinted with the colour of its kind, not a solid block of it. Its own painting is skipped;
            // the text, the icon and the buttons are its children and paint themselves.
            const QPalette palette = widget->palette();
            const QColor tint = _helper->messageTint(widget);
            QPainter painter(widget);
            _helper->clearUnder(&painter, widget->rect());
            painter.setRenderHint(QPainter::Antialiasing, true);
            painter.setPen(Qt::NoPen);
            painter.setBrush(tint);
            if (widget->property("position").toInt() == 0) {
                painter.drawRoundedRect(QRectF(widget->rect()).adjusted(1, 1, -1, -1), 10, 10); // inline: a rounded sheet
            } else {
                painter.drawRect(widget->rect()); // a header or a footer runs from edge to edge
            }
            Q_UNUSED(palette)
            return true;
        }
        if (event->type() == QEvent::Paint && _helper->isAurora() && widget->inherits("CustomTitle") && widget->window()->property("_breeze_ng_glass").toBool()) {
            return true; // (see polish: the window's glass shows through, under the title)
        }
        if (event->type() == QEvent::Paint && widget->property("_breeze_ng_side_card_host").toBool() && _helper->isAurora()) {
            // the card under a Qt Quick sidebar (see ngGlassQuick)
            const auto children = widget->findChildren<QWidget *>(Qt::FindDirectChildrenOnly);
            for (const QWidget *child : children) {
                if (child->property("_breeze_ng_side_card").toBool() && child->isVisible()) {
                    QPainter painter(widget);
                    // from the bare glass every time: laid over what was there, the veil piled up at every repaint
                    // and the card grew lighter and lighter
                    _helper->clearUnder(&painter, child->geometry());
                    // (2026-12-02: taken off for half an hour, with Discover's bare sidebar as the standard, and put
                    // back when Dolphin NG's sidebar became it: every sidebar on a card, Discover's too, which the
                    // Kirigami plugin lays through Style::ngPaintSideCard)
                    // (a view at neither side of its window is a panel inside a page, not the window's sidebar: the
                    // list of networks in System Settings' Wi-Fi page. Its own content runs to its edges, its search
                    // field first: the card covers the whole view, or the field stood out of it, 2026-12-04)
                    const int left = child->mapTo(child->window(), QPoint(0, 0)).x();
                    const bool atSide = left <= 8 || left + child->width() >= child->window()->width() - 8;
                    // (a panel inside a page is on the page's card, as the other parts of the settings pages: the
                    // sidebar's card, milky with the tinted glow at its foot, stood apart there, Wi-Fi & Networks'
                    // list of connections, 2026-12-21)
                    if (!atSide) {
                        _helper->renderAuroraPageCard(&painter, QRectF(child->geometry()), widget->palette(), false, 14, true);
                    } else {
                        _helper->renderAuroraSideCard(&painter, QRectF(child->geometry()), widget->palette(), _helper->sideCardEdges(widget, QRectF(child->geometry())), 6);
                    }
                }
            }
        }

        if (event->type() == QEvent::Paint && widget->property("_breeze_ng_form_host").toBool() && _helper->isAurora()) {
            const QList<QRect> cards = ngFormCards(widget);
            // (for Helper::glassLayers: what is cleared under a control of the form is laid with the card in it)
            if (widget->property("_breeze_ng_form_cards").value<QList<QRect>>() != cards) {
                widget->setProperty("_breeze_ng_form_cards", QVariant::fromValue(cards));
            }
            if (!cards.isEmpty()) {
                QPainter painter(widget);
                painter.setClipRegion(static_cast<QPaintEvent *>(event)->region());
                // (the bare glass under all, then the shadows, then the cards: see the cards of Qt Quick views below)
                for (const QRect &card : cards) {
                    _helper->clearUnder(&painter, QRectF(card.adjusted(-12, -12, 12, 12)) & QRectF(widget->rect()));
                }
                for (const QRect &card : cards) {
                    _helper->renderAuroraPageCardShadow(&painter, QRectF(card), widget->palette());
                }
                for (const QRect &card : cards) {
                    _helper->renderAuroraPageCard(&painter, QRectF(card), widget->palette(), false);
                }
            }
        }
        if (event->type() == QEvent::Paint && widget->property("_breeze_ng_card_host").toBool() && _helper->isAurora()) {
            // the cards of a Qt Quick view inside this window (System Settings' pages made of a list): see ngQuickCardsChanged
            const auto children = widget->findChildren<QWidget *>(Qt::FindDirectChildrenOnly);
            for (const QWidget *child : children) {
                const QPointer<QObject> shown = child->property("_breeze_ng_quick_cards_window").value<QPointer<QObject>>();
                if (!shown || !child->isVisible() || static_cast<QWindow *>(shown.data())->size() != child->size()) {
                    continue;
                }
                const QVariantList rects = shown->property("_breeze_ng_quick_cards").toList();
                if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_KCM")) {
                    qWarning("breeze-ng kcm style: paint of %s, %d cards", widget->metaObject()->className(), int(rects.size()));
                }
                if (rects.isEmpty()) {
                    continue;
                }
                QPainter painter(widget);
                painter.setClipRegion(static_cast<QPaintEvent *>(event)->region());
                painter.setClipRect(child->geometry(), Qt::IntersectClip);
                // each: the whole card and the part of it shown, both in the view (cut where the view that scrolls
                // it ends). First the bare glass under every card and its shadow, then the shadows, then the cards:
                // a card's clearing would wipe its neighbour's shadow, and laying over what was there piled it up
                QList<QPair<QRectF, QRectF>> cards;
                const QPointF at = child->geometry().topLeft();
                for (const QVariant &entry : rects) {
                    const QVariantList pair = entry.toList();
                    if (pair.size() == 2) {
                        cards.append({pair.at(0).toRectF().translated(at), pair.at(1).toRectF().translated(at)});
                    }
                }
                for (const auto &card : std::as_const(cards)) {
                    _helper->clearUnder(&painter, card.second.adjusted(-12, -12, 12, 12) & QRectF(child->geometry()));
                }
                for (const auto &card : std::as_const(cards)) {
                    painter.save();
                    painter.setClipRect(card.second.adjusted(-12, -12, 12, 12), Qt::IntersectClip);
                    if (card.second == card.first) {
                        _helper->renderAuroraPageCardShadow(&painter, card.first, widget->palette());
                    }
                    painter.restore();
                }
                for (const auto &card : std::as_const(cards)) {
                    painter.save();
                    painter.setClipRect(card.second, Qt::IntersectClip);
                    _helper->renderAuroraPageCard(&painter, card.first, widget->palette(), false);
                    painter.restore();
                }
            }
        }

        // Breeze NG Aurora: a Qt Quick view loads new pages as the user moves around: look again a moment after each
        // click or key (see ngGlassQuick)
        // debugging (BREEZE_NG_DEBUG_GRABWIN=folder): a picture of each window of widgets, eight seconds after it shows
        if (event->type() == QEvent::Show && widget->isWindow() && qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_GRABWIN") && !widget->property("_breeze_ng_grabwin").toBool()) {
            widget->setProperty("_breeze_ng_grabwin", true);
            QPointer<QWidget> seen(widget);
            QTimer::singleShot(8000, widget, [seen] {
                if (seen && seen->isVisible()) {
                    const QString name = QStringLiteral("%1/win-%2-%3x%4.png").arg(qEnvironmentVariable("BREEZE_NG_DEBUG_GRABWIN"), QString::fromLatin1(seen->metaObject()->className())).arg(seen->width()).arg(seen->height());
                    qWarning("breeze-ng grabwin: %s saved %d", qPrintable(name), int(seen->grab().save(name)));
                }
            });
        }
        if ((event->type() == QEvent::MouseButtonRelease || event->type() == QEvent::KeyRelease || event->type() == QEvent::Show) && _helper->isAurora()
            && widget->inherits("QQuickWidget")) {
            ngScheduleGlassQuick(event->type() == QEvent::Show);
        }

        // Breeze NG Glass: a translucent window never paints its background (WA_TranslucentBackground implies
        // WA_NoSystemBackground), so nothing would clear the area under the controls between their repaints and
        // their translucent hover veils would pile up. Lay the sheet here, in Source mode, before the children paint.
        if ((event->type() == QEvent::WindowActivate || event->type() == QEvent::WindowDeactivate) && _helper->isAurora()
            && widget->property("_breeze_ng_glass").toBool()) {
            // Aurora: a window in the background dims its lights, as its title bar does: everything on it paints again
            if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_FOCUS")) { // (when, by the system's monotonic clock: set against KWin's)
                QElapsedTimer now;
                now.start();
                qWarning("breeze-ng FOCUS %lld told %s: %s", static_cast<long long>(now.msecsSinceReference()), event->type() == QEvent::WindowActivate ? "active" : "inactive",
                         qPrintable(widget->windowTitle()));
                widget->setProperty("_breeze_ng_focus_told", now.msecsSinceReference());
            }
            widget->update();
            const auto children = widget->findChildren<QWidget *>();
            for (QWidget *child : children) {
                child->update();
            }
        }
        if (event->type() == QEvent::Paint && widget->property("_breeze_ng_focus_told").isValid()) {
            // (every paint of the window for half a second after it was told, and how much of it)
            QElapsedTimer now;
            now.start();
            const QRect part = static_cast<QPaintEvent *>(event)->region().boundingRect();
            qWarning("breeze-ng FOCUS %lld painted: %dx%d at %d,%d", static_cast<long long>(now.msecsSinceReference()), part.width(), part.height(), part.x(), part.y());
            if (now.msecsSinceReference() - widget->property("_breeze_ng_focus_told").toLongLong() > 500) {
                widget->setProperty("_breeze_ng_focus_told", QVariant());
            }
        }
        if (event->type() == QEvent::Paint && widget->property("_breeze_ng_glass").toBool()) {
            QPainter painter(widget);
            painter.setClipRegion(static_cast<QPaintEvent *>(event)->region());
            if (_helper->isAurora()) {
                // Aurora: start again from the bare sheet, then the lights. (Laying the sheet under what is there
                // piled it up at every repaint: the body of a plain window grew opaque, and the controls, cleared to
                // one sheet, stood out as paler boxes.) The children paint after this, in the same pass.
                painter.setCompositionMode(QPainter::CompositionMode_Source);
                painter.fillRect(widget->rect(), _helper->alphaColor(widget->palette().color(QPalette::Window), _helper->windowSheetAlpha()));
                painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
                _helper->renderAuroraLights(&painter, widget->rect(), widget->palette(), _helper->windowActive(widget), _helper->alphaColor(widget->palette().color(QPalette::Window), _helper->windowSheetAlpha()));
                _helper->cutCorners(&painter, widget);
                return false;
            }
            // (Glass too: laid under what was there, the sheet piled up at every repaint, and the controls, cleared to one
            // sheet, stood on paler squares)
            painter.setCompositionMode(QPainter::CompositionMode_Source);
            painter.fillRect(widget->rect(), _helper->alphaColor(widget->palette().color(QPalette::Window), _helper->windowSheetAlpha()));
            return false;
        }

        if (widget->objectName() == QLatin1String("KPageView::Search") || widget->objectName() == QLatin1String("KPageView::TitleWidget")) {
            return eventFilterPageViewHeader(widget, event);
        } else if (auto dialogButtonBox = qobject_cast<QDialogButtonBox *>(object)) {
            if (widget->property(PropertyNames::forceFrame).toBool() || (widget->parentWidget() && widget->parentWidget()->inherits("KPageView"))) {
                // QDialogButtonBox has no paintEvent
                return eventFilterDialogButtonBox(dialogButtonBox, event);
            }
        } else if (widget->inherits("QAbstractScrollArea") || widget->inherits("KTextEditor::View")) {
            return eventFilterScrollArea(widget, event);
        } else if (widget->inherits("QComboBoxPrivateContainer")) {
            return eventFilterComboBoxContainer(widget, event);
        }
    }

    // fallback
    return ParentStyleClass::eventFilter(object, event);
}

//____________________________________________________________________________
// Breeze NG: whether a widget is drawn by this style, directly or through proxies (Dolphin NG puts one on its window)
bool Style::ngDrawnByThis(const QWidget *widget) const
{
    const QStyle *style = widget ? widget->style() : nullptr;
    const QStyle *own = this;
    while (auto proxy = qobject_cast<const QProxyStyle *>(style)) {
        if (static_cast<const QStyle *>(proxy) == own) {
            return true;
        }
        style = proxy->baseStyle();
    }
    return style == own;
}

//____________________________________________________________________________
// Breeze NG: a settings or properties dialog of KDE (KPageDialog) lays its content against the window's edges: no
// margin of its own (to have a list of pages flush with the edge), its buttons 4 px from it. With round corners and
// pill buttons the text and the buttons touched the edges, OK and Cancel the curve of the corner. With tabs, or one
// page alone, the content comes in from the sides as in any dialog; the buttons too, with room under them.
void Style::ngInsetPageDialog(QWidget *dialog)
{
    // (the kind of page view: tabs or one page alone are "flat"; the others have the list of pages at the side)
    bool flat = false;
    QDialogButtonBox *buttons = nullptr;
    const auto children = dialog->findChildren<QWidget *>();
    for (QWidget *child : children) {
        if (child->inherits("KDEPrivate::KPageTabbedView") || child->inherits("KDEPrivate::KPagePlainView")) {
            flat = true;
        } else if (auto box = qobject_cast<QDialogButtonBox *>(child); box && box->parentWidget() && box->parentWidget()->inherits("KPageView")) {
            buttons = box; // (the buttons, as the page view's footer)
        }
    }
    const int side = Metrics::Layout_TopLevelMarginWidth;
    // (the margins as the program set them, kept for unpolish(): a dialog that changes style gets them back; review)
    const bool first = !dialog->property("_breeze_ng_page_inset").toBool();
    dialog->setProperty("_breeze_ng_page_inset", true);
    if (flat && dialog->layout()) {
        if (!dialog->property("_breeze_ng_saved_margins").isValid()) {
            dialog->setProperty("_breeze_ng_saved_margins", QVariant::fromValue(dialog->layout()->contentsMargins()));
        }
        dialog->layout()->setContentsMargins(side, Metrics::Layout_ChildMarginWidth, side, 0);
    }
    if (buttons) {
        if (!buttons->property("_breeze_ng_saved_margins").isValid()) {
            buttons->setProperty("_breeze_ng_saved_margins", QVariant::fromValue(buttons->contentsMargins()));
            dialog->setProperty("_breeze_ng_page_buttons", QVariant::fromValue(QPointer<QWidget>(buttons)));
        }
        buttons->setContentsMargins(flat ? 0 : side, 8, flat ? 0 : side, side);
    }
    // (the dialog comes back at the size it had, made for no margins: a long line was cut at the right. As large as
    // its content needs now, larger if it was; the first time only: a dialog the user made smaller since, down to its
    // minimum, keeps that size when it is shown again; review)
    if (first && dialog->layout()) {
        dialog->layout()->activate();
        const QSize need = dialog->sizeHint();
        if (dialog->width() < need.width() || dialog->height() < need.height()) {
            dialog->resize(qMax(dialog->width(), need.width()), qMax(dialog->height(), need.height()));
        }
    }
}

//____________________________________________________________________________
// Breeze NG Glass: System Settings (whose foot asks for its line, forceFrame) shows its Qt Quick pages solid: its pages
// of widgets and the foot solid too, or they were see-through beside the rest of the window
void Style::ngFillSettingsPage(QWidget *foot)
{
    QWidget *page = foot->parentWidget();
    if (page && _helper->isGlass() && !_helper->isAurora() && foot->property(PropertyNames::forceFrame).toBool() && !page->isWindow() && !page->autoFillBackground()) {
        page->setAutoFillBackground(true);
        foot->setProperty("_breeze_ng_page_filled", true);
    }
}

//____________________________________________________________________________
bool Style::eventFilterDialogButtonBox(QDialogButtonBox *widget, QEvent *event)
{
    if (event->type() == QEvent::DynamicPropertyChange) {
        ngFillSettingsPage(widget); // (System Settings asks for the line after the foot was polished)
    }
    if (event->type() == QEvent::Paint) {
        QPainter painter(widget);
        auto paintEvent = static_cast<QPaintEvent *>(event);
        painter.setClipRegion(paintEvent->region());

        // store rect and palette
        auto rect(widget->rect());
        rect.setHeight(1);
        const auto &palette(widget->palette());

        // define color and render
        const auto color(_helper->separatorColor(palette));
        _helper->renderSeparator(&painter, rect, color, false);
    }

    return false;
}

//____________________________________________________________________________
bool Style::eventFilterPageViewHeader(QWidget *widget, QEvent *event)
{
    if (event->type() == QEvent::Paint && (_helper->isAurora() || (_helper->isGlass() && widget->objectName() == QLatin1String("KPageView::TitleWidget")))
        && widget->window()->property("_breeze_ng_glass").toBool()) {
        // Aurora: the header of a settings dialog is the window's glass, like the rest (no band, no line). Glass: over the
        // page only, the search is on the solid list of pages
        return false;
    }
    if (event->type() == QEvent::Paint) {
        QPainter painter(widget);
        const auto &palette(_toolsAreaManager->palette());

        painter.setBrush(palette.color(QPalette::Window));
        painter.setPen(Qt::NoPen);
        painter.drawRect(widget->rect());

        // Add separator next to the search field
        if (widget->objectName() == QLatin1String("KPageView::Search")) {
            auto rect(widget->rect());
            if (widget->layoutDirection() == Qt::RightToLeft) {
                rect.setWidth(1);
            } else {
                rect.setLeft(rect.width() - 1);
            }
            rect.setHeight(rect.height() - Metrics::ToolBar_SeparatorVerticalMargin * 2);
            rect.setY(Metrics::ToolBar_SeparatorVerticalMargin);

            // define color and render
            const auto color(_helper->separatorColor(palette));
            _helper->renderSeparator(&painter, rect, color, true);
        }
    }

    return false;
}

//____________________________________________________________________________
bool Style::eventFilterScrollArea(QWidget *widget, QEvent *event)
{
    // Breeze NG Aurora: QScrollArea::setWidget() makes the widget it is given fill itself, and applications call it
    // after the scroll area was polished (Kontact's summary builds its page late): look again when it paints
    if ((event->type() == QEvent::Paint || event->type() == QEvent::Show) && _helper->isAurora()) {
        if (auto scrollArea = qobject_cast<QScrollArea *>(widget)) {
            ngUnfill(scrollArea->viewport());
            ngUnfill(scrollArea->widget());
        } else if (auto area = qobject_cast<QAbstractScrollArea *>(widget); area && event->type() == QEvent::Show) {
            // (any scroll area's viewport, once its window is known to be glass: polished before its window, the
            // viewport of a text editor was looked at too early and kept its solid page)
            ngUnfill(area->viewport());
        }
    }

    switch (event->type()) {
    case QEvent::Paint: {
        // get scrollarea viewport
        auto scrollArea(qobject_cast<QAbstractScrollArea *>(widget));
        QWidget *viewport;
        if (!(scrollArea && (viewport = scrollArea->viewport()))) {
            break;
        }

        // get scrollarea horizontal and vertical containers
        QWidget *child(nullptr);
        QList<QWidget *> children;
        if (!widget->inherits("QComboBoxListView")) {
            if ((child = scrollArea->findChild<QWidget *>("qt_scrollarea_vcontainer")) && child->isVisible()) {
                children.append(child);
            }

            if ((child = scrollArea->findChild<QWidget *>("qt_scrollarea_hcontainer")) && child->isVisible()) {
                children.append(child);
            }
        }

        if (children.empty()) {
            break;
        }
        if (!scrollArea->styleSheet().isEmpty()) {
            break;
        }

        if (_helper->isAurora() && !viewport->autoFillBackground()) {
            break; // Aurora: a view with no background of its own stands on the window's glass, its scroll bars too
        }
        if (auto page = qobject_cast<QScrollArea *>(scrollArea); page && _helper->isGlass() && !viewport->autoFillBackground() && page->widget() && !page->widget()->autoFillBackground()) {
            break; // Glass: the same for a page of settings (KWrite's), whose scroll bar stood on a solid strip
        }
        // make sure proper background is rendered behind the containers
        QPainter painter(scrollArea);
        painter.setClipRegion(static_cast<QPaintEvent *>(event)->region());

        painter.setPen(Qt::NoPen);

        // decide background color
        const QPalette::ColorRole role(viewport->backgroundRole());
        QColor background;
        if (role == QPalette::Window && hasAlteredBackground(viewport)) {
            background = _helper->frameBackgroundColor(viewport->palette());
        } else {
            background = viewport->palette().color(role);
        }
        painter.setBrush(background);

        // render
        for (auto *child : std::as_const(children)) {
            painter.drawRect(child->geometry());
        }

    } break;

    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
    case QEvent::MouseMove: {
        // case event
        QMouseEvent *mouseEvent(static_cast<QMouseEvent *>(event));

        // get frame framewidth
        const int frameWidth(pixelMetric(PM_DefaultFrameWidth, nullptr, widget));

        // We would just send it to where we were before, stop.
        // NOTE: From Qt 6.9 sending the event will lead to infinite recursion!
        if (!frameWidth) {
            return false;
        }

        // find list of scrollbars
        QList<QScrollBar *> scrollBars;
        if (auto scrollArea = qobject_cast<QAbstractScrollArea *>(widget)) {
            if (scrollArea->horizontalScrollBarPolicy() != Qt::ScrollBarAlwaysOff) {
                scrollBars.append(scrollArea->horizontalScrollBar());
            }
            if (scrollArea->verticalScrollBarPolicy() != Qt::ScrollBarAlwaysOff) {
                scrollBars.append(scrollArea->verticalScrollBar());
            }

        } else if (widget->inherits("KTextEditor::View")) {
            scrollBars = widget->findChildren<QScrollBar *>();
        }

        // loop over found scrollbars
        for (QScrollBar *scrollBar : std::as_const(scrollBars)) {
            if (!(scrollBar && scrollBar->isVisible() && scrollBar->isEnabled())) {
                continue;
            }

            QPoint offset;
            if (scrollBar->orientation() == Qt::Horizontal) {
                offset = QPoint(0, frameWidth);
            } else {
                offset = QPoint(QApplication::isLeftToRight() ? frameWidth : -frameWidth, 0);
            }

            // map position to scrollarea
            QPoint position(scrollBar->mapFrom(widget, mouseEvent->pos() - offset));

            // check if contains
            if (!scrollBar->rect().contains(position)) {
                continue;
            }

            // copy event, send and return
            QMouseEvent copy(mouseEvent->type(),
                             position,
#if QT_VERSION >= QT_VERSION_CHECK(6, 4, 0)
                             QCursor::pos(),
#endif
                             mouseEvent->button(),
                             mouseEvent->buttons(),
                             mouseEvent->modifiers());

            QCoreApplication::sendEvent(scrollBar, &copy);
            event->setAccepted(true);
            return true;
        }

        break;
    }

    default:
        break;
    }

    return ParentStyleClass::eventFilter(widget, event);
}

//_________________________________________________________
bool Style::eventFilterComboBoxContainer(QWidget *widget, QEvent *event)
{
    if (event->type() == QEvent::Paint) {
        QPainter painter(widget);
        auto paintEvent = static_cast<QPaintEvent *>(event);
        painter.setClipRegion(paintEvent->region());

        // Breeze NG: the list of a combo box is a menu: same sheet, same corners, joined to the combo it opens from
        const bool hasAlpha(_helper->hasAlphaChannel(widget));
        if (hasAlpha) {
            painter.setCompositionMode(QPainter::CompositionMode_Source);
        }
        ngRenderPopupPanel(&painter, widget->rect(), widget->palette(), hasAlpha, widget);
    }

    return false;
}

//____________________________________________________________________________
// Breeze NG: when a popup (a menu, the list of a combo box) opens right under or over the button it comes from,
// the two become one shape: the popup loses its corners on that side, the button loses its own, and both share
// the popup's background. Breeze's "seamless edges" property does the popup half; the button half is read by
// renderNgButtonFrame(). The popup's shadow is re-applied so that it casts none over the button.
bool Style::eventFilterNgPopup(QWidget *popup, QEvent *event)
{
    static const char joinedProperty[] = "_breeze_ng_joined";
    static const bool debug = qEnvironmentVariableIsSet("BREEZE_NG_DEBUG");
    if (event->type() == QEvent::Show && QApplication::mouseButtons() != Qt::NoButton) {
        // A menu opened with a click on a window that was in the background: on Wayland the compositor makes the window
        // the active one (its title bar says so) but the keyboard goes to the popup, and Qt hears of the activation
        // only when the menu closes: under its open menu the window stayed dimmed, its default button grey. Qt is told
        // now; the compositor's own word follows when the menu closes (or says otherwise)
        QWidget *owner = popup->parentWidget() ? popup->parentWidget()->window() : nullptr;
        if (owner && owner != popup && owner->isVisible() && !owner->isActiveWindow() && owner->windowType() != Qt::Popup
            && owner->geometry().contains(QCursor::pos())) {
            QT_WARNING_PUSH
            QT_WARNING_DISABLE_DEPRECATED
            QApplication::setActiveWindow(owner);
            QT_WARNING_POP
        }
    }
    if (event->type() == QEvent::Show) {
        if (!StyleConfigData::menuJoin()) {
            return false; // switched off in the settings
        }
        // the application decided the edges itself. Not when it says none: Plasma's menus (PlasmaExtras.Menu) always
        // set the property, empty unless the menu stands against a panel, and its ☰ buttons never joined their menu
        // (2026-12-20)
        if (const QVariant edges = popup->property(PropertyNames::menuSeamlessEdges); edges.isValid() && edges.value<Qt::Edges>() != Qt::Edges()) {
            if (debug) {
                qWarning("breeze-ng: popup with seamless edges %d set by the application: not joined", int(edges.value<Qt::Edges>()));
            }
            return false;
        }
        const QPoint topLeft = popup->pos();
        QWidget *button = nullptr;
        QObject *quickButton = nullptr; // (a button of Qt Quick: see below)
        QRect quickRect;
        if (popup->inherits("QComboBoxPrivateContainer")) {
            // the combo box itself; an editable one too since 2026-12-03, Aurora's fields being pills as its selects
            // are (it was left out as a field, not a button, and its list hung under it on its own: the cloned MAC
            // address in System Settings' Wi-Fi page)
            auto comboBox = qobject_cast<QComboBox *>(popup->parentWidget());
            if (!comboBox || (comboBox->isEditable() && !_helper->isAurora())) {
                return false;
            }
            button = comboBox;
        } else {
            auto buttonAt = [popup](const QPoint &globalPos) -> QWidget * {
                QWidget *widget = QApplication::widgetAt(globalPos);
                while (widget && widget != popup && !qobject_cast<QAbstractButton *>(widget) && !qobject_cast<QComboBox *>(widget) && !qobject_cast<QMenuBar *>(widget)) {
                    widget = widget->parentWidget();
                }
                return (widget && widget != popup) ? widget : nullptr;
            };
            // a button just above the menu, or just below it (a menu that opens upwards); at its left corner, or at its
            // right one for a menu lined up on the button's right edge (Plasma's ☰ buttons, 2026-12-20)
            const int right = topLeft.x() + popup->width() - 1;
            const int foot = topLeft.y() + popup->height();
            for (const QPoint &at : {topLeft + QPoint(6, -3), topLeft + QPoint(6, -8) /* a menu bar may leave a few pixels under its items */,
                                     QPoint(topLeft.x() + 6, foot + 3), QPoint(right - 6, topLeft.y() - 3), QPoint(right - 6, foot + 3)}) {
                if ((button = buttonAt(at))) {
                    break;
                }
            }
            // A button of Qt Quick (System Settings' sidebar button opens a QMenu under itself): Breeze NG's Kirigami
            // plugin finds it (QuickBridge) and is told to draw it joined; the view it is in stands for it here
            if (!button && _helper->isAurora()) {
                if (QObject *quick = qApp->property("_breeze_ng_quick").value<QObject *>()) {
                    // (a few points over the menu's top corner, and under its foot for a menu that opens upwards: a round
                    // button may not reach the menu's very corner, and the menu may stand a pixel or two off)
                    // (and the same at its right corner. The view need not be a widget: in Plasma the popup the button is
                    // in is a window of Qt Quick, and no widget at all is there)
                    for (const QPoint &at : {topLeft + QPoint(6, -3), topLeft + QPoint(14, -3), topLeft + QPoint(10, -6), topLeft + QPoint(20, -8),
                                             QPoint(topLeft.x() + 6, foot + 3), QPoint(topLeft.x() + 14, foot + 6),
                                             QPoint(right - 6, topLeft.y() - 3), QPoint(right - 14, topLeft.y() - 3), QPoint(right - 10, topLeft.y() - 6),
                                             QPoint(right - 20, topLeft.y() - 8), QPoint(right - 6, foot + 3), QPoint(right - 14, foot + 6)}) {
                        QVariantList found;
                        if (QMetaObject::invokeMethod(quick, "ngButtonAt", Qt::DirectConnection, Q_RETURN_ARG(QVariantList, found), Q_ARG(QPoint, at)) && found.size() == 2) {
                            // (the button the menu is lined up with, on its left or right edge, before any other: the
                            // ☰ menu of Plasma's Bluetooth popup, narrower in English, had its left corner under the
                            // popup's back button, and joined that one, 2026-12-20)
                            const QRect rect = found.at(1).toRect();
                            const bool lined = qAbs(rect.left() - topLeft.x()) <= 2 || qAbs(rect.right() - right) <= 2;
                            if (!quickButton || lined) {
                                quickButton = found.at(0).value<QObject *>();
                                quickRect = rect;
                                button = QApplication::widgetAt(at); // (none in Plasma)
                            }
                            if (lined) {
                                break;
                            }
                        }
                    }
                }
            }
            if (debug) {
                const QWidget *at = QApplication::widgetAt(topLeft + QPoint(6, -3));
                qWarning("breeze-ng: popup shown at %d,%d size %dx%d; widget above: %s (%s); button: %s", topLeft.x(), topLeft.y(), popup->width(), popup->height(),
                         at ? at->metaObject()->className() : "none", at ? qPrintable(at->objectName()) : "", button ? button->metaObject()->className() : "none");
            }
        }
        if (!button && !quickButton) {
            return false;
        }
        // the popup must really sit against the button, within a couple of pixels, above or below it
        QRect buttonRect = quickButton ? quickRect : QRect(button->mapToGlobal(QPoint(0, 0)), button->size());
        if (auto menuBar = qobject_cast<QMenuBar *>(button)) {
            // a menu of the menu bar joins the open title: its rectangle, down to the bottom edge of the bar
            QAction *active = menuBar->activeAction();
            if (!active) {
                return false;
            }
            QRect item = menuBar->actionGeometry(active);
            menuBar->setProperty("_breeze_ng_joined_item", item);
            item.setBottom(menuBar->rect().bottom());
            buttonRect = QRect(menuBar->mapToGlobal(item.topLeft()), item.size());
            if (!menuBar->property("_breeze_ng_filtered").toBool()) {
                menuBar->setProperty("_breeze_ng_filtered", true);
                menuBar->installEventFilter(this);
            }
        }
        const int gapBelow = topLeft.y() - buttonRect.bottom(); // popup under the button
        const int gapAbove = buttonRect.top() - (topLeft.y() + popup->height()); // popup over the button
        Qt::Edge menuEdge;
        QString buttonSide;
        if (gapBelow >= -2 && gapBelow <= 4) {
            menuEdge = Qt::TopEdge;
            buttonSide = QStringLiteral("bottom");
        } else if (gapAbove >= -2 && gapAbove <= 4) {
            menuEdge = Qt::BottomEdge;
            buttonSide = QStringLiteral("top");
        } else {
            if (debug) {
                qWarning("breeze-ng: button rect %d,%d %dx%d, gaps %d / %d: not joined", buttonRect.x(), buttonRect.y(), buttonRect.width(), buttonRect.height(), gapBelow, gapAbove);
            }
            return false;
        }
        // (a menu narrower than its button: as wide as the button, so that the two are one shape; the button's
        // corner past the menu's edge stood out square)
        if (popup->width() < buttonRect.width()) {
            popup->resize(buttonRect.width(), popup->height());
        }
        popup->setProperty("_breeze_ng_joins", QVariant::fromValue(QPointer<QWidget>(button)));
        popup->setProperty("_breeze_ng_join_button", buttonRect);
        popup->setProperty("_breeze_ng_join_top", menuEdge == Qt::TopEdge);
        ngAnchorPopupToButton(popup, button, buttonRect, menuEdge == Qt::TopEdge);
        ngUpdateJoinSpan(popup);
        QColor outline;
        // (panels in relief: the menu's sheet is lighter at its top, Helper::renderMenuFrame; the button joined to it
        // takes that tone, or it read a step darker than the menu under it)
        const QColor sheet = _helper->panelReliefTop(_helper->menuSheet(popup->palette(), _helper->hasAlphaChannel(popup), &outline, true), menuEdge == Qt::BottomEdge);
        if (quickButton) {
            // (the button of Qt Quick is drawn by the style through its style item: told by the plugin, which draws it
            // again, Style::drawPanelButtonToolPrimitive. Let go when the menu hides)
            if (QObject *quick = qApp->property("_breeze_ng_quick").value<QObject *>()) {
                // (and the menu's edge, which the button carries on its sides and top: without it the menu's edge began
                // at the join and the menu read one pixel in from the button, on the light theme, 2026-12-20)
                // (the menu's own edge colour: the darker ink a button of widgets takes, below, read twice as dark as
                // the menu's edge here, 178 beside 221)
                const QColor edge = outline;
                QMetaObject::invokeMethod(quick, "ngMarkButton", Qt::DirectConnection, Q_ARG(QObject *, quickButton), Q_ARG(QString, buttonSide), Q_ARG(QColor, sheet),
                                          Q_ARG(QColor, edge));
            }
            popup->setProperty("_breeze_ng_quick_button", QVariant::fromValue(QPointer<QObject>(quickButton)));
            popup->setProperty("_breeze_ng_joins", QVariant());
            _shadowHelper->updateShadows(popup);
            return false;
        }
        button->setProperty(joinedProperty, buttonSide);
        // (a new opening: a release still waiting for the last menu's fade must not let go of this one)
        button->setProperty("_breeze_ng_join_round", button->property("_breeze_ng_join_round").toInt() + 1);
        button->setProperty("_breeze_ng_joined_fade", QVariant());
        // One opening for the button and its menu. KWin fades the menu in ("Fading popups", 150 ms at the normal
        // speed): the button takes the menu's sheet at the same pace, over the button as it was, while the corners on
        // the joined side go from round to square. (Its sheet came at once, whole, with the menu still nearly
        // invisible under it: a click on the button, then the menu, two movements)
        const qreal speed = KSharedConfig::openConfig(QStringLiteral("kdeglobals"))->group(QStringLiteral("KDE")).readEntry("AnimationDurationFactor", 1.0);
        const int fadeIn = StyleConfigData::animationsEnabled() ? qBound(0, qRound(150 * speed), 600) : 0;
        if (fadeIn > 0) {
            button->setProperty("_breeze_ng_join_corner", 1.0);
            button->setProperty("_breeze_ng_joined_fade", 0.0);
            const int openRound = button->property("_breeze_ng_join_round").toInt();
            QPointer<QWidget> opened(button);
            auto *square = new QVariantAnimation(button);
            square->setDuration(fadeIn);
            square->setStartValue(0.0);
            square->setEndValue(1.0);
            QObject::connect(square, &QVariantAnimation::valueChanged, button, [opened, openRound](const QVariant &value) {
                if (opened && opened->property("_breeze_ng_join_round").toInt() == openRound) {
                    const qreal t = value.toReal();
                    opened->setProperty("_breeze_ng_joined_fade", t); // (the menu's own opacity of the moment)
                    opened->setProperty("_breeze_ng_join_corner", 1.0 - t);
                    opened->update();
                }
            });
            QObject::connect(square, &QVariantAnimation::finished, button, [opened, openRound] {
                if (opened && opened->property("_breeze_ng_join_round").toInt() == openRound) {
                    opened->setProperty("_breeze_ng_joined_fade", QVariant());
                    opened->setProperty("_breeze_ng_join_corner", 0.0);
                    opened->update();
                }
            });
            square->start(QAbstractAnimation::DeleteWhenStopped);
        } else {
            button->setProperty("_breeze_ng_join_corner", 0.0);
        }
        button->setProperty("_breeze_ng_joined_bg", sheet);
        // (on Aurora's light frost the menu's edge is a white hairline, which a joined button on the frost did not
        // show: the button's open side read as no edge at all. There a faint edge of ink, as the menu's shadow draws it)
        // (2026-12-03: for a solid joined menu too. Its plain edge of ink lies on its shadow and reads about twice as
        // dark as the same edge round the button: 161 beside 196, measured)
        if (_helper->isAurora() && !_helper->isDark(popup->palette())) {
            outline = _helper->alphaColor(_helper->ink(popup->palette()), 0.34); // (as dark as the menu's edge with its shadow, also on the darker glass of a menu bar)
        }
        button->setProperty("_breeze_ng_joined_edge", outline);
        button->update();
        _shadowHelper->updateShadows(popup); // no shadow on the joined side
    } else if (event->type() == QEvent::Move && (popup->property("_breeze_ng_joins").isValid() || popup->property("_breeze_ng_quick_button").isValid())) {
        // on Wayland the compositor has the last word on where a popup goes: it slides a menu that would leave the
        // screen (the menu of a button at the right edge of a window) after Qt placed it. The span follows.
        ngUpdateJoinSpan(popup);
        _shadowHelper->updateShadows(popup);
        popup->update();
    } else if (event->type() == QEvent::Hide) {
        if (popup->property("_breeze_ng_quick_button").isValid()) {
            // (the button told to let go if it is still there; the popup's own state cleared either way)
            QObject *quickButton = popup->property("_breeze_ng_quick_button").value<QPointer<QObject>>();
            QObject *quick = qApp->property("_breeze_ng_quick").value<QObject *>();
            if (quickButton && quick) {
                QMetaObject::invokeMethod(quick, "ngMarkButton", Qt::DirectConnection, Q_ARG(QObject *, quickButton), Q_ARG(QString, QString()), Q_ARG(QColor, QColor()));
            }
            popup->setProperty("_breeze_ng_quick_button", QVariant());
            popup->setProperty("_breeze_ng_join_span", QVariant());
            popup->setProperty("_breeze_ng_join_button", QVariant());
            popup->setProperty("_breeze_ng_join_top", QVariant());
            if (QWindow *handle = popup->windowHandle(); handle && handle->property("_breeze_ng_anchored").toBool()) {
                handle->setProperty("_q_waylandPopupAnchorRect", QVariant());
                handle->setProperty("_q_waylandPopupAnchor", QVariant());
                handle->setProperty("_q_waylandPopupGravity", QVariant());
                handle->setProperty("_breeze_ng_anchored", QVariant());
            }
            _shadowHelper->updateShadows(popup);
        }
        const QVariant joins = popup->property("_breeze_ng_joins");
        if (joins.isValid()) {
            if (QWidget *button = joins.value<QPointer<QWidget>>()) {
                // the button lets go of the menu when the menu is gone: KWin fades a closing popup out (its "Fading
                // popups", 600 ms at the normal speed), and a button let go at once showed the menu fading with its
                // corner cut, joined to nothing. A new opening meanwhile keeps the button joined (the counter)
                const int round = button->property("_breeze_ng_join_round").toInt() + 1;
                button->setProperty("_breeze_ng_join_round", round);
                const qreal factor = KSharedConfig::openConfig(QStringLiteral("kdeglobals"))->group(QStringLiteral("KDE")).readEntry("AnimationDurationFactor", 1.0);
                const int fadeOut = StyleConfigData::animationsEnabled() ? qBound(0, qRound(600 * factor), 1500) : 0;
                QPointer<QWidget> guard(button);
                // (the fade runs on the button: the style may be gone, a change of style, before it ends)
                QPointer<QObject> self(this);
                auto release = [this, self, guard, round] {
                    QWidget *button = guard.data();
                    if (!self || !button || button->property("_breeze_ng_join_round").toInt() != round) {
                        return;
                    }
                    button->setProperty(joinedProperty, QVariant());
                    button->setProperty("_breeze_ng_join_corner", QVariant());
                    button->setProperty("_breeze_ng_joined_bg", QVariant());
                    button->setProperty("_breeze_ng_joined_edge", QVariant());
                    button->setProperty("_breeze_ng_joined_item", QVariant());
                    // while the popup was open the button counted as pressed; drop that at once, or the hover tone
                    // would fade out over the button as if the pointer had just left it
                    _animations->widgetStateEngine().snap(button, AnimationHover, false);
                    _animations->widgetStateEngine().snap(button, AnimationFocus, false);
                    _animations->widgetStateEngine().snap(button, AnimationPressed, false);
                    button->update();
                };
                if (fadeOut > 0) {
                    // the joined shape fades as the menu does: opacity (1 - t)^4, KWin's OutQuart
                    auto *fade = new QVariantAnimation(button);
                    fade->setDuration(fadeOut);
                    fade->setStartValue(0.0);
                    fade->setEndValue(1.0);
                    QObject::connect(fade, &QVariantAnimation::valueChanged, button, [guard, round](const QVariant &value) {
                        if (!guard || guard->property("_breeze_ng_join_round").toInt() != round) {
                            return;
                        }
                        const qreal t = value.toReal();
                        const qreal opacity = std::pow(1.0 - t, 4.0);
                        guard->setProperty("_breeze_ng_joined_fade", opacity);
                        guard->setProperty("_breeze_ng_join_corner", 1.0 - opacity); // (the corners round off as the menu goes)
                        guard->update();
                    });
                    QObject::connect(fade, &QVariantAnimation::finished, button, [release, guard] {
                        if (guard) {
                            guard->setProperty("_breeze_ng_joined_fade", QVariant());
                        }
                        release();
                    });
                    fade->start(QAbstractAnimation::DeleteWhenStopped);
                } else {
                    release();
                }
            }
            popup->setProperty("_breeze_ng_joins", QVariant());
            popup->setProperty("_breeze_ng_join_span", QVariant());
            popup->setProperty("_breeze_ng_join_button", QVariant());
            popup->setProperty("_breeze_ng_join_top", QVariant());
            if (QWindow *handle = popup->windowHandle(); handle && handle->property("_breeze_ng_anchored").toBool()) {
                // the next opening may not join a button: let Qt place it its own way again
                handle->setProperty("_q_waylandPopupAnchorRect", QVariant());
                handle->setProperty("_q_waylandPopupAnchor", QVariant());
                handle->setProperty("_q_waylandPopupGravity", QVariant());
                handle->setProperty("_breeze_ng_anchored", QVariant());
            }
            _shadowHelper->updateShadows(popup);
        }
    }
    return false;
}

//____________________________________________________________________________
// Breeze NG: on Wayland Qt describes where a menu goes as a 1x1 point next to the requested position, and with the
// window margins it applies the menu of a button lands one pixel to the right of it (Qt 6.11, KWin 6.8): the outline
// of a joined menu then steps off the button's. Qt reads the anchor from a few window properties instead when they
// are set; given the button's own rectangle, the compositor lines the menu up with it exactly. Set at the Show event,
// which Qt sends before it maps the popup. The flip and slide on the screen's edges stay Qt's.
void Style::ngAnchorPopupToButton(QWidget *popup, QWidget *button, const QRect &buttonGlobal, bool below) const
{
    if (!QGuiApplication::platformName().startsWith(QLatin1String("wayland"))) {
        return;
    }
    QWindow *handle = popup->windowHandle();
    // (no widget for a button of Qt Quick in a window of Qt Quick, Plasma's popups: that window, the menu's parent)
    QWidget *parentWidget = button ? button->window() : nullptr;
    QWindow *parentWindow = parentWidget ? parentWidget->windowHandle() : (handle ? handle->transientParent() : nullptr);
    if (!handle || !parentWindow) {
        return;
    }
    QRect anchorRect(parentWidget ? parentWidget->mapFromGlobal(buttonGlobal.topLeft()) : parentWindow->mapFromGlobal(buttonGlobal.topLeft()), buttonGlobal.size());
    // with a fractional scale (125%...) the edge of the button falls inside a screen pixel, and the menu placed right
    // under it left a thin line of whatever is behind between the two: the menu overlaps the button by one pixel
    // (the same sheet: the seam is not seen)
    if (const qreal dpr = parentWindow->devicePixelRatio(); !qFuzzyCompare(dpr, std::round(dpr)) && anchorRect.height() > 2) {
        if (below) {
            anchorRect.setBottom(anchorRect.bottom() - 1);
        } else {
            anchorRect.setTop(anchorRect.top() + 1);
        }
    }
    // the side of the button the menu starts from: its left edge, or its right edge for a menu lined up on that side
    const bool fromRight = popup->x() != buttonGlobal.left() && popup->geometry().right() == buttonGlobal.right();
    const Qt::Edges vertical = below ? Qt::BottomEdge : Qt::TopEdge;
    handle->setProperty("_q_waylandPopupAnchorRect", anchorRect);
    handle->setProperty("_q_waylandPopupAnchor", QVariant::fromValue(Qt::Edges(vertical | (fromRight ? Qt::RightEdge : Qt::LeftEdge))));
    handle->setProperty("_q_waylandPopupGravity", QVariant::fromValue(Qt::Edges(vertical | (fromRight ? Qt::LeftEdge : Qt::RightEdge))));
    handle->setProperty("_breeze_ng_anchored", true);
}

//____________________________________________________________________________
// Breeze NG: where the joined button sits along the popup's edge, in the popup's coordinates, from where the popup
// is now: on the top (y 0) or bottom (y 1) side
void Style::ngUpdateJoinSpan(QWidget *popup) const
{
    const QRect buttonRect = popup->property("_breeze_ng_join_button").toRect();
    if (!buttonRect.isValid()) {
        return;
    }
    const QPoint topLeft = popup->pos();
    const int x1 = qMax(0, buttonRect.left() - topLeft.x());
    const int x2 = qMin(popup->width() - 1, buttonRect.right() - topLeft.x());
    if (x2 < x1) {
        popup->setProperty("_breeze_ng_join_span", QVariant()); // slid away from the button entirely: a plain menu
        return;
    }
    const QRect span(x1, popup->property("_breeze_ng_join_top").toBool() ? 0 : 1, x2 - x1 + 1, 1);
    if (popup->property("_breeze_ng_join_span").toRect() != span) {
        popup->setProperty("_breeze_ng_join_span", span);
        _blurHelper->update(popup); // (the blur follows the square corners of the join: Helper::menuFrameRegion)
        if (_helper->isGlass() && qobject_cast<QMenu *>(popup)) {
            _blurHelper->registerWidget(popup); // the blurred shape follows: its corner under the button is square
        }
    }
}

//____________________________________________________________________________
// Breeze NG: the panel of a popup, menu or combo list, and the trimming that joins it to its button
void Style::ngRenderPopupPanel(QPainter *painter, const QRect &rect, const QPalette &palette, bool hasAlpha, const QWidget *widget) const
{
    const auto seamlessEdges = _helper->menuSeamlessEdges(widget);
    const QRect joinSpan = widget ? widget->property("_breeze_ng_join_span").toRect() : QRect();
    QColor outline;
    const QColor background = _helper->menuSheet(palette, hasAlpha, &outline, joinSpan.isValid());
    if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG")) {
        qWarning("breeze-ng: popup panel paint, alpha %d, span %d,%d %dx%d, background alpha %d, opacity setting %d", hasAlpha, joinSpan.x(), joinSpan.y(), joinSpan.width(), joinSpan.height(), background.alpha(), StyleConfigData::menuOpacity());
    }

    painter->save();
    const auto mode = painter->compositionMode();
    // (joined to a button: the edge over the sheet, as the button's is. See Helper::renderMenuFrame)
    _helper->renderMenuFrame(painter, rect, background, outline, hasAlpha, seamlessEdges, joinSpan.isValid());

    // (2026-12-01: the edge along the button's side was taken off for an evening and put back the same night, darker:
    // see Helper::menuSheet)
    if (joinSpan.isValid()) {
        // the button continues the panel: no outline under it, and a square corner if it sits on one
        const int radius = Metrics::Menu_Radius + 2;
        const bool top = joinSpan.y() <= 0;
        painter->setRenderHint(QPainter::Antialiasing, false);
        painter->setPen(Qt::NoPen);
        // (with the panels in relief, the tone of the menu's top there and of the button: the plain sheet left a darker
        // band between the two, "si vede un rettangolo più scuro tra pulsante e menu", 2026-12-19)
        painter->setBrush(_helper->panelReliefTop(background, !top));
        if (background.alpha() < 255) {
            painter->setCompositionMode(QPainter::CompositionMode_Source); // a see-through sheet: replace, do not add to the frame's
        }
        const int y = top ? rect.top() : rect.bottom() - 1;
        // the outline stays under the two side lines of the button (one pixel at each end of the span): when the
        // popup is wider than the button or shifted, its edge then meets the button's sides without a break
        painter->drawRect(QRect(joinSpan.left() + 1, y, qMax(1, joinSpan.width() - 2), 2));
        // a corner under the button becomes square, and the side outline runs straight up to the button
        if (hasAlpha) {
            // a see-through sheet: the corner is the frame itself again, drawn by the same code with its top (and the
            // side towards the button) left open, so that the side line is the same antialiased stroke over half a pixel
            // of sheet as the rest of the edge. A plain line laid there came out lighter than the edge below it
            auto openCorner = [&](const QRect &corner, Qt::Edges open) {
                painter->save();
                painter->setCompositionMode(QPainter::CompositionMode_Source);
                painter->fillRect(corner, Qt::transparent);
                painter->setCompositionMode(mode);
                _helper->renderMenuFrame(painter, corner, background, outline, true, open, true, QRectF(rect));
                painter->restore();
            };
            const int cornerY = top ? rect.top() : rect.bottom() - radius + 1;
            if (joinSpan.left() <= rect.left() + radius) {
                openCorner(QRect(rect.left(), cornerY, radius, radius), Qt::TopEdge | Qt::RightEdge | Qt::BottomEdge);
            }
            if (joinSpan.right() >= rect.right() - radius) {
                openCorner(QRect(rect.right() - radius + 1, cornerY, radius, radius), Qt::TopEdge | Qt::LeftEdge | Qt::BottomEdge);
            }
        } else {
            const int cornerTop = top ? rect.top() : rect.bottom() - radius;
            const QColor sideLine = KColorUtils::overlayColors(background, outline);
            if (joinSpan.left() <= rect.left() + radius) {
                painter->drawRect(QRect(rect.left(), cornerTop, radius, radius));
                painter->fillRect(QRect(rect.left(), cornerTop, 1, radius), sideLine);
            }
            if (joinSpan.right() >= rect.right() - radius) {
                painter->drawRect(QRect(rect.right() - radius, cornerTop, radius + 1, radius));
                painter->fillRect(QRect(rect.right(), cornerTop, 1, radius), sideLine);
            }
        }
    }

    painter->restore();
}

//____________________________________________________________________________
// Aurora: a docked panel whose title Qt draws (no title bar widget of the application's, horizontal) has it inside
// the card its content stands on (eventFilterDockWidget, drawDockWidgetTitleControl)
static bool ngDockTitleInCard(const QDockWidget *dockWidget)
{
    return dockWidget && !dockWidget->isFloating() && !dockWidget->titleBarWidget() && !(dockWidget->features() & QDockWidget::DockWidgetVerticalTitleBar)
        && dockWidget->window() && dockWidget->window()->property("_breeze_ng_glass").toBool() && dockWidget->widget()
        && !dockWidget->widget()->inherits("KFilePlacesView");
}

bool Style::eventFilterDockWidget(QDockWidget *dockWidget, QEvent *event)
{
    // Breeze NG Glass: inside a translucent window the dock area is not cleared before its children repaint, so
    // translucent paints would pile up (a 16 % selection turning white). Lay a fresh sheet under it every time.
    if (event->type() == QEvent::Paint && !dockWidget->isFloating() && dockWidget->window() && dockWidget->window()->property("_breeze_ng_glass").toBool()) {
        QPainter painter(dockWidget);
        painter.setClipRegion(static_cast<QPaintEvent *>(event)->region());
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.fillRect(dockWidget->rect(), _helper->alphaColor(dockWidget->palette().color(QPalette::Window), _helper->windowSheetAlpha()));
        if (_helper->isAurora()) {
            painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
            _helper->renderAuroraLights(&painter, QRectF(dockWidget->mapFrom(dockWidget->window(), QPoint(0, 0)), dockWidget->window()->size()), dockWidget->palette(), _helper->windowActive(dockWidget), _helper->alphaColor(dockWidget->palette().color(QPalette::Window), _helper->windowSheetAlpha()));
        }
        painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
        // Aurora, the controls of 2026-11-24: the content of a docked panel (Places, a sidebar) stands on a card, a
        // different tone from the window, as Dolphin NG's sidebar (it stood on the bare glass)
        // (not under a panel of Dolphin NG, which lays its own card: the two came out as a double white edge)
        if (_helper->isAurora() && dockWidget->widget() && dockWidget->widget()->isVisible() && !dockWidget->widget()->inherits("KFilePlacesView")
            && !dockWidget->inherits("DolphinDockWidget")) {
            QRectF card = QRectF(dockWidget->widget()->geometry()).adjusted(-2, -2, 2, 2);
            // the panel's own title ("Places") inside the card, as a group's title in its card (it stood above the
            // card, on the bare glass); a title bar of the application's own stays outside
            if (ngDockTitleInCard(dockWidget)) {
                card.setTop(0);
                // (its float and close buttons, which Qt lays flush with the panel's edge: in from the card's edge)
                const auto buttons = dockWidget->findChildren<QAbstractButton *>(Qt::FindDirectChildrenOnly);
                int right = 0;
                for (const QAbstractButton *button : buttons) {
                    if (button->isVisible() && button->objectName().startsWith(QLatin1String("qt_dockwidget_"))) {
                        right = qMax(right, button->geometry().right());
                    }
                }
                const int shift = right - (dockWidget->width() - 14);
                if (right > 0 && shift > 0) {
                    for (QAbstractButton *button : buttons) {
                        if (button->objectName().startsWith(QLatin1String("qt_dockwidget_"))) {
                            button->move(button->x() - shift, button->y());
                        }
                    }
                }
            }
            _helper->renderAuroraSideCard(&painter, card, dockWidget->palette(), _helper->sideCardEdges(dockWidget, card));
        }
        _helper->cutCorners(&painter, dockWidget); // (a window that rounds its own corners: the dock reaches into one)
        return false;
    }

    if (event->type() == QEvent::Paint && dockWidget->isFloating()) {
        // create painter and clip
        QPainter painter(dockWidget);
        QPaintEvent *paintEvent = static_cast<QPaintEvent *>(event);
        painter.setClipRegion(paintEvent->region());

        // store palette and set colors
        const auto &palette(dockWidget->palette());
        const auto background(_helper->frameBackgroundColor(palette));
        const auto outline(_helper->frameOutlineColor(palette));

        // store rect
        const auto rect(dockWidget->rect());

        // render
        _helper->renderMenuFrame(&painter, rect, background, outline, false);
    }

    return false;
}

//____________________________________________________________________________
bool Style::eventFilterMdiSubWindow(QMdiSubWindow *subWindow, QEvent *event)
{
    if (event->type() == QEvent::Paint) {
        QPainter painter(subWindow);
        QPaintEvent *paintEvent(static_cast<QPaintEvent *>(event));
        painter.setClipRegion(paintEvent->region());

        const auto rect(subWindow->rect());
        const auto background(subWindow->palette().color(QPalette::Window));

        if (subWindow->isMaximized()) {
            // full painting
            painter.setPen(Qt::NoPen);
            painter.setBrush(background);
            painter.drawRect(rect);

        } else {
            // framed painting
            _helper->renderMenuFrame(&painter, rect, background, QColor());
        }
    }

    // continue with normal painting
    return false;
}

//____________________________________________________________________________
bool Style::eventFilterCommandLinkButton(QCommandLinkButton *button, QEvent *event)
{
    if (event->type() == QEvent::Paint) {
        // painter
        QPainter painter(button);
        painter.setClipRegion(static_cast<QPaintEvent *>(event)->region());

        const bool isFlat = false;

        // option
        QStyleOptionButton option;
        option.initFrom(button);
        option.features |= QStyleOptionButton::CommandLinkButton;
        if (isFlat) {
            option.features |= QStyleOptionButton::Flat;
        }
        option.text = QString();
        option.icon = QIcon();

        if (button->isChecked()) {
            option.state |= State_On;
        }
        if (button->isDown()) {
            option.state |= State_Sunken;
        }

        // frame
        drawControl(QStyle::CE_PushButton, &option, &painter, button);

        // offset
        const int margin(Metrics::Button_MarginWidth + Metrics::Frame_FrameWidth);
        QPoint offset(margin, margin);

        // state
        const State &state(option.state);
        const bool enabled(state & State_Enabled);

        // icon
        if (!button->icon().isNull()) {
            const auto pixmapSize(button->icon().actualSize(button->iconSize()));
            const QRect pixmapRect(QPoint(offset.x(), button->description().isEmpty() ? (button->height() - pixmapSize.height()) / 2 : offset.y()), pixmapSize);
            const qreal dpr = painter.device() ? painter.device()->devicePixelRatioF() : qApp->devicePixelRatio();
            const QPixmap pixmap(_helper->coloredIcon(button->icon(),
                                                      button->palette(),
                                                      pixmapSize,
                                                      dpr,
                                                      enabled ? QIcon::Normal : QIcon::Disabled,
                                                      button->isChecked() ? QIcon::On : QIcon::Off));
            drawItemPixmap(&painter, pixmapRect, Qt::AlignCenter, pixmap);

            offset.rx() += pixmapSize.width() + Metrics::Button_ItemSpacing;
        }

        // text rect
        QRect textRect(offset, QSize(button->size().width() - offset.x() - margin, button->size().height() - 2 * margin));
        const QPalette::ColorRole textRole = QPalette::ButtonText;
        if (!button->text().isEmpty()) {
            QFont font(button->font());
            font.setBold(true);
            painter.setFont(font);
            if (button->description().isEmpty()) {
                drawItemText(&painter, textRect, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextHideMnemonic, button->palette(), enabled, button->text(), textRole);

            } else {
                drawItemText(&painter, textRect, Qt::AlignLeft | Qt::AlignTop | Qt::TextHideMnemonic, button->palette(), enabled, button->text(), textRole);
                textRect.setTop(textRect.top() + QFontMetrics(font).height());
            }

            painter.setFont(button->font());
        }

        if (!button->description().isEmpty()) {
            drawItemText(&painter, textRect, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, button->palette(), enabled, button->description(), textRole);
        }

        return true;
    }

    // continue with normal painting
    return false;
}

//_____________________________________________________________________
void Style::configurationChanged()
{
    // reload
    StyleConfigData::self()->load();

    // reload configuration
    loadConfiguration();
}

//_____________________________________________________________________
void Style::loadGlobalAnimationSettings()
{
    KSharedConfig::Ptr config = KSharedConfig::openConfig();
    const KConfigGroup cg(config, QStringLiteral("KDE"));

    // Don't override if it isn't set by the user
    if (!cg.hasKey("AnimationDurationFactor")) {
        return;
    }

    const int animationsDuration = cg.readEntry("AnimationDurationFactor", StyleConfigData::animationsDuration() / 100.0f) * 100;
    if (animationsDuration > 0) {
        StyleConfigData::setAnimationsDuration(animationsDuration);
        StyleConfigData::setAnimationsEnabled(true);
    } else {
        StyleConfigData::setAnimationsEnabled(false);
    }
}

//_____________________________________________________________________
void Style::globalConfigurationChanged(int type, int arg)
{
    Q_UNUSED(arg);

    // 3 == SettingsChanged, which is manually redefined in
    // plasma-integration/src/platformtheme/khintssettings.h and fetched
    // from KGlobalConfig in kdelibs4support in plasma-desktop/kcms/*,
    // seems to be agreed on by everything in plasma is what sets the
    // animation duration
    if (type != 3) {
        return;
    }

    // Reload the new values
    loadGlobalAnimationSettings();

    // reinitialize engines
    _animations->setupEngines();
}

//____________________________________________________________________
QIcon Style::standardIconImplementation(StandardPixmap standardPixmap, const QStyleOption *option, const QWidget *widget) const
{
    // lookup cache
    if (_iconCache.contains(standardPixmap)) {
        return _iconCache.value(standardPixmap);
    }

    QIcon icon;
    switch (standardPixmap) {
    case SP_TitleBarNormalButton:
    case SP_TitleBarMinButton:
    case SP_TitleBarMaxButton:
    case SP_TitleBarCloseButton:
    case SP_DockWidgetCloseButton:
        icon = titleBarButtonIcon(standardPixmap, option, widget);
        break;

    case SP_ToolBarHorizontalExtensionButton:
    case SP_ToolBarVerticalExtensionButton:
        icon = toolBarExtensionIcon(standardPixmap, option, widget);
        break;

    default:
        break;
    }

    if (icon.isNull()) {
        // do not cache parent style icon, since it may change at runtime
        return ParentStyleClass::standardIcon(standardPixmap, option, widget);

    } else {
        const_cast<IconCache *>(&_iconCache)->insert(standardPixmap, icon);
        return icon;
    }
}

//_____________________________________________________________________
void Style::loadConfiguration()
{
    // load helper configuration
    _helper->loadConfig();
    _ownGlass->setOn(_helper->isAurora()); // Breeze NG

    loadGlobalAnimationSettings();

    // reinitialize engines
    _animations->setupEngines();
    _windowManager->initialize();

    // mnemonics
    _mnemonics->setMode(StyleConfigData::mnemonicsMode());

    // splitter proxy
    _splitterFactory->setEnabled(StyleConfigData::splitterProxyEnabled());

    // reset shadow tiles
    _shadowHelper->loadConfig();

    // set mdiwindow factory shadow tiles
    _mdiWindowShadowFactory->setShadowHelper(_shadowHelper.get());

    // clear icon cache
    _iconCache.clear();

    // scrollbar buttons
    switch (StyleConfigData::scrollBarAddLineButtons()) {
    case 0:
        _addLineButtons = NoButton;
        break;
    case 1:
        _addLineButtons = SingleButton;
        break;

    default:
    case 2:
        _addLineButtons = DoubleButton;
        break;
    }

    switch (StyleConfigData::scrollBarSubLineButtons()) {
    case 0:
        _subLineButtons = NoButton;
        break;
    case 1:
        _subLineButtons = SingleButton;
        break;

    default:
    case 2:
        _subLineButtons = DoubleButton;
        break;
    }

    // frame focus
    if (StyleConfigData::viewDrawFocusIndicator()) {
        _frameFocusPrimitive = &Style::drawFrameFocusRectPrimitive;
    } else {
        _frameFocusPrimitive = &Style::emptyPrimitive;
    }

    // widget explorer
    _widgetExplorer->setEnabled(StyleConfigData::widgetExplorerEnabled());
    _widgetExplorer->setDrawWidgetRects(StyleConfigData::drawWidgetRects());

    // Breeze NG: what is open shows the new settings at once (opacity, veils, lights, selections): the values were
    // read again above, but the windows kept what they had painted until something repainted them by chance. A
    // moment later, so that every window has had the change too.
    // The titles (AccentText) are laid in when a label is polished: the labels already open take the option again
    // (the size of check boxes, when it changed: the buttons keep the size they worked out until their style changes, and
    // one laid out with a smaller box cut its label)
    const int box = checkBoxSize();
    const bool resized = _checkBoxSize > 0 && _checkBoxSize != box;
    _checkBoxSize = box;
    QTimer::singleShot(0, this, [this, resized] {
        const auto widgets = QApplication::topLevelWidgets();
        for (QWidget *widget : widgets) {
            const auto labels = widget->findChildren<QLabel *>();
            for (QLabel *label : labels) {
                ngAccentTitle(label, *_helper);
            }
            if (widget->isVisible()) {
                widget->update();
                const auto children = widget->findChildren<QWidget *>();
                for (QWidget *child : children) {
                    child->update();
                }
            }
            if (resized) {
                const auto buttons = widget->findChildren<QAbstractButton *>();
                for (QAbstractButton *button : buttons) {
                    if (qobject_cast<QCheckBox *>(button) || qobject_cast<QRadioButton *>(button)) {
                        QEvent changed(QEvent::StyleChange);
                        QApplication::sendEvent(button, &changed);
                        button->updateGeometry();
                    }
                }
            }
        }
    });
}

//___________________________________________________________________________________________________________________
QRect Style::pushButtonContentsRect(const QStyleOption *option, const QWidget *) const
{
    return insideMargin(option->rect, Metrics::Frame_FrameWidth);
}

//___________________________________________________________________________________________________________________
QRect Style::checkBoxContentsRect(const QStyleOption *option, const QWidget *) const
{
    return visualRect(option, option->rect.adjusted(checkBoxSize() + Metrics::CheckBox_ItemSpacing, 0, 0, 0));
}

//___________________________________________________________________________________________________________________
QRect Style::lineEditContentsRect(const QStyleOption *option, const QWidget *widget) const
{
    // cast option and check
    const auto frameOption(qstyleoption_cast<const QStyleOptionFrame *>(option));
    if (!frameOption) {
        return option->rect;
    }

    // check flatness
    const bool flat(frameOption->lineWidth == 0);
    if (flat) {
        return option->rect;
    }

    // copy rect and take out margins
    auto rect(option->rect);

    // take out margins if there is enough room
    const int frameWidth(pixelMetric(PM_DefaultFrameWidth, option, widget));
    if (rect.height() >= option->fontMetrics.height() + 2 * frameWidth) {
        // (Aurora: the field is a pill, its text keeps clear of the round ends)
        return _helper->isAurora() ? insideMargin(rect, frameWidth).adjusted(Metrics::NgPillInset, 0, -Metrics::NgPillInset, 0) : insideMargin(rect, frameWidth);
    } else {
        return rect;
    }
}

//___________________________________________________________________________________________________________________
QRect Style::progressBarGrooveRect(const QStyleOption *option, const QWidget *widget) const
{
    // cast option and check
    const auto progressBarOption(qstyleoption_cast<const QStyleOptionProgressBar *>(option));
    if (!progressBarOption) {
        return option->rect;
    }

    // get flags and orientation
    const bool textVisible(progressBarOption->textVisible);
    const bool busy(progressBarOption->minimum == 0 && progressBarOption->maximum == 0);
    const bool horizontal(BreezePrivate::isProgressBarHorizontal(progressBarOption));

    // copy rectangle and adjust
    auto rect(option->rect);
    const int progressThickness = _helper->isAurora() ? Metrics::ProgressBar_AuroraThickness : Metrics::ProgressBar_Thickness;
    const int frameWidth(pixelMetric(PM_DefaultFrameWidth, option, widget));
    if (horizontal) {
        rect = insideMargin(rect, frameWidth, 0);
    } else {
        rect = insideMargin(rect, 0, frameWidth);
    }

    if (textVisible && !busy && horizontal) {
        auto textRect(subElementRect(SE_ProgressBarLabel, option, widget));
        textRect = visualRect(option, textRect);
        rect.setRight(textRect.left() - Metrics::ProgressBar_ItemSpacing - 1);
        rect = visualRect(option, rect);
        rect = centerRect(rect, rect.width(), progressThickness);

    } else if (horizontal) {
        rect = centerRect(rect, rect.width(), progressThickness);

    } else {
        rect = centerRect(rect, progressThickness, rect.height());
    }

    return rect;
}

//___________________________________________________________________________________________________________________
QRect Style::progressBarContentsRect(const QStyleOption *option, const QWidget *widget) const
{
    // cast option and check
    const auto progressBarOption(qstyleoption_cast<const QStyleOptionProgressBar *>(option));
    if (!progressBarOption) {
        return QRect();
    }

    // get groove rect
    const auto rect(progressBarGrooveRect(option, widget));

    // in busy mode, grooveRect is used
    const bool busy(progressBarOption->minimum == 0 && progressBarOption->maximum == 0);
    if (busy) {
        return rect;
    }

    // get orientation
    const bool horizontal(BreezePrivate::isProgressBarHorizontal(progressBarOption));

    // check inverted appearance
    bool reverse = (horizontal && (option->direction == Qt::RightToLeft)) || !horizontal;
    if (progressBarOption->invertedAppearance) {
        reverse = !reverse;
    }

    // get progress and steps
    const int progress(progressBarOption->progress - progressBarOption->minimum);
    const int steps(qMax(progressBarOption->maximum - progressBarOption->minimum, 1));

    // Calculate width fraction
    const qreal position = qreal(progress) / qreal(steps);

    // convert the pixel width
    const int indicatorSize(position * (horizontal ? rect.width() : rect.height()));

    QRect indicatorRect;
    if (horizontal) {
        indicatorRect = QRect(rect.left() + (reverse ? rect.width() - indicatorSize : 0), rect.y(), indicatorSize, rect.height());
    } else {
        indicatorRect = QRect(rect.x(), reverse ? rect.top() : (rect.bottom() - indicatorSize + 1), rect.width(), indicatorSize);
    }

    return indicatorRect;
}

//___________________________________________________________________________________________________________________
QRect Style::frameContentsRect(const QStyleOption *option, const QWidget *widget) const
{
    if (widget) {
        const auto borders = widget->property(PropertyNames::bordersSides);
        if (borders.isValid() && borders.canConvert<Qt::Edges>()) {
            const auto value = borders.value<Qt::Edges>();
            auto rect = option->rect;

            if ((value & Qt::LeftEdge && widget->layoutDirection() == Qt::LeftToRight)
                || (value & Qt::RightEdge && widget->layoutDirection() == Qt::RightToLeft)) {
                rect.adjust(1, 0, 0, 0);
            }
            if ((value & Qt::RightEdge && widget->layoutDirection() == Qt::LeftToRight)
                || (value & Qt::LeftEdge && widget->layoutDirection() == Qt::RightToLeft)) {
                rect.adjust(0, 0, -1, 0);
            }
            if (value & Qt::TopEdge) {
                rect.adjust(0, 1, 0, 0);
            }
            if (value & Qt::BottomEdge) {
                rect.adjust(0, 0, 0, -1);
            }

            return rect;
        }
    }

    if (!StyleConfigData::sidePanelDrawFrame() && qobject_cast<const QAbstractScrollArea *>(widget)
        && widget->property(PropertyNames::sidePanelView).toBool()) {
        // adjust margins for sidepanel widgets
        return option->rect.adjusted(0, 0, -1, 0);

    } else {
        // base class implementation
        return ParentStyleClass::subElementRect(SE_FrameContents, option, widget);
    }
}

//___________________________________________________________________________________________________________________
QRect Style::progressBarLabelRect(const QStyleOption *option, const QWidget *) const
{
    // cast option and check
    const auto progressBarOption(qstyleoption_cast<const QStyleOptionProgressBar *>(option));
    if (!progressBarOption) {
        return QRect();
    }

    // get flags and check
    const bool textVisible(progressBarOption->textVisible);
    const bool busy(progressBarOption->minimum == 0 && progressBarOption->maximum == 0);
    if (!textVisible || busy) {
        return QRect();
    }

    // get direction and check
    const bool horizontal(BreezePrivate::isProgressBarHorizontal(progressBarOption));
    if (!horizontal) {
        return QRect();
    }

    int textWidth = qMax(option->fontMetrics.size(_mnemonics->textFlags(), progressBarOption->text).width(),
                         option->fontMetrics.size(_mnemonics->textFlags(), QStringLiteral("100%")).width());

    auto rect(insideMargin(option->rect, Metrics::Frame_FrameWidth, 0));
    rect.setLeft(rect.right() - textWidth + 1);
    rect = visualRect(option, rect);

    return rect;
}

//___________________________________________________________________________________________________________________
QRect Style::headerArrowRect(const QStyleOption *option, const QWidget *) const
{
    // cast option and check
    const auto headerOption(qstyleoption_cast<const QStyleOptionHeader *>(option));
    if (!headerOption) {
        return option->rect;
    }

    // check if arrow is necessary
    if (headerOption->sortIndicator == QStyleOptionHeader::None) {
        return QRect();
    }

    auto arrowRect(insideMargin(option->rect, Metrics::Header_MarginWidth));
    arrowRect.setLeft(arrowRect.right() - Metrics::Header_ArrowSize + 1);

    return visualRect(option, arrowRect);
}

//___________________________________________________________________________________________________________________
QRect Style::headerLabelRect(const QStyleOption *option, const QWidget *) const
{
    // cast option and check
    const auto headerOption(qstyleoption_cast<const QStyleOptionHeader *>(option));
    if (!headerOption) {
        return option->rect;
    }

    // check if arrow is necessary
    auto labelRect(insideMargin(option->rect, Metrics::Header_MarginWidth, 0));
    if (headerOption->sortIndicator == QStyleOptionHeader::None) {
        return labelRect;
    }

    labelRect.adjust(0, 0, -Metrics::Header_ArrowSize - Metrics::Header_ItemSpacing, 0);
    return visualRect(option, labelRect);
}

//____________________________________________________________________
QRect Style::tabBarTabLeftButtonRect(const QStyleOption *option, const QWidget *) const
{
    // cast option and check
    const auto tabOption(qstyleoption_cast<const QStyleOptionTab *>(option));
    if (!tabOption || tabOption->leftButtonSize.isEmpty()) {
        return QRect();
    }

    const auto rect(option->rect);
    const QSize size(tabOption->leftButtonSize);
    QRect buttonRect(QPoint(0, 0), size);

    // vertical positioning
    switch (tabOption->shape) {
    case QTabBar::RoundedNorth:
    case QTabBar::TriangularNorth:

    case QTabBar::RoundedSouth:
    case QTabBar::TriangularSouth:
        buttonRect.moveLeft(rect.left() + Metrics::TabBar_TabMarginWidth);
        buttonRect.moveTop((rect.height() - buttonRect.height()) / 2);
        buttonRect = visualRect(option, buttonRect);
        break;

    case QTabBar::RoundedWest:
    case QTabBar::TriangularWest:
        buttonRect.moveTop(rect.top() + ((rect.height() - buttonRect.height()) / 2));
        buttonRect.moveLeft((rect.width() - buttonRect.width()) / 2);
        break;

    case QTabBar::RoundedEast:
    case QTabBar::TriangularEast:
        buttonRect.moveTop(rect.top() + ((rect.height() - buttonRect.height()) / 2));
        buttonRect.moveLeft((rect.width() - buttonRect.width()) / 2);
        break;

    default:
        break;
    }

    return buttonRect;
}

//____________________________________________________________________
QRect Style::tabBarTabRightButtonRect(const QStyleOption *option, const QWidget *) const
{
    // cast option and check
    const auto tabOption(qstyleoption_cast<const QStyleOptionTab *>(option));
    if (!tabOption || tabOption->rightButtonSize.isEmpty()) {
        return QRect();
    }

    const auto rect(option->rect);
    const auto size(tabOption->rightButtonSize);
    QRect buttonRect(QPoint(0, 0), size);

    // vertical positioning
    switch (tabOption->shape) {
    case QTabBar::RoundedNorth:
    case QTabBar::TriangularNorth:

    case QTabBar::RoundedSouth:
    case QTabBar::TriangularSouth:
        buttonRect.moveRight(rect.right() - Metrics::TabBar_TabMarginWidth);
        buttonRect.moveTop((rect.height() - buttonRect.height()) / 2);
        buttonRect = visualRect(option, buttonRect);
        break;

    case QTabBar::RoundedWest:
    case QTabBar::TriangularWest:
        buttonRect.moveTop(rect.top() + Metrics::TabBar_TabMarginWidth);
        buttonRect.moveLeft((rect.width() - buttonRect.width()) / 2);
        break;

    case QTabBar::RoundedEast:
    case QTabBar::TriangularEast:
        buttonRect.moveBottom(rect.bottom() - Metrics::TabBar_TabMarginWidth);
        buttonRect.moveLeft((rect.width() - buttonRect.width()) / 2);
        break;

    default:
        break;
    }

    return buttonRect;
}

//____________________________________________________________________
QRect Style::tabWidgetTabBarRect(const QStyleOption *option, const QWidget *widget) const
{
    // cast option and check
    const auto tabOption = qstyleoption_cast<const QStyleOptionTabWidgetFrame *>(option);
    if (!tabOption) {
        return ParentStyleClass::subElementRect(SE_TabWidgetTabBar, option, widget);
    }

    const auto tabWidget = qobject_cast<const QTabWidget *>(widget);
    const auto documentMode = tabWidget ? tabWidget->documentMode() : false;

    // do nothing if tabbar is hidden
    const QSize tabBarSize(tabOption->tabBarSize);

    auto rect(option->rect);
    QRect tabBarRect(QPoint(0, 0), tabBarSize);

    Qt::Alignment tabBarAlignment(styleHint(SH_TabBar_Alignment, option, widget));

    // horizontal positioning
    const bool verticalTabs(isVerticalTab(tabOption->shape));
    if (verticalTabs) {
        tabBarRect.setHeight(qMin(tabBarRect.height(), rect.height() - (documentMode ? 0 : 2)));
        if (tabBarAlignment == Qt::AlignCenter) {
            tabBarRect.moveTop(rect.top() + (rect.height() - tabBarRect.height()) / 2);
        } else {
            tabBarRect.moveTop(rect.top() + (documentMode ? 0 : 1));
        }

    } else {
        // account for corner rects
        // need to re-run visualRect to remove right-to-left handling, since it is re-added on tabBarRect at the end
        const auto leftButtonRect(visualRect(option, subElementRect(SE_TabWidgetLeftCorner, option, widget)));
        const auto rightButtonRect(visualRect(option, subElementRect(SE_TabWidgetRightCorner, option, widget)));

        rect.setLeft(leftButtonRect.width());
        rect.setRight(rightButtonRect.left());

        tabBarRect.setWidth(qMin(tabBarRect.width(), rect.width() - (documentMode ? 0 : 2)));
        if (tabBarAlignment == Qt::AlignCenter) {
            tabBarRect.moveLeft(rect.left() + (rect.width() - tabBarRect.width()) / 2);
        } else {
            tabBarRect.moveLeft(rect.left() + (documentMode ? 0 : 1));
        }

        tabBarRect = visualRect(option, tabBarRect);
    }

    // expand the tab bar towards the frame to cover the frame's border
    switch (tabOption->shape) {
    case QTabBar::RoundedNorth:
    case QTabBar::TriangularNorth:
        tabBarRect.moveTop(rect.top());
        tabBarRect.setBottom(tabBarRect.bottom() + 1);
        break;

    case QTabBar::RoundedSouth:
    case QTabBar::TriangularSouth:
        tabBarRect.moveBottom(rect.bottom());
        tabBarRect.setTop(tabBarRect.top() - 1);
        break;

    case QTabBar::RoundedWest:
    case QTabBar::TriangularWest:
        tabBarRect.moveLeft(rect.left());
        tabBarRect.setRight(tabBarRect.right() + 1);
        break;

    case QTabBar::RoundedEast:
    case QTabBar::TriangularEast:
        tabBarRect.moveRight(rect.right());
        tabBarRect.setLeft(tabBarRect.left() - 1);
        break;

    default:
        break;
    }

    return tabBarRect;
}

//____________________________________________________________________
QRect Style::tabWidgetTabContentsRect(const QStyleOption *option, const QWidget *widget) const
{
    // cast option and check
    const auto tabOption = qstyleoption_cast<const QStyleOptionTabWidgetFrame *>(option);
    if (!tabOption) {
        return option->rect;
    }

    // do nothing if tabbar is hidden
    if (tabOption->tabBarSize.isEmpty()) {
        return option->rect;
    }
    const auto rect = tabWidgetTabPaneRect(option, widget);

    const bool documentMode(tabOption->lineWidth == 0);
    if (documentMode) {
        // Breeze NG: no base line under the tabs, so no margin either: the page starts right under the tab bar
        // and the current tab is one surface with it
        // (tabs on top: under the whole of them. The pane starts inside the tab bar, by its overlap: beside the last tab
        // the page showed that much higher, a step in Konsole)
        if (tabOption->shape == QTabBar::RoundedNorth || tabOption->shape == QTabBar::TriangularNorth) {
            return rect.adjusted(0, Metrics::TabBar_BaseOverlap, 0, 0);
        }
        return rect;
        // add margin only to the relevant side
        switch (tabOption->shape) {
        case QTabBar::RoundedNorth:
        case QTabBar::TriangularNorth:
            return rect.adjusted(0, Metrics::TabWidget_MarginWidth, 0, 0);

        case QTabBar::RoundedSouth:
        case QTabBar::TriangularSouth:
            return rect.adjusted(0, 0, 0, -Metrics::TabWidget_MarginWidth);

        case QTabBar::RoundedWest:
        case QTabBar::TriangularWest:
            return rect.adjusted(Metrics::TabWidget_MarginWidth, 0, 0, 0);

        case QTabBar::RoundedEast:
        case QTabBar::TriangularEast:
            return rect.adjusted(0, 0, -Metrics::TabWidget_MarginWidth, 0);

        default:
            return rect;
        }

    } else {
        return insideMargin(rect, Metrics::TabWidget_MarginWidth);
    }
}

//____________________________________________________________________
QRect Style::tabWidgetTabPaneRect(const QStyleOption *option, const QWidget *) const
{
    const auto tabOption = qstyleoption_cast<const QStyleOptionTabWidgetFrame *>(option);
    if (!tabOption || tabOption->tabBarSize.isEmpty()) {
        return option->rect;
    }

    const int overlap = Metrics::TabBar_BaseOverlap - 1;
    const QSize tabBarSize(tabOption->tabBarSize - QSize(overlap, overlap));

    auto rect(option->rect);
    switch (tabOption->shape) {
    case QTabBar::RoundedNorth:
    case QTabBar::TriangularNorth:
        rect.adjust(0, tabBarSize.height(), 0, 0);
        break;

    case QTabBar::RoundedSouth:
    case QTabBar::TriangularSouth:
        rect.adjust(0, 0, 0, -tabBarSize.height());
        break;

    case QTabBar::RoundedWest:
    case QTabBar::TriangularWest:
        rect.adjust(tabBarSize.width(), 0, 0, 0);
        break;

    case QTabBar::RoundedEast:
    case QTabBar::TriangularEast:
        rect.adjust(0, 0, -tabBarSize.width(), 0);
        break;

    default:
        return QRect();
    }

    return rect;
}

//____________________________________________________________________
QRect Style::tabWidgetCornerRect(SubElement element, const QStyleOption *option, const QWidget *) const
{
    // cast option and check
    const auto tabOption = qstyleoption_cast<const QStyleOptionTabWidgetFrame *>(option);
    if (!tabOption) {
        return option->rect;
    }

    // do nothing if tabbar is hidden
    const QSize tabBarSize(tabOption->tabBarSize);
    if (tabBarSize.isEmpty()) {
        return QRect();
    }

    // do nothing for vertical tabs
    const bool verticalTabs(isVerticalTab(tabOption->shape));
    if (verticalTabs) {
        return QRect();
    }

    const auto rect(option->rect);
    QRect cornerRect;
    switch (element) {
    case SE_TabWidgetLeftCorner:
        cornerRect = QRect(QPoint(0, 0), tabOption->leftCornerWidgetSize);
        cornerRect.moveLeft(rect.left());
        break;

    case SE_TabWidgetRightCorner:
        cornerRect = QRect(QPoint(0, 0), tabOption->rightCornerWidgetSize);
        cornerRect.moveRight(rect.right());
        break;

    default:
        break;
    }

    // expend height to tabBarSize, if needed, to make sure base is properly rendered
    cornerRect.setHeight(qMax(cornerRect.height(), tabBarSize.height() + 1));

    switch (tabOption->shape) {
    case QTabBar::RoundedNorth:
    case QTabBar::TriangularNorth:
        cornerRect.moveTop(rect.top());
        break;

    case QTabBar::RoundedSouth:
    case QTabBar::TriangularSouth:
        cornerRect.moveBottom(rect.bottom());
        break;

    default:
        break;
    }

    // return cornerRect;
    cornerRect = visualRect(option, cornerRect);
    return cornerRect;
}

//____________________________________________________________________
QRect Style::toolBoxTabContentsRect(const QStyleOption *option, const QWidget *widget) const
{
    // cast option and check
    const auto toolBoxOption(qstyleoption_cast<const QStyleOptionToolBox *>(option));
    if (!toolBoxOption) {
        return option->rect;
    }

    // copy rect
    const auto &rect(option->rect);

    int contentsWidth(0);
    if (!toolBoxOption->icon.isNull()) {
        const int iconSize(pixelMetric(QStyle::PM_SmallIconSize, option, widget));
        contentsWidth += iconSize;

        if (!toolBoxOption->text.isEmpty()) {
            contentsWidth += Metrics::ToolBox_TabItemSpacing;
        }
    }

    if (!toolBoxOption->text.isEmpty()) {
        const int textWidth = toolBoxOption->fontMetrics.size(_mnemonics->textFlags(), toolBoxOption->text).width();
        contentsWidth += textWidth;
    }

    contentsWidth += 2 * Metrics::ToolBox_TabMarginWidth;
    contentsWidth = qMin(contentsWidth, rect.width());
    contentsWidth = qMax(contentsWidth, int(Metrics::ToolBox_TabMinWidth));
    return centerRect(rect, contentsWidth, rect.height());
}

//____________________________________________________________________
QRect Style::genericLayoutItemRect(const QStyleOption *option, const QWidget *) const
{
    return insideMargin(option->rect, -Metrics::Frame_FrameWidth);
}

//______________________________________________________________
QRect Style::groupBoxSubControlRect(const QStyleOptionComplex *option, SubControl subControl, const QWidget *widget) const
{
    QRect rect = option->rect;
    switch (subControl) {
    case SC_GroupBoxFrame:
        return rect;

    case SC_GroupBoxContents: {
        // cast option and check
        const auto groupBoxOption = qstyleoption_cast<const QStyleOptionGroupBox *>(option);
        if (!groupBoxOption) {
            break;
        }

        // take out frame width
        rect = insideMargin(rect, Metrics::Frame_FrameWidth);

        // get state
        const bool checkable(groupBoxOption->subControls & QStyle::SC_GroupBoxCheckBox);
        const bool emptyText(groupBoxOption->text.isEmpty());

        // calculate title height
        int titleHeight(0);
        if (!emptyText) {
            titleHeight = groupBoxOption->fontMetrics.height();
        }
        if (checkable) {
            titleHeight = qMax(titleHeight, checkBoxSize());
        }

        // add margin
        if (titleHeight > 0) {
            titleHeight += 2 * Metrics::GroupBox_TitleMarginWidth;
        }

        rect.adjust(0, titleHeight, 0, 0);
        return rect;
    }

    case SC_GroupBoxCheckBox:
    case SC_GroupBoxLabel: {
        // cast option and check
        const auto groupBoxOption = qstyleoption_cast<const QStyleOptionGroupBox *>(option);
        if (!groupBoxOption) {
            break;
        }

        // take out frame width
        rect = insideMargin(rect, Metrics::Frame_FrameWidth);

        const bool emptyText(groupBoxOption->text.isEmpty());
        const bool checkable(groupBoxOption->subControls & QStyle::SC_GroupBoxCheckBox);

        QFont font = widget ? widget->font() : qApp->font("QGroupBox");
        if (groupBoxOption->features == QStyleOptionFrame::Flat && !(groupBoxOption->subControls & SC_GroupBoxCheckBox)
            && font.isCopyOf(qApp->font("QGroupBox"))) {
            font.setPointSize(font.pointSize() + 1);
            font.setBold(true);
        }
        const QFontMetrics fontMetrics(font);

        // calculate title height
        int titleHeight(0);
        int titleWidth(0);
        if (!emptyText) {
            titleHeight = qMax(titleHeight, fontMetrics.height());
            titleWidth += fontMetrics.size(_mnemonics->textFlags(), groupBoxOption->text).width();
        }

        if (checkable) {
            titleHeight = qMax(titleHeight, checkBoxSize());
            titleWidth += checkBoxSize();
            if (!emptyText) {
                titleWidth += Metrics::CheckBox_ItemSpacing;
            }
        }

        // adjust height
        auto titleRect(rect);
        titleRect.setHeight(titleHeight);
        titleRect.translate(0, Metrics::GroupBox_TitleMarginWidth);

        // center
        titleRect = centerRect(titleRect, titleWidth, titleHeight);

        if (subControl == SC_GroupBoxCheckBox) {
            // vertical centering
            titleRect = centerRect(titleRect, titleWidth, checkBoxSize());

            // horizontal positioning
            const QRect subRect(titleRect.topLeft(), QSize(checkBoxSize(), titleRect.height()));
            return visualRect(option->direction, titleRect, subRect);

        } else {
            // vertical centering
            QFontMetrics fontMetrics = option->fontMetrics;
            titleRect = centerRect(titleRect, titleWidth, fontMetrics.height());

            // horizontal positioning
            auto subRect(titleRect);
            if (checkable) {
                subRect.adjust(checkBoxSize() + Metrics::CheckBox_ItemSpacing, 0, 0, 0);
            }
            return visualRect(option->direction, titleRect, subRect);
        }
    }

    default:
        break;
    }

    return ParentStyleClass::subControlRect(CC_GroupBox, option, subControl, widget);
}

//___________________________________________________________________________________________________________________
QRect Style::toolButtonSubControlRect(const QStyleOptionComplex *option, SubControl subControl, const QWidget *widget) const
{
    // cast option and check
    const auto toolButtonOption = qstyleoption_cast<const QStyleOptionToolButton *>(option);
    if (!toolButtonOption) {
        return ParentStyleClass::subControlRect(CC_ToolButton, option, subControl, widget);
    }

    const auto menuStyle = BreezePrivate::toolButtonMenuArrowStyle(toolButtonOption);

    // store rect
    const auto &rect(option->rect);
    const int menuButtonWidth(Metrics::MenuButton_IndicatorWidth);
    switch (subControl) {
    case SC_ToolButtonMenu: {
        // check features
        if (menuStyle == BreezePrivate::ToolButtonMenuArrowStyle::None) {
            return QRect();
        }

        auto menuRect(rect);
        if (menuStyle == BreezePrivate::ToolButtonMenuArrowStyle::InlineSmall) {
            QRect arrowRect(0, 0, Metrics::SmallArrowSize, Metrics::SmallArrowSize);
            arrowRect.moveBottomRight(menuRect.bottomRight() - QPoint(4, 3));
            menuRect = arrowRect;
        } else {
            menuRect.setLeft(rect.right() - menuButtonWidth + 1);
        }

        return visualRect(option, menuRect);
    }

    case SC_ToolButton: {
        if (menuStyle == BreezePrivate::ToolButtonMenuArrowStyle::SubControl) {
            auto contentsRect(rect);
            contentsRect.setRight(rect.right() - menuButtonWidth);
            return visualRect(option, contentsRect);

        } else {
            return rect;
        }
    }

    default:
        return QRect();
    }
}

//___________________________________________________________________________________________________________________
QRect Style::comboBoxSubControlRect(const QStyleOptionComplex *option, SubControl subControl, const QWidget *widget) const
{
    // cast option and check
    const auto comboBoxOption(qstyleoption_cast<const QStyleOptionComboBox *>(option));
    if (!comboBoxOption) {
        return ParentStyleClass::subControlRect(CC_ComboBox, option, subControl, widget);
    }

    const bool editable(comboBoxOption->editable);
    const bool flat(editable && !comboBoxOption->frame);

    // copy rect
    auto rect(option->rect);

    switch (subControl) {
    case SC_ComboBoxFrame:
        return flat ? rect : QRect();
    case SC_ComboBoxListBoxPopup:
        return rect;

    case SC_ComboBoxArrow: {
        // take out frame width
        if (!flat) {
            rect = insideMargin(rect, Metrics::Frame_FrameWidth);
        }

        QRect arrowRect(rect.right() - Metrics::MenuButton_IndicatorWidth + 1, rect.top(), Metrics::MenuButton_IndicatorWidth, rect.height());

        arrowRect = centerRect(arrowRect, Metrics::MenuButton_IndicatorWidth, Metrics::MenuButton_IndicatorWidth);
        return visualRect(option, arrowRect);
    }

    case SC_ComboBoxEditField: {
        QRect labelRect;
        const int frameWidth(pixelMetric(PM_ComboBoxFrameWidth, option, widget));
        labelRect = QRect(rect.left(), rect.top(), rect.width() - Metrics::MenuButton_IndicatorWidth, rect.height());

        // remove margins
        if (!flat && rect.height() >= option->fontMetrics.height() + 2 * frameWidth) {
            labelRect.adjust(frameWidth, frameWidth, 0, -frameWidth);
        }
        // (Aurora: the select is a pill, its text keeps clear of the round end as a text field's does. Not when it
        // can be typed into: the field inside it brings its own distance)
        if (_helper->isAurora() && !flat && !editable) {
            labelRect.adjust(Metrics::NgPillInset, 0, 0, 0);
        }

        return visualRect(option, labelRect);
    }

    default:
        break;
    }

    return ParentStyleClass::subControlRect(CC_ComboBox, option, subControl, widget);
}

//___________________________________________________________________________________________________________________
QRect Style::spinBoxSubControlRect(const QStyleOptionComplex *option, SubControl subControl, const QWidget *widget) const
{
    // cast option and check
    const auto spinBoxOption(qstyleoption_cast<const QStyleOptionSpinBox *>(option));
    if (!spinBoxOption) {
        return ParentStyleClass::subControlRect(CC_SpinBox, option, subControl, widget);
    }
    const bool flat(!spinBoxOption->frame);

    // copy rect
    auto rect(option->rect);

    switch (subControl) {
    case SC_SpinBoxFrame:
        return flat ? QRect() : rect;

    case SC_SpinBoxUp:
    case SC_SpinBoxDown: {
        // (Aurora: the field is a pill with two round buttons, less at its left end and more at its right one)
        if (_helper->isAurora() && !flat && rect.height() >= 26) {
            const int side = qMin(26, rect.height() - 8);
            const int y = rect.top() + (rect.height() - side) / 2;
            return visualRect(option, subControl == SC_SpinBoxDown ? QRect(rect.left() + 4, y, side, side) : QRect(rect.right() - 3 - side, y, side, side));
        }
        // take out frame width
        if (!flat && rect.height() >= 2 * Metrics::Frame_FrameWidth + Metrics::SpinBox_ArrowButtonWidth) {
            rect = insideMargin(rect, Metrics::Frame_FrameWidth);
        }

        QRect arrowRect;
        arrowRect = QRect(rect.right() - Metrics::SpinBox_ArrowButtonWidth + 1, rect.top(), Metrics::SpinBox_ArrowButtonWidth, rect.height());

        const int arrowHeight(qMin(rect.height(), int(Metrics::SpinBox_ArrowButtonWidth)));
        arrowRect = centerRect(arrowRect, Metrics::SpinBox_ArrowButtonWidth, arrowHeight);
        arrowRect.setHeight(arrowHeight / 2);
        if (subControl == SC_SpinBoxDown) {
            arrowRect.translate(0, arrowHeight / 2);
        }

        return visualRect(option, arrowRect);
    }

    case SC_SpinBoxEditField: {
        const bool showButtons = spinBoxOption->buttonSymbols != QAbstractSpinBox::NoButtons;
        if (_helper->isAurora() && !flat && rect.height() >= 26) {
            // (between the two buttons; without them, clear of the round ends)
            const int side = showButtons ? qMin(26, rect.height() - 8) + 8 : int(Metrics::NgPillInset) + 6;
            const int frame(pixelMetric(PM_SpinBoxFrameWidth, option, widget));
            const int v = rect.height() >= option->fontMetrics.height() + 2 * frame ? frame : 0;
            return visualRect(option, rect.adjusted(side, v, -side, -v));
        }

        QRect labelRect = rect;
        if (showButtons) {
            labelRect.setRight(rect.right() - Metrics::SpinBox_ArrowButtonWidth);
        }

        // remove right side line editor margins
        const int frameWidth(pixelMetric(PM_SpinBoxFrameWidth, option, widget));
        if (!flat && labelRect.height() >= option->fontMetrics.height() + 2 * frameWidth) {
            labelRect.adjust(frameWidth, frameWidth, showButtons ? 0 : -frameWidth, -frameWidth);
        }

        return visualRect(option, labelRect);
    }

    default:
        break;
    }

    return ParentStyleClass::subControlRect(CC_SpinBox, option, subControl, widget);
}

//___________________________________________________________________________________________________________________
QRect Style::scrollBarInternalSubControlRect(const QStyleOptionComplex *option, SubControl subControl) const
{
    const auto &rect = option->rect;
    const State &state(option->state);
    const bool horizontal(state & State_Horizontal);

    switch (subControl) {
    case SC_ScrollBarSubLine: {
        int majorSize(scrollBarButtonHeight(_subLineButtons));
        if (horizontal) {
            return visualRect(option, QRect(rect.left(), rect.top(), majorSize, rect.height()));
        } else {
            return visualRect(option, QRect(rect.left(), rect.top(), rect.width(), majorSize));
        }
    }

    case SC_ScrollBarAddLine: {
        int majorSize(scrollBarButtonHeight(_addLineButtons));
        if (horizontal) {
            return visualRect(option, QRect(rect.right() - majorSize + 1, rect.top(), majorSize, rect.height()));
        } else {
            return visualRect(option, QRect(rect.left(), rect.bottom() - majorSize + 1, rect.width(), majorSize));
        }
    }

    default:
        return QRect();
    }
}

//___________________________________________________________________________________________________________________
QRect Style::scrollBarSubControlRect(const QStyleOptionComplex *option, SubControl subControl, const QWidget *widget) const
{
    // cast option and check
    const auto sliderOption(qstyleoption_cast<const QStyleOptionSlider *>(option));
    if (!sliderOption) {
        return ParentStyleClass::subControlRect(CC_ScrollBar, option, subControl, widget);
    }

    // get relevant state
    const State &state(option->state);
    const bool horizontal(state & State_Horizontal);

    switch (subControl) {
    case SC_ScrollBarSubLine:
    case SC_ScrollBarAddLine:
        return scrollBarInternalSubControlRect(option, subControl);

    case SC_ScrollBarGroove: {
        auto topRect = visualRect(option, scrollBarInternalSubControlRect(option, SC_ScrollBarSubLine));
        auto bottomRect = visualRect(option, scrollBarInternalSubControlRect(option, SC_ScrollBarAddLine));

        QPoint topLeftCorner;
        QPoint botRightCorner;

        if (horizontal) {
            topLeftCorner = QPoint(topRect.right() + 1, topRect.top());
            botRightCorner = QPoint(bottomRect.left() - 1, topRect.bottom());

        } else {
            topLeftCorner = QPoint(topRect.left(), topRect.bottom() + 1);
            botRightCorner = QPoint(topRect.right(), bottomRect.top() - 1);
        }

        // define rect
        return visualRect(option, QRect(topLeftCorner, botRightCorner));
    }

    case SC_ScrollBarSlider: {
        // handle RTL here to unreflect things if need be
        auto groove = visualRect(option, subControlRect(CC_ScrollBar, option, SC_ScrollBarGroove, widget));

        if (sliderOption->minimum == sliderOption->maximum) {
            return groove;
        }

        // Figure out how much room there is
        int space(horizontal ? groove.width() : groove.height());

        // Calculate the portion of this space that the slider should occupy
        int sliderSize = space * qreal(sliderOption->pageStep) / (sliderOption->maximum - sliderOption->minimum + sliderOption->pageStep);
        sliderSize = qMax(sliderSize, static_cast<int>(Metrics::ScrollBar_MinSliderHeight));
        sliderSize = qMin(sliderSize, space);

        space -= sliderSize;
        if (space <= 0) {
            return groove;
        }

        int pos = qRound(qreal(sliderOption->sliderPosition - sliderOption->minimum) / (sliderOption->maximum - sliderOption->minimum) * space);
        if (sliderOption->upsideDown) {
            pos = space - pos;
        }
        if (horizontal) {
            return visualRect(option, QRect(groove.left() + pos, groove.top(), sliderSize, groove.height()));
        } else {
            return visualRect(option, QRect(groove.left(), groove.top() + pos, groove.width(), sliderSize));
        }
    }

    case SC_ScrollBarSubPage: {
        // handle RTL here to unreflect things if need be
        auto slider = visualRect(option, subControlRect(CC_ScrollBar, option, SC_ScrollBarSlider, widget));
        auto groove = visualRect(option, subControlRect(CC_ScrollBar, option, SC_ScrollBarGroove, widget));

        if (horizontal) {
            return visualRect(option, QRect(groove.left(), groove.top(), slider.left() - groove.left(), groove.height()));
        } else {
            return visualRect(option, QRect(groove.left(), groove.top(), groove.width(), slider.top() - groove.top()));
        }
    }

    case SC_ScrollBarAddPage: {
        // handle RTL here to unreflect things if need be
        auto slider = visualRect(option, subControlRect(CC_ScrollBar, option, SC_ScrollBarSlider, widget));
        auto groove = visualRect(option, subControlRect(CC_ScrollBar, option, SC_ScrollBarGroove, widget));

        if (horizontal) {
            return visualRect(option, QRect(slider.right() + 1, groove.top(), groove.right() - slider.right(), groove.height()));
        } else {
            return visualRect(option, QRect(groove.left(), slider.bottom() + 1, groove.width(), groove.bottom() - slider.bottom()));
        }
    }

    default:
        return ParentStyleClass::subControlRect(CC_ScrollBar, option, subControl, widget);
    }
}

//___________________________________________________________________________________________________________________
QRect Style::dialSubControlRect(const QStyleOptionComplex *option, SubControl subControl, const QWidget *widget) const
{
    // cast option and check
    const auto sliderOption(qstyleoption_cast<const QStyleOptionSlider *>(option));
    if (!sliderOption) {
        return ParentStyleClass::subControlRect(CC_Dial, option, subControl, widget);
    }

    // adjust rect to be square, and centered
    auto rect(option->rect);
    const int dimension(qMin(rect.width(), rect.height()));
    rect = centerRect(rect, dimension, dimension);

    switch (subControl) {
    case QStyle::SC_DialGroove:
        return insideMargin(rect, (Metrics::Slider_ControlThickness - Metrics::Slider_GrooveThickness) / 2);
    case QStyle::SC_DialHandle: {
        // calculate angle at which handle needs to be drawn
        const qreal angle(dialAngle(sliderOption, sliderOption->sliderPosition));

        // groove rect
        const QRectF grooveRect(insideMargin(rect, Metrics::Slider_ControlThickness / 2));
        qreal radius(grooveRect.width() / 2);

        // slider center
        QPointF center(grooveRect.center() + QPointF(radius * std::cos(angle), -radius * std::sin(angle)));

        // slider rect
        QRect handleRect(0, 0, Metrics::Slider_ControlThickness, Metrics::Slider_ControlThickness);
        handleRect.moveCenter(center.toPoint());
        return handleRect;
    }

    default:
        return ParentStyleClass::subControlRect(CC_Dial, option, subControl, widget);
    }
}

//___________________________________________________________________________________________________________________
QRect Style::sliderSubControlRect(const QStyleOptionComplex *option, SubControl subControl, const QWidget *widget) const
{
    // cast option and check
    const auto sliderOption(qstyleoption_cast<const QStyleOptionSlider *>(option));
    if (!sliderOption) {
        return ParentStyleClass::subControlRect(CC_Slider, option, subControl, widget);
    }

    // direction
    const bool horizontal(sliderOption->orientation == Qt::Horizontal);

    // somewhat a copy-pasta of QCommonStyle::subControlRect, except we want
    // to account for our specific tick marks, and perform centering.
    const bool aurora = _helper->isAurora();
    auto rect(sliderRectWithoutTickMarks(sliderOption, aurora));
    // (Aurora: the pill is as thick as the knob's place, its round ends are where the knob stops)
    const int thickness = sliderThickness();
    if (smallControls() && isSwitch(sliderOption)) { // (a switch made before the option was changed has the room of a full one)
        rect = centerRect(rect, qMin<int>(rect.width(), Metrics::Switch_SmallWidth), rect.height());
    }

    switch (subControl) {
    case SC_SliderHandle: {
        QRect ret(centerRect(rect, thickness, thickness));
        const int len = thickness;
        const int sliderPos = sliderPositionFromValue(sliderOption->minimum,
                                                      sliderOption->maximum,
                                                      sliderOption->sliderPosition,
                                                      (horizontal ? rect.width() : rect.height()) - len,
                                                      sliderOption->upsideDown);
        if (horizontal) {
            ret.moveLeft(rect.x() + sliderPos);
        } else {
            ret.moveTop(rect.y() + sliderPos);
        }
        ret = visualRect(option->direction, rect, ret);
        return ret;
    }

    case SC_SliderGroove: {
        if (aurora) { // (the whole length: the knob runs inside it, end to end)
            return horizontal ? centerRect(rect, rect.width(), thickness) : centerRect(rect, thickness, rect.height());
        }
        auto grooveRect = insideMargin(rect, pixelMetric(PM_DefaultFrameWidth, option, widget));

        // centering
        if (horizontal) {
            grooveRect = centerRect(rect, grooveRect.width(), Metrics::Slider_GrooveThickness);
        } else {
            grooveRect = centerRect(rect, Metrics::Slider_GrooveThickness, grooveRect.height());
        }
        return grooveRect;
    }

    default:
        return ParentStyleClass::subControlRect(CC_Slider, option, subControl, widget);
    }
}

//______________________________________________________________
QSize Style::checkBoxSizeFromContents(const QStyleOption *option, const QSize &contentsSize, const QWidget *) const
{
    // get contents size
    QSize size(contentsSize);

    // add focus height
    size = expandSize(size, 0, Metrics::CheckBox_FocusMarginWidth);

    // make sure there is enough height for indicator
    // (a small box keeps the height of a full one: the label beside it in a form is centred on it, as on a slider)
    size.setHeight(qMax(size.height(), int(Metrics::CheckBox_Size)));

    // Add space for the indicator
    size.rwidth() += checkBoxSize();

    auto buttonOption = qstyleoption_cast<const QStyleOptionButton *>(option);
    if (!buttonOption) {
        return size;
    }

    if (!buttonOption->icon.isNull()) {
        // Add space for the icon
        size.rwidth() += Metrics::CheckBox_ItemSpacing;
    }

    if (!buttonOption->text.isEmpty()) {
        // also add extra space, to leave room to the right of the label
        size.rwidth() += Metrics::CheckBox_ItemSpacing;
    }

    return size;
}

//______________________________________________________________
QSize Style::lineEditSizeFromContents(const QStyleOption *option, const QSize &contentsSize, const QWidget *widget) const
{
    // cast option and check
    const auto frameOption(qstyleoption_cast<const QStyleOptionFrame *>(option));
    if (!frameOption) {
        return contentsSize;
    }

    const bool flat(frameOption->lineWidth == 0);
    const int frameWidth(pixelMetric(PM_DefaultFrameWidth, option, widget));
    // (Aurora: room for the text's distance from the pill's round ends, see lineEditContentsRect)
    return flat ? contentsSize : expandSize(contentsSize, frameWidth) + QSize(_helper->isAurora() ? 2 * Metrics::NgPillInset : 0, 0);
}

//______________________________________________________________
QSize Style::comboBoxSizeFromContents(const QStyleOption *option, const QSize &contentsSize, const QWidget *widget) const
{
    // cast option and check
    const auto comboBoxOption(qstyleoption_cast<const QStyleOptionComboBox *>(option));
    if (!comboBoxOption) {
        return contentsSize;
    }

    // copy size
    QSize size(contentsSize);

    // make sure there is enough height for the button
    size.setHeight(qMax(size.height(), int(Metrics::MenuButton_IndicatorWidth)));

    // add relevant margin
    const int frameWidth(pixelMetric(PM_ComboBoxFrameWidth, option, widget));
    size = expandSize(size, frameWidth);

    // add button width and spacing
    size.rwidth() += Metrics::MenuButton_IndicatorWidth + 2;
    size.rwidth() += Metrics::Button_ItemSpacing;

    return size;
}

//______________________________________________________________
QSize Style::spinBoxSizeFromContents(const QStyleOption *option, const QSize &contentsSize, const QWidget *widget) const
{
    // cast option and check
    const auto spinBoxOption(qstyleoption_cast<const QStyleOptionSpinBox *>(option));
    if (!spinBoxOption) {
        return contentsSize;
    }

    const bool flat(!spinBoxOption->frame);

    // copy size
    QSize size(contentsSize);

    // add editor margins
    const int frameWidth(pixelMetric(PM_SpinBoxFrameWidth, option, widget));
    if (!flat) {
        size = expandSize(size, frameWidth);
    }

    // make sure there is enough height for the button
    size.setHeight(qMax(size.height(), int(Metrics::SpinBox_ArrowButtonWidth)));

    // add button width and spacing
    const bool showButtons = spinBoxOption->buttonSymbols != QAbstractSpinBox::NoButtons;
    if (showButtons) {
        size.rwidth() += Metrics::SpinBox_ArrowButtonWidth;
    }
    if (_helper->isAurora() && !flat) {
        // (two round buttons, one at each end, in place of the one column of arrows; or the pill's round ends)
        size.rwidth() += showButtons ? 2 * 34 - Metrics::SpinBox_ArrowButtonWidth - 2 * frameWidth : 2 * Metrics::NgPillInset;
        // (and room for the value between the buttons: a little air round it, never less than three digits. Held to
        // its size, the Keyboard page's spare layouts showed its two buttons and no number between them, 2026-12-21)
        if (showButtons) {
            const int digits = option->fontMetrics.horizontalAdvance(QStringLiteral("000"));
            size.setWidth(qMax(size.width() + 8, 2 * 34 + digits + 8));
        }
    }

    return size;
}

// the small controls of the settings (SliderStyle): sliders, switches and check boxes in the same form, smaller
bool Style::smallControls() const
{
    return _helper->isAurora() && StyleConfigData::sliderStyle() == 1;
}

int Style::checkBoxSize() const
{
    return smallControls() ? Metrics::CheckBox_SmallSize : Metrics::CheckBox_Size;
}

int Style::sliderThickness() const
{
    return !_helper->isAurora() ? Metrics::Slider_ControlThickness : smallControls() ? Metrics::Slider_SmallThickness : Metrics::Slider_AuroraThickness;
}

// a slider whose one step is its whole length: a switch (ng/qqc2-style, NgSwitchIndicator.qml)
bool Style::isSwitch(const QStyleOptionSlider *option)
{
    return option->minimum == 0 && option->maximum == 1000 && option->singleStep >= 1000;
}

// The place a check box or radio button is drawn in. A small one is the full one's drawing, scaled: its mark, dot, ring
// and round corners keep their proportions. (The painter is changed: to be called between save and restore.)
QRectF Style::boxPlace(QPainter *painter, const QRect &rect) const
{
    if (!smallControls()) {
        return rect;
    }
    const QPointF centre = QRectF(rect).center();
    const qreal full = Metrics::CheckBox_Size;
    painter->translate(centre);
    painter->scale(14.0 / 18.0, 14.0 / 18.0);
    return QRectF(-full / 2, -full / 2, full, full);
}

int Style::sliderTickMarksLength(bool aurora)
{
    // (Aurora: the ticks are dots inside the pill, no room for them beside it)
    const bool disableTicks(aurora || !StyleConfigData::sliderDrawTickMarks());

    /*
     * Qt adds its own tick length directly inside QSlider.
     * Take it out and replace by ours, if needed
     */
    const int tickLength(disableTicks ? 0
                                      : (Metrics::Slider_TickLength + Metrics::Slider_TickMarginWidth
                                         + (Metrics::Slider_GrooveThickness - Metrics::Slider_ControlThickness) / 2));
    constexpr int builtInTickLength(5);
    return tickLength - builtInTickLength;
}

QRect Style::sliderRectWithoutTickMarks(const QStyleOptionSlider *option, bool aurora)
{
    // store tick position and orientation
    // (Aurora: the ticks are inside the pill, which is centred in whatever room it is given. Taking Qt's own tick room
    // away was right for a QSlider, which adds it before asking the style, and wrong for a Qt Quick slider, which does
    // not: in System Settings the pill stood 2-3 px too high and its top was cut, 2026-12-04)
    if (aurora) {
        return option->rect;
    }
    const QSlider::TickPosition tickPosition(option->tickPosition);
    const bool horizontal(option->orientation == Qt::Horizontal);
    const int tick = sliderTickMarksLength(aurora);

    auto rect(option->rect);

    if (horizontal) {
        if (tickPosition & QSlider::TicksAbove) {
            rect.setTop(-tick);
        }
        if (tickPosition & QSlider::TicksBelow) {
            rect.setBottom(rect.bottom() + tick);
        }
    } else {
        if (tickPosition & QSlider::TicksAbove) {
            rect.setLeft(-tick);
        }
        if (tickPosition & QSlider::TicksBelow) {
            rect.setRight(rect.right() + tick);
        }
    }

    return rect;
}

//______________________________________________________________
QSize Style::sliderSizeFromContents(const QStyleOption *option, const QSize &contentsSize, const QWidget *) const
{
    // cast option and check
    const auto sliderOption(qstyleoption_cast<const QStyleOptionSlider *>(option));
    if (!sliderOption) {
        return contentsSize;
    }

    // store tick position and orientation
    const QSlider::TickPosition tickPosition(sliderOption->tickPosition);
    const bool horizontal(sliderOption->orientation == Qt::Horizontal);
    const int tick = sliderTickMarksLength(_helper->isAurora());

    // do nothing if no ticks are requested (nor on Aurora, whose ticks are inside the pill: see sliderRectWithoutTickMarks)
    if (tickPosition == QSlider::NoTicks || _helper->isAurora()) {
        return contentsSize;
    }

    QSize size(contentsSize);
    if (horizontal) {
        if (tickPosition & QSlider::TicksAbove) {
            size.rheight() += tick;
        }
        if (tickPosition & QSlider::TicksBelow) {
            size.rheight() += tick;
        }
    } else {
        if (tickPosition & QSlider::TicksAbove) {
            size.rwidth() += tick;
        }
        if (tickPosition & QSlider::TicksBelow) {
            size.rwidth() += tick;
        }
    }

    return size;
}

//______________________________________________________________
QSize Style::pushButtonSizeFromContents(const QStyleOption *option, const QSize &contentsSize, const QWidget *widget) const
{
    // cast option and check
    const auto buttonOption(qstyleoption_cast<const QStyleOptionButton *>(option));
    if (!buttonOption) {
        return contentsSize;
    }

    // output
    QSize size;

    // check text and icon
    const bool hasText(!buttonOption->text.isEmpty());
    const bool flat(buttonOption->features & QStyleOptionButton::Flat);
    bool hasIcon(!buttonOption->icon.isNull());

    if (!(hasText || hasIcon)) {
        /*
        no text nor icon is passed.
        assume custom button and use contentsSize as a starting point
        */
        size = contentsSize;

    } else {
        /*
        rather than trying to guess what Qt puts into its contents size calculation,
        we recompute the button size entirely, based on button option
        this ensures consistency with the rendering stage
        */

        // update has icon to honour showIconsOnPushButtons, when possible
        hasIcon &= (showIconsOnPushButtons() || flat || !hasText);

        // text
        if (hasText) {
            const int textFlags(_mnemonics->textFlags() | Qt::AlignCenter);
            size = option->fontMetrics.size(textFlags, buttonOption->text);
        }

        // icon
        if (hasIcon) {
            QSize iconSize = buttonOption->iconSize;
            if (!iconSize.isValid()) {
                iconSize = QSize(pixelMetric(PM_SmallIconSize, option, widget), pixelMetric(PM_SmallIconSize, option, widget));
            }

            size.setHeight(qMax(size.height(), iconSize.height()));
            size.rwidth() += iconSize.width();

            if (hasText) {
                size.rwidth() += Metrics::Button_ItemSpacing;
            }
        }
    }

    // menu
    const bool hasMenu(buttonOption->features & QStyleOptionButton::HasMenu);
    if (hasMenu) {
        size.rwidth() += Metrics::MenuButton_IndicatorWidth;
        if (hasText || hasIcon) {
            size.rwidth() += Metrics::Button_ItemSpacing;
        }
    }

    // expand with buttons margin
    size = expandSize(size, Metrics::Button_MarginWidth);

    // make sure buttons have a minimum width
    if (hasText) {
        size.setWidth(qMax(size.width(), int(Metrics::Button_MinWidth)));
    }

    // finally add frame margins
    return expandSize(size, Metrics::Frame_FrameWidth);
}

//______________________________________________________________
QSize Style::toolButtonSizeFromContents(const QStyleOption *option, const QSize &contentsSize, [[maybe_unused]] const QWidget *widget) const
{
    // cast option and check
    const auto toolButtonOption = qstyleoption_cast<const QStyleOptionToolButton *>(option);
    if (!toolButtonOption) {
        return contentsSize;
    }

    // copy size
    QSize size = contentsSize;

    // get relevant state flags
    const State &state(option->state);
    const bool autoRaise(state & State_AutoRaise);

    const auto menuStyle = BreezePrivate::toolButtonMenuArrowStyle(toolButtonOption);
    if (menuStyle == BreezePrivate::ToolButtonMenuArrowStyle::InlineLarge) {
        size.rwidth() += Metrics::MenuButton_IndicatorWidth;
    }

    const int marginWidth(autoRaise ? Metrics::ToolButton_MarginWidth : Metrics::Button_MarginWidth + Metrics::Frame_FrameWidth);

    size = expandSize(size, marginWidth);

    return size;
}

//______________________________________________________________
QSize Style::menuBarItemSizeFromContents(const QStyleOption *, const QSize &contentsSize, const QWidget *) const
{
    return expandSize(contentsSize, Metrics::MenuBarItem_MarginWidth, Metrics::MenuBarItem_MarginHeight);
}

//______________________________________________________________
QSize Style::menuItemSizeFromContents(const QStyleOption *option, const QSize &contentsSize, const QWidget *widget) const
{
    // cast option and check
    const auto menuItemOption = qstyleoption_cast<const QStyleOptionMenuItem *>(option);
    if (!menuItemOption) {
        return contentsSize;
    }

    /*
     * First calculate the intrinsic size of the item.
     * this must be kept consistent with what's in drawMenuItemControl
     */
    switch (menuItemOption->menuItemType) {
    case QStyleOptionMenuItem::Normal:
    case QStyleOptionMenuItem::DefaultItem:
    case QStyleOptionMenuItem::SubMenu: {
        QString text = menuItemOption->text;
        qsizetype acceleratorSeparatorPos = text.indexOf(QLatin1Char('\t'));
        const bool hasAccelerator = acceleratorSeparatorPos >= 0;
        if (hasAccelerator) {
            text = text.left(acceleratorSeparatorPos);
        }

        QFontMetrics fm(menuItemOption->font);
        QSize size = fm.boundingRect({}, Qt::TextHideMnemonic, text).size();

        int iconWidth = 0;
        if (showIconsInMenuItems()) {
            iconWidth = isQtQuickControl(option, widget) ? qMax(pixelMetric(PM_SmallIconSize, option, widget), menuItemOption->maxIconWidth)
                                                         : menuItemOption->maxIconWidth;
        }

        int leftColumnWidth = 0;

        // add icon width
        if (iconWidth > 0) {
            leftColumnWidth += iconWidth + Metrics::MenuItem_ItemSpacing;
        }

        // add checkbox indicator width
        if (menuItemOption->menuHasCheckableItems) {
            leftColumnWidth += checkBoxSize() + Metrics::MenuItem_ItemSpacing;
        }

        // add spacing for accelerator
        /*
         * Note:
         * The width of the accelerator itself is not included here since
         * Qt will add that on separately after obtaining the
         * sizeFromContents() for each menu item in the menu to be shown
         * ( see QMenuPrivate::calcActionRects() )
         */
        if (hasAccelerator) {
            size.rwidth() += Metrics::MenuItem_AcceleratorSpace;
        }

        // right column
        const int rightColumnWidth = Metrics::MenuButton_IndicatorWidth + Metrics::MenuItem_ItemSpacing;
        size.rwidth() += leftColumnWidth + rightColumnWidth;

        // make sure height is large enough for icon and arrow
        size.setHeight(qMax(size.height(), int(Metrics::MenuButton_IndicatorWidth)));
        size.setHeight(qMax(size.height(), checkBoxSize()));
        size.setHeight(qMax(size.height(), iconWidth));
        size.setHeight(size.height() + 1); // Make sure to add one pixel here to follow QQC2 style more closely
        return expandSize(size, Metrics::MenuItem_MarginWidth, Metrics::MenuItem_MarginHeight);
    }

    case QStyleOptionMenuItem::Separator: {
        // contentsSize for separators in QMenuPrivate::updateActionRects() is {2,2}
        // We choose to override that.
        // Have at least 1px for separator line.
        int w = 1;
        int h = 1;

        // If the menu item is a section, add width for text
        // and make height the same as other menu items, plus extra top padding.
        if (!menuItemOption->text.isEmpty()) {
            auto font = menuItemOption->font;
            font.setBold(true);
            QFontMetrics fm(font);
            QRect textRect = fm.boundingRect({}, Qt::TextSingleLine | Qt::TextHideMnemonic,
                                             menuItemOption->text);
            w = qMax(w, textRect.width());
            h = qMax(h, fm.height());

            if (showIconsInMenuItems()) {
                int iconWidth = menuItemOption->maxIconWidth;
                if (isQtQuickControl(option, widget)) {
                    iconWidth = qMax(pixelMetric(PM_SmallIconSize, option, widget), iconWidth);
                }
                h = qMax(h, iconWidth);
            }

            if (menuItemOption->menuHasCheckableItems) {
                h = qMax(h, checkBoxSize());
            }

            h = qMax(h, Metrics::MenuButton_IndicatorWidth);
            h += Metrics::MenuItem_MarginHeight; // extra top padding
        }

        return {w + Metrics::MenuItem_MarginWidth * 2, h + Metrics::MenuItem_MarginHeight};
    }

    // for all other cases, return input
    default:
        return contentsSize;
    }
}

//______________________________________________________________
QSize Style::progressBarSizeFromContents(const QStyleOption *option, const QSize &contentsSize, const QWidget *) const
{
    // cast option
    const auto progressBarOption(qstyleoption_cast<const QStyleOptionProgressBar *>(option));
    if (!progressBarOption) {
        return contentsSize;
    }

    const bool horizontal(BreezePrivate::isProgressBarHorizontal(progressBarOption));

    // make local copy
    QSize size(contentsSize);

    if (horizontal) {
        // check text visibility
        const bool textVisible(progressBarOption->textVisible);

        const int thickness = _helper->isAurora() ? Metrics::ProgressBar_AuroraThickness : Metrics::ProgressBar_Thickness;
        size.setWidth(qMax(size.width(), thickness));
        size.setHeight(qMax(size.height(), thickness));
        if (textVisible) {
            size.setHeight(qMax(size.height(), option->fontMetrics.height()));
        }

    } else {
        const int thickness = _helper->isAurora() ? Metrics::ProgressBar_AuroraThickness : Metrics::ProgressBar_Thickness;
        size.setHeight(qMax(size.height(), thickness));
        size.setWidth(qMax(size.width(), thickness));
    }

    return size;
}

//______________________________________________________________
QSize Style::tabWidgetSizeFromContents(const QStyleOption *option, const QSize &contentsSize, const QWidget *widget) const
{
    // cast option and check
    const auto tabOption = qstyleoption_cast<const QStyleOptionTabWidgetFrame *>(option);
    if (!tabOption) {
        return expandSize(contentsSize, Metrics::TabWidget_MarginWidth);
    }

    // try to find direct children of type QTabBar and QStackedWidget
    // this is needed in order to add TabWidget margins only if they are necessary around tabWidget content, not the tabbar
    if (!widget) {
        return expandSize(contentsSize, Metrics::TabWidget_MarginWidth);
    }
    QTabBar *tabBar = nullptr;
    QStackedWidget *stack = nullptr;
    const auto children(widget->children());
    for (auto child : children) {
        if (!tabBar) {
            tabBar = qobject_cast<QTabBar *>(child);
        }
        if (!stack) {
            stack = qobject_cast<QStackedWidget *>(child);
        }
        if (tabBar && stack) {
            break;
        }
    }

    if (!(tabBar && stack)) {
        return expandSize(contentsSize, Metrics::TabWidget_MarginWidth);
    }

    // tab orientation
    const bool verticalTabs(tabOption && isVerticalTab(tabOption->shape));
    if (verticalTabs) {
        const int tabBarHeight = tabBar->minimumSizeHint().height();
        const int stackHeight = stack->minimumSizeHint().height();
        if (contentsSize.height() == tabBarHeight && tabBarHeight + 2 * (Metrics::Frame_FrameWidth - 1) >= stackHeight + 2 * Metrics::TabWidget_MarginWidth) {
            return QSize(contentsSize.width() + 2 * Metrics::TabWidget_MarginWidth, contentsSize.height() + 2 * (Metrics::Frame_FrameWidth - 1));
        } else {
            return expandSize(contentsSize, Metrics::TabWidget_MarginWidth);
        }

    } else {
        const int tabBarWidth = tabBar->minimumSizeHint().width();
        const int stackWidth = stack->minimumSizeHint().width();
        if (contentsSize.width() == tabBarWidth && tabBarWidth + 2 * (Metrics::Frame_FrameWidth - 1) >= stackWidth + 2 * Metrics::TabWidget_MarginWidth) {
            return QSize(contentsSize.width() + 2 * (Metrics::Frame_FrameWidth - 1), contentsSize.height() + 2 * Metrics::TabWidget_MarginWidth);
        } else {
            return expandSize(contentsSize, Metrics::TabWidget_MarginWidth);
        }
    }
}

//______________________________________________________________
QSize Style::tabBarTabSizeFromContents(const QStyleOption *option, const QSize &contentsSize, const QWidget *widget) const
{
    const auto tabOption(qstyleoption_cast<const QStyleOptionTab *>(option));
    const bool hasText(tabOption && !tabOption->text.isEmpty());
    const bool hasIcon(tabOption && !tabOption->icon.isNull());
    const bool hasLeftButton(tabOption && !tabOption->leftButtonSize.isEmpty());
    const bool hasRightButton(tabOption && !tabOption->leftButtonSize.isEmpty());

    // compare to minimum size
    const bool verticalTabs(tabOption && isVerticalTab(tabOption));

    const auto tabBar = qobject_cast<const QTabBar *>(widget);
    const bool isStatic =
        tabOption && tabOption->documentMode && tabBar && !tabBar->tabsClosable() && !tabBar->isMovable() && (tabBar->expanding() || verticalTabs);
    const auto minHeight = isStatic ? Metrics::TabBar_StaticTabMinHeight : Metrics::TabBar_TabMinHeight;

    // calculate width increment for horizontal tabs
    int widthIncrement = 0;
    if (hasIcon && !(hasText || hasLeftButton || hasRightButton)) {
        widthIncrement -= 4;
    }
    if (hasText && hasIcon) {
        widthIncrement += Metrics::TabBar_TabItemSpacing;
    }
    if (hasLeftButton && (hasText || hasIcon)) {
        widthIncrement += Metrics::TabBar_TabItemSpacing;
    }
    if (hasRightButton && (hasText || hasIcon || hasLeftButton)) {
        widthIncrement += Metrics::TabBar_TabItemSpacing;
    }

    // add margins
    QSize size(contentsSize);

    if (verticalTabs) {
        size.rheight() += widthIncrement;
        if (hasIcon && !hasText) {
            size = size.expandedTo(QSize(minHeight, 0));
        } else {
            size = size.expandedTo(QSize(minHeight, Metrics::TabBar_TabMinWidth));
        }

    } else {
        size.rwidth() += widthIncrement;
        if (hasIcon && !hasText) {
            size = size.expandedTo(QSize(0, minHeight));
        } else {
            size = size.expandedTo(QSize(Metrics::TabBar_TabMinWidth, minHeight));
        }
    }

    return size;
}

//______________________________________________________________
QSize Style::headerSectionSizeFromContents(const QStyleOption *option, const QSize &contentsSize, const QWidget *) const
{
    // cast option and check
    const auto headerOption(qstyleoption_cast<const QStyleOptionHeader *>(option));
    if (!headerOption) {
        return contentsSize;
    }

    // get text size
    const bool horizontal(headerOption->orientation == Qt::Horizontal);
    const bool hasText(!headerOption->text.isEmpty());
    const bool hasIcon(!headerOption->icon.isNull());

    const QSize textSize(hasText ? headerOption->fontMetrics.size(0, headerOption->text) : QSize());
    const QSize iconSize(hasIcon ? QSize(22, 22) : QSize());

    // contents width
    int contentsWidth(0);
    if (hasText) {
        contentsWidth += textSize.width();
    }
    if (hasIcon) {
        contentsWidth += iconSize.width();
        if (hasText) {
            contentsWidth += Metrics::Header_ItemSpacing;
        }
    }

    // contents height
    int contentsHeight(hasText ? textSize.height() : headerOption->fontMetrics.height());
    if (hasIcon) {
        contentsHeight = qMax(contentsHeight, iconSize.height());
    }

    if (horizontal && headerOption->sortIndicator != QStyleOptionHeader::None) {
        // also add space for sort indicator
        contentsWidth += Metrics::Header_ArrowSize + Metrics::Header_ItemSpacing;
        contentsHeight = qMax(contentsHeight, int(Metrics::Header_ArrowSize));
    }

    // update contents size, add margins and return
    const QSize size(contentsSize.expandedTo(QSize(contentsWidth, contentsHeight)));
    return expandSize(size, Metrics::Header_MarginWidth);
}

//______________________________________________________________
// Breeze NG: is this view a sidebar whose rows are made compact (SidebarCompact)? Not Dolphin NG's, which has its own,
// nor the Places view, which sizes its rows itself
bool Style::ngCompactSide(const QWidget *widget) const
{
    return StyleConfigData::sidebarCompact() && widget && widget->property(PropertyNames::sidePanelView).toBool() && !widget->inherits("KFilePlacesView")
        && !(widget->window() && widget->window()->inherits("DolphinMainWindow"));
}

QSize Style::itemViewItemSizeFromContents(const QStyleOption *option, const QSize &contentsSize, const QWidget *widget) const
{
    // call base class
    const QSize size(ParentStyleClass::sizeFromContents(CT_ItemViewItem, option, contentsSize, widget));
    // Breeze NG: a sidebar's rows compact, as those of Dolphin NG's sidebar (about 30 px: one line, a small icon)
    if (ngCompactSide(widget)) {
        const QMargins margins = _helper->itemViewItemMargins(qstyleoption_cast<const QStyleOptionViewItem *>(option));
        return QSize(size.width() + margins.left() + margins.right() + Metrics::ItemView_ItemPaddingWidth * 2, qMax(size.height(), 18) + 12);
    }
    if (!qobject_cast<const QTableView *>(widget)) {
        const QMargins margins = _helper->itemViewItemMargins(qstyleoption_cast<const QStyleOptionViewItem *>(option));

        return size
            + QSize(margins.left() + margins.right() + Metrics::ItemView_ItemPaddingWidth * 2,
                    margins.top() + margins.bottom() + Metrics::ItemView_ItemPaddingHeight * 2);
    }
    return expandSize(size,
                      Metrics::ItemView_ItemMarginLeft + Metrics::ItemView_ItemMarginRight,
                      Metrics::ItemView_ItemMarginBottom + Metrics::ItemView_ItemMarginTop);
}

//______________________________________________________________
bool Style::drawFramePrimitive(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    // copy palette and rect
    const auto &palette(option->palette);
    const auto &rect(option->rect);

    // copy state
    const State &state(option->state);
    if (!(state & (State_Sunken | State_Raised))) {
        return true;
    }

    const bool isInputWidget((widget && widget->testAttribute(Qt::WA_Hover))
                             || (isQtQuickControl(option, widget) && option->styleObject->property("elementType").toString() == QStringLiteral("edit")));

    const bool enabled(state & State_Enabled);
    const bool mouseOver(enabled && isInputWidget && (state & State_MouseOver));
    const bool hasFocus(enabled && isInputWidget && (state & State_HasFocus));

    // focus takes precedence over mouse over
    _animations->inputWidgetEngine().updateState(widget, AnimationFocus, hasFocus);
    _animations->inputWidgetEngine().updateState(widget, AnimationHover, mouseOver && !hasFocus);

    // retrieve animation mode and opacity
    const AnimationMode mode(_animations->inputWidgetEngine().frameAnimationMode(widget));
    const qreal opacity(_animations->inputWidgetEngine().frameOpacity(widget));

    if (widget && widget->property(PropertyNames::bordersSides).isValid()) {
        if (_helper->isAurora() && widget->window()->property("_breeze_ng_glass").toBool()) {
            // Aurora: the list of pages of a settings dialog is a card on the window's glass, as the sidebar of
            // Dolphin NG: a rounded veil with a little air around it, no box, no lines
            painter->setRenderHint(QPainter::Antialiasing, true);
            painter->setPen(Qt::NoPen);
            painter->setBrush(_helper->auroraVeilColor(palette, false));
            // (the air is for a list, which keeps its rows inside its frame. A plain frame that holds other widgets,
            // as the display of KCalc, lays them out to its very edge: the card is the whole frame, or they stick out)
            if (!qobject_cast<const QAbstractScrollArea *>(widget)) {
                // (a display, as KCalc's: its status line, its input line and its result are one field, the way the
                // application lays them out, with no margin above or below. As a card with two fields inside, the
                // empty status line read as a wide padding above them and none below)
                const bool dark = _helper->isDark(palette);
                painter->setPen(dark ? QPen(Qt::NoPen) : QPen(_helper->alphaColor(_helper->ink(palette), 0.10), 1));
                painter->setBrush(_helper->inputBackground(palette));
                const qreal half = dark ? 0 : 0.5;
                const QPoint inset = widget->property("_breeze_ng_display_inset").toPoint();
                painter->drawRoundedRect(QRectF(rect).adjusted(inset.x() + half, half, -inset.y() - half, -half), 8, 8);
                return true;
            }
            // (as every other sidebar's card: with "sidebar without borders" (SidebarFlush) it runs past the window's
            // side and foot where the list lies on them; it kept its 5 px of air, the only sidebar that did, his
            // screenshot of Konsole's settings, 2026-12-18)
            _helper->renderAuroraSideCard(painter, QRectF(rect), palette, _helper->sideCardEdges(widget, QRectF(rect)), 5);
            return true;
        }
        const auto background(palette.base().color());
        const auto outline(_helper->frameOutlineColor(palette));
        _helper->renderFrameWithSides(painter, rect, background, widget->property(PropertyNames::bordersSides).value<Qt::Edges>(), outline);

        return true;
    }

    // render
    // (any side panel of a glass window: the veil mark is set only when the panel filled itself, and a dock's list that
    // did not stood on the bare glass, the same as the window)
    if (_helper->isAurora() && widget && widget->property(PropertyNames::sidePanelView).toBool() && widget->window()->property("_breeze_ng_glass").toBool()
        && !widget->inherits("KFilePlacesView")) {
        // Aurora: a side panel is a card on the glass, as the sidebar of Dolphin NG
        _helper->renderAuroraSideCard(painter, QRectF(rect), palette, _helper->sideCardEdges(widget, QRectF(rect)));
    } else if (!StyleConfigData::sidePanelDrawFrame() && widget && widget->property(PropertyNames::sidePanelView).toBool()) {
        const auto outline(_helper->sidePanelOutlineColor(palette, hasFocus, opacity, mode));
        const bool reverseLayout(option->direction == Qt::RightToLeft);
        const Side side(reverseLayout ? SideRight : SideLeft);
        _helper->renderSidePanelFrame(painter, rect, outline, side);

    } else {
        if (_frameShadowFactory->isRegistered(widget)) {
            // update frame shadow factory
            _frameShadowFactory->updateShadowsGeometry(widget, rect);
            _frameShadowFactory->updateState(widget, hasFocus, mouseOver, opacity, mode);
        }

        // Breeze NG Aurora: the frame of a list, a tree or a table in a glass window is the card of the settings pages
        // (Helper::renderAuroraPageCard, at the frame's radius: the view's rows reach its corners), so that a page of
        // widgets matches the pages of Qt Quick beside it (Device Actions, USB devices: a bare veil, 2026-12-21)
        if (_helper->isAurora() && qobject_cast<const QAbstractItemView *>(widget) && widget->window()->property("_breeze_ng_glass").toBool()) {
            _helper->renderAuroraPageCard(painter, QRectF(rect), palette, false, _helper->frameRadius(PenWidth::Frame) + 2);
            return true;
        }
        // Breeze NG Aurora: inside a glass window a frame is a veil, not a box of the Base colour (see polishScrollArea
        // and the general rule in polish(): what keeps a solid background of its own covers the veil anyway)
        const bool veil = widget && (widget->property("_breeze_ng_veil").toBool() || (_helper->isAurora() && widget->window()->property("_breeze_ng_glass").toBool()));
        const auto background(veil ? _helper->auroraVeilColor(palette, false) : palette.base().color());
        const auto outline(_helper->frameOutlineColor(palette, mouseOver, hasFocus, opacity, mode));
        _helper->renderFrame(painter, rect, background, outline);
    }

    return true;
}

//______________________________________________________________
bool Style::drawFrameLineEditPrimitive(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    // copy palette and rect
    const auto &palette(option->palette);
    const auto &rect(option->rect);

    if (widget) {
        const auto borders = widget->property(PropertyNames::bordersSides);
        if (borders.isValid()) {
            const auto value = borders.value<Qt::Edges>();

            // copy state
            const State &state(option->state);
            const bool enabled(state & State_Enabled);
            const bool mouseOver(enabled && (state & State_MouseOver));
            const bool hasFocus(enabled && (state & State_HasFocus));

            // Draw background
            const auto &background = palette.color(QPalette::Base);
            painter->setPen(Qt::NoPen);
            painter->setBrush(background);
            painter->drawRect(rect);

            // Draw focus frame
            if (mouseOver || hasFocus) {
                // Retrieve animation mode and opacity
                const AnimationMode mode(_animations->inputWidgetEngine().frameAnimationMode(widget));
                const qreal opacity(_animations->inputWidgetEngine().frameOpacity(widget));

                const auto outline(hasHighlightNeutral(widget, option, mouseOver, hasFocus)
                                       ? _helper->neutralText(palette)
                                       : _helper->frameOutlineColor(palette, mouseOver, hasFocus, opacity, mode));

                auto outlineRect = rect.adjusted(0, 0, -1, -1);
                if (value & Qt::LeftEdge) {
                    outlineRect = outlineRect.adjusted(1, 0, 0, 0);
                }
                if (value & Qt::TopEdge) {
                    outlineRect = outlineRect.adjusted(0, 1, 0, 0);
                }
                if (value & Qt::RightEdge) {
                    outlineRect = outlineRect.adjusted(0, 0, -1, 0);
                }
                if (value & Qt::BottomEdge) {
                    outlineRect = outlineRect.adjusted(0, 0, 0, -1);
                }

                painter->setPen(outline);
                painter->setBrush(Qt::NoBrush);
                painter->drawRect(outlineRect);
            }

            // Draw border
            const auto borderColor = _helper->frameOutlineColor(palette, false, false, 1, AnimationMode::AnimationNone);
            painter->setRenderHint(QPainter::Antialiasing, false);
            painter->setBrush(Qt::NoBrush);
            painter->setPen(borderColor);

            if (value & Qt::LeftEdge) {
                painter->drawLine(rect.topLeft(), rect.bottomLeft());
            }
            if (value & Qt::RightEdge) {
                painter->drawLine(rect.topRight(), rect.bottomRight());
            }
            if (value & Qt::TopEdge) {
                painter->drawLine(rect.topLeft(), rect.topRight());
            }
            if (value & Qt::BottomEdge) {
                painter->drawLine(rect.bottomLeft(), rect.bottomRight());
            }

            return true;
        }
    }

    // make sure there is enough room to render frame
    // (Aurora: a field a little short of the full frame, as the location bar in a tool bar is, is drawn as every
    // other field, with its hairline and the shade inside its top edge. As a plain block it was the one field of the
    // window without them, beside the search field that has them)
    if (rect.height() < 2 * Metrics::LineEdit_FrameWidth + option->fontMetrics.height() && !(_helper->isAurora() && rect.height() >= 24)) {
        const auto background = _helper->inputBackground(palette); // Breeze NG

        painter->setPen(Qt::NoPen);
        painter->setBrush(background);
        if (rect.height() >= 24) {
            // Breeze NG: a field a little short of the full frame (a location bar in a tool bar) is still a field:
            // the corners of every other one, not a square block (in every look: Soft drew the square block)
            painter->setRenderHint(QPainter::Antialiasing);
            const qreal radius = qMin<qreal>(_helper->frameRadius(PenWidth::NoPen), rect.height() / 2.0);
            painter->drawRoundedRect(QRectF(rect), radius, radius);
        } else {
            painter->drawRect(rect);
        }
        return true;

    } else {
        // copy state
        const State &state(option->state);
        // the location bar's path (KUrlNavigator) asks for this frame under its buttons. An older KIO (6.24) asks
        // without State_Enabled: it came out as a field that cannot be used, a dashed outline with no ground
        const bool locationBar = widget && widget->inherits("KUrlNavigator");
        const bool enabled((state & State_Enabled) || locationBar);
        // (the path of the location bar is a row of buttons, not where one types: no glow under the pointer and no
        // accent edge for the view that is active, which the bar reports as focus. It stays the plain slot)
        const bool mouseOver(enabled && (state & State_MouseOver) && !locationBar);
        const bool hasFocus(enabled && (state & State_HasFocus) && !locationBar);

        // focus takes precedence over mouse over
        _animations->inputWidgetEngine().updateState(widget, AnimationFocus, hasFocus);
        _animations->inputWidgetEngine().updateState(widget, AnimationHover, mouseOver && !hasFocus);

        // retrieve animation mode and opacity
        const AnimationMode mode(_animations->inputWidgetEngine().frameAnimationMode(widget));
        const qreal opacity(_animations->inputWidgetEngine().frameOpacity(widget));

        // render: Breeze NG: the field keeps its resting edge; attention is a neon glow inside it, faded in and out
        // (Aurora: the path is not where one types but a row of buttons: its ground is a sheet of its own (dark: the card
        // of the panels; light: see below), not a field's; the field proper appears when the path is
        // edited)
        // (2026-12-01, asked for: on a dark scheme the path is a field as every other, the dark slot with its hairline
        // and the shade inside its top edge. On the panels' card, beside the search field of the same row, it read as
        // another kind of thing. Light schemes keep the white sheet, which the search beside it shares: see barField)
        if (_helper->isAurora()) {
            // (2026-12-03: every field of Aurora is a pill, see Helper::renderAuroraPillField. The location bar's path
            // too, which was already one on light schemes)
            const bool wrong = hasHighlightNeutral(widget, option, mouseOver, hasFocus);
            _helper->renderAuroraPillField(painter, rect, palette, enabled, mouseOver, hasFocus, wrong ? _helper->neutralText(palette) : QColor());
            return true;
        }
        const bool pathPill = locationBar && _helper->isAurora() && !_helper->isDark(palette);
        if (pathPill) {
            // (light: white that lets a little of the blurred glass through, lighter than a field's 97 %; the
            // card of the panels read grey beside the white field of the search)
            _helper->renderFrame(painter, rect, QColor(255, 255, 255, 209), _helper->alphaColor(_helper->ink(palette), 0.10));
            return true;
        }
        auto background = _helper->inputBackground(palette);
        bool barField = false;
        if (_helper->isAurora() && !_helper->isDark(palette) && enabled && !isQtQuickControl(option, widget)) {
            // a field in a tool bar (a search beside the location bar): the same white sheet as the path, a little of
            // the glass through it, so that the row is of one kind (and, below, the path's fainter edge and no shade
            // inside its top edge: with them it still read as another kind of thing beside the path)
            for (const QWidget *parent = widget ? widget->parentWidget() : nullptr; parent && !parent->isWindow(); parent = parent->parentWidget()) {
                if (parent->inherits("QToolBar")) {
                    background = QColor(255, 255, 255, 209);
                    barField = true;
                    break;
                }
            }
        }
        const bool neutral = hasHighlightNeutral(widget, option, mouseOver, hasFocus);
        // (only a field of widgets: a Qt Quick one is drawn into an offscreen view cleared to nothing, where a lighter,
        // more see-through ground came out a grey block once laid on the window)
        const bool readOnly = (state & State_ReadOnly) && !isQtQuickControl(option, widget);
        QColor edge = neutral ? _helper->neutralText(palette) : _helper->frameOutlineColor(palette, false, false, 1.0, AnimationNone);
        if (_helper->isGlass() && !neutral) {
            // a field is a slot in the glass: a hairline round it so that it reads as one (a flat block of veil, the
            // same tone as a button, did not say "type here"); one that cannot be typed into is the same slot, its
            // ground much lighter, so that its text (a font's name, a path) still reads as the content
            edge = _helper->alphaColor(_helper->ink(palette), _helper->isDark(palette) ? 0.22 : 0.12);
            if (_helper->isAurora()) {
                // (2026-12-02, asked for: every field as the location bar was, a plain slot of the field's colour.
                // Dark: no hairline; light: the path's faint one. And no shade inside the top edge, below. The
                // hairline and the shade made the search field another kind of thing beside the location bar)
                edge = _helper->isDark(palette) ? QColor(0, 0, 0, 0) : _helper->alphaColor(_helper->ink(palette), 0.10);
            }
            if (!enabled || readOnly) {
                background = _helper->alphaColor(background, 0.40);
                edge = _helper->alphaColor(edge, enabled ? 0.9 : 0.6);
            }
        }
        // Aurora, the controls of 2026-11-24: a focused field is edged with the accent (the glow inside stays, softer);
        // a field that cannot be used is only a dashed outline, no ground
        const bool dashed = _helper->isAurora() && !enabled && !isQtQuickControl(option, widget);
        if (barField && !neutral) {
            edge = _helper->alphaColor(_helper->ink(palette), 0.10);
        }
        if (_helper->isAurora() && hasFocus && !neutral) {
            edge = _helper->auroraAccent(palette, 1.0);
        }
        if (dashed) {
            _helper->renderFrame(painter, rect, QColor(0, 0, 0, 0), QColor(0, 0, 0, 0));
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing, true);
            QPen pen(_helper->alphaColor(_helper->ink(palette), _helper->isDark(palette) ? 0.28 : 0.24), 1.0, Qt::DashLine);
            pen.setDashPattern({3, 3});
            painter->setPen(pen);
            painter->setBrush(Qt::NoBrush);
            const qreal radius = _helper->frameRadius(PenWidth::Frame);
            painter->drawRoundedRect(QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
            painter->restore();
            return true;
        }
        _helper->renderFrame(painter, rect, background, edge);
        if (_helper->isGlass() && !_helper->isAurora() && enabled && !readOnly && !barField) {
            // and a soft shade along the inside of its top edge, as a slot has: light from above
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing, true);
            const QRectF inner = QRectF(rect).adjusted(1.5, 1.5, -1.5, -1.5);
            const qreal radius = qMax<qreal>(0.0, _helper->frameRadius(PenWidth::NoPen) - 1.5);
            QPainterPath slot;
            slot.addRoundedRect(inner, radius, radius);
            painter->setClipPath(slot);
            QLinearGradient shade(inner.topLeft(), inner.topLeft() + QPointF(0, 5));
            const QColor shadeColor = _helper->isDark(palette) ? QColor(0, 0, 0, 92) : _helper->alphaColor(_helper->ink(palette), 0.07);
            shade.setColorAt(0.0, shadeColor);
            shade.setColorAt(1.0, _helper->alphaColor(shadeColor, 0.0));
            painter->fillRect(QRectF(inner.left(), inner.top(), inner.width(), 5), shade);
            painter->restore();
        }
        qreal strength = 0.0;
        if (mode == AnimationFocus) {
            strength = opacity;
        } else if (hasFocus) {
            strength = 1.0;
        } else if (mode == AnimationHover) {
            strength = 0.45 * opacity;
        } else if (mouseOver) {
            strength = 0.45;
        }
        if (_helper->isAurora() && !neutral) {
            strength *= 0.55; // (the accent edge says it now)
        }
        _helper->renderNgGlow(painter, rect, neutral ? _helper->neutralText(palette) : _helper->focusColor(palette), strength);
    }

    return true;
}

//___________________________________________________________________________________
bool Style::drawFrameFocusRectPrimitive(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    // no focus indicator on buttons / scrollbars, since it is rendered elsewhere
    if (qobject_cast<const QAbstractButton *>(widget) || qobject_cast<const QScrollBar *>(widget) || qobject_cast<const QGroupBox *>(widget)) {
        return true;
    }

    // no focus indicator on ComboBox list items
    if (widget && widget->inherits("QComboBoxListView")) {
        return true;
    }
    // nor on the days of a calendar on Aurora: the chosen day is its disc (a square block around it was the focus)
    if (_helper->isAurora() && widget && (widget->objectName() == QLatin1String("qt_calendar_calendarview")
                                         || (widget->parentWidget() && widget->parentWidget()->objectName() == QLatin1String("qt_calendar_calendarview")))) {
        return true;
    }

    if (option->styleObject && option->styleObject->property("elementType") == QLatin1String("button")) {
        return true;
    }

    const State &state(option->state);
    if (!(state & State_HasFocus)) {
        return true;
    }

    const auto &palette(option->palette);
    auto outlineColor(palette.color(HighlightColor));
    const auto focusRectOption = qstyleoption_cast<const QStyleOptionFocusRect *>(option);
    if (focusRectOption && focusRectOption->backgroundColor.isValid()) {
        outlineColor = focusRectOption->backgroundColor;
    }
    outlineColor = outlineColor.lighter(Metrics::Focus_LightenColorValue);

    auto drawItemViewFocus = [option, painter, widget, outlineColor, this]() {
        auto rect(option->rect);

        QStyleOptionViewItem viewItemOption;
        if (widget) {
            viewItemOption.initFrom(widget);
        }
        viewItemOption.viewItemPosition = QStyleOptionViewItem::ViewItemPosition::OnlyOne;
        rect = rect.marginsRemoved(_helper->itemViewItemMargins(&viewItemOption));

        if (rect.width() < 10) {
            return;
        }

        _helper->renderFocusRect(painter, rect, Qt::transparent, outlineColor, AllSides);
    };

    // no focus indicator on selected list items
    if (qobject_cast<const QAbstractItemView *>(widget)) {
        if (!(state & State_Selected)) {
            drawItemViewFocus();
        }
        return true;
    }

    // Dolphin uses these
    if (qobject_cast<const QGraphicsWidget *>(option->styleObject)) {
        drawItemViewFocus();
        return true;
    }

    const auto itemView = qobject_cast<const QAbstractItemView *>(option->styleObject);
    if (itemView && itemView->selectionModel()) {
        if (!itemView->selectionModel()->hasSelection()) {
            drawItemViewFocus();
        }
        return true;
    }

    const auto rect(option->rect.adjusted(0, 0, 0, 1));

    if (rect.width() < 10) {
        return true;
    }

    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->setPen(outlineColor);
    painter->drawLine(QPoint(rect.bottomLeft() - QPoint(0, 1)), QPoint(rect.bottomRight() - QPoint(0, 1)));

    return true;
}

//___________________________________________________________________________________
bool Style::drawFrameMenuPrimitive(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    // only draw frame for (expanded) toolbars and QtQuick controls
    // do nothing for other cases, for which frame is rendered via drawPanelMenuPrimitive
    if (qobject_cast<const QToolBar *>(widget)) {
        const auto &palette(option->palette);
        const auto background(_helper->frameBackgroundColor(palette));
        const auto outline(_helper->frameOutlineColor(palette));

        const bool hasAlpha(_helper->hasAlphaChannel(widget));
        _helper->renderMenuFrame(painter, option->rect, background, outline, hasAlpha);

    } else if (isQtQuickControl(option, widget)) {
        const auto &palette(option->palette);
        const auto background(_helper->frameBackgroundColor(palette));
        const auto outline(_helper->frameOutlineColor(palette));

        const bool hasAlpha(_helper->hasAlphaChannel(widget));
        _helper->renderMenuFrame(painter, option->rect, background, outline, hasAlpha);
    }

    return true;
}

//______________________________________________________________
bool Style::drawFrameGroupBoxPrimitive(const QStyleOption *option, QPainter *painter, const QWidget *) const
{
    // cast option and check
    const auto frameOption(qstyleoption_cast<const QStyleOptionFrame *>(option));
    if (!frameOption) {
        return true;
    }

    // no frame for flat groupboxes
    if (frameOption->features & QStyleOptionFrame::Flat) {
        return true;
    }

    // normal frame
    const auto &palette(option->palette);
    auto background(_helper->frameBackgroundColor(palette));
    auto outline(_helper->frameOutlineColor(palette));
    // Aurora, the controls of 2026-11-24: a group box is a card of the glass, a veil with a light hairline (the solid
    // mix of window and base it had made every card an opaque block on the glass)
    painter->setClipRegion(option->rect);
    if (_helper->isAurora()) {
        _helper->renderAuroraCard(painter, QRectF(option->rect), palette, _helper->frameRadius(PenWidth::Frame));
        return true;
    }

    /*
     * need to reset painter's clip region in order to paint behind textbox label
     * (was taken out in QCommonStyle)
     */

    _helper->renderFrame(painter, option->rect, background, outline);

    return true;
}

//___________________________________________________________________________________
bool Style::drawFrameTabWidgetPrimitive(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    // cast option and check
    const auto tabOption(qstyleoption_cast<const QStyleOptionTabWidgetFrame *>(option));
    if (!tabOption) {
        return true;
    }

    // do nothing if tabbar is hidden
    const bool isQtQuickControl(this->isQtQuickControl(option, widget));
    if (tabOption->tabBarSize.isEmpty() && !isQtQuickControl) {
        return true;
    }

    // adjust rect to handle overlaps
    auto rect(option->rect);

    const auto tabBarRect(tabOption->tabBarRect);
    const QSize tabBarSize(tabOption->tabBarSize);

    // define colors
    const auto &palette(option->palette);
    const auto background(_helper->tabPanelColor(palette)); // Breeze NG: body and current tab are one sheet
    const QColor outline;

    Corners corners = AllCorners;

    // adjust corners to deal with oversized tabbars
    switch (tabOption->shape) {
    case QTabBar::RoundedNorth:
    case QTabBar::TriangularNorth:
        if (isQtQuickControl) {
            rect.adjust(-1, -1, 1, 0);
        }
        if (tabBarSize.width() >= rect.width() - 2 * Metrics::Frame_FrameRadius) {
            corners &= ~CornersTop;
        }
        if (tabBarRect.left() < rect.left() + Metrics::Frame_FrameRadius) {
            corners &= ~CornerTopLeft;
        }
        if (tabBarRect.right() > rect.right() - Metrics::Frame_FrameRadius) {
            corners &= ~CornerTopRight;
        }
        break;

    case QTabBar::RoundedSouth:
    case QTabBar::TriangularSouth:
        if (isQtQuickControl) {
            rect.adjust(-1, 0, 1, 1);
        }
        if (tabBarSize.width() >= rect.width() - 2 * Metrics::Frame_FrameRadius) {
            corners &= ~CornersBottom;
        }
        if (tabBarRect.left() < rect.left() + Metrics::Frame_FrameRadius) {
            corners &= ~CornerBottomLeft;
        }
        if (tabBarRect.right() > rect.right() - Metrics::Frame_FrameRadius) {
            corners &= ~CornerBottomRight;
        }
        break;

    case QTabBar::RoundedWest:
    case QTabBar::TriangularWest:
        if (isQtQuickControl) {
            rect.adjust(-1, 0, 0, 0);
        }
        if (tabBarSize.height() >= rect.height() - 2 * Metrics::Frame_FrameRadius) {
            corners &= ~CornersLeft;
        }
        if (tabBarRect.top() < rect.top() + Metrics::Frame_FrameRadius) {
            corners &= ~CornerTopLeft;
        }
        if (tabBarRect.bottom() > rect.bottom() - Metrics::Frame_FrameRadius) {
            corners &= ~CornerBottomLeft;
        }
        break;

    case QTabBar::RoundedEast:
    case QTabBar::TriangularEast:
        if (isQtQuickControl) {
            rect.adjust(0, 0, 1, 0);
        }
        if (tabBarSize.height() >= rect.height() - 2 * Metrics::Frame_FrameRadius) {
            corners &= ~CornersRight;
        }
        if (tabBarRect.top() < rect.top() + Metrics::Frame_FrameRadius) {
            corners &= ~CornerTopRight;
        }
        if (tabBarRect.bottom() > rect.bottom() - Metrics::Frame_FrameRadius) {
            corners &= ~CornerBottomRight;
        }
        break;

    default:
        break;
    }

    _helper->renderTabWidgetFrame(painter, rect, background, outline, corners);

    return true;
}

//___________________________________________________________________________________
bool Style::drawFrameTabBarBasePrimitive(const QStyleOption *option, QPainter *painter, const QWidget *) const
{
    // Breeze NG: no base line under the tabs
    Q_UNUSED(option)
    Q_UNUSED(painter)
    return true;

    // tabbar frame used either for 'separate' tabbar, or in 'document mode'

    // cast option and check
    const auto tabOption(qstyleoption_cast<const QStyleOptionTabBarBase *>(option));
    if (!tabOption) {
        return true;
    }

    // get rect, orientation, palette
    const QRectF rect(option->rect);
    const auto outline(_helper->frameOutlineColor(option->palette));

    // setup painter
    painter->setBrush(Qt::NoBrush);
    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->setPen(QPen(outline, PenWidth::Frame));

    // render
    switch (tabOption->shape) {
    case QTabBar::RoundedNorth:
    case QTabBar::TriangularNorth:
        painter->drawLine(rect.bottomLeft() - QPointF(1, 0), rect.bottomRight() + QPointF(1, 0));
        break;

    case QTabBar::RoundedSouth:
    case QTabBar::TriangularSouth:
        painter->drawLine(rect.topLeft() - QPointF(1, 0), rect.topRight() + QPointF(1, 0));
        break;

    case QTabBar::RoundedWest:
    case QTabBar::TriangularWest:
        painter->drawLine(rect.topRight() - QPointF(0, 1), rect.bottomRight() + QPointF(1, 0));
        break;

    case QTabBar::RoundedEast:
    case QTabBar::TriangularEast:
        painter->drawLine(rect.topLeft() - QPointF(0, 1), rect.bottomLeft() + QPointF(1, 0));
        break;

    default:
        break;
    }

    return true;
}

//___________________________________________________________________________________
bool Style::drawFrameWindowPrimitive(const QStyleOption *option, QPainter *painter, const QWidget *) const
{
    // copy rect and palette
    const auto &rect(option->rect);
    const auto &palette(option->palette);
    const State state(option->state);
    const bool selected(state & State_Selected);

    // render frame outline
    const auto outline(_helper->frameOutlineColor(palette, false, selected));
    _helper->renderMenuFrame(painter, rect, QColor(), outline);

    return true;
}

//___________________________________________________________________________________
bool Style::drawIndicatorArrowPrimitive(ArrowOrientation orientation, const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    // store rect and palette
    const auto &rect(option->rect);
    const auto &palette(option->palette);

    // store state
    const State &state(option->state);
    const bool enabled(state & State_Enabled);
    bool mouseOver(enabled && (state & State_MouseOver));
    bool hasFocus(enabled && (state & State_HasFocus));

    // detect special buttons
    const bool inTabBar(widget && qobject_cast<const QTabBar *>(widget->parentWidget()));
    const bool inToolButton(qstyleoption_cast<const QStyleOptionToolButton *>(option));

    // color
    QColor color;
    if (inTabBar) {
        // for tabbar arrows one uses animations to get the arrow color
        /*
         * get animation state
         * there is no need to update the engine since this was already done when rendering the frame
         */
        const AnimationMode mode(_animations->widgetStateEngine().buttonAnimationMode(widget));
        const qreal opacity(_animations->widgetStateEngine().buttonOpacity(widget));
        color = _helper->arrowColor(palette, mouseOver, hasFocus, opacity, mode);

    } else if (mouseOver && !inToolButton) {
        color = _helper->hoverColor(palette);

    } else if (inToolButton) {
        const bool flat(state & State_AutoRaise);

        // cast option
        const QStyleOptionToolButton *toolButtonOption(static_cast<const QStyleOptionToolButton *>(option));
        const auto menuStyle = BreezePrivate::toolButtonMenuArrowStyle(toolButtonOption);
        const bool sunken = state & State_Sunken;
        const bool checked = state & State_On;
        const bool arrowHover = mouseOver && (toolButtonOption->activeSubControls & SC_ToolButtonMenu);
        if (flat && menuStyle != BreezePrivate::ToolButtonMenuArrowStyle::None) {
            if (sunken && !mouseOver) {
                color = palette.color(QPalette::HighlightedText);
            } else if (checked && !mouseOver) {
                color = _helper->arrowColor(palette, QPalette::WindowText);
            } else if (checked && arrowHover) {
                // If the button is checked we have a focus color tinted background on hover
                color = palette.color(QPalette::HighlightedText);
            } else {
                // for menu arrows in flat toolbutton one uses animations to get the arrow color
                // handle arrow over animation
                _animations->toolButtonEngine().updateState(widget, AnimationHover, arrowHover);

                const bool animated(_animations->toolButtonEngine().isAnimated(widget, AnimationHover));
                const qreal opacity(_animations->toolButtonEngine().opacity(widget, AnimationHover));

                color = _helper->arrowColor(palette, arrowHover, false, opacity, animated ? AnimationHover : AnimationNone);
            }

        } else if (flat) {
            if (sunken && hasFocus && !mouseOver) {
                color = palette.color(QPalette::WindowText);
            } else {
                color = _helper->arrowColor(palette, QPalette::WindowText);
            }

        } else if (hasFocus && !mouseOver) {
            color = palette.color(QPalette::ButtonText);

        } else {
            color = _helper->arrowColor(palette, QPalette::ButtonText);
        }

    } else {
        color = _helper->arrowColor(palette, QPalette::WindowText);
    }

    // render
    _helper->renderArrow(painter, rect, color, orientation);

    return true;
}

//___________________________________________________________________________________
bool Style::drawIndicatorHeaderArrowPrimitive(const QStyleOption *option, QPainter *painter, const QWidget *) const
{
    const auto headerOption(qstyleoption_cast<const QStyleOptionHeader *>(option));
    const State &state(option->state);

    // arrow orientation
    ArrowOrientation orientation(ArrowNone);
    if (state & State_UpArrow || (headerOption && headerOption->sortIndicator == QStyleOptionHeader::SortUp)) {
        orientation = ArrowUp;
    } else if (state & State_DownArrow || (headerOption && headerOption->sortIndicator == QStyleOptionHeader::SortDown)) {
        orientation = ArrowDown;
    }
    if (orientation == ArrowNone) {
        return true;
    }

    // invert arrows if requested by (hidden) options
    if (StyleConfigData::viewInvertSortIndicator()) {
        orientation = (orientation == ArrowUp) ? ArrowDown : ArrowUp;
    }

    // state, rect and palette
    const auto &rect(option->rect);
    const auto &palette(option->palette);

    // define color and polygon for drawing arrow
    const auto color = _helper->arrowColor(palette, QPalette::ButtonText);

    // render
    _helper->renderArrow(painter, rect, color, orientation);

    return true;
}

//______________________________________________________________
bool Style::drawPanelButtonCommandPrimitive(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    // button state
    bool enabled = option->state & QStyle::State_Enabled;
    bool activeFocus = option->state & QStyle::State_HasFocus;
    // Using `widget->focusProxy() == nullptr` to work around a possible Qt bug
    // where buttons that have a focusProxy still show focus.
    bool visualFocus = activeFocus && option->state & QStyle::State_KeyboardFocusChange && (widget == nullptr || widget->focusProxy() == nullptr);
    bool hovered = option->state & QStyle::State_MouseOver;
    bool down = option->state & QStyle::State_Sunken;
    bool checked = option->state & QStyle::State_On;
    bool flat = false;
    bool hasMenu = false;
    // Use to determine if this button is a default button.
    bool defaultButton = false;
    bool hasNeutralHighlight = hasHighlightNeutral(widget, option);
    bool roundButton = widget ? widget->property(PropertyNames::roundButton).toBool() : false;
    if (!roundButton && option->styleObject) {
        roundButton = option->styleObject->property(PropertyNames::roundButton).toBool();
    }

    const auto buttonOption = qstyleoption_cast<const QStyleOptionButton *>(option);
    if (buttonOption) {
        flat = buttonOption->features & QStyleOptionButton::Flat;
        hasMenu = buttonOption->features & QStyleOptionButton::HasMenu;
        // If autoDefault is re-enabled by undoing a change to this file and
        // we decide that the default button highlight moving around outside
        // of the QDialogButtonBox is annoying, we could add
        // ` && widget->parentWidget()->inherits("QDialogButtonBox")`.
        // The downside would be that you can't see which button is the
        // default button when a QPushButton in a QDialog outside of a
        // QDialogButtonBox is focused.
        defaultButton = buttonOption->features & QStyleOptionButton::DefaultButton;
    }

    // NOTE: Using focus animation for bg down because the pressed animation only works on press when enabled for buttons and not on release.
    _animations->widgetStateEngine().updateState(widget, AnimationFocus, down && enabled);
    // NOTE: Using hover animation for all pen animations to prevent flickering when closing the menu.
    _animations->widgetStateEngine().updateState(widget, AnimationHover, (hovered || visualFocus || down) && enabled);
    qreal bgAnimation = _animations->widgetStateEngine().opacity(widget, AnimationFocus);
    qreal penAnimation = _animations->widgetStateEngine().opacity(widget, AnimationHover);

    QHash<QByteArray, bool> stateProperties;
    stateProperties["enabled"] = enabled;
    stateProperties["visualFocus"] = visualFocus;
    stateProperties["hovered"] = hovered;
    stateProperties["down"] = down;
    stateProperties["checked"] = checked;
    stateProperties["flat"] = flat;
    stateProperties["hasMenu"] = hasMenu;
    stateProperties["defaultButton"] = defaultButton;
    stateProperties["hasNeutralHighlight"] = hasNeutralHighlight;
    stateProperties["isActiveWindow"] = widget ? widget->isActiveWindow() : true;
    stateProperties["roundButton"] = roundButton;

    // Breeze NG: the buttons of a location bar are as tall as the bar, so their hover covered the field's rim: inside the
    // field, as a selection inside a pill
    QRect rect = option->rect;
    if (flat && widget && widget->parentWidget() && widget->parentWidget()->inherits("KUrlNavigator") && rect.height() > 16) {
        rect.adjust(1, 3, -1, -3);
    }
    _helper->renderButtonFrame(painter, rect, option->palette, stateProperties, bgAnimation, penAnimation);

    return true;
}

//______________________________________________________________
bool Style::drawPanelButtonToolPrimitive(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    // a button of Qt Quick with its menu open and joined under it (Menu.qml of org.kde.breezeng places the menu, the
    // Kirigami plugin marks the button, "left" or "right" as the menu lies): the top of the one shape, the menus' sheet,
    // as a select of Qt Quick with its list open (drawComboBoxComplexControl)
    if (_helper->isAurora() && isQtQuickControl(option, widget) && option->styleObject) {
        const QObject *control = option->styleObject->property("control").value<QObject *>();
        const QString joinedSide = control ? control->property("_breeze_ng_menu_joined").toString() : QString();
        if (!joinedSide.isEmpty()) {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing, true);
            const QRectF r(option->rect);
            const qreal radius = qMin(r.height() / 2.0, 12.0);
            QPainterPath shape;
            shape.moveTo(r.left(), r.bottom() + 1);
            shape.lineTo(r.left(), r.top() + radius);
            shape.arcTo(QRectF(r.left(), r.top(), 2 * radius, 2 * radius), 180, -90);
            shape.lineTo(r.right() - radius, r.top());
            shape.arcTo(QRectF(r.right() - 2 * radius, r.top(), 2 * radius, 2 * radius), 90, -90);
            shape.lineTo(r.right(), r.bottom() + 1);
            shape.closeSubpath();
            if (joinedSide == QLatin1String("top")) { // (the menu above the button: the shape upside down)
                QTransform flip;
                flip.translate(0, r.top() + r.bottom());
                flip.scale(1, -1);
                shape = flip.map(shape);
            }
            const QColor own = control->property("_breeze_ng_menu_joined_bg").value<QColor>(); // (a menu of widgets: its own sheet)
            painter->fillPath(shape, own.isValid() ? own : ngMenuSheetColour());
            // the menu's edge along the button's sides and top (the open side left open)
            const QColor edge = control->property("_breeze_ng_menu_joined_edge").value<QColor>();
            if (edge.isValid() && edge.alpha() > 0) {
                const QRectF e = r.adjusted(0.5, 0.5, -0.5, 0);
                const qreal er = qMax(0.0, radius - 0.5);
                QPainterPath line;
                line.moveTo(e.left(), e.bottom() + 1);
                line.lineTo(e.left(), e.top() + er);
                line.arcTo(QRectF(e.left(), e.top(), 2 * er, 2 * er), 180, -90);
                line.lineTo(e.right() - er, e.top());
                line.arcTo(QRectF(e.right() - 2 * er, e.top(), 2 * er, 2 * er), 90, -90);
                line.lineTo(e.right(), e.bottom() + 1);
                if (joinedSide == QLatin1String("top")) {
                    QTransform flip;
                    flip.translate(0, r.top() + r.bottom());
                    flip.scale(1, -1);
                    line = flip.map(line);
                }
                painter->setPen(QPen(edge, 1));
                painter->setBrush(Qt::NoBrush);
                painter->drawPath(line);
            }
            painter->restore();
            return true;
        }
    }
    // button state
    bool enabled = option->state & QStyle::State_Enabled;
    bool activeFocus = option->state & QStyle::State_HasFocus;
    bool visualFocus = activeFocus && option->state & QStyle::State_KeyboardFocusChange && (widget == nullptr || widget->focusProxy() == nullptr);
    bool hovered = option->state & QStyle::State_MouseOver;
    bool down = option->state & QStyle::State_Sunken;
    bool checked = option->state & QStyle::State_On;
    bool flat = option->state & QStyle::State_AutoRaise;
    bool hasNeutralHighlight = hasHighlightNeutral(widget, option);

    // NOTE: Using focus animation for bg down because the pressed animation only works on press when enabled for buttons and not on release.
    _animations->widgetStateEngine().updateState(widget, AnimationFocus, down && enabled);
    // NOTE: Using hover animation for all pen animations to prevent flickering when closing the menu.
    _animations->widgetStateEngine().updateState(widget, AnimationHover, (hovered || visualFocus || down) && enabled);
    qreal bgAnimation = _animations->widgetStateEngine().opacity(widget, AnimationFocus);
    qreal penAnimation = _animations->widgetStateEngine().opacity(widget, AnimationHover);

    QRect baseRect = option->rect;
    // adjust frame in case of menu
    const auto menuStyle = BreezePrivate::toolButtonMenuArrowStyle(option);
    if (menuStyle == BreezePrivate::ToolButtonMenuArrowStyle::SubControl) {
        // NOTE: working around weird issue with flat toolbuttons having unusually wide rects
        const auto clipRect = baseRect.adjusted(0, 0, flat ? -Metrics::ToolButton_InlineIndicatorWidth - Metrics::ToolButton_ItemSpacing * 2 : 0, 0);
        painter->setClipRect(visualRect(option, clipRect));
        baseRect.adjust(0, 0, Metrics::Frame_FrameRadius + PenWidth::Shadow, 0);
        baseRect = visualRect(option, baseRect);
    }

    QHash<QByteArray, bool> stateProperties;
    stateProperties["enabled"] = enabled;
    stateProperties["visualFocus"] = visualFocus;
    stateProperties["hovered"] = hovered;
    stateProperties["down"] = down;
    stateProperties["checked"] = checked;
    stateProperties["flat"] = flat;
    stateProperties["hasNeutralHighlight"] = hasNeutralHighlight;
    stateProperties["isActiveWindow"] = widget ? widget->isActiveWindow() : true;

    _helper->renderButtonFrame(painter, baseRect, option->palette, stateProperties, bgAnimation, penAnimation);
    if (painter->hasClipping()) {
        painter->setClipping(false);
    }

    return true;
}

//______________________________________________________________
bool Style::drawTabBarPanelButtonToolPrimitive(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    // copy palette and rect
    auto rect(option->rect);

    // static_cast is safe here since check was already performed in calling function
    const QTabBar *tabBar(static_cast<QTabBar *>(widget->parentWidget()));

    // overlap.
    // subtract 1, because of the empty pixel left the tabwidget frame
    const int overlap(Metrics::TabBar_BaseOverlap - 1);

    // adjust rect based on tabbar shape
    switch (tabBar->shape()) {
    case QTabBar::RoundedNorth:
    case QTabBar::TriangularNorth:
        rect.adjust(0, 0, 0, -overlap);
        break;

    case QTabBar::RoundedSouth:
    case QTabBar::TriangularSouth:
        rect.adjust(0, overlap, 0, 0);
        break;

    case QTabBar::RoundedWest:
    case QTabBar::TriangularWest:
        rect.adjust(0, 0, -overlap, 0);
        break;

    case QTabBar::RoundedEast:
    case QTabBar::TriangularEast:
        rect.adjust(overlap, 0, 0, 0);
        break;

    default:
        break;
    }

    // Breeze NG: in a glass window what lies under the scroll buttons of a tab bar is the window's glass with the
    // panels the bar stands on, not the Window colour: that was a solid dark block at the end of the tabs
    if (widget->window() && widget->window()->property("_breeze_ng_glass").toBool()) {
        _helper->clearUnder(painter, rect);
        return true;
    }

    // get the relevant palette
    const QWidget *parent(tabBar->parentWidget());
    if (qobject_cast<const QTabWidget *>(parent)) {
        parent = parent->parentWidget();
    }
    const auto &palette(parent ? parent->palette() : QApplication::palette());
    const auto color = hasAlteredBackground(parent) ? _helper->frameBackgroundColor(palette) : palette.color(QPalette::Window);

    // render flat background
    painter->setPen(Qt::NoPen);
    painter->setBrush(color);
    painter->drawRect(rect);

    return true;
}

//___________________________________________________________________________________
bool Style::drawPanelScrollAreaCornerPrimitive(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    // make sure background role matches viewport
    const QAbstractScrollArea *scrollArea;
    // Breeze NG Glass: on a glass window the viewport's colour is see-through, so the corner between the two scroll
    // bars was left unpainted, a black square: the window's glass is laid again there, with the view's veil if it has one
    if (widget && widget->window() && widget->window()->property("_breeze_ng_glass").toBool()) {
        _helper->clearUnder(painter, option->rect);
        if (widget->property("_breeze_ng_veil").toBool()) {
            painter->fillRect(option->rect, _helper->auroraVeilColor(widget->palette(), false));
        }
        return true;
    }
    if ((scrollArea = qobject_cast<const QAbstractScrollArea *>(widget)) && scrollArea->viewport()) {
        // need to adjust clipRect in order not to render outside of frame
        const int frameWidth(pixelMetric(PM_DefaultFrameWidth, nullptr, scrollArea));
        painter->setClipRect(insideMargin(scrollArea->rect(), frameWidth));
        painter->setBrush(scrollArea->viewport()->palette().color(scrollArea->viewport()->backgroundRole()));
        painter->setPen(Qt::NoPen);
        painter->drawRect(option->rect);
        return true;

    } else {
        return false;
    }
}

//___________________________________________________________________________________
bool Style::drawPanelMenuPrimitive(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    /*
     * do nothing if menu is embedded in another widget
     * this corresponds to having a transparent background
     */
    if (widget && !widget->isWindow()) {
        return true;
    }

    const bool hasAlpha(_helper->hasAlphaChannel(widget));
    painter->save();
    if (widget && widget->isWindow()) {
        painter->setCompositionMode(QPainter::CompositionMode_Source);
    }
    ngRenderPopupPanel(painter, option->rect, option->palette, hasAlpha, widget); // Breeze NG
    painter->restore();

    return true;
}

//___________________________________________________________________________________
bool Style::drawPanelTipLabelPrimitive(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    // force registration of widget
    if (widget && widget->window()) {
        _shadowHelper->registerWidget(widget->window(), true);
    }

    const auto &palette(option->palette);
    const auto &background = palette.color(QPalette::ToolTipBase);
    const auto outline(KColorUtils::mix(palette.color(QPalette::ToolTipBase), palette.color(QPalette::ToolTipText), _helper->frameIntensityBias()));
    const bool hasAlpha(_helper->hasAlphaChannel(widget));

    _helper->renderMenuFrame(painter, option->rect, background, outline, hasAlpha);
    return true;
}

//___________________________________________________________________________________
bool Style::drawPanelItemViewItemPrimitive(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    // cast option and check
    const auto viewItemOption = qstyleoption_cast<const QStyleOptionViewItem *>(option);
    if (!viewItemOption) {
        return false;
    }

    const QWidget *actualWidget = widget;
    if (!actualWidget) {
        actualWidget = viewItemOption->widget;
    }

    // try cast widget
    const auto abstractItemView = qobject_cast<const QAbstractItemView *>(actualWidget);

    // store palette and rect
    const auto &palette(option->palette);
    auto rect(option->rect);

    bool quickRow = false; // a row of a Qt Quick list that has insets of its own: see below
    if (!qobject_cast<const QTableView *>(actualWidget)) {
        QMargins margins = _helper->itemViewItemMargins(viewItemOption);
        // A row of a Qt Quick list (qqc2-desktop-style's DefaultListItemBackground, KDE Frameworks 6.31 and later): the
        // row has its own insets, and hands a rectangle that is its background's, wider on each side by the padding
        // that is not inset. The selection is that background, exactly: taking the widgets' margins off it again made
        // a pill of 22 px in a background of 30 (Discover's sidebar), and one that ran past the sidebar's edge
        // wherever a row's padding and insets were not four pixels apart (System Settings' sidebar, which Breeze NG's
        // Kirigami plugin gives its own air).
        static const bool debugRows = qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_ROWS");
        if (debugRows) {
            const QObject *row = option->styleObject ? option->styleObject->property("control").value<QObject *>() : nullptr;
            qWarning("breeze-ng row panel: widget %s styleObject %s control %s rect %d,%d %dx%d", widget ? widget->metaObject()->className() : "-",
                     option->styleObject ? option->styleObject->metaObject()->className() : "-", row ? row->metaObject()->className() : "-",
                     option->rect.x(), option->rect.y(), option->rect.width(), option->rect.height());
        }
        if (!widget && option->styleObject) {
            const QObject *row = option->styleObject->property("control").value<QObject *>();
            if (row && (row->property("leftInset").toReal() > 0 || row->property("rightInset").toReal() > 0)) {
                margins = QMargins(qMax(0, qRound(row->property("leftPadding").toReal() - row->property("leftInset").toReal())), 0,
                                   qMax(0, qRound(row->property("rightPadding").toReal() - row->property("rightInset").toReal())), 0);
                quickRow = true;
            }
        }
        rect = rect.marginsRemoved(margins);
    }

    const auto treeItemView = qobject_cast<const QTreeView *>(actualWidget);
    auto viewItemPosition = viewItemOption->viewItemPosition;
    if (abstractItemView && abstractItemView->selectionBehavior() != QAbstractItemView::SelectRows) {
        viewItemPosition = QStyleOptionViewItem::OnlyOne;
    }
    if (treeItemView && treeItemView->header()) {
        // If the last column is very narrow, there won't be enough room to draw the rounded border,
        // so in that case remove move everything in the second to last column
        // And the same case is valid for the first column
        const int thisColumn = treeItemView->header()->visualIndex(viewItemOption->index.column());
        int prevColumn = thisColumn - 1;
        int nextColumn = thisColumn + 1;

        // ignore hidden columns when trying to find prev and next
        while (prevColumn > 0 && treeItemView->isColumnHidden(prevColumn)) {
            prevColumn--;
        }
        const int count = treeItemView->header()->count();
        while (nextColumn < count - 1 && treeItemView->isColumnHidden(nextColumn)) {
            nextColumn++;
        }

        // Make sure to check that the column exists, since columnWidth will report 0 for nonexistent columns too!
        if (treeItemView->columnViewportPosition(prevColumn) != -1) {
            if (viewItemPosition != QStyleOptionViewItem::Beginning && viewItemPosition != QStyleOptionViewItem::OnlyOne
                && treeItemView->columnWidth(prevColumn) < Metrics::Frame_FrameRadius) {
                rect.setX(rect.x() + Metrics::Frame_FrameRadius);
            }
        }
        if (treeItemView->columnViewportPosition(thisColumn) != -1) {
            if (treeItemView->columnWidth(thisColumn) < Metrics::Frame_FrameRadius) {
                if (viewItemPosition == QStyleOptionViewItem::Beginning) {
                    rect.setWidth(rect.width() + Metrics::Frame_FrameRadius);
                } else {
                    rect.setX(rect.x() - Metrics::Frame_FrameRadius);
                }
            }
        }
        if (treeItemView->columnViewportPosition(nextColumn) != -1) {
            if (viewItemPosition != QStyleOptionViewItem::End && treeItemView->columnWidth(nextColumn) < Metrics::Frame_FrameRadius) {
                rect.setWidth(rect.width() - Metrics::Frame_FrameRadius);
            }
        }
    }

    // store flags
    const State &state(option->state);
    const bool mouseOver((state & State_MouseOver) && (!abstractItemView || abstractItemView->selectionMode() != QAbstractItemView::NoSelection));
    // (a view that gave itself a clear highlight colour draws its own selection, as the Places panel of Dolphin NG
    // does, pill and slide: nothing of ours under it. Aurora takes its selection from the accent, not from the
    // palette, and painted a second pill at once on the entry the panel's own was still sliding to.)
    const bool selected((state & State_Selected) && palette.color(QPalette::Highlight).alpha() != 0);
    const bool enabled(state & State_Enabled);
    const bool active(state & State_Active);

    // Aurora, the controls of 2026-11-24: the chosen day of a calendar is a round disc of the accent, the square of
    // the cell's smaller side, centred (never stretched to an ellipse); hover a faint disc
    const auto inCalendar = [](const QWidget *w) {
        for (int depth = 0; w && depth < 4; w = w->parentWidget(), ++depth) {
            if (w->objectName() == QLatin1String("qt_calendar_calendarview") || w->inherits("QCalendarWidget")) {
                return true;
            }
        }
        return false;
    };
    if (_helper->isAurora() && (inCalendar(actualWidget) || inCalendar(widget)) && ((state & State_Selected) || mouseOver)) {
        const bool selected = state & State_Selected; // (its highlight is clear on purpose, see polish)
        // (the cell's own ground first, the calendar's opaque Base as its neighbours have: without, the chosen cell
        // stayed see-through, a square of glass around the disc)
        _helper->clearUnder(painter, option->rect); // (as every other cell: the calendar's cells are clear, see polish)
        const qreal side = qMin(rect.width(), rect.height()) - 4;
        const QRectF disc(QRectF(rect).center().x() - side / 2, QRectF(rect).center().y() - side / 2, side, side);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setPen(Qt::NoPen);
        // (the application's accent: the calendar's own highlight is clear, see polish)
        QColor dayColour = _helper->auroraAccent(QApplication::palette(), 1.0);
        if (_helper->isDark(palette)) {
            dayColour = QColor::fromHslF(dayColour.hslHueF(), dayColour.hslSaturationF(), 0.60); // (the deeper accent under a white number)
        }
        painter->setBrush(selected ? dayColour : _helper->auroraVeilColor(palette, false));
        painter->drawEllipse(disc);
        painter->restore();
        return true;
    }

    const bool hasCustomBackground = viewItemOption->backgroundBrush.style() != Qt::NoBrush && !selected;
    const bool hasSolidBackground = !hasCustomBackground || viewItemOption->backgroundBrush.style() == Qt::SolidPattern;
    const bool hasAlternateBackground(viewItemOption->features & QStyleOptionViewItem::Alternate);

    // Breeze NG: in a list with one selection, the selection slides from the old entry to the new one
    NgSelectionSlide *slide = nullptr;
    // (not in the list of a combo box: a popup that follows the pointer, repainted at every step of the slide, laid
    // its see-through rows over each other and the entries above came out lighter and lighter)
    if (auto listView = qobject_cast<const QListView *>(actualWidget); listView && listView->viewMode() == QListView::ListMode
                                                                        && !listView->inherits("QComboBoxListView")
                                                                        && listView->selectionMode() == QAbstractItemView::SingleSelection
                                                                        && !hasCustomBackground && viewItemOption->index.isValid()) {
        slide = static_cast<NgSelectionSlide *>(listView->property("_breeze_ng_slide").value<QObject *>());
        if (selected) {
            if (!slide) {
                auto view = const_cast<QListView *>(listView);
                slide = new NgSelectionSlide(view);
                view->setProperty("_breeze_ng_slide", QVariant::fromValue<QObject *>(slide));
            }
            slide->moveTo(viewItemOption->index, rect, listView->verticalScrollBar()->value(), StyleConfigData::animationsEnabled() ? 240 : 0);
        }
        if (slide && !slide->running()) {
            slide = nullptr;
        }
    }

    // do nothing if no background is to be rendered
    // (only in a view: other widgets borrow this primitive for their hover, as the folders of a location bar do, and
    // sit on something that clearUnder does not know: there it wiped a rectangle of the field around the folder,
    // which seemed to stick out of it. Their parent is painted again under them anyway.)
    if (!(mouseOver || selected || hasCustomBackground || hasAlternateBackground || slide)) {
        if (abstractItemView) {
            _helper->clearUnder(painter, option->rect); // Breeze NG Glass: the veil of the last hover goes
        }
        return true;
    }
    if (abstractItemView) {
        _helper->clearUnder(painter, option->rect);
    }

    // define color group
    QPalette::ColorGroup colorGroup;
    if (enabled) {
        colorGroup = active ? QPalette::Active : QPalette::Inactive;
    } else {
        colorGroup = QPalette::Disabled;
    }

    // render alternate background
    if (hasAlternateBackground) {
        painter->setPen(Qt::NoPen);
        _helper->renderViewItemPosition(painter,
                                        viewItemPosition,
                                        viewItemOption->direction,
                                        option->rect,
                                        // Breeze NG Aurora: in a glass window the other row is a breath of ink on the
                                        // glass, not a stripe of the scheme's solid colour (black bars in a dark scheme)
                                        (_helper->isAurora() && widget && widget->window()->property("_breeze_ng_glass").toBool())
                                            ? _helper->auroraVeilColor(palette, false, 0.5)
                                            : palette.color(colorGroup, QPalette::AlternateBase),
                                        QColor());
    }

    // stop here if no highlight is needed
    if (!(mouseOver || selected || hasCustomBackground || slide)) {
        return true;
    }

    // render custom background
    if (hasCustomBackground && !hasSolidBackground) {
        painter->setBrushOrigin(viewItemOption->rect.topLeft());
        _helper->renderViewItemPosition(painter, viewItemPosition, viewItemOption->direction, viewItemOption->rect, viewItemOption->backgroundBrush, QColor());
        return true;
    }

    // render selection
    // define color
    QColor color;
    if (hasCustomBackground && hasSolidBackground) {
        color = viewItemOption->backgroundBrush.color();
    } else {
        color = palette.color(colorGroup, QPalette::Highlight);
    }

    // change color to implement mouse over
    if (mouseOver && !hasCustomBackground) {
        if (!selected) {
            color.setAlphaF(Metrics::Blend_Value);
        } else {
            color = color.lighter(Metrics::Focus_LightenColorValue);
        }
    }

    // Focus decoration
    QColor focusColor = color;
    if (!hasCustomBackground) {
        focusColor.setAlphaF(selected ? 1.0 : 0.8);
    }

    // Breeze NG Glass: the selection is a pale sheet with a faint edge, not a block of colour.
    // Breeze NG Soft: the same, without the edge, in side panels (Places, sidebars): the accent is for the content.
    const bool sidePanel = actualWidget && actualWidget->property(PropertyNames::sidePanelView).toBool();
    QColor slideColor = palette.color(colorGroup, QPalette::Highlight); // the selection at rest, for the sliding one
    if (_helper->isAurora() && !hasCustomBackground) {
        // Aurora: the selection wears the accent, as a light sheet; the hover is the veil of every other surface
        const bool dark = _helper->isDark(palette);
        slideColor = _helper->auroraSelection(palette);
        color = selected ? _helper->auroraSelection(palette, mouseOver ? 0.08 : 0.0) : _helper->auroraVeilColor(palette, false);
        Q_UNUSED(dark)
        focusColor = QColor(0, 0, 0, 0);
    } else if (_helper->isGlass() && !hasCustomBackground) {
        const QColor inkColor = _helper->ink(palette);
        slideColor = _helper->alphaColor(inkColor, 0.16);
        color = _helper->alphaColor(inkColor, selected ? (mouseOver ? 0.21 : 0.16) : 0.07);
        focusColor = _helper->alphaColor(inkColor, selected && _helper->hasRims() ? 0.22 : 0.0);
    } else if (sidePanel && !hasCustomBackground) {
        const QColor inkColor = _helper->ink(palette);
        slideColor = _helper->alphaColor(inkColor, 0.11);
        color = _helper->alphaColor(inkColor, selected ? (mouseOver ? 0.15 : 0.11) : 0.06);
        focusColor = QColor(0, 0, 0, 0);
    }

    if (slide) {
        // the selection is on its way: every entry draws the part of it that crosses its own rectangle (under its
        // own text, whatever the order the view paints the entries in); an entry under the pointer keeps its veil
        if (mouseOver && !selected) {
            painter->setBrush(color);
            _helper->renderViewItemPosition(painter, viewItemPosition, viewItemOption->direction, rect, color, QColor(0, 0, 0, 0));
        }
        if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_ROWS")) {
            const QRectF at = slide->current();
            qWarning("breeze-ng slide: row %d rect %d,%d %dx%d pill %.0f,%.0f %.0fx%.0f colour %s selected %d", viewItemOption->index.row(), option->rect.x(), option->rect.y(), option->rect.width(),
                     option->rect.height(), at.x(), at.y(), at.width(), at.height(), qPrintable(slideColor.name(QColor::HexArgb)), int(selected));
        }
        painter->save();
        painter->setClipRect(option->rect, Qt::IntersectClip);
        painter->setBrush(slideColor);
        _helper->renderViewItemPosition(painter, QStyleOptionViewItem::OnlyOne, viewItemOption->direction, slide->current(), slideColor, QColor(0, 0, 0, 0));
        painter->restore();
        return true;
    }

    if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_ROWS") && selected) {
        qWarning("breeze-ng row selected: quick %d custom %d colour %s, palette highlight %s window %s, dark %d", int(quickRow), int(hasCustomBackground), qPrintable(color.name(QColor::HexArgb)),
                 qPrintable(palette.color(QPalette::Active, QPalette::Highlight).name(QColor::HexArgb)), qPrintable(palette.color(QPalette::Window).name(QColor::HexArgb)), int(_helper->isDark(palette)));
    }
    if (quickRow && !hasCustomBackground) {
        // (the row's background, whole: a pill as the rows of Dolphin NG's sidebar. The chip below, made for the
        // folders of a location bar, took four pixels off its height again and all of the handed rectangle's width:
        // 22 px in a row of 36, and past the sidebar's edge)
        const QRectF pill(rect);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setPen(Qt::NoPen);
        // (Aurora: the selected row in the gradient of the two colours, across it, as a slider's filled part: "la
        // selezione delle voci ... quelle della sidebar", 2026-12-19; the hover stays the veil)
        const bool gradient = _helper->isAurora() && selected && !slide;
        const auto selectionBrush = [&](const QRectF &across) {
            return gradient ? _helper->auroraFillBrush(color, across.topLeft(), across.topRight(), palette) : QBrush(color);
        };
        painter->setBrush(selectionBrush(pill));
        // (a pill up to the height of one line: a taller row, a name over its state as the networks of System Settings,
        // keeps that rounding; half its height made an oval that cut into the text, 2026-12-03)
        const qreal rounding = qMin(pill.height() / 2.0, 16.0);
        // A Qt Quick view inside a window of widgets (the sidebar of System Settings): what the view draws is laid on
        // the window with its opacity ADDED to the window's, not blended with it, so a see-through pill made the
        // glass under it opaque. The blurred desktop behind was gone there, and the selection came out darker and
        // of another hue than the same colour in Dolphin NG's sidebar (measured 2026-12-15: half white over the
        // sidebar gave 156,164,173 on screen where 169,172,192 was due). The pill keeps its colour and gives up as
        // much of its opacity as the glass under it already has: the sum is then what a blend would have made.
        const QObject *control = option->styleObject ? option->styleObject->property("control").value<QObject *>() : nullptr;
        // (dark schemes only, where it was measured: on a light one it took so much of the pill's opacity that the
        // selection of System Settings' sidebar came out a white pill beside the gradient of the lists in its pages,
        // "le selezioni degli elementi nelle sidebar/panel sono differenti", 2026-12-21)
        // (not with Breeze NG's Qt Gui, which blends the view's opacity over the window as it should: the symbol it
        // carries, see the Kirigami plugin's qtGlassFixed)
        static const bool glassFixed = dlsym(RTLD_DEFAULT, "ng_qt_glass_blend") != nullptr;
        if (_helper->isAurora() && !glassFixed && _helper->isDark(palette) && control && control->property("_breeze_ng_in_widgets").toBool() && color.alpha() > 0 && color.alpha() < 255 && painter->device()) {
            const bool dark = _helper->isDark(palette);
            const qreal card = Helper::auroraSidebarOpacity(dark);
            const qreal under = 1.0 - (1.0 - card) * (1.0 - _helper->auroraVeilColor(palette, false).alphaF());
            const qreal dpr = painter->device()->devicePixelRatioF();
            QImage sheet((QSizeF(option->rect.size()) * dpr).toSize(), QImage::Format_ARGB32_Premultiplied);
            sheet.setDevicePixelRatio(dpr);
            sheet.fill(Qt::transparent);
            {
                QPainter own(&sheet);
                own.setRenderHint(QPainter::Antialiasing, true);
                own.setPen(Qt::NoPen);
                own.setBrush(selectionBrush(pill.translated(-option->rect.topLeft())));
                own.drawRoundedRect(pill.translated(-option->rect.topLeft()), rounding, rounding);
            }
            for (int y = 0; y < sheet.height(); ++y) {
                QRgb *line = reinterpret_cast<QRgb *>(sheet.scanLine(y));
                for (int x = 0; x < sheet.width(); ++x) {
                    // (the colour already multiplied by the pill's own opacity; the opacity is cut. With less
                    // opacity the pill dims the glass under it less than a blend would, and came out a tenth
                    // lighter than Dolphin NG's: the colour gives that back, a share of it found by measure on a
                    // dark scheme, a quarter at the usual opacities)
                    const qreal keep = 1.0 - 0.35 * under;
                    line[x] = qRgba(qRound(qRed(line[x]) * keep), qRound(qGreen(line[x]) * keep), qRound(qBlue(line[x]) * keep), qRound(qAlpha(line[x]) * (1.0 - under)));
                }
            }
            painter->drawImage(option->rect.topLeft(), sheet);
            painter->restore();
            return true;
        }
        painter->drawRoundedRect(pill, rounding, rounding);
        painter->restore();
        return true;
    }

    if (!abstractItemView && (_helper->isGlass() || sidePanel) && !hasCustomBackground) {
        // Breeze NG: not an entry of a view but a widget that borrows its hover, as the folders of a location bar do:
        // a chip inside the field, clear of its edges, not a block as tall as the field
        const QRectF chip = QRectF(option->rect).adjusted(1, 4, -1, -4);
        if (chip.height() >= 8) {
            const qreal radius = qMin(8.0, chip.height() / 2.0);
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing, true);
            painter->setPen(Qt::NoPen);
            painter->setBrush(color);
            painter->drawRoundedRect(chip, radius, radius);
            painter->restore();
            return true;
        }
    }

    // Breeze NG: a row of a compact sidebar, as Dolphin NG's: a pill, a pixel shorter than the row at either end
    if (abstractItemView && ngCompactSide(actualWidget) && !hasCustomBackground && !qobject_cast<const QTableView *>(viewItemOption->widget)) {
        const QRectF pill = QRectF(rect).adjusted(0, 1, 0, -1);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setPen(Qt::NoPen);
        // (Aurora: the selected row in the gradient of the two colours, as a slider's; see the Qt Quick rows above)
        painter->setBrush(_helper->isAurora() && selected ? _helper->auroraFillBrush(color, pill.topLeft(), pill.topRight(), palette) : QBrush(color));
        // (a pill up to the height of one line: a taller row, a name over its state as the networks of System Settings,
        // keeps that rounding; half its height made an oval that cut into the text, 2026-12-03)
        painter->drawRoundedRect(pill, qMin(pill.height() / 2.0, 16.0), qMin(pill.height() / 2.0, 16.0));
        painter->restore();
        return true;
    }

    // render
    painter->setBrush(color);
    const auto isTable = qobject_cast<const QTableView *>(viewItemOption->widget);
    // We want table cells to not be rounded
    if (isTable) {
        _helper->renderViewItemPosition(painter, QStyleOptionViewItem::ViewItemPosition::Invalid, viewItemOption->direction, rect, color, focusColor);
    } else {
        _helper->renderViewItemPosition(painter, viewItemPosition, viewItemOption->direction, rect, color, focusColor);
    }

    return true;
}

//___________________________________________________________________________________
bool Style::drawIndicatorCheckBoxPrimitive(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    const QObject *styleObject = widget ? widget : option->styleObject;
    isQtQuickControl(option, widget); // registers it with widgetStateEngine.

    // copy rect and palette
    const auto &rect(option->rect);
    const auto &palette(option->palette);

    // store flags
    const State &state(option->state);
    const bool enabled(state & State_Enabled);
    const bool sunken(state & State_Sunken);
    const bool mouseOver(enabled && (state & State_MouseOver));

    // checkbox state
    CheckBoxState checkBoxState(CheckOff);
    if (state & State_NoChange) {
        checkBoxState = CheckPartial;
    } else if (state & State_On) {
        checkBoxState = CheckOn;
    }

    // animation state
    _animations->widgetStateEngine().updateState(styleObject, AnimationHover, mouseOver);
    _animations->widgetStateEngine().updateState(styleObject, AnimationPressed, checkBoxState != CheckOff);
    auto target = checkBoxState;
    if (_animations->widgetStateEngine().isAnimated(styleObject, AnimationPressed)) {
        checkBoxState = CheckAnimated;
    }
    const qreal animation(_animations->widgetStateEngine().opacity(styleObject, AnimationPressed));

    const qreal opacity(_animations->widgetStateEngine().opacity(styleObject, AnimationHover));

    // render
    // (a box that cannot be used is drawn faded, the mark included: switched on, it was the same block of the accent
    // as one that can, and only its label told them apart)
    painter->save();
    if (!enabled) {
        painter->setOpacity(painter->opacity() * 0.45);
    }
    const QRectF box = boxPlace(painter, rect);
    _helper->renderCheckBoxBackground(painter, box, palette, checkBoxState, hasHighlightNeutral(widget, option, mouseOver), sunken, animation);
    _helper
        ->renderCheckBox(painter, box, palette, mouseOver, checkBoxState, target, hasHighlightNeutral(widget, option, mouseOver), sunken, animation, opacity);
    painter->restore();
    return true;
}

//___________________________________________________________________________________
bool Style::drawIndicatorRadioButtonPrimitive(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    const QObject *styleObject = widget ? widget : option->styleObject;
    isQtQuickControl(option, widget); // registers it with widgetStateEngine.

    // copy rect and palette
    const auto &rect(option->rect);
    const auto &palette(option->palette);

    // store flags
    const State &state(option->state);
    const bool enabled(state & State_Enabled);
    const bool sunken(state & State_Sunken);
    const bool mouseOver(enabled && (state & State_MouseOver));

    // radio button state
    RadioButtonState radioButtonState((state & State_On) ? RadioOn : RadioOff);

    // animation state
    _animations->widgetStateEngine().updateState(styleObject, AnimationHover, mouseOver);
    _animations->widgetStateEngine().updateState(styleObject, AnimationPressed, radioButtonState != RadioOff);
    if (_animations->widgetStateEngine().isAnimated(styleObject, AnimationPressed)) {
        radioButtonState = RadioAnimated;
    }
    const qreal animation(_animations->widgetStateEngine().opacity(styleObject, AnimationPressed));

    // colors
    const qreal opacity(_animations->widgetStateEngine().opacity(styleObject, AnimationHover));

    // render
    painter->save();
    if (!enabled) {
        painter->setOpacity(painter->opacity() * 0.45); // (as a check box that cannot be used)
    }
    const QRectF box = boxPlace(painter, rect);
    _helper->renderRadioButtonBackground(painter, box, palette, radioButtonState, hasHighlightNeutral(styleObject, option, mouseOver), sunken, animation);
    _helper->renderRadioButton(painter,
                               box,
                               palette,
                               mouseOver,
                               radioButtonState,
                               hasHighlightNeutral(styleObject, option, mouseOver),
                               sunken,
                               animation,
                               opacity);

    painter->restore();
    return true;
}

//___________________________________________________________________________________
bool Style::drawIndicatorButtonDropDownPrimitive(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    // cast option and check
    const auto complexOption(qstyleoption_cast<const QStyleOptionComplex *>(option));
    if (!complexOption || !(complexOption->subControls & SC_ToolButtonMenu)) {
        return true;
    }

    // button state
    bool enabled = option->state & QStyle::State_Enabled;
    bool activeFocus = option->state & QStyle::State_HasFocus;
    bool visualFocus = activeFocus && option->state & QStyle::State_KeyboardFocusChange && (widget == nullptr || widget->focusProxy() == nullptr);
    bool hovered = option->state & QStyle::State_MouseOver;
    bool down = option->state & QStyle::State_Sunken;
    bool checked = option->state & QStyle::State_On;
    bool flat = option->state & QStyle::State_AutoRaise;
    bool hasNeutralHighlight = hasHighlightNeutral(widget, option);

    // update animation state
    // NOTE: Using focus animation for bg down because the pressed animation only works on press when enabled for buttons and not on release.
    _animations->widgetStateEngine().updateState(widget, AnimationFocus, down && enabled);
    // NOTE: Using hover animation for all pen animations to prevent flickering when closing the menu.
    _animations->widgetStateEngine().updateState(widget, AnimationHover, (hovered || visualFocus || down) && enabled);
    qreal bgAnimation = _animations->widgetStateEngine().opacity(widget, AnimationFocus);
    qreal penAnimation = _animations->widgetStateEngine().opacity(widget, AnimationHover);

    QRect baseRect = option->rect;
    const auto clipRect = visualRect(option, baseRect);
    painter->setClipRect(clipRect);
    baseRect.adjust(-Metrics::Frame_FrameRadius - qRound(PenWidth::Shadow), 0, 0, 0);
    baseRect = visualRect(option, baseRect);

    QHash<QByteArray, bool> stateProperties;
    stateProperties["enabled"] = enabled;
    stateProperties["visualFocus"] = visualFocus;
    stateProperties["hovered"] = hovered;
    stateProperties["down"] = down;
    stateProperties["checked"] = checked;
    stateProperties["flat"] = flat;
    stateProperties["hasNeutralHighlight"] = hasNeutralHighlight;
    stateProperties["isActiveWindow"] = widget ? widget->isActiveWindow() : true;

    _helper->renderButtonFrame(painter, baseRect, option->palette, stateProperties, bgAnimation, penAnimation);

    QRectF frameRect = _helper->strokedRect(_helper->shadowedRect(baseRect));

    // Breeze NG: no separator between a button and its menu arrow
    Q_UNUSED(frameRect)

    if (painter->hasClipping()) {
        painter->setClipping(false);
    }

    return true;
}

//___________________________________________________________________________________
bool Style::drawIndicatorTabClosePrimitive(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    // get icon and check
    QIcon icon(standardIcon(SP_TitleBarCloseButton, option, widget));
    if (icon.isNull()) {
        return false;
    }

    // store state
    const State &state(option->state);
    const bool enabled(state & State_Enabled);
    const bool active(state & State_Raised);
    const bool sunken(state & State_Sunken);

    // decide icon mode and state
    QIcon::Mode iconMode;
    QIcon::State iconState;
    if (!enabled) {
        iconMode = QIcon::Disabled;
        iconState = QIcon::Off;

    } else {
        if (active) {
            iconMode = QIcon::Active;
        } else {
            iconMode = QIcon::Normal;
        }

        iconState = sunken ? QIcon::On : QIcon::Off;
    }

    // icon size
    const int iconWidth(pixelMetric(QStyle::PM_SmallIconSize, option, widget));
    const QSize iconSize(iconWidth, iconWidth);

    // get pixmap
    const qreal dpr = painter->device() ? painter->device()->devicePixelRatioF() : qApp->devicePixelRatio();
    const QPixmap pixmap(_helper->coloredIcon(icon, option->palette, iconSize, dpr, iconMode, iconState));

    // render
    drawItemPixmap(painter, option->rect, Qt::AlignCenter, pixmap);
    return true;
}

//___________________________________________________________________________________
bool Style::drawIndicatorTabTearPrimitive(const QStyleOption *option, QPainter *painter, const QWidget *) const
{
    // cast option and check
    const auto tabOption(qstyleoption_cast<const QStyleOptionTab *>(option));
    if (!tabOption) {
        return true;
    }

    // store palette and rect
    const auto &palette(option->palette);
    auto rect(option->rect);

    const bool reverseLayout(option->direction == Qt::RightToLeft);

    const auto color(_helper->alphaColor(palette.color(QPalette::WindowText), 0.2));
    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->setPen(color);
    painter->setBrush(Qt::NoBrush);
    switch (tabOption->shape) {
    case QTabBar::TriangularNorth:
    case QTabBar::RoundedNorth:
        rect.adjust(0, 1, 0, 0);
        if (reverseLayout) {
            painter->drawLine(rect.topRight(), rect.bottomRight());
        } else {
            painter->drawLine(rect.topLeft(), rect.bottomLeft());
        }
        break;

    case QTabBar::TriangularSouth:
    case QTabBar::RoundedSouth:
        rect.adjust(0, 0, 0, -1);
        if (reverseLayout) {
            painter->drawLine(rect.topRight(), rect.bottomRight());
        } else {
            painter->drawLine(rect.topLeft(), rect.bottomLeft());
        }
        break;

    case QTabBar::TriangularWest:
    case QTabBar::RoundedWest:
        rect.adjust(1, 0, 0, 0);
        painter->drawLine(rect.topLeft(), rect.topRight());
        break;

    case QTabBar::TriangularEast:
    case QTabBar::RoundedEast:
        rect.adjust(0, 0, -1, 0);
        painter->drawLine(rect.topLeft(), rect.topRight());
        break;

    default:
        break;
    }

    return true;
}

//___________________________________________________________________________________
bool Style::drawIndicatorToolBarHandlePrimitive(const QStyleOption *option, QPainter *painter, const QWidget *) const
{
    // do nothing if disabled from options
    if (!StyleConfigData::toolBarDrawItemSeparator()) {
        return true;
    }

    // store rect and palette
    auto rect(option->rect);
    const auto &palette(option->palette);

    // store state
    const State &state(option->state);
    const bool separatorIsVertical(state & State_Horizontal);

    // define color and render
    const auto color(_helper->separatorColor(palette));
    if (separatorIsVertical) {
        rect.setWidth(Metrics::ToolBar_HandleWidth);
        rect = centerRect(option->rect, rect.size());
        rect.setWidth(3);
        _helper->renderSeparator(painter, rect, color, separatorIsVertical);

        rect.translate(2, 0);
        _helper->renderSeparator(painter, rect, color, separatorIsVertical);

    } else {
        rect.setHeight(Metrics::ToolBar_HandleWidth);
        rect = centerRect(option->rect, rect.size());
        rect.setHeight(3);
        _helper->renderSeparator(painter, rect, color, separatorIsVertical);

        rect.translate(0, 2);
        _helper->renderSeparator(painter, rect, color, separatorIsVertical);
    }

    return true;
}

//___________________________________________________________________________________
bool Style::drawIndicatorToolBarSeparatorPrimitive(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    /*
     * do nothing if disabled from options
     * also need to check if widget is a combobox, because of Qt hack using 'toolbar' separator primitive
     * for rendering separators in comboboxes
     */
    if (!(StyleConfigData::toolBarDrawItemSeparator() || qobject_cast<const QComboBox *>(widget))) {
        return true;
    }

    // store rect and palette
    const auto &rect(option->rect);
    const auto &palette(option->palette);

    // store state
    const State &state(option->state);
    const bool separatorIsVertical(state & State_Horizontal);

    // Breeze NG: no lines anywhere; the separators of a toolbar, when asked for in the settings, are a short faint
    // rounded mark instead (the combo box hack keeps drawing nothing)
    if (!qobject_cast<const QComboBox *>(widget)) {
        const QRectF area(rect);
        QRectF mark;
        if (separatorIsVertical) {
            const qreal height = area.height() * 0.5;
            mark = QRectF(area.center().x() - 1, area.center().y() - height / 2, 2, height);
        } else {
            const qreal width = area.width() * 0.5;
            mark = QRectF(area.center().x() - width / 2, area.center().y() - 1, width, 2);
        }
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setPen(Qt::NoPen);
        painter->setBrush(_helper->alphaColor(_helper->ink(palette), 0.22));
        painter->drawRoundedRect(mark, 1, 1);
        painter->restore();
    }
    Q_UNUSED(state)

    return true;
}

//___________________________________________________________________________________
bool Style::drawIndicatorBranchPrimitive(const QStyleOption *option, QPainter *painter, const QWidget *) const
{
    // copy rect and palette
    const auto &rect(option->rect);
    const auto &palette(option->palette);

    // state
    const State &state(option->state);
    const bool reverseLayout(option->direction == Qt::RightToLeft);

    // draw expander
    int expanderAdjust = 0;
    if (state & State_Children) {
        // state
        const bool expanderOpen(state & State_Open);
        const bool enabled(state & State_Enabled);
        const bool mouseOver(enabled && (state & State_MouseOver));

        // expander rect
        int expanderSize = qMin(rect.width(), rect.height());
        expanderSize = qMin(expanderSize, int(Metrics::ItemView_ArrowSize));
        expanderAdjust = expanderSize / 2 + 1;
        const auto arrowRect = centerRect(rect, expanderSize, expanderSize);

        // get orientation from option
        ArrowOrientation orientation;
        if (expanderOpen) {
            orientation = ArrowDown;
        } else if (reverseLayout) {
            orientation = ArrowLeft;
        } else {
            orientation = ArrowRight;
        }

        // color
        const auto arrowColor(mouseOver ? _helper->hoverColor(palette) : _helper->arrowColor(palette, QPalette::Text));

        // render
        _helper->renderArrow(painter, arrowRect, arrowColor, orientation);
    }

    // tree branches
    if (!StyleConfigData::viewDrawTreeBranchLines()) {
        return true;
    }

    const auto center(rect.center());
    const auto lineColor(KColorUtils::mix(palette.color(QPalette::Base), palette.color(QPalette::Text), 0.25));
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->translate(0.5, 0.5);
    painter->setPen(QPen(lineColor, 1));
    if (state & (State_Item | State_Children | State_Sibling)) {
        const QLineF line(QPointF(center.x(), rect.top()), QPointF(center.x(), center.y() - expanderAdjust - 1));
        painter->drawLine(line);
    }

    // The right/left (depending on direction) line gets drawn if we have an item
    if (state & State_Item) {
        const QLineF line = reverseLayout ? QLineF(QPointF(rect.left(), center.y()), QPointF(center.x() - expanderAdjust, center.y()))
                                          : QLineF(QPointF(center.x() + expanderAdjust, center.y()), QPointF(rect.right(), center.y()));
        painter->drawLine(line);
    }

    // The bottom if we have a sibling
    if (state & State_Sibling) {
        const QLineF line(QPointF(center.x(), center.y() + expanderAdjust), QPointF(center.x(), rect.bottom()));
        painter->drawLine(line);
    }

    return true;
}

bool Style::drawDockWidgetResizeHandlePrimitive(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    Q_UNUSED(widget);

    painter->setBrush(_helper->separatorColor(option->palette));
    painter->setPen(Qt::NoPen);
    painter->drawRect(option->rect);

    return true;
}

bool Style::drawPanelStatusBarPrimitive(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    if (widget && !widget->property("_breeze_statusbar_separator").toBool() && widget->parent() && !widget->parent()->inherits("QMainWindow")) {
        return true;
    }
    auto rect(option->rect);
    const auto color(_helper->separatorColor(option->palette));
    const auto size = pixelMetric(QStyle::PM_SplitterWidth, option, widget);
    rect.setHeight(size);
    _helper->renderSeparator(painter, rect, color, false);

    return true;
}

//___________________________________________________________________________________
bool Style::drawPushButtonLabelControl(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    // Breeze NG Aurora: the label of what is on takes the colour of text on a selection (white on the full accent,
    // the deep accent on its light sheet in a light scheme)
    if (_helper->isAurora() && (_helper->auroraFullSelection() || !_helper->isDark(option->palette)) && (option->state & State_On) && option->palette.color(QPalette::ButtonText) != _helper->auroraSelectionText(option->palette)) {
        if (const auto original = qstyleoption_cast<const QStyleOptionButton *>(option)) {
            QStyleOptionButton copy(*original);
            const QColor onSelection = _helper->auroraSelectionText(option->palette);
            for (QPalette::ColorRole role : {QPalette::ButtonText, QPalette::WindowText, QPalette::Text}) {
                copy.palette.setColor(role, onSelection);
            }
            return drawPushButtonLabelControl(&copy, painter, widget);
        }
    }
    // Breeze NG Soft: the primary action is a block of the full accent (Helper::renderButtonFrame): its label and icon
    // take the colour of text on a selection (on a light scheme they stayed dark on the blue)
    // (Aurora too, since the controls of 2026-11-24: its primary action is the full accent, its label white)
    const QColor onPrimary = _helper->isAurora() ? QColor(255, 255, 255) : option->palette.color(QPalette::HighlightedText);
    if ((!_helper->isGlass() || _helper->isAurora()) && (option->state & State_Enabled) && (option->state & State_Active) && !(option->state & State_On)
        && option->palette.color(QPalette::ButtonText) != onPrimary) {
        // (a destructive button, _breeze_ng_destructive: full red under the label, Helper::renderNgButtonFrame; Aurora only)
        const bool destructive = _helper->isAurora() && widget && widget->property("_breeze_ng_destructive").toBool();
        if (const auto original = qstyleoption_cast<const QStyleOptionButton *>(option);
            original && ((original->features & QStyleOptionButton::DefaultButton) || destructive) && !(original->features & QStyleOptionButton::Flat)) {
            QStyleOptionButton copy(*original);
            for (QPalette::ColorRole role : {QPalette::ButtonText, QPalette::WindowText, QPalette::Text}) {
                copy.palette.setColor(role, onPrimary);
            }
            // (the label stands on the full accent, not on the glass: no glass shadow, which doubled the white text)
            const bool before = _ngNoGlassShadow;
            _ngNoGlassShadow = true;
            const bool done = drawPushButtonLabelControl(&copy, painter, widget);
            _ngNoGlassShadow = before;
            return done;
        }
    }
    // (Aurora: the primary action that cannot be used yet, see Helper::renderNgButtonFrame: its label in the accent, the
    // deep one on the light key, nearly white on the dark one)
    // (Glass: its label in the text's own colour, a little faded; the disabled one could not be read)
    if (_helper->isGlass() && !(option->state & State_Enabled) && !(option->state & State_On)) {
        QColor faded = option->palette.color(QPalette::Active, QPalette::ButtonText);
        faded.setAlpha(180);
        const QColor later = !_helper->isAurora() ? faded : _helper->isDark(option->palette) ? QColor(255, 255, 255, 190) : _helper->auroraInk(option->palette);
        if (const auto original = qstyleoption_cast<const QStyleOptionButton *>(option); original && (original->features & QStyleOptionButton::DefaultButton)
            && !(original->features & QStyleOptionButton::Flat) && option->palette.color(QPalette::Disabled, QPalette::ButtonText) != later) {
            QStyleOptionButton copy(*original);
            for (QPalette::ColorRole role : {QPalette::ButtonText, QPalette::WindowText, QPalette::Text}) {
                copy.palette.setColor(role, later);
            }
            return drawPushButtonLabelControl(&copy, painter, widget);
        }
    }
    // cast option and check
    const auto buttonOption(qstyleoption_cast<const QStyleOptionButton *>(option));
    if (!buttonOption) {
        return true;
    }

    // copy rect and palette
    const auto &rect(option->rect);
    const auto &palette(option->palette);

    // state
    const State &state(option->state);
    const bool enabled(state & State_Enabled);
    const bool sunken(state & (State_On | State_Sunken));
    const bool mouseOver(enabled && (option->state & State_MouseOver));
    const bool hasFocus(enabled && !mouseOver && (option->state & State_HasFocus));
    const bool flat(buttonOption->features & QStyleOptionButton::Flat);

    // (the primary action that cannot be used yet: the colours chosen for it above, not faded once more)
    const bool later(!enabled && !flat && !(state & State_On) && _helper->isGlass() && (buttonOption->features & QStyleOptionButton::DefaultButton));

    // content
    const bool hasText(!buttonOption->text.isEmpty());
    const bool hasIcon((showIconsOnPushButtons() || flat || !hasText) && !buttonOption->icon.isNull());

    // contents
    auto contentsRect(rect);

    // color role
    QPalette::ColorRole textRole;
    if (flat) {
        if (hasFocus && sunken) {
            textRole = QPalette::WindowText;
        } else {
            textRole = QPalette::WindowText;
        }

    } else if (hasFocus) {
        textRole = QPalette::ButtonText;
    } else {
        textRole = QPalette::ButtonText;
    }

    // menu arrow
    if (buttonOption->features & QStyleOptionButton::HasMenu) {
        // define rect
        auto arrowRect(contentsRect);
        arrowRect.setLeft(contentsRect.right() - Metrics::MenuButton_IndicatorWidth + 1);
        arrowRect = centerRect(arrowRect, Metrics::MenuButton_IndicatorWidth, Metrics::MenuButton_IndicatorWidth);

        contentsRect.setRight(arrowRect.left() - Metrics::Button_ItemSpacing - 1);
        contentsRect.adjust(Metrics::Button_MarginWidth, 0, 0, 0);

        arrowRect = visualRect(option, arrowRect);

        // define color
        const auto arrowColor(_helper->arrowColor(palette, textRole));
        _helper->renderArrow(painter, arrowRect, arrowColor, ArrowDown);
    }

    // icon size
    QSize iconSize;
    if (hasIcon) {
        iconSize = buttonOption->iconSize;
        if (!iconSize.isValid()) {
            const int metric(pixelMetric(PM_SmallIconSize, option, widget));
            iconSize = QSize(metric, metric);
        }
    }

    // text size
    const int textFlags(_mnemonics->textFlags() | Qt::AlignCenter);
    const QSize textSize(option->fontMetrics.size(textFlags, buttonOption->text));

    // adjust text and icon rect based on options
    QRect iconRect;
    QRect textRect;

    if (hasText && !hasIcon) {
        textRect = contentsRect;
    } else if (hasIcon && !hasText) {
        iconRect = contentsRect;
    } else {
        const int contentsWidth(iconSize.width() + textSize.width() + Metrics::Button_ItemSpacing);
        iconRect = QRect(
            QPoint(contentsRect.left() + (contentsRect.width() - contentsWidth) / 2, contentsRect.top() + (contentsRect.height() - iconSize.height()) / 2),
            iconSize);
        textRect = QRect(QPoint(iconRect.right() + Metrics::ToolButton_ItemSpacing + 1, contentsRect.top() + (contentsRect.height() - textSize.height()) / 2),
                         textSize);
    }

    // handle right to left
    if (iconRect.isValid()) {
        iconRect = visualRect(option, iconRect);
    }
    if (textRect.isValid()) {
        textRect = visualRect(option, textRect);
    }

    // make sure there is enough room for icon
    if (iconRect.isValid()) {
        iconRect = centerRect(iconRect, iconSize);
    }

    // render icon
    if (hasIcon && iconRect.isValid()) {
        // icon state and mode
        const QIcon::State iconState(sunken ? QIcon::On : QIcon::Off);
        QIcon::Mode iconMode;
        if (!enabled && !later) {
            iconMode = QIcon::Disabled;
        } else {
            iconMode = QIcon::Normal;
        }

        const qreal dpr = painter->device() ? painter->device()->devicePixelRatioF() : qApp->devicePixelRatio();
        auto pixmap = _helper->coloredIcon(buttonOption->icon, buttonOption->palette, iconSize, dpr, iconMode, iconState);
        if (_helper->isAurora() && (!enabled || (state & State_Active)) && !(state & State_On) && !flat && (buttonOption->features & QStyleOptionButton::DefaultButton)) {
            // (on the full accent of the primary action an icon in the accent was not seen at all)
            pixmap = BreezeNg::inkedIcon(pixmap, palette.color(enabled ? QPalette::Active : QPalette::Disabled, textRole));
        }
        drawItemPixmap(painter, iconRect, Qt::AlignCenter, pixmap);
    }

    // render text
    if (hasText && textRect.isValid()) {
        drawItemText(painter, textRect, textFlags, palette, enabled || later, buttonOption->text, textRole);
    }

    return true;
}

bool Style::drawIconButtonControl(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    const auto styleOptionButton = qstyleoption_cast<const QStyleOptionButton *>(option);
    if (!styleOptionButton) {
        return true;
    }

    QStyleOptionButton overlayOption(*styleOptionButton);
    const int buttonIconSize = pixelMetric(QStyle::PM_ButtonIconSize, &overlayOption, widget);
    overlayOption.iconSize = QSize(buttonIconSize, buttonIconSize);

    // Basically pushButtonSizeFromContents.
    QSize overlaySize = overlayOption.iconSize;
    overlaySize = expandSize(overlaySize, Metrics::Button_MarginWidth);
    overlaySize = expandSize(overlaySize, Metrics::Frame_FrameWidth);

    // Fit the overlay button and be able to see at least some part of the icon.
    const QSize minimumSize = overlaySize + QSize(buttonIconSize, buttonIconSize);

    // No room for an overlay, just render the button as a button.
    if (styleOptionButton->rect.size().width() <= minimumSize.width() || styleOptionButton->rect.size().height() <= minimumSize.height()) {
        drawControl(QStyle::CE_PushButton, option, painter, widget);
        return true;
    }

    // Draw original button contents without the frame.
    // TODO Consider SE_PushButtonContents?
    drawPushButtonLabelControl(styleOptionButton, painter, widget);

    // Now draw an edit button into a corner.
    overlayOption.icon = QIcon::fromTheme(QStringLiteral("document-edit"));

    overlayOption.rect.setSize(overlaySize);
    // Paint it into the respective corner.
    if (styleOptionButton->direction == Qt::RightToLeft) {
        overlayOption.rect.moveBottomLeft(styleOptionButton->rect.bottomLeft());
    } else {
        overlayOption.rect.moveBottomRight(styleOptionButton->rect.bottomRight());
    }

    // button state
    const bool enabled = option->state & QStyle::State_Enabled;
    const bool activeFocus = option->state & QStyle::State_HasFocus;
    // Using `widget->focusProxy() == nullptr` to work around a possible Qt bug
    // where buttons that have a focusProxy still show focus.
    const bool visualFocus = activeFocus && option->state & QStyle::State_KeyboardFocusChange && (widget == nullptr || widget->focusProxy() == nullptr);
    const bool hovered = option->state & QStyle::State_MouseOver;
    const bool down = option->state & QStyle::State_Sunken;

    // NOTE: Using focus animation for bg down because the pressed animation only works on press when enabled for buttons and not on release.
    _animations->widgetStateEngine().updateState(widget, AnimationFocus, down && enabled);
    _animations->widgetStateEngine().updateState(widget, AnimationHover, (hovered || visualFocus || down) && enabled);
    const qreal bgAnimation = _animations->widgetStateEngine().opacity(widget, AnimationFocus);
    const qreal penAnimation = _animations->widgetStateEngine().opacity(widget, AnimationHover);

    const QHash<QByteArray, bool> stateProperties{
        {"enabled", enabled},
        {"visualFocus", visualFocus},
        {"hovered", hovered},
        {"down", down},
        {"isActiveWindow", widget ? widget->isActiveWindow() : true},
        {"roundButton", true},
    };

    _helper->renderButtonFrame(painter, overlayOption.rect, overlayOption.palette, stateProperties, bgAnimation, penAnimation);

    drawPushButtonLabelControl(&overlayOption, painter, widget);

    return true;
}

//___________________________________________________________________________________
// Breeze NG: a picture whose grey parts are all of a tone far from the text's (dark greys where the text is light, or
// the other way round) gets those parts in the text's colour; its coloured parts stay as they are. Anything else (a
// picture in colours, one with both dark and light greys, one that reads well already) comes back untouched.
static QPixmap ngReadableIcon(const QPixmap &pixmap, const QColor &text)
{
    if (pixmap.isNull() || !text.isValid()) {
        return pixmap;
    }
    const QString key = QStringLiteral("breeze-ng-readable-%1-%2").arg(pixmap.cacheKey()).arg(text.rgba());
    QPixmap cached;
    if (QPixmapCache::find(key, &cached)) {
        return cached;
    }
    QImage image = pixmap.toImage().convertToFormat(QImage::Format_ARGB32);
    const int textLight = qGray(text.rgb());
    const bool lightText = textLight > 150;
    if (!lightText && textLight > 105) {
        return pixmap; // a text of a middle tone: nothing to gain
    }
    const auto isGrey = [](QRgb c) {
        return qMax(qRed(c), qMax(qGreen(c), qBlue(c))) - qMin(qRed(c), qMin(qGreen(c), qBlue(c))) < 40;
    };
    int solid = 0, grey = 0, far = 0;
    for (int y = 0; y < image.height(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            if (qAlpha(line[x]) < 32) {
                continue;
            }
            ++solid;
            if (isGrey(line[x])) {
                ++grey;
                far += lightText ? qGray(line[x]) < 150 : qGray(line[x]) > 105;
            }
        }
    }
    QPixmap result = pixmap;
    if (solid > 0 && grey * 3 >= solid && far * 10 >= grey * 9) {
        for (int y = 0; y < image.height(); ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < image.width(); ++x) {
                if (qAlpha(line[x]) > 0 && isGrey(line[x])) {
                    line[x] = qRgba(text.red(), text.green(), text.blue(), qAlpha(line[x]) * text.alpha() / 255);
                }
            }
        }
        result = QPixmap::fromImage(image);
        result.setDevicePixelRatio(pixmap.devicePixelRatio());
    }
    QPixmapCache::insert(key, result);
    return result;
}

//___________________________________________________________________________________
bool Style::drawToolButtonLabelControl(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    // Breeze NG: a button that is on stands on its own fill (the accent, or a sheet of it): its text and icon need no
    // glass shadow, and the shadow (of the opposite tone of the window's text) put a light blur round white text and
    // icons on the accent of a light scheme
    struct NoShadow {
        bool &flag;
        bool before;
        ~NoShadow()
        {
            flag = before;
        }
    } restore{_ngNoGlassShadow, _ngNoGlassShadow};
    if (option->state & State_On) {
        _ngNoGlassShadow = true;
    }

    // Breeze NG Aurora: the label of what is on takes the colour of text on a selection (white on the full accent,
    // the deep accent on its light sheet in a light scheme)
    if (_helper->isAurora() && (_helper->auroraFullSelection() || !_helper->isDark(option->palette)) && (option->state & State_On) && option->palette.color(QPalette::ButtonText) != _helper->auroraSelectionText(option->palette)) {
        if (const auto original = qstyleoption_cast<const QStyleOptionToolButton *>(option)) {
            QStyleOptionToolButton copy(*original);
            const QColor onSelection = _helper->auroraSelectionText(option->palette);
            for (QPalette::ColorRole role : {QPalette::ButtonText, QPalette::WindowText, QPalette::Text}) {
                copy.palette.setColor(role, onSelection);
            }
            return drawToolButtonLabelControl(&copy, painter, widget);
        }
    }
    // cast option and check
    const auto toolButtonOption(qstyleoption_cast<const QStyleOptionToolButton *>(option));

    // copy rect and palette
    const auto &rect = option->rect;

    // state
    const State &state(option->state);
    const bool enabled(state & State_Enabled);
    const bool sunken(state & (State_On | State_Sunken));
    const bool mouseOver(enabled && (option->state & State_MouseOver));
    const bool flat(state & State_AutoRaise);

    // contents
    auto contentsRect(rect);

    const auto menuStyle = BreezePrivate::toolButtonMenuArrowStyle(option);
    if (menuStyle == BreezePrivate::ToolButtonMenuArrowStyle::InlineLarge) {
        // Place contents to the left of the menu arrow.
        const auto arrowRect = toolButtonSubControlRect(toolButtonOption, SC_ToolButtonMenu, widget);
        contentsRect.setRight(contentsRect.right() - arrowRect.width());
    }

    const auto toolButtonStyle = toolButtonOption->toolButtonStyle;
    const bool hasArrow = toolButtonOption->features & QStyleOptionToolButton::Arrow;
    bool hasIcon = toolButtonStyle != Qt::ToolButtonTextOnly
            && ((!toolButtonOption->icon.isNull() && !toolButtonOption->iconSize.isEmpty())
                || hasArrow);
    bool hasText = toolButtonStyle != Qt::ToolButtonIconOnly && !toolButtonOption->text.isEmpty();
    const bool textUnderIcon = hasIcon && hasText && toolButtonStyle == Qt::ToolButtonTextUnderIcon;

    const QSize &availableSize = contentsRect.size();
    const QSize &iconSize = toolButtonOption->iconSize;
    int textFlags(_mnemonics->textFlags());
    const QSize textSize(option->fontMetrics.size(textFlags, toolButtonOption->text));

    // adjust text and icon rect based on options
    QRect iconRect;
    QRect textRect;

    if (availableSize.isEmpty()) {
        hasIcon = false;
        hasText = false;
    }

    if (hasIcon && !hasText) { // icon only
        iconRect = contentsRect;
    } else if (!hasIcon && hasText) { // text only
        textRect = visualRect(option, contentsRect);
        textFlags |= Qt::AlignCenter;
    } else if (textUnderIcon) {
        const int contentsHeight(iconSize.height() + textSize.height() + Metrics::ToolButton_ItemSpacing);
        iconRect = {
            QPoint(contentsRect.left() + (contentsRect.width() - iconSize.width()) / 2,
                   contentsRect.top() + (contentsRect.height() - contentsHeight) / 2),
            iconSize
        };
        textRect = {
            QPoint(contentsRect.left() + (contentsRect.width() - textSize.width()) / 2,
                   iconRect.bottom() + Metrics::ToolButton_ItemSpacing + 1),
            textSize
        };

        // handle right to left layouts
        iconRect = visualRect(option, iconRect);
        textRect = visualRect(option, textRect);

        textFlags |= Qt::AlignCenter;
    } else if (hasIcon && hasText) {
        const bool leftAlign(widget && widget->property(PropertyNames::toolButtonAlignment).toInt() == Qt::AlignLeft);
        if (leftAlign) {
            const int marginWidth(Metrics::Button_MarginWidth + Metrics::Frame_FrameWidth + 1);
            iconRect = {
                QPoint(contentsRect.left() + marginWidth,
                       contentsRect.top() + (contentsRect.height() - iconSize.height()) / 2),
                iconSize
            };
        } else {
            const int contentsWidth(iconSize.width() + textSize.width() + Metrics::ToolButton_ItemSpacing);
            iconRect = {
                QPoint(contentsRect.left() + (contentsRect.width() - contentsWidth) / 2,
                       contentsRect.top() + (contentsRect.height() - iconSize.height()) / 2),
                iconSize
            };
        }

        const int padding = (contentsRect.height() - textSize.height()) / 2;
        textRect = {QPoint(iconRect.right() + Metrics::ToolButton_ItemSpacing + 1, contentsRect.top() + padding),
                    QSize(textSize.width(), contentsRect.height() - 2 * padding)};

        // Don't use QRect::isEmpty(). It does not return true if size is 0x0.
        hasText = !textRect.size().isEmpty();

        // handle right to left layouts
        iconRect = visualRect(option, iconRect);
        textRect = visualRect(option, textRect);

        textFlags |= Qt::AlignLeft | Qt::AlignVCenter;
    }

    // render arrow or icon
    if (hasIcon) {
        iconRect = centerRect(iconRect, iconSize);
        if (hasArrow) {
            QStyleOptionToolButton copy(*toolButtonOption);
            copy.rect = iconRect;
            switch (toolButtonOption->arrowType) {
            case Qt::LeftArrow:
                drawPrimitive(PE_IndicatorArrowLeft, &copy, painter, widget);
                break;
            case Qt::RightArrow:
                drawPrimitive(PE_IndicatorArrowRight, &copy, painter, widget);
                break;
            case Qt::UpArrow:
                drawPrimitive(PE_IndicatorArrowUp, &copy, painter, widget);
                break;
            case Qt::DownArrow:
                drawPrimitive(PE_IndicatorArrowDown, &copy, painter, widget);
                break;
            default:
                break;
            }

        } else {
            // icon state and mode
            const QIcon::State iconState(sunken ? QIcon::On : QIcon::Off);
            QIcon::Mode iconMode;
            if (!enabled) {
                // Breeze NG: a QML program hands the icon of a disabled button over already in the faded colour (see
                // NgQmlDisabledInk): drawn as it is. With the disabled look on top it was dimmed twice, and lost
                const bool fadedAlready = !widget && painter->device() && painter->device()->devType() != QInternal::Widget;
                iconMode = fadedAlready ? QIcon::Normal : QIcon::Disabled;
            } else if (mouseOver && flat) {
                iconMode = QIcon::Active;
            } else {
                iconMode = QIcon::Normal;
            }

            const qreal dpr = painter->device() ? painter->device()->devicePixelRatioF() : qApp->devicePixelRatio();
            QPixmap pixmap = _helper->coloredIcon(toolButtonOption->icon, toolButtonOption->palette, iconSize, dpr, iconMode, iconState);
            // Breeze NG: an application's own icon (not one of the theme) drawn in one grey that does not follow the
            // colours, as VLC's are, is hard to see on a button of a tone near its own: it takes the text's colour
            if (toolButtonOption->icon.name().isEmpty()) {
                pixmap = ngReadableIcon(pixmap, toolButtonOption->palette.color(flat ? QPalette::WindowText : QPalette::ButtonText));
            }
            drawItemPixmap(painter, iconRect, Qt::AlignCenter, pixmap);
        }
    }

    // render text
    if (hasText) {
        QPalette::ColorRole textRole(QPalette::ButtonText);
        if (flat) {
            textRole = QPalette::WindowText;
        }

        auto palette = option->palette;

        painter->setFont(toolButtonOption->font);
        drawItemText(painter, textRect, textFlags, palette, enabled, toolButtonOption->text, textRole);
    }

    return true;
}

//___________________________________________________________________________________
bool Style::drawCheckBoxLabelControl(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    // cast option and check
    const auto buttonOption(qstyleoption_cast<const QStyleOptionButton *>(option));
    if (!buttonOption) {
        return true;
    }

    const QObject *styleObject = widget ? widget : option->styleObject;
    isQtQuickControl(option, widget); // registers it with widgetStateEngine.

    // copy palette and rect
    const auto &palette(option->palette);
    const auto &rect(option->rect);

    // store state
    const State &state(option->state);
    const bool enabled(state & State_Enabled);

    // text alignment
    const bool reverseLayout(option->direction == Qt::RightToLeft);
    const Qt::Alignment iconFlags(Qt::AlignVCenter | Qt::AlignLeft);
    const Qt::Alignment textFlags(_mnemonics->textFlags() | Qt::AlignVCenter | (reverseLayout ? Qt::AlignRight : Qt::AlignLeft));

    // text rect
    auto textRect(rect);
    // focus rect
    auto focusRect(rect);

    // render icon
    if (!buttonOption->icon.isNull()) {
        const QIcon::Mode mode(enabled ? QIcon::Normal : QIcon::Disabled);
        const qreal dpr = painter->device() ? painter->device()->devicePixelRatioF() : qApp->devicePixelRatio();
        const QPixmap pixmap(_helper->coloredIcon(buttonOption->icon, buttonOption->palette, buttonOption->iconSize, dpr, mode));
        drawItemPixmap(painter, rect, iconFlags, pixmap);

        // adjust rect (copied from QCommonStyle)
        textRect.setLeft(textRect.left() + buttonOption->iconSize.width() + 4);
        textRect = visualRect(option, textRect);
        // shrink, flip and vertically center
        focusRect.setWidth(buttonOption->iconSize.width());
        focusRect = visualRect(option, focusRect);
        focusRect = centerRect(focusRect, buttonOption->iconSize);
    }

    // render text
    if (!buttonOption->text.isEmpty()) {
        textRect = option->fontMetrics.boundingRect(textRect, textFlags, buttonOption->text);
        focusRect.setTop(textRect.top());
        focusRect.setBottom(textRect.bottom());
        if (reverseLayout) {
            focusRect.setLeft(textRect.left());
        } else {
            focusRect.setRight(textRect.right());
        }
        drawItemText(painter, textRect, textFlags, palette, enabled, buttonOption->text, QPalette::WindowText);
    }

    // check focus state
    const bool hasFocus(enabled && (state & State_HasFocus));

    // update animation state
    _animations->widgetStateEngine().updateState(styleObject, AnimationFocus, hasFocus);

    const bool isFocusAnimated(_animations->widgetStateEngine().isAnimated(styleObject, AnimationFocus));
    const qreal opacity(_animations->widgetStateEngine().opacity(styleObject, AnimationFocus));
    // focus color
    QColor focusColor;
    if (isFocusAnimated) {
        focusColor = _helper->alphaColor(_helper->focusColor(palette), opacity);
    } else if (hasFocus) {
        focusColor = _helper->focusColor(palette);
    }

    // render focus
    _helper->renderFocusLine(painter, focusRect, focusColor);

    return true;
}

//___________________________________________________________________________________
bool Style::drawComboBoxLabelControl(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    const auto comboBoxOption(qstyleoption_cast<const QStyleOptionComboBox *>(option));
    if (!comboBoxOption) {
        return false;
    }
    if (comboBoxOption->editable) {
        return false;
    }

    // need to alter palette for focused buttons
    const State &state(option->state);
    const bool enabled(state & State_Enabled);
    const bool sunken(state & (State_On | State_Sunken));
    const bool mouseOver(enabled && (option->state & State_MouseOver));
    const bool hasFocus(enabled && !mouseOver && (option->state & State_HasFocus));
    const bool flat(!comboBoxOption->frame);

    QPalette::ColorRole textRole;
    if (flat) {
        if (hasFocus && sunken) {
            textRole = QPalette::WindowText;
        } else {
            textRole = QPalette::WindowText;
        }

    } else if (hasFocus) {
        textRole = QPalette::ButtonText;
    } else {
        textRole = QPalette::ButtonText;
    }

    // change pen color directly
    painter->setPen(QPen(option->palette.color(textRole), 1));

    if (const auto cb = qstyleoption_cast<const QStyleOptionComboBox *>(option)) {
        auto editRect = proxy()->subControlRect(CC_ComboBox, cb, SC_ComboBoxEditField, widget);
        painter->save();
        painter->setClipRect(editRect);
        if (!cb->currentIcon.isNull()) {
            QIcon::Mode mode;

            if (!enabled) {
                mode = QIcon::Disabled;
            } else {
                mode = QIcon::Normal;
            }

            const qreal dpr = painter->device() ? painter->device()->devicePixelRatioF() : qApp->devicePixelRatio();
            const QPixmap pixmap = _helper->coloredIcon(cb->currentIcon, cb->palette, cb->iconSize, dpr, mode);
            auto iconRect(editRect);
            iconRect.setWidth(cb->iconSize.width() + 4);
            iconRect = alignedRect(cb->direction, Qt::AlignLeft | Qt::AlignVCenter, iconRect.size(), editRect);
            if (cb->editable) {
                painter->fillRect(iconRect, option->palette.brush(QPalette::Base));
            }
            proxy()->drawItemPixmap(painter, iconRect, Qt::AlignCenter, pixmap);

            if (cb->direction == Qt::RightToLeft) {
                editRect.translate(-4 - cb->iconSize.width(), 0);
            } else {
                editRect.translate(cb->iconSize.width() + 4, 0);
            }
        }
        if (!cb->currentText.isEmpty() && !cb->editable) {
            proxy()->drawItemText(painter,
                                  editRect.adjusted(1, 0, -1, 0),
                                  visualAlignment(cb->direction, Qt::AlignLeft | Qt::AlignVCenter),
                                  cb->palette,
                                  cb->state & State_Enabled,
                                  cb->currentText);
        }
        painter->restore();
    }

    return true;
}

//___________________________________________________________________________________
bool Style::drawMenuBarItemControl(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    // cast option and check
    const auto menuItemOption = qstyleoption_cast<const QStyleOptionMenuItem *>(option);
    if (!menuItemOption) {
        return true;
    }

    // copy rect and palette
    const auto &rect(option->rect);
    const auto &palette(option->palette);

    // store state
    const State &state(option->state);
    const bool enabled(state & State_Enabled);
    const bool selected(enabled && (state & State_Selected));
    const bool sunken(enabled && (state & State_Sunken));
    const bool useStrongFocus(StyleConfigData::menuItemDrawStrongFocus());

    painter->save();
    painter->setRenderHints(QPainter::Antialiasing);

    // Breeze NG: the title whose menu is open is one shape with it: the sheet and outline of the menu, round on top
    const bool joined = sunken && widget && widget->property("_breeze_ng_joined").isValid() && widget->property("_breeze_ng_joined_item").toRect() == rect;
    if (joined) {
        const QColor sheet = widget->property("_breeze_ng_joined_bg").value<QColor>();
        // (a see-through sheet: the edge itself, a hairline of ink over the fill, as the menu's frame draws it. Mixed
        // with the sheet first it came out a dark line round the title, beside the menu's light one)
        const QColor rawEdge = widget->property("_breeze_ng_joined_edge").value<QColor>();
        const QColor edge = sheet.alpha() < 255 ? rawEdge : KColorUtils::overlayColors(sheet, rawEdge);
        const qreal radius = _helper->frameRadius(PenWidth::Frame);
        QRectF shape = _helper->strokedRect(QRectF(rect));
        shape.adjust(0, 0, 0, radius + 3); // past the bottom: the painter is clipped to the title
        QPainterPath shapePath;
        shapePath.addRoundedRect(shape, radius, radius);
        if (_helper->joinedGlass()) {
            _helper->joinedFill(painter, shapePath, sheet, QPen(edge, PenWidth::Frame));
        } else {
            painter->setBrush(sheet);
            painter->setPen(QPen(edge, PenWidth::Frame));
            painter->drawRoundedRect(shape, radius, radius);
        }
        _helper->joinedGrain(painter, shapePath); // (the menu's grain on its title too)
    } else if (useStrongFocus && (selected || sunken)) {
        // Breeze NG: a title under the pointer gets a faint veil, as the buttons do, not a block of the accent
        const QColor color = _helper->alphaColor(_helper->ink(palette), sunken ? 0.14 : 0.08);

        const qreal radius = _helper->frameRadius(PenWidth::Frame);

        painter->setBrush(color);
        painter->setPen(Qt::NoPen);
        painter->drawRoundedRect(rect, radius, radius);
    }

    /*
    check if item as an icon, in which case only the icon should be rendered
    consistently with comment in QMenuBarPrivate::calcActionRects
    */
    if (!menuItemOption->icon.isNull()) {
        // icon size is forced to SmallIconSize
        const auto iconSize = pixelMetric(QStyle::PM_SmallIconSize, nullptr, widget);
        const auto iconRect = centerRect(rect, iconSize, iconSize);

        // decide icon mode and state
        QIcon::Mode iconMode;
        QIcon::State iconState;
        if (!enabled) {
            iconMode = QIcon::Disabled;
            iconState = QIcon::Off;

        } else {
            if (useStrongFocus && sunken) {
                iconMode = QIcon::Selected;
            } else if (useStrongFocus && selected) {
                iconMode = QIcon::Active;
            } else {
                iconMode = QIcon::Normal;
            }

            iconState = sunken ? QIcon::On : QIcon::Off;
        }

        const qreal dpr = painter->device() ? painter->device()->devicePixelRatioF() : qApp->devicePixelRatio();
        const auto pixmap = _helper->coloredIcon(menuItemOption->icon, menuItemOption->palette, iconRect.size(), dpr, iconMode, iconState);
        drawItemPixmap(painter, iconRect, Qt::AlignCenter, pixmap);

        // render outline
        if (!useStrongFocus && (selected || sunken)) {
            QColor outlineColor;
            if (sunken) {
                outlineColor = _helper->focusColor(palette);
            } else if (selected) {
                outlineColor = _helper->hoverColor(palette);
            }

            _helper->renderFocusLine(painter, iconRect, outlineColor);
        }

    } else {
        // get text rect
        const int textFlags(Qt::AlignCenter | _mnemonics->textFlags());
        const auto textRect = option->fontMetrics.boundingRect(rect, textFlags, menuItemOption->text);

        // render text
        const QPalette::ColorRole role = QPalette::WindowText; // Breeze NG: the veil keeps the normal text colour
        drawItemText(painter, textRect, textFlags, palette, enabled, menuItemOption->text, role);

        // render outline
        if (!useStrongFocus && (selected || sunken)) {
            QColor outlineColor;
            if (sunken) {
                outlineColor = _helper->focusColor(palette);
            } else if (selected) {
                outlineColor = _helper->hoverColor(palette);
            }

            _helper->renderFocusLine(painter, textRect, outlineColor);
        }
    }

    painter->restore();

    return true;
}

//___________________________________________________________________________________
bool Style::drawMenuItemControl(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    // Breeze NG Aurora: the item under the pointer is a selection as any other: a light sheet of the accent or the
    // full accent (the setting), with the text and marks of a selection
    if (_helper->isAurora() && (option->state & State_Enabled) && (option->state & (State_Selected | State_Sunken))
        && option->palette.color(QPalette::WindowText) != _helper->auroraSelectionText(option->palette)) {
        if (const auto original = qstyleoption_cast<const QStyleOptionMenuItem *>(option)) {
            QStyleOptionMenuItem copy(*original);
            const QColor onSelection = _helper->auroraSelectionText(option->palette);
            for (QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::HighlightedText}) {
                copy.palette.setColor(role, onSelection);
            }
            return drawMenuItemControl(&copy, painter, widget);
        }
    }
    // cast option and check
    const auto menuItemOption = qstyleoption_cast<const QStyleOptionMenuItem *>(option);
    if (!menuItemOption) {
        return true;
    }
    if (menuItemOption->menuItemType == QStyleOptionMenuItem::EmptyArea) {
        return true;
    }

    // Size should be from sizeFromContents(CT_MenuItem, ...),
    // but with width set to the widest menu item width.
    // see QMenuPrivate::updateActionRects()
    const auto &rect = option->rect;
    const auto &palette = option->palette;

    // store state
    const State &state = option->state;
    const bool enabled = state & State_Enabled;
    const bool selected = enabled && (state & State_Selected);
    const bool sunken = enabled && (state & (State_Sunken));
    const bool reverseLayout = option->direction == Qt::RightToLeft;
    const bool useStrongFocus = StyleConfigData::menuItemDrawStrongFocus();

    // deal with separators
    if (menuItemOption->menuItemType == QStyleOptionMenuItem::Separator) {
        auto contentsRect = rect.adjusted(Metrics::MenuItem_MarginWidth, 0,
                                         -Metrics::MenuItem_MarginWidth, 0);
        QColor separatorColor;
        if (StyleConfigData::menuOpacity() < 100) {
            separatorColor = _helper->alphaColor(palette.color(QPalette::WindowText), _helper->frameIntensityBias());
        } else {
            separatorColor = _helper->alphaColor(_helper->ink(palette), 0.10); // Breeze NG: menus keep a whisper of a line
        }

        if (!menuItemOption->text.isEmpty()) { // icon is ignored on purpose
            contentsRect.adjust(0, Metrics::MenuItem_MarginHeight, 0, 0);
            int flags = visualAlignment(option->direction, Qt::AlignLeft) | Qt::AlignVCenter;
            flags |= Qt::TextSingleLine | Qt::TextHideMnemonic | Qt::TextDontClip;
            auto font = menuItemOption->font;
            font.setBold(true);
            QFontMetrics fm(font);
            auto textRect = fm.boundingRect(contentsRect, flags, menuItemOption->text);
            const auto &labelColor = palette.color(QPalette::Current, QPalette::WindowText);
            painter->setFont(font);
            painter->setBrush(Qt::NoBrush);
            // 0.7 is from Kirigami ListSectionHeader.
            // Not using painter->setOpacity() because it disables text antialiasing.
            painter->setPen(_helper->alphaColor(labelColor, 0.7));
            painter->drawText(textRect, flags, menuItemOption->text);
            // Make spacing between label and line the same as
            // the margin from the label to the left menu outline.
            // This is intentionally not factored into CT_MenuItem
            // size calculations since the line is meant to fill the
            // remaining available area after the label has been rendered.
            const qreal spacing = pixelMetric(PM_MenuHMargin, option, widget)
                                + Metrics::MenuItem_MarginWidth - 1;
            if (reverseLayout) {
                contentsRect.setRight(textRect.left() - spacing);
            } else {
                contentsRect.setLeft(textRect.right() + spacing);
            }
        }

        _helper->renderSeparator(painter, contentsRect, separatorColor);
        return true;
    }

    // Breeze NG: the item under the pointer sits on a light sheet of the accent, not on the full colour (a block of
    // full blue was too strong for something that only follows the pointer): its text, arrow and icon keep the
    // menu's own colours, readable on it in dark and light schemes alike
    const bool onAccent = false;
    // render hover and focus
    if (useStrongFocus && (selected || sunken)) {
        // Breeze NG: the current item sits on the accent, a solid rounded block without outline
        auto color = palette.color(QPalette::Highlight);
        color.setAlphaF(sunken ? 0.40 : 0.26);
        QBrush brush(color);
        if (_helper->isAurora()) {
            color = _helper->auroraSelection(QApplication::palette(), sunken ? 0.08 : 0.0);
            // (in the gradient of the two colours, across the entry, as a slider's filled part: "la selezione delle
            // entry nei menu può essere fatta come gli slider, con un gradiente dei due colori accent?", 2026-12-19.
            // The menus of Qt Quick too: their entry is drawn here, MenuItem.qml of org.kde.breezeng)
            const QRectF across(rect);
            brush = _helper->auroraFillBrush(color, option->direction == Qt::RightToLeft ? across.topRight() : across.topLeft(),
                                             option->direction == Qt::RightToLeft ? across.topLeft() : across.topRight(), QApplication::palette());
        }
        const QColor outlineColor(0, 0, 0, 0);

        Sides sides;
        if (!menuItemOption->menuRect.isNull()) {
            const auto seamlessEdges = _helper->menuSeamlessEdges(widget);

            if (rect.top() <= menuItemOption->menuRect.top() && !seamlessEdges.testFlag(Qt::TopEdge)) {
                sides |= SideTop;
            }
            if (rect.bottom() >= menuItemOption->menuRect.bottom() && !seamlessEdges.testFlag(Qt::BottomEdge)) {
                sides |= SideBottom;
            }
            if (rect.left() <= menuItemOption->menuRect.left() && !seamlessEdges.testFlag(Qt::LeftEdge)) {
                sides |= SideLeft;
            }
            if (rect.right() >= menuItemOption->menuRect.right() && !seamlessEdges.testFlag(Qt::RightEdge)) {
                sides |= SideRight;
            }
        }

        _helper->renderFocusRect(painter, rect, brush, outlineColor, SideTop | SideBottom | SideLeft | SideRight);
    }

    // get rect available for contents
    auto contentsRect(insideMargin(rect, Metrics::MenuItem_MarginWidth, Metrics::MenuItem_MarginHeight));
    contentsRect = contentsRect.marginsRemoved(QMargins(Metrics::MenuItem_TextLeftMargin, 0, 0, 0));

    // define relevant rectangles
    // checkbox
    QRect checkBoxRect;
    if (menuItemOption->menuHasCheckableItems) {
        checkBoxRect = QRect(contentsRect.left() - Metrics::MenuItem_TextLeftMargin,
                             contentsRect.top() + (contentsRect.height() - checkBoxSize()) / 2,
                             checkBoxSize(),
                             checkBoxSize());
        contentsRect.setLeft(checkBoxRect.right() + (Metrics::MenuItem_TextLeftMargin));
    }

    // render checkbox indicator
    if (menuItemOption->checkType == QStyleOptionMenuItem::NonExclusive) {
        checkBoxRect = visualRect(option, checkBoxRect);

        // checkbox state

        CheckBoxState state(menuItemOption->checked ? CheckOn : CheckOff);
        painter->save();
        const QRectF box = boxPlace(painter, checkBoxRect);
        _helper->renderCheckBoxBackground(painter, box, palette, state, false, sunken);
        _helper->renderCheckBox(painter, box, palette, selected, state, state, false, sunken);
        painter->restore();

    } else if (menuItemOption->checkType == QStyleOptionMenuItem::Exclusive) {
        checkBoxRect = visualRect(option, checkBoxRect);

        const bool active(menuItemOption->checked);
        painter->save();
        const QRectF box = boxPlace(painter, checkBoxRect);
        _helper->renderRadioButtonBackground(painter, box, palette, active ? RadioOn : RadioOff, false, sunken);
        _helper->renderRadioButton(painter, box, palette, selected, active ? RadioOn : RadioOff, false, sunken);
        painter->restore();
    }

    // icon
    int iconMetric = 0;
    int iconWidth = 0;
    const bool showIcon(showIconsInMenuItems());
    if (showIcon) {
        iconMetric = pixelMetric(PM_SmallIconSize, option, widget);
        iconWidth = isQtQuickControl(option, widget) ? qMax(iconMetric, menuItemOption->maxIconWidth) : menuItemOption->maxIconWidth;
    }

    QRect iconRect;
    if (showIcon && iconWidth > 0) {
        iconRect = QRect(contentsRect.left(), contentsRect.top() + (contentsRect.height() - iconWidth) / 2, iconWidth, iconWidth);
        contentsRect.setLeft(iconRect.right() + Metrics::MenuItem_ItemSpacing + 1);
        const QSize iconSize(iconMetric, iconMetric);
        iconRect = centerRect(iconRect, iconSize);
    } else {
        contentsRect.setLeft(contentsRect.left() + Metrics::MenuItem_ExtraLeftMargin);
    }

    if (showIcon && !menuItemOption->icon.isNull()) {
        iconRect = visualRect(option, iconRect);

        // icon mode
        QIcon::Mode mode;
        if (enabled) {
            mode = onAccent ? QIcon::Selected : QIcon::Normal;
        } else {
            mode = QIcon::Disabled;
        }

        // icon state
        const QIcon::State iconState(sunken ? QIcon::On : QIcon::Off);
        const qreal dpr = painter->device() ? painter->device()->devicePixelRatioF() : qApp->devicePixelRatio();
        const QPixmap pixmap = _helper->coloredIcon(menuItemOption->icon, menuItemOption->palette, iconRect.size(), dpr, mode, iconState);
        drawItemPixmap(painter, iconRect, Qt::AlignCenter, pixmap);
    }

    // arrow
    QRect arrowRect(contentsRect.right() - Metrics::MenuButton_IndicatorWidth + 1,
                    contentsRect.top() + (contentsRect.height() - Metrics::MenuButton_IndicatorWidth) / 2,
                    Metrics::MenuButton_IndicatorWidth,
                    Metrics::MenuButton_IndicatorWidth);
    contentsRect.setRight(arrowRect.left() - Metrics::MenuItem_ItemSpacing - 1);

    if (menuItemOption->menuItemType == QStyleOptionMenuItem::SubMenu) {
        // apply right-to-left layout
        arrowRect = visualRect(option, arrowRect);

        // arrow orientation
        const ArrowOrientation orientation(reverseLayout ? ArrowLeft : ArrowRight);

        // color
        const QColor arrowColor = _helper->arrowColor(palette, onAccent ? QPalette::HighlightedText : QPalette::WindowText);

        // render
        _helper->renderArrow(painter, arrowRect, arrowColor, orientation);
    }

    // text
    auto textRect = contentsRect;
    if (!menuItemOption->text.isEmpty()) {
        // adjust textRect
        QString text = menuItemOption->text;
        textRect = centerRect(textRect, textRect.width(), option->fontMetrics.size(_mnemonics->textFlags(), text).height());
        textRect = visualRect(option, textRect);

        // set font
        painter->setFont(menuItemOption->font);

        // color role
        QPalette::ColorRole role = onAccent ? QPalette::HighlightedText : QPalette::WindowText;

        // locate accelerator and render
        const int tabPosition(text.indexOf(QLatin1Char('\t')));
        if (tabPosition >= 0) {
            const int textFlags(Qt::AlignVCenter | Qt::AlignRight);
            QString accelerator(text.mid(tabPosition + 1));
            text = text.left(tabPosition);
            painter->save();
            painter->setOpacity(0.5); // Breeze NG: the shortcut is a whisper
            drawItemText(painter, textRect, textFlags, palette, enabled, accelerator, role);
            painter->restore();
        }

        // render text
        const int textFlags(Qt::AlignVCenter | (reverseLayout ? Qt::AlignRight : Qt::AlignLeft) | _mnemonics->textFlags());
        textRect = option->fontMetrics.boundingRect(textRect, textFlags, text);
        drawItemText(painter, textRect, textFlags, palette, enabled, text, role);

        // render hover and focus
        if (!useStrongFocus && (selected || sunken)) {
            QColor outlineColor;
            if (sunken) {
                outlineColor = _helper->focusColor(palette);
            } else if (selected) {
                outlineColor = _helper->hoverColor(palette);
            }

            _helper->renderFocusLine(painter, textRect, outlineColor);
        }
    }

    return true;
}

//___________________________________________________________________________________
bool Style::drawProgressBarControl(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    const auto progressBarOption(qstyleoption_cast<const QStyleOptionProgressBar *>(option));
    if (!progressBarOption) {
        return true;
    }

    // render groove
    QStyleOptionProgressBar progressBarOption2 = *progressBarOption;
    progressBarOption2.rect = subElementRect(SE_ProgressBarGroove, progressBarOption, widget);
    drawControl(CE_ProgressBarGroove, &progressBarOption2, painter, widget);

    const QObject *styleObject(widget ? widget : progressBarOption->styleObject);

    const bool busy(progressBarOption->minimum == 0 && progressBarOption->maximum == 0);

    // enable busy animations
    // need to check both widget and passed styleObject, used for QML
    if (styleObject && _animations->busyIndicatorEngine().enabled()) {
        // register QML object if defined
        if (!widget && progressBarOption->styleObject) {
            _animations->busyIndicatorEngine().registerWidget(progressBarOption->styleObject);
        }

        _animations->busyIndicatorEngine().setAnimated(styleObject, busy);
    }

    // check if animated and pass to option
    if (_animations->busyIndicatorEngine().isAnimated(styleObject)) {
        progressBarOption2.progress = _animations->busyIndicatorEngine().value();
    }

    // render contents
    progressBarOption2.rect = subElementRect(SE_ProgressBarContents, progressBarOption, widget);
    drawControl(CE_ProgressBarContents, &progressBarOption2, painter, widget);

    // render text
    const bool textVisible(progressBarOption->textVisible);
    if (textVisible && !busy) {
        progressBarOption2.rect = subElementRect(SE_ProgressBarLabel, progressBarOption, widget);
        drawControl(CE_ProgressBarLabel, &progressBarOption2, painter, widget);
    }

    return true;
}

//___________________________________________________________________________________
bool Style::drawProgressBarContentsControl(const QStyleOption *option, QPainter *painter, const QWidget *) const
{
    const auto progressBarOption(qstyleoption_cast<const QStyleOptionProgressBar *>(option));
    if (!progressBarOption) {
        return true;
    }

    // copy rect and palette
    auto rect(option->rect);
    const auto &palette(option->palette);

    // get direction
    const bool horizontal(BreezePrivate::isProgressBarHorizontal(progressBarOption));
    const bool inverted(progressBarOption->invertedAppearance);
    bool reverse = horizontal && option->direction == Qt::RightToLeft;
    if (inverted) {
        reverse = !reverse;
    }

    // check if anything is to be drawn
    const bool busy((progressBarOption->minimum == 0 && progressBarOption->maximum == 0));
    if (busy) {
        const int progress(_animations->busyIndicatorEngine().value());

        const auto &first = palette.color(HighlightColor);
        const auto second(KColorUtils::mix(palette.color(HighlightColor), palette.color(QPalette::Window), 0.7));
        _helper->renderProgressBarBusyContents(painter, rect, first, second, horizontal, reverse, progress);

    } else {
        const QRegion oldClipRegion(painter->clipRegion());
        const int thickness = _helper->isAurora() ? Metrics::ProgressBar_AuroraThickness : Metrics::ProgressBar_Thickness;
        if (horizontal) {
            if (rect.width() < thickness) {
                painter->setClipRect(rect, Qt::IntersectClip);
                if (reverse) {
                    rect.setLeft(rect.left() - thickness + rect.width());
                } else {
                    rect.setWidth(thickness);
                }
            }

        } else {
            if (rect.height() < thickness) {
                painter->setClipRect(rect, Qt::IntersectClip);
                if (reverse) {
                    rect.setHeight(thickness);
                } else {
                    rect.setTop(rect.top() - thickness + rect.height());
                }
            }
        }

        auto contentsColor(option->state.testFlag(QStyle::State_Selected) ? palette.color(QPalette::HighlightedText) : palette.color(HighlightColor));
        if (_helper->isAurora() && !option->state.testFlag(QStyle::State_Selected) && option->state.testFlag(QStyle::State_Enabled)) {
            contentsColor = _helper->auroraFill(palette); // (as a slider's track)
        }

        if (_helper->isAurora()) {
            // (Aurora: a pill of the accent in the pill of the veil, as a slider's filled part; no edge)
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing, true);
            painter->setPen(Qt::NoPen);
            painter->setBrush(contentsColor);
            if (!option->state.testFlag(QStyle::State_Selected) && option->state.testFlag(QStyle::State_Enabled)) {
                // (in the gradient of the two colours, from where it starts to where it has got: as a slider's)
                const bool across = horizontal;
                const QRectF r(rect);
                painter->setBrush(_helper->auroraFillBrush(contentsColor, across ? (reverse ? r.topRight() : r.topLeft()) : (reverse ? r.topLeft() : r.bottomLeft()),
                                                           across ? (reverse ? r.topLeft() : r.topRight()) : (reverse ? r.bottomLeft() : r.topLeft()), palette));
            }
            const qreal radius = 0.5 * qMin(rect.width(), rect.height());
            painter->drawRoundedRect(QRectF(rect), radius, radius);
            painter->restore();
        } else {
            _helper->renderProgressBarGroove(painter, rect, contentsColor, palette.color(QPalette::Window));
        }
        painter->setClipRegion(oldClipRegion);
    }

    return true;
}

//___________________________________________________________________________________
bool Style::drawProgressBarGrooveControl(const QStyleOption *option, QPainter *painter, const QWidget *) const
{
    const auto &palette(option->palette);
    if (_helper->isAurora()) {
        // (Aurora: the veil of a field and of a slider's pill, a frost with a fine edge on a light scheme)
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        QRectF pill(option->rect);
        if (Helper::isDark(palette)) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor(255, 255, 255, 28));
        } else {
            pill.adjust(0.5, 0.5, -0.5, -0.5);
            painter->setPen(QPen(_helper->alphaColor(Helper::ink(palette), 0.14), 1.0));
            painter->setBrush(QColor(255, 255, 255, 205));
        }
        const qreal radius = 0.5 * qMin(pill.width(), pill.height());
        painter->drawRoundedRect(pill, radius, radius);
        painter->restore();
        return true;
    }
    const auto color(_helper->alphaColor(palette.color(QPalette::WindowText), 0.2));
    _helper->renderProgressBarGroove(painter, option->rect, color, palette.color(QPalette::Window));
    return true;
}

//___________________________________________________________________________________
bool Style::drawProgressBarLabelControl(const QStyleOption *option, QPainter *painter, const QWidget *) const
{
    // cast option and check
    const auto progressBarOption(qstyleoption_cast<const QStyleOptionProgressBar *>(option));
    if (!progressBarOption) {
        return true;
    }

    // get direction and check
    const bool horizontal(BreezePrivate::isProgressBarHorizontal(progressBarOption));
    if (!horizontal) {
        return true;
    }

    // store rect and palette
    const auto &rect(option->rect);
    const auto &palette(option->palette);

    // store state and direction
    const State &state(option->state);
    const bool enabled(state & State_Enabled);

    // define text rect
    const Qt::Alignment hAlign((progressBarOption->textAlignment == Qt::AlignLeft) ? Qt::AlignHCenter : progressBarOption->textAlignment);
    const QPalette::ColorRole role(progressBarOption->state.testFlag(QStyle::State_Selected) ? QPalette::HighlightedText : QPalette::Text);
    drawItemText(painter, rect, Qt::AlignVCenter | hAlign, palette, enabled, progressBarOption->text, role);

    return true;
}

//___________________________________________________________________________________
bool Style::drawScrollBarSliderControl(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    // cast option and check
    const auto sliderOption(qstyleoption_cast<const QStyleOptionSlider *>(option));
    if (!sliderOption) {
        return true;
    }

    // copy rect and palette
    // const auto& rect( option->rect );
    const auto &palette(option->palette);

    // need to make it center due to the thin line separator
    QRect rect = option->rect;

    if (option->state & State_Horizontal) {
        rect.setTop(PenWidth::Frame);
    } else if (option->direction == Qt::RightToLeft) {
        rect.setRight(rect.right() - qRound(PenWidth::Frame));
    } else {
        rect.setLeft(PenWidth::Frame);
    }

    // try to understand if anywhere the widget is under mouse, not just the handle, use _animations in case of QWidget, option->styleObject in case of QML
    bool widgetMouseOver((option->state & State_MouseOver));
    if (widget) {
        widgetMouseOver = _animations->scrollBarEngine().isHovered(widget, QStyle::SC_ScrollBarGroove);
    } else if (option->styleObject) {
        widgetMouseOver = option->styleObject->property("hover").toBool();
    }

    qreal grooveAnimationOpacity(_animations->scrollBarEngine().opacity(widget, QStyle::SC_ScrollBarGroove));
    if (grooveAnimationOpacity == AnimationData::OpacityInvalid) {
        grooveAnimationOpacity = (widgetMouseOver ? 1 : 0);
    }

    // define handle rect
    QRect handleRect;
    const State &state(option->state);
    const bool horizontal(state & State_Horizontal);
    if (horizontal) {
        handleRect = centerRect(rect, rect.width(), Metrics::ScrollBar_SliderWidth);
    } else {
        handleRect = centerRect(rect, Metrics::ScrollBar_SliderWidth, rect.height());
    }

    const bool enabled(state & State_Enabled);
    const bool mouseOver(enabled && (state & State_MouseOver));

    // check focus from relevant parent
    const QWidget *parent(scrollBarParent(widget));
    const bool hasFocus(enabled && ((widget && widget->hasFocus()) || (parent && parent->hasFocus())));

    // enable animation state
    const bool handleActive(sliderOption->activeSubControls & SC_ScrollBarSlider);
    _animations->scrollBarEngine().updateState(widget, AnimationFocus, hasFocus);

    _animations->scrollBarEngine().updateState(widget, AnimationHover, mouseOver && handleActive);

    const auto mode(_animations->scrollBarEngine().animationMode(widget, SC_ScrollBarSlider));
    const qreal opacity(_animations->scrollBarEngine().opacity(widget, SC_ScrollBarSlider));

    // Breeze NG Aurora: a slim pill of the accent's ink, round at both ends, that widens under the pointer and takes the
    // two colours of the accent as a slider's filled part ("mi fai anche le scrollbar più belline?", 2026-12-21: a
    // dark grey stick it was)
    if (_helper->isAurora()) {
        const qreal grown = qBound(0.0, grooveAnimationOpacity, 1.0);
        const bool pressed = enabled && (state & State_Sunken) && handleActive;
        const qreal thickness = 5.0 + 3.0 * grown;
        const QRectF along = horizontal ? QRectF(rect.left(), rect.center().y() - thickness / 2.0 + 0.5, rect.width(), thickness)
                                        : QRectF(rect.center().x() - thickness / 2.0 + 0.5, rect.top(), thickness, rect.height());
        const QRectF pill = along.adjusted(horizontal ? 2 : 0, horizontal ? 0 : 2, horizontal ? -2 : 0, horizontal ? 0 : -2);
        const qreal radius = thickness / 2.0;
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setPen(Qt::NoPen);
        // (in the accent's two colours at rest too, slim: "la scrollbar falla con i colori accent sottile", 2026-12-21;
        // a little see-through at rest, whole under the pointer or held)
        const qreal lit = enabled ? (pressed ? 1.0 : qMax(grown, (mouseOver && handleActive) ? 1.0 : 0.0)) : 0.0;
        painter->setOpacity(enabled ? 0.72 + 0.28 * lit : 0.25);
        const QPointF from = pill.topLeft();
        const QPointF to = horizontal ? pill.topRight() : pill.bottomLeft();
        painter->setBrush(_helper->auroraFillBrush(_helper->auroraAccent(palette, 1.0), from, to, palette));
        painter->drawRoundedRect(pill, radius, radius);
        painter->restore();
        return true;
    }

    auto color = _helper->scrollBarHandleColor(palette, mouseOver, hasFocus, opacity, mode);
    if (StyleConfigData::animationsEnabled()) {
        color.setAlphaF(color.alphaF() * (0.7 + Metrics::Blend_Value * grooveAnimationOpacity));
    }

    // Breeze NG, glass with the text shadow on: the handle gets a thin ring of the opposite tone, as text gets its shadow
    // (a light handle at 45% vanished over a white window behind the glass)
    if (QColor shadow; _helper->textShadow(painter->device(), color, &shadow)) {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        shadow.setAlphaF(0.5);
        painter->setPen(QPen(shadow, 1.0));
        painter->setBrush(Qt::NoBrush);
        const QRectF ring = QRectF(handleRect).adjusted(-0.5, -0.5, 0.5, 0.5);
        const qreal radius = 0.5 * std::min({ring.width(), ring.height(), qreal(Metrics::ScrollBar_SliderWidth) + 1});
        painter->drawRoundedRect(ring, radius, radius);
        painter->restore();
    }
    _helper->renderScrollBarHandle(painter, handleRect, color, palette.color(QPalette::Window));
    return true;
}

//___________________________________________________________________________________
bool Style::drawScrollBarAddLineControl(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    // do nothing if no buttons are defined
    if (_addLineButtons == NoButton) {
        return true;
    }

    // cast option and check
    const auto sliderOption(qstyleoption_cast<const QStyleOptionSlider *>(option));
    if (!sliderOption) {
        return true;
    }

    const State &state(option->state);
    const bool horizontal(state & State_Horizontal);
    const bool reverseLayout(option->direction == Qt::RightToLeft);

    // adjust rect, based on number of buttons to be drawn
    auto rect(scrollBarInternalSubControlRect(sliderOption, SC_ScrollBarAddLine));

    // need to make it center due to the thin line separator
    if (option->state & State_Horizontal) {
        rect.setTop(PenWidth::Frame);
    } else if (option->direction == Qt::RightToLeft) {
        rect.setRight(rect.right() - qRound(PenWidth::Frame));
    } else {
        rect.setLeft(PenWidth::Frame);
    }

    QColor color;
    QStyleOptionSlider copy(*sliderOption);
    if (_addLineButtons == DoubleButton) {
        if (horizontal) {
            // Draw the arrows
            const QSize halfSize(rect.width() / 2, rect.height());
            const QRect leftSubButton(rect.topLeft(), halfSize);
            const QRect rightSubButton(leftSubButton.topRight() + QPoint(1, 0), halfSize);

            copy.rect = leftSubButton;
            color = scrollBarArrowColor(&copy, reverseLayout ? SC_ScrollBarAddLine : SC_ScrollBarSubLine, widget);
            _helper->renderArrow(painter, leftSubButton, color, ArrowLeft);

            copy.rect = rightSubButton;
            color = scrollBarArrowColor(&copy, reverseLayout ? SC_ScrollBarSubLine : SC_ScrollBarAddLine, widget);
            _helper->renderArrow(painter, rightSubButton, color, ArrowRight);

        } else {
            const QSize halfSize(rect.width(), rect.height() / 2);
            const QRect topSubButton(rect.topLeft(), halfSize);
            const QRect botSubButton(topSubButton.bottomLeft() + QPoint(0, 1), halfSize);

            copy.rect = topSubButton;
            color = scrollBarArrowColor(&copy, SC_ScrollBarSubLine, widget);
            _helper->renderArrow(painter, topSubButton, color, ArrowUp);

            copy.rect = botSubButton;
            color = scrollBarArrowColor(&copy, SC_ScrollBarAddLine, widget);
            _helper->renderArrow(painter, botSubButton, color, ArrowDown);
        }

    } else if (_addLineButtons == SingleButton) {
        copy.rect = rect;
        color = scrollBarArrowColor(&copy, SC_ScrollBarAddLine, widget);
        if (horizontal) {
            if (reverseLayout) {
                _helper->renderArrow(painter, rect, color, ArrowLeft);
            } else {
                _helper->renderArrow(painter, rect.translated(1, 0), color, ArrowRight);
            }

        } else {
            _helper->renderArrow(painter, rect.translated(0, 1), color, ArrowDown);
        }
    }

    return true;
}

//___________________________________________________________________________________
bool Style::drawScrollBarSubLineControl(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    // do nothing if no buttons are set
    if (_subLineButtons == NoButton) {
        return true;
    }

    // cast option and check
    const auto sliderOption(qstyleoption_cast<const QStyleOptionSlider *>(option));
    if (!sliderOption) {
        return true;
    }

    const State &state(option->state);
    const bool horizontal(state & State_Horizontal);
    const bool reverseLayout(option->direction == Qt::RightToLeft);

    // adjust rect, based on number of buttons to be drawn
    auto rect(scrollBarInternalSubControlRect(sliderOption, SC_ScrollBarSubLine));

    // need to make it center due to the thin line separator
    if (option->state & State_Horizontal) {
        rect.setTop(PenWidth::Frame);
    } else if (option->direction == Qt::RightToLeft) {
        rect.setRight(rect.right() - qRound(PenWidth::Frame));
    } else {
        rect.setLeft(PenWidth::Frame);
    }

    QColor color;
    QStyleOptionSlider copy(*sliderOption);
    if (_subLineButtons == DoubleButton) {
        if (horizontal) {
            // Draw the arrows
            const QSize halfSize(rect.width() / 2, rect.height());
            const QRect leftSubButton(rect.topLeft(), halfSize);
            const QRect rightSubButton(leftSubButton.topRight() + QPoint(1, 0), halfSize);

            copy.rect = leftSubButton;
            color = scrollBarArrowColor(&copy, reverseLayout ? SC_ScrollBarAddLine : SC_ScrollBarSubLine, widget);
            _helper->renderArrow(painter, leftSubButton, color, ArrowLeft);

            copy.rect = rightSubButton;
            color = scrollBarArrowColor(&copy, reverseLayout ? SC_ScrollBarSubLine : SC_ScrollBarAddLine, widget);
            _helper->renderArrow(painter, rightSubButton, color, ArrowRight);

        } else {
            const QSize halfSize(rect.width(), rect.height() / 2);
            const QRect topSubButton(rect.topLeft(), halfSize);
            const QRect botSubButton(topSubButton.bottomLeft() + QPoint(0, 1), halfSize);

            copy.rect = topSubButton;
            color = scrollBarArrowColor(&copy, SC_ScrollBarSubLine, widget);
            _helper->renderArrow(painter, topSubButton, color, ArrowUp);

            copy.rect = botSubButton;
            color = scrollBarArrowColor(&copy, SC_ScrollBarAddLine, widget);
            _helper->renderArrow(painter, botSubButton, color, ArrowDown);
        }

    } else if (_subLineButtons == SingleButton) {
        copy.rect = rect;
        color = scrollBarArrowColor(&copy, SC_ScrollBarSubLine, widget);
        if (horizontal) {
            if (reverseLayout) {
                _helper->renderArrow(painter, rect.translated(1, 0), color, ArrowRight);
            } else {
                _helper->renderArrow(painter, rect, color, ArrowLeft);
            }

        } else {
            _helper->renderArrow(painter, rect, color, ArrowUp);
        }
    }

    return true;
}

//___________________________________________________________________________________
bool Style::drawShapedFrameControl(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    // cast option and check
    const auto frameOpt = qstyleoption_cast<const QStyleOptionFrame *>(option);
    if (!frameOpt) {
        return false;
    }

    switch (frameOpt->frameShape) {
    case QFrame::Box: {
        if (option->state & State_Sunken) {
            return true;
        } else {
            break;
        }
    }

    case QFrame::HLine:
    case QFrame::VLine: {
        const auto &rect(option->rect);
        const auto color(_helper->separatorColor(option->palette));
        const bool isVertical(frameOpt->frameShape == QFrame::VLine);
        _helper->renderSeparator(painter, rect, color, isVertical);
        return true;
    }

    case QFrame::StyledPanel: {
        if (isQtQuickControl(option, widget) && option->styleObject->property("elementType").toString() == QLatin1String("combobox")) {
            // ComboBox popup frame
            drawFrameMenuPrimitive(option, painter, widget);
            return true;
        }

        // pixelMetric(PM_DefaultFrameWidth) contains heuristics to decide
        // when to draw a frame and return 0 when we shouldn't draw a frame.
        return pixelMetric(PM_DefaultFrameWidth, option, widget) == 0;
    }

    default:
        break;
    }

    return false;
}

// Adapted from QMacStylePrivate::drawFocusRing()
bool Style::drawFocusFrame(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    const QFocusFrame *focusFrame = qobject_cast<const QFocusFrame *>(widget);
    const QWidget *targetWidget = focusFrame ? focusFrame->widget() : nullptr;
    // If we have a QFocusFrame and no target widget, don't draw anything.
    if (focusFrame && !targetWidget) {
        return true;
    }

    const int hmargin = proxy()->pixelMetric(QStyle::PM_FocusFrameHMargin, option, widget);
    const int vmargin = proxy()->pixelMetric(QStyle::PM_FocusFrameVMargin, option, widget);
    // Not using targetWidget->rect() to get this because this should still work when widget is null.
    const QRect targetWidgetRect = option->rect.adjusted(hmargin, vmargin, -hmargin, -vmargin);

    QRect innerRect = targetWidgetRect;
    QRect outerRect = option->rect;

    qreal innerRadius = Metrics::Frame_FrameRadius;
    qreal outerRadius = innerRadius + vmargin;

    QPainterPath focusFramePath;
    focusFramePath.setFillRule(Qt::OddEvenFill);

    // If focusFrame is null, make it still possible to draw something since
    // most draw functions allow drawing something when the widget is null
    if (!focusFrame) {
        focusFramePath.addRoundedRect(innerRect, innerRadius, innerRadius);
        focusFramePath.addRoundedRect(outerRect, outerRadius, outerRadius);
    } else if (targetWidget->inherits("QLineEdit") || targetWidget->inherits("QTextEdit") || targetWidget->inherits("QAbstractSpinBox")
               || targetWidget->inherits("QComboBox") || targetWidget->inherits("QPushButton") || targetWidget->inherits("QToolButton")) {
        /* It's OK to check for QAbstractSpinBox instead of more specific classes
         * because QAbstractSpinBox handles the painting for spinboxes,
         * unlike most abstract widget classes.
         */
        innerRect.adjust(1, 1, -1, -1);
        focusFramePath.addRoundedRect(innerRect, innerRadius, innerRadius);
        outerRect = innerRect.adjusted(-hmargin, -vmargin, hmargin, vmargin);
        focusFramePath.addRoundedRect(outerRect, outerRadius, outerRadius);
    } else if (auto checkBox = qobject_cast<const QCheckBox *>(targetWidget)) {
        QStyleOptionButton opt;
        opt.initFrom(checkBox);
        if (checkBox->isDown()) {
            opt.state |= QStyle::State_Sunken;
        }
        if (checkBox->isTristate()) {
            opt.state |= QStyle::State_NoChange;
        } else if (checkBox->isChecked()) {
            opt.state |= QStyle::State_On;
        } else {
            opt.state |= QStyle::State_Off;
        }
        opt.text = checkBox->text();
        opt.icon = checkBox->icon();
        opt.iconSize = checkBox->iconSize();
        innerRect = subElementRect(SE_CheckBoxIndicator, &opt, checkBox);
        innerRect.adjust(2, 2, -2, -2);
        innerRect.translate(hmargin, vmargin);
        focusFramePath.addRoundedRect(innerRect, innerRadius, innerRadius);
        outerRect = innerRect.adjusted(-hmargin, -vmargin, hmargin, vmargin);
        focusFramePath.addRoundedRect(outerRect, outerRadius, outerRadius);
    } else if (auto radioButton = qobject_cast<const QRadioButton *>(targetWidget)) {
        QStyleOptionButton opt;
        opt.initFrom(radioButton);
        if (radioButton->isDown()) {
            opt.state |= QStyle::State_Sunken;
        }
        if (radioButton->isChecked()) {
            opt.state |= QStyle::State_On;
        } else {
            opt.state |= QStyle::State_Off;
        }
        opt.text = radioButton->text();
        opt.icon = radioButton->icon();
        opt.iconSize = radioButton->iconSize();
        innerRect = subElementRect(SE_RadioButtonIndicator, &opt, radioButton);
        innerRect.adjust(2, 2, -2, -2);
        innerRect.translate(hmargin, vmargin);
        innerRadius = innerRect.height() / 2.0;
        focusFramePath.addRoundedRect(innerRect, innerRadius, innerRadius);
        outerRect = innerRect.adjusted(-hmargin, -vmargin, hmargin, vmargin);
        outerRadius = outerRect.height() / 2.0;
        focusFramePath.addRoundedRect(outerRect, outerRadius, outerRadius);
    } else if (auto slider = qobject_cast<const QSlider *>(targetWidget)) {
        QStyleOptionSlider opt;
        _helper->initSliderStyleOption(slider, &opt);
        innerRect = subControlRect(CC_Slider, &opt, SC_SliderHandle, slider);
        auto outerRect = _helper->pathForSliderHandleFocusFrame(focusFramePath, innerRect, hmargin, vmargin);
        if (_focusFrame) {
            // Workaround QFocusFrame not fully repainting outside the bounds of the targetWidget
            auto previousRect = _focusFrame->property("_lastOuterRect").value<QRectF>();
            if (previousRect != outerRect) {
                _focusFrame->update();
                _focusFrame->setProperty("_lastOuterRect", outerRect);
            }
        }
    } else if (auto dial = qobject_cast<const QDial *>(targetWidget)) {
        QStyleOptionSlider opt;
        opt.initFrom(dial);
        opt.maximum = dial->maximum();
        opt.minimum = dial->minimum();
        opt.sliderPosition = dial->sliderPosition();
        opt.sliderValue = dial->value();
        opt.singleStep = dial->singleStep();
        opt.pageStep = dial->pageStep();
        opt.upsideDown = !dial->invertedAppearance();
        opt.notchTarget = dial->notchTarget();
        opt.dialWrapping = dial->wrapping();
        if (!dial->notchesVisible()) {
            opt.subControls &= ~QStyle::SC_DialTickmarks;
            opt.tickPosition = QSlider::TicksAbove;
        } else {
            opt.tickPosition = QSlider::NoTicks;
        }
        opt.tickInterval = dial->notchSize();
        innerRect = subControlRect(CC_Dial, &opt, SC_DialHandle, dial);
        innerRect.adjust(1, 1, -1, -1);
        innerRect.translate(hmargin, vmargin);
        innerRadius = innerRect.height() / 2.0;
        focusFramePath.addRoundedRect(innerRect, innerRadius, innerRadius);
        outerRect = innerRect.adjusted(-hmargin, -vmargin, hmargin, vmargin);
        outerRadius = outerRect.height() / 2.0;
        focusFramePath.addRoundedRect(outerRect, outerRadius, outerRadius);
        if (_focusFrame) {
            // Workaround QFocusFrame not fully repainting outside the bounds of the targetWidget
            auto previousRect = _focusFrame->property("_lastOuterRect").value<QRect>();
            if (previousRect != outerRect) {
                _focusFrame->update();
                _focusFrame->setProperty("_lastOuterRect", outerRect);
            }
        }
    } else if (auto groupBox = qobject_cast<const QGroupBox *>(targetWidget)) {
        QStyleOptionGroupBox opt;
        opt.initFrom(groupBox);
        opt.lineWidth = 1;
        opt.midLineWidth = 0;
        opt.textAlignment = groupBox->alignment();
        opt.subControls = QStyle::SC_GroupBoxFrame;
        if (groupBox->isCheckable()) {
            opt.subControls |= QStyle::SC_GroupBoxCheckBox;
            if (groupBox->isChecked()) {
                opt.state |= QStyle::State_On;
            } else {
                opt.state |= QStyle::State_Off;
            }
            // NOTE: we can't get the sunken state of the checkbox
        }
        opt.text = groupBox->title();
        if (!opt.text.isEmpty()) {
            opt.subControls |= QStyle::SC_GroupBoxLabel;
        }
        innerRect = subControlRect(CC_GroupBox, &opt, SC_GroupBoxCheckBox, groupBox);
        innerRect.adjust(2, 2, -2, -2);
        innerRect.translate(hmargin, vmargin);
        innerRect = visualRect(option, innerRect);
        focusFramePath.addRoundedRect(innerRect, innerRadius, innerRadius);
        outerRect = innerRect.adjusted(-hmargin, -vmargin, hmargin, vmargin);
        focusFramePath.addRoundedRect(outerRect, outerRadius, outerRadius);
    } else {
        focusFramePath.addRoundedRect(innerRect, innerRadius, innerRadius);
        focusFramePath.addRoundedRect(outerRect, outerRadius, outerRadius);
    }

    auto outerColor = _helper->alphaColor(option->palette.highlight().color(), Metrics::Blend_Value);

    painter->setRenderHint(QPainter::Antialiasing);
    painter->fillPath(focusFramePath, outerColor);
    return true;
}

//___________________________________________________________________________________
bool Style::drawRubberBandControl(const QStyleOption *option, QPainter *painter, const QWidget *) const
{
    painter->save();
    painter->setRenderHints(QPainter::Antialiasing);

    const auto &palette(option->palette);
    const auto outline = KColorUtils::lighten(palette.color(HighlightColor));
    auto background = palette.color(HighlightColor);
    background.setAlphaF(0.20);

    painter->setPen(outline);
    painter->setBrush(background);
    painter->drawRoundedRect(_helper->strokedRect(option->rect), Metrics::Frame_FrameRadius, Metrics::Frame_FrameRadius);

    painter->restore();
    return true;
}

//___________________________________________________________________________________
bool Style::drawHeaderSectionControl(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    const auto &rect(option->rect);
    const auto &palette(option->palette);
    const auto &state(option->state);
    const bool enabled(state & State_Enabled);
    const bool mouseOver(enabled && (state & State_MouseOver));
    const bool sunken(enabled && (state & (State_On | State_Sunken)));

    const auto headerOption(qstyleoption_cast<const QStyleOptionHeader *>(option));
    if (!headerOption) {
        return true;
    }

    const bool horizontal(headerOption->orientation == Qt::Horizontal);
    const bool isCorner(widget && widget->inherits("QTableCornerButton"));
    const bool reverseLayout(option->direction == Qt::RightToLeft);

    // update animation state
    _animations->headerViewEngine().updateState(widget, rect.topLeft(), mouseOver);
    const bool animated(enabled && _animations->headerViewEngine().isAnimated(widget, rect.topLeft()));
    const qreal opacity(_animations->headerViewEngine().opacity(widget, rect.topLeft()));

    // fill
    auto normal = palette.color(QPalette::Window); // Breeze NG: the header is the surface itself
    auto focus(KColorUtils::mix(normal, _helper->focusColor(palette), 0.2));
    auto hover(KColorUtils::mix(normal, _helper->ink(palette), 0.07));
    if (_helper->isAurora() && widget && widget->property("_breeze_ng_veil").toBool()) {
        // Aurora: the header lies on the veil of its list; only what is under the pointer or pressed gets more of it
        normal = QColor(0, 0, 0, 0);
        hover = _helper->alphaColor(_helper->ink(palette), 0.07);
        focus = _helper->auroraAccent(palette, 0.28);
    }

    QColor color;
    if (sunken) {
        color = focus;
    } else if (animated) {
        color = KColorUtils::mix(normal, hover, opacity);
    } else if (mouseOver) {
        color = hover;
    } else {
        color = normal;
    }

    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->setBrush(color);
    painter->setPen(Qt::NoPen);
    painter->drawRect(rect);

    // outline
    painter->setBrush(Qt::NoBrush);
    painter->setPen(Qt::NoPen); // Breeze NG: no lines between header sections

    if (isCorner) {
        if (reverseLayout) {
            painter->drawPoint(rect.bottomLeft());
        } else {
            painter->drawPoint(rect.bottomRight());
        }

    } else if (horizontal) {
        painter->drawLine(rect.bottomLeft(), rect.bottomRight());

    } else {
        if (reverseLayout) {
            painter->drawLine(rect.topLeft(), rect.bottomLeft());
        } else {
            painter->drawLine(rect.topRight(), rect.bottomRight());
        }
    }

    // separators
    painter->setPen(Qt::NoPen); // Breeze NG: no lines between header sections

    // If the separator is next to a "HeaderEmptyArea", skip it and let that draw
    // the separator instead. This means that those separators are only visible when necessary.

    if (horizontal) {
        if (headerOption->position != QStyleOptionHeader::OnlyOneSection) {
            if (reverseLayout && headerOption->position != QStyleOptionHeader::Beginning) {
                painter->drawLine(rect.topLeft(), rect.bottomLeft() - QPoint(0, 1));
            } else if (!reverseLayout && headerOption->position != QStyleOptionHeader::End) {
                painter->drawLine(rect.topRight(), rect.bottomRight() - QPoint(0, 1));
            }
        }

    } else if (headerOption->position != QStyleOptionHeader::End) {
        if (reverseLayout) {
            painter->drawLine(rect.bottomLeft() + QPoint(1, 0), rect.bottomRight());
        } else {
            painter->drawLine(rect.bottomLeft(), rect.bottomRight() - QPoint(1, 0));
        }
    }

    return true;
}

//___________________________________________________________________________________
bool Style::drawHeaderEmptyAreaControl(const QStyleOption *option, QPainter *painter, const QWidget *) const
{
    // use the same background as in drawHeaderPrimitive
    const auto &rect(option->rect);
    auto palette(option->palette);

    const bool horizontal(option->state & QStyle::State_Horizontal);
    const bool reverseLayout(option->direction == Qt::RightToLeft);

    if (_helper->isAurora() && painter->device() && painter->device()->devType() == QInternal::Widget) {
        const QWidget *device = static_cast<const QWidget *>(painter->device());
        if (device->property("_breeze_ng_veil").toBool() || (device->parentWidget() && device->parentWidget()->property("_breeze_ng_veil").toBool())) {
            return true; // Aurora: the rest of a header is the veil of its list, see drawHeaderSectionControl
        }
    }

    // fill
    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->setBrush(palette.color(QPalette::Button));
    painter->setPen(Qt::NoPen);
    painter->drawRect(rect);

    // outline
    painter->setBrush(Qt::NoBrush);
    painter->setPen(_helper->alphaColor(palette.color(QPalette::ButtonText), 0.1));

    if (horizontal) {
        painter->drawLine(rect.bottomLeft(), rect.bottomRight());

    } else {
        if (reverseLayout) {
            painter->drawLine(rect.topLeft(), rect.bottomLeft());
        } else {
            painter->drawLine(rect.topRight(), rect.bottomRight());
        }
    }

    // separators
    painter->setPen(Qt::NoPen); // Breeze NG: no lines between header sections

    if (horizontal) {
        // 26aa20407d in qtbase introduced a 1px empty area in reversed horizontal headers. Ignore it.
        if (reverseLayout && rect.width() != 1) {
            painter->drawLine(rect.topRight(), rect.bottomRight() - QPoint(0, 1));
        } else if (!reverseLayout) {
            painter->drawLine(rect.topLeft(), rect.bottomLeft() - QPoint(0, 1));
        }

    } else {
        if (reverseLayout) {
            painter->drawLine(rect.topLeft() + QPoint(1, 0), rect.topRight());
        } else {
            painter->drawLine(rect.topLeft(), rect.topRight() - QPoint(1, 0));
        }
    }

    return true;
}

// SPDX-SnippetBegin
// SPDX-FileCopyrightText: 2016 The Qt Company Ltd.
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only
void Style::tabLayout(const QStyleOptionTab *opt, const QWidget *widget, QRect *textRect, QRect *iconRect, bool isExpanding) const
{
    Q_ASSERT(textRect);
    Q_ASSERT(iconRect);
    QRect tr = opt->rect;
    bool verticalTabs = opt->shape == QTabBar::RoundedEast || opt->shape == QTabBar::RoundedWest || opt->shape == QTabBar::TriangularEast
        || opt->shape == QTabBar::TriangularWest;
    if (verticalTabs)
        tr.setRect(0, 0, tr.height(), tr.width()); // 0, 0 as we will have a translate transform

    int verticalShift = pixelMetric(QStyle::PM_TabBarTabShiftVertical, opt, widget);
    int horizontalShift = pixelMetric(QStyle::PM_TabBarTabShiftHorizontal, opt, widget);
    int hpadding = pixelMetric(QStyle::PM_TabBarTabHSpace, opt, widget) / 2;
    int vpadding = pixelMetric(QStyle::PM_TabBarTabVSpace, opt, widget) / 2;
    if (opt->shape == QTabBar::RoundedSouth || opt->shape == QTabBar::TriangularSouth)
        verticalShift = -verticalShift;
    tr.adjust(hpadding, verticalShift - vpadding, horizontalShift - hpadding, vpadding);
    bool selected = opt->state & QStyle::State_Selected;
    if (selected) {
        tr.setTop(tr.top() - verticalShift);
        tr.setRight(tr.right() - horizontalShift);
    }

    // left widget
    if (!opt->leftButtonSize.isEmpty()) {
        tr.setLeft(tr.left() + 4 + (verticalTabs ? opt->leftButtonSize.height() : opt->leftButtonSize.width()));
    }
    // right widget
    if (!opt->rightButtonSize.isEmpty()) {
        tr.setRight(tr.right() - 4 - (verticalTabs ? opt->rightButtonSize.height() : opt->rightButtonSize.width()));
    }

    // icon
    if (!opt->icon.isNull()) {
        QSize iconSize = opt->iconSize;
        if (!iconSize.isValid()) {
            int iconExtent = pixelMetric(QStyle::PM_SmallIconSize, opt, widget);
            iconSize = QSize(iconExtent, iconExtent);
        }
        QSize tabIconSize = opt->icon.actualSize(iconSize,
                                                 (opt->state & QStyle::State_Enabled) ? QIcon::Normal : QIcon::Disabled,
                                                 (opt->state & QStyle::State_Selected) ? QIcon::On : QIcon::Off);
        // High-dpi icons do not need adjustment; make sure tabIconSize is not larger than iconSize
        tabIconSize = QSize(qMin(tabIconSize.width(), iconSize.width()), qMin(tabIconSize.height(), iconSize.height()));

        const int offsetX = (iconSize.width() - tabIconSize.width()) / 2;
        if (opt->text.isEmpty() && opt->documentMode && isExpanding) {
            *iconRect =
                QRect(tr.center().x() - tabIconSize.height() / 2, tr.center().y() - tabIconSize.height() / 2, tabIconSize.width(), tabIconSize.height());
        } else {
            *iconRect = QRect(tr.left() + offsetX, tr.center().y() - tabIconSize.height() / 2, tabIconSize.width(), tabIconSize.height());
        }
        if (!verticalTabs)
            *iconRect = QStyle::visualRect(opt->direction, opt->rect, *iconRect);
        tr.setLeft(tr.left() + tabIconSize.width() + 4);
    }

    if (!verticalTabs)
        tr = QStyle::visualRect(opt->direction, opt->rect, tr);

    *textRect = tr;
}
// SPDX-SnippetEnd

//___________________________________________________________________________________
bool Style::drawTabBarTabLabelControl(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    // Breeze NG Aurora: the label of what is on takes the colour of text on a selection (white on the full accent,
    // the deep accent on its light sheet in a light scheme)
    // (not a tab of a page: a segment of a segmented control since 2026-11-24, white or a light veil, its label the
    // normal text; white on a dark scheme)
    const auto *segmentTab = qstyleoption_cast<const QStyleOptionTab *>(option);
    const bool segment = _helper->isAurora() && segmentTab && !segmentTab->documentMode && !isQtQuickControl(option, widget)
        && !(widget && widget->property("_breeze_ng_pill_tabs").toBool());
    if (segment && (option->state & State_Selected)) {
        // (the plain text on the raised segment: white on a dark scheme, the window's text on a light one. Not the
        // accent some tab bars give their current tab: on white it read as a link)
        // (2026-12-03: the segment is the accent now, its label white on both schemes)
        const QColor onSegment(255, 255, 255);
        if (option->palette.color(QPalette::ButtonText) != onSegment || option->palette.color(QPalette::WindowText) != onSegment
            || option->palette.color(QPalette::Highlight) != onSegment) {
            QStyleOptionTab copy(*segmentTab);
            for (QPalette::ColorRole role : {QPalette::ButtonText, QPalette::WindowText, QPalette::Text, QPalette::Highlight, QPalette::HighlightedText}) {
                copy.palette.setColor(role, onSegment);
            }
            return drawTabBarTabLabelControl(&copy, painter, widget);
        }
    }
    if (!segment && _helper->isAurora() && (_helper->auroraFullSelection() || !_helper->isDark(option->palette)) && (option->state & State_Selected) && option->palette.color(QPalette::ButtonText) != _helper->auroraSelectionText(option->palette)) {
        if (const auto original = qstyleoption_cast<const QStyleOptionTab *>(option)) {
            QStyleOptionTab copy(*original);
            const QColor onSelection = _helper->auroraSelectionText(option->palette);
            for (QPalette::ColorRole role : {QPalette::ButtonText, QPalette::WindowText, QPalette::Text}) {
                copy.palette.setColor(role, onSelection);
            }
            return drawTabBarTabLabelControl(&copy, painter, widget);
        }
    }
    // call parent style method

    // we draw the focus ourselves so we don't need the parent to do it for us.
    auto old = option->state;
    // clear the State_HasFocus bit
    const_cast<QStyleOption *>(option)->state &= ~State_HasFocus;

    // SPDX-SnippetBegin
    // SPDX-FileCopyrightText: 2016 The Qt Company Ltd.
    // SPDX-License-Identifier: LicenseRef-Qt-Commercial OR LGPL-3.0-only OR GPL-2.0-only OR GPL-3.0-only
    if (const QStyleOptionTab *tab = qstyleoption_cast<const QStyleOptionTab *>(option)) {
        QRect tr = tab->rect;
        bool verticalTabs = tab->shape == QTabBar::RoundedEast || tab->shape == QTabBar::RoundedWest || tab->shape == QTabBar::TriangularEast
            || tab->shape == QTabBar::TriangularWest;

        int alignment = Qt::AlignCenter | Qt::TextShowMnemonic;
        if (!proxy()->styleHint(SH_UnderlineShortcut, option, widget))
            alignment |= Qt::TextHideMnemonic;

        BreezePrivate::PainterStateSaver pss(painter, verticalTabs);
        if (verticalTabs) {
            int newX, newY, newRot;
            if (tab->shape == QTabBar::RoundedEast || tab->shape == QTabBar::TriangularEast) {
                newX = tr.width() + tr.x();
                newY = tr.y();
                newRot = 90;
            } else {
                newX = tr.x();
                newY = tr.y() + tr.height();
                newRot = -90;
            }
            QTransform m = QTransform::fromTranslate(newX, newY);
            m.rotate(newRot);
            painter->setTransform(m, true);
        }
        QRect iconRect;
        auto tabbar = qobject_cast<const QTabBar *>(widget);
        tabLayout(tab, widget, &tr, &iconRect, tabbar && tabbar->expanding());

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        // compute tr again, unless tab is moving, because the style may override subElementRect
        if (tab->position != QStyleOptionTab::TabPosition::Moving)
            tr = proxy()->subElementRect(SE_TabBarTabText, option, widget);
#endif

        if (!tab->icon.isNull()) {
            QPixmap tabIcon = tab->icon.pixmap(tab->iconSize,
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
                                               painter->device()->devicePixelRatio(),
#endif
                                               (tab->state & State_Enabled) ? QIcon::Normal : QIcon::Disabled,
                                               (tab->state & State_Selected) ? QIcon::On : QIcon::Off);
            painter->drawPixmap(iconRect.x(), iconRect.y(), tabIcon);
        }

        proxy()->drawItemText(painter,
                              tr,
                              alignment,
                              tab->palette,
                              tab->state & State_Enabled,
                              tab->text,
                              widget ? widget->foregroundRole() : QPalette::WindowText);
        pss.restore();

        if (tab->state & State_HasFocus) {
            const int OFFSET = 1 + pixelMetric(PM_DefaultFrameWidth, option, widget);

            int x1, x2;
            x1 = tab->rect.left();
            x2 = tab->rect.right() - 1;

            QStyleOptionFocusRect fropt;
            fropt.QStyleOption::operator=(*tab);
            fropt.rect.setRect(x1 + 1 + OFFSET, tab->rect.y() + OFFSET, x2 - x1 - 2 * OFFSET, tab->rect.height() - 2 * OFFSET);
            drawPrimitive(PE_FrameFocusRect, &fropt, painter, widget);
        }
    }
    // SPDX-SnippetEnd

    const_cast<QStyleOption *>(option)->state = old;

    // store rect and palette
    const auto &rect(option->rect);
    const auto &palette(option->palette);

    // check focus
    const State &state(option->state);
    const bool enabled(state & State_Enabled);
    const bool selected(state & State_Selected);
    const bool hasFocus(enabled && selected && (state & State_HasFocus));

    // update mouse over animation state
    _animations->tabBarEngine().updateState(widget, rect.topLeft(), AnimationFocus, hasFocus);
    const bool animated(enabled && selected && _animations->tabBarEngine().isAnimated(widget, rect.topLeft(), AnimationFocus));
    const qreal opacity(_animations->tabBarEngine().opacity(widget, rect.topLeft(), AnimationFocus));

    if (!(hasFocus || animated)) {
        return true;
    }

    // code is copied from QCommonStyle, but adds focus
    // cast option and check
    const auto tabOption(qstyleoption_cast<const QStyleOptionTab *>(option));
    if (!tabOption || tabOption->text.isEmpty()) {
        return true;
    }

    // tab option rect
    const bool verticalTabs(isVerticalTab(tabOption));
    const int textFlags(Qt::AlignCenter | _mnemonics->textFlags());

    // text rect
    auto textRect(subElementRect(SE_TabBarTabText, option, widget));

    if (verticalTabs) {
        // properly rotate painter
        painter->save();
        int newX, newY, newRot;
        if (tabOption->shape == QTabBar::RoundedEast || tabOption->shape == QTabBar::TriangularEast) {
            newX = rect.width() + rect.x();
            newY = rect.y();
            newRot = 90;

        } else {
            newX = rect.x();
            newY = rect.y() + rect.height();
            newRot = -90;
        }

        QTransform transform;
        transform.translate(newX, newY);
        transform.rotate(newRot);
        painter->setTransform(transform, true);
    }

    // adjust text rect based on font metrics
    textRect = option->fontMetrics.boundingRect(textRect, textFlags, tabOption->text);

    // focus color
    QColor focusColor;
    if (animated) {
        focusColor = _helper->alphaColor(_helper->focusColor(palette), opacity);
    } else if (hasFocus) {
        focusColor = _helper->focusColor(palette);
    }

    // render focus line
    _helper->renderFocusLine(painter, textRect, focusColor);

    if (verticalTabs) {
        painter->restore();
    }

    return true;
}

//___________________________________________________________________________________
bool Style::drawTabBarTabShapeControl(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    const auto tabOption(qstyleoption_cast<const QStyleOptionTab *>(option));
    if (!tabOption) {
        return true;
    }

    // palette and state
    const bool enabled = option->state & State_Enabled;
    const bool activeFocus = option->state & State_HasFocus;
    const bool visualFocus = activeFocus && option->state & QStyle::State_KeyboardFocusChange;
    const bool hovered = option->state & State_MouseOver;
    const bool down = option->state & State_Sunken;
    const bool selected = option->state & State_Selected;
    const bool north = tabOption->shape == QTabBar::RoundedNorth || tabOption->shape == QTabBar::TriangularNorth;
    const bool south = tabOption->shape == QTabBar::RoundedSouth || tabOption->shape == QTabBar::TriangularSouth;
    const bool west = tabOption->shape == QTabBar::RoundedWest || tabOption->shape == QTabBar::TriangularWest;
    const bool east = tabOption->shape == QTabBar::RoundedEast || tabOption->shape == QTabBar::TriangularEast;

    // check if tab is being dragged
    const bool isDragged(widget && selected && painter->device() != widget);
    const bool isLocked(widget && _tabBarData->isLocked(widget));

    // store rect
    auto rect(option->rect);

    // update mouse over animation state
    _animations->tabBarEngine().updateState(widget, rect.topLeft(), AnimationHover, hovered && !selected && enabled);
    const qreal animation = _animations->tabBarEngine().opacity(widget, rect.topLeft(), AnimationHover);

    // lock state
    if (selected && widget && isDragged) {
        _tabBarData->lock(widget);
    } else if (widget && selected && _tabBarData->isLocked(widget)) {
        _tabBarData->release();
    }

    // tab position
    const QStyleOptionTab::TabPosition &position = tabOption->position;
    const bool isSingle(position == QStyleOptionTab::OnlyOneTab);
    const bool isQtQuickControl(this->isQtQuickControl(option, widget));
    bool isFirst(isSingle || position == QStyleOptionTab::Beginning);
    bool isLast(isSingle || position == QStyleOptionTab::End);
    bool isLeftOfSelected(!isLocked && tabOption->selectedPosition == QStyleOptionTab::NextIsSelected);
    bool isRightOfSelected(!isLocked && tabOption->selectedPosition == QStyleOptionTab::PreviousIsSelected);
    const bool verticalTabs(isVerticalTab(tabOption));
    const auto tabBar = qobject_cast<const QTabBar *>(widget);
    const bool isStatic = tabOption->documentMode && tabBar && !tabBar->tabsClosable() && !tabBar->isMovable() && (tabBar->expanding() || verticalTabs);

    // true if widget is aligned to the frame
    // need to check for 'isRightOfSelected' because for some reason the isFirst flag is set when active tab is being moved
    isFirst &= !isRightOfSelected;
    isLast &= !isLeftOfSelected;

    // swap state based on reverse layout, so that they become layout independent
    const bool reverseLayout(option->direction == Qt::RightToLeft);
    if (reverseLayout && !verticalTabs) {
        qSwap(isFirst, isLast);
        qSwap(isLeftOfSelected, isRightOfSelected);
    }

    // Aurora, the controls of 2026-11-24: the tabs of a page (not a document bar) are a segmented control, drawn in
    // each tab's own rectangle, before the classic tabs' overlaps change it
    if (_helper->isAurora() && !tabOption->documentMode && !isQtQuickControl && !(widget && widget->property("_breeze_ng_pill_tabs").toBool())
        && (tabOption->shape == QTabBar::RoundedNorth || tabOption->shape == QTabBar::RoundedSouth || tabOption->shape == QTabBar::TriangularNorth
            || tabOption->shape == QTabBar::TriangularSouth)) {
        // (the track is laid once for the whole bar by the tab bar's paint filter, see eventFilter; without a tab bar
        // widget, each tab lays the part over its own rectangle)
        // (with a tab bar the track and the current segment are its paint filter's, see eventFilter)
        if (!qobject_cast<const QTabBar *>(widget)) {
            _helper->renderSegmentTrack(painter, QRectF(rect), option->palette);
            _helper->renderSegmentTab(painter, QRectF(rect), option->palette, selected, isFirst, isLast);
        }
        return true;
    }

    // overlap
    // for QtQuickControls, overlap is already accounted for in the option. Unlike in the qwidget case
    const int overlap = isQtQuickControl || isStatic ? 0 : Metrics::TabBar_TabOverlap;

    // adjust rect and define corners based on tabbar orientation
    Corners corners;
    switch (tabOption->shape) {
    case QTabBar::RoundedNorth:
    case QTabBar::TriangularNorth:
        if (selected) {
            corners = CornersTop;
        } else {
            if (isFirst) {
                corners |= CornerTopLeft;
            }
            if (isLast) {
                corners |= CornerTopRight;
            }
            if (isRightOfSelected) {
                rect.adjust(-Metrics::Frame_FrameRadius, 0, 0, 0);
            }
            if (isLeftOfSelected) {
                rect.adjust(0, 0, Metrics::Frame_FrameRadius, 0);
            } else if (!isLast) {
                rect.adjust(0, 0, overlap, 0);
            }
        }
        break;

    case QTabBar::RoundedSouth:
    case QTabBar::TriangularSouth:
        if (selected) {
            corners = CornersBottom;
        } else {
            if (isFirst) {
                corners |= CornerBottomLeft;
            }
            if (isLast) {
                corners |= CornerBottomRight;
            }
            if (isRightOfSelected) {
                rect.adjust(-Metrics::Frame_FrameRadius, 0, 0, 0);
            }
            if (isLeftOfSelected) {
                rect.adjust(0, 0, Metrics::Frame_FrameRadius, 0);
            } else if (!isLast) {
                rect.adjust(0, 0, overlap, 0);
            }
        }
        break;

    case QTabBar::RoundedWest:
    case QTabBar::TriangularWest:
        if (selected) {
            corners = CornersLeft;
        } else {
            if (isFirst) {
                corners |= CornerTopLeft;
            }
            if (isLast) {
                corners |= CornerBottomLeft;
            }
            if (isRightOfSelected) {
                rect.adjust(0, -Metrics::Frame_FrameRadius, 0, 0);
            }
            if (isLeftOfSelected) {
                rect.adjust(0, 0, 0, Metrics::Frame_FrameRadius);
            } else if (!isLast) {
                rect.adjust(0, 0, 0, overlap);
            }
        }
        break;

    case QTabBar::RoundedEast:
    case QTabBar::TriangularEast:
        if (selected) {
            corners = CornersRight;
        } else {
            if (isFirst) {
                corners |= CornerTopRight;
            }
            if (isLast) {
                corners |= CornerBottomRight;
            }
            if (isRightOfSelected) {
                rect.adjust(0, -Metrics::Frame_FrameRadius, 0, 0);
            }
            if (isLeftOfSelected) {
                rect.adjust(0, 0, 0, Metrics::Frame_FrameRadius);
            } else if (!isLast) {
                rect.adjust(0, 0, 0, overlap);
            }
        }
        break;

    default:
        break;
    }
    switch (tabOption->shape) {
    case QTabBar::RoundedNorth:
    case QTabBar::TriangularNorth:
        rect.adjust(0, 0, 0, 1);
        break;
    case QTabBar::RoundedSouth:
    case QTabBar::TriangularSouth:
        rect.adjust(0, 0, 0, -1);
        break;
    case QTabBar::RoundedWest:
    case QTabBar::TriangularWest:
        rect.adjust(0, 0, 1, 0);
        break;
    case QTabBar::RoundedEast:
    case QTabBar::TriangularEast:
        rect.adjust(0, 0, -1, 0);
        break;
    }

    if (tabOption->documentMode && !isStatic && !isQtQuickControl) {
        // Breeze NG: pills stand side by side, each in its own rectangle. The adjustments above tuck classic tabs
        // under the current one (and the current one over its neighbours): pills overlapped by a few pixels.
        rect = option->rect;
    }

    QHash<QByteArray, bool> stateProperties;
    stateProperties["enabled"] = enabled;
    stateProperties["visualFocus"] = visualFocus;
    stateProperties["hovered"] = hovered;
    stateProperties["down"] = down;
    stateProperties["selected"] = selected;
    stateProperties["documentMode"] = true;
    stateProperties["north"] = north;
    stateProperties["south"] = south;
    stateProperties["west"] = west;
    stateProperties["east"] = east;
    stateProperties["isRightOfSelected"] = isRightOfSelected;
    stateProperties["isFirst"] = isFirst;
    stateProperties["isLast"] = isLast;
    stateProperties["isQtQuickControl"] = isQtQuickControl;
    stateProperties["hasAlteredBackground"] = hasAlteredBackground(widget);
    // Breeze NG: tabs of a document bar (Dolphin, Kate, Konsole: no frame, the page sits right under the tabs)
    // are pills; outside Aurora the current one is a tongue in the colour of the page it opens on
    stateProperties["pillBar"] = tabOption->documentMode && !isStatic && !isQtQuickControl;
    // a bar that asks for pills only (Dolphin NG's tabs in the title bar: there is no page right under them for a
    // tongue to run into), the current tab a whole pill too
    stateProperties["pillsOnly"] = widget && widget->property("_breeze_ng_pill_tabs").toBool();

    if (isStatic) {
        _helper->renderStaticTabBarTab(painter, rect, option->palette, stateProperties, corners, animation);
    } else {
        _helper->renderTabBarTab(painter, rect, option->palette, stateProperties, corners, animation);
    }

    return true;
}

//___________________________________________________________________________________
bool Style::drawToolBoxTabLabelControl(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    // rendering is similar to drawPushButtonLabelControl
    // cast option and check
    const auto toolBoxOption(qstyleoption_cast<const QStyleOptionToolBox *>(option));
    if (!toolBoxOption) {
        return true;
    }

    // copy palette
    const auto &palette(option->palette);

    const State &state(option->state);
    const bool enabled(state & State_Enabled);

    // text alignment
    const int textFlags(_mnemonics->textFlags() | Qt::AlignCenter);

    // contents rect
    const auto rect(subElementRect(SE_ToolBoxTabContents, option, widget));

    // store icon size
    const int iconSize(pixelMetric(QStyle::PM_SmallIconSize, option, widget));

    // find contents size and rect
    auto contentsRect(rect);
    QSize contentsSize;
    if (!toolBoxOption->text.isEmpty()) {
        contentsSize = option->fontMetrics.size(_mnemonics->textFlags(), toolBoxOption->text);
        if (!toolBoxOption->icon.isNull()) {
            contentsSize.rwidth() += Metrics::ToolBox_TabItemSpacing;
        }
    }

    // icon size
    if (!toolBoxOption->icon.isNull()) {
        contentsSize.setHeight(qMax(contentsSize.height(), iconSize));
        contentsSize.rwidth() += iconSize;
    }

    // adjust contents rect
    contentsRect = centerRect(contentsRect, contentsSize);

    // render icon
    if (!toolBoxOption->icon.isNull()) {
        // icon rect
        QRect iconRect;
        if (toolBoxOption->text.isEmpty()) {
            iconRect = centerRect(contentsRect, iconSize, iconSize);
        } else {
            iconRect = contentsRect;
            iconRect.setWidth(iconSize);
            iconRect = centerRect(iconRect, iconSize, iconSize);
            contentsRect.setLeft(iconRect.right() + Metrics::ToolBox_TabItemSpacing + 1);
        }

        iconRect = visualRect(option, iconRect);
        const QIcon::Mode mode(enabled ? QIcon::Normal : QIcon::Disabled);
        const qreal dpr = painter->device() ? painter->device()->devicePixelRatioF() : qApp->devicePixelRatio();
        const QPixmap pixmap(_helper->coloredIcon(toolBoxOption->icon, toolBoxOption->palette, iconRect.size(), dpr, mode));
        drawItemPixmap(painter, iconRect, textFlags, pixmap);
    }

    // render text
    if (!toolBoxOption->text.isEmpty()) {
        contentsRect = visualRect(option, contentsRect);
        drawItemText(painter, contentsRect, textFlags, palette, enabled, toolBoxOption->text, QPalette::WindowText);
    }

    return true;
}

//___________________________________________________________________________________
bool Style::drawToolBoxTabShapeControl(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    // cast option and check
    const auto toolBoxOption(qstyleoption_cast<const QStyleOptionToolBox *>(option));
    if (!toolBoxOption) {
        return true;
    }

    // copy rect and palette
    const auto &rect(option->rect);
    const auto tabRect(toolBoxTabContentsRect(option, widget));

    /*
     * important: option returns the wrong palette.
     * we use the widget palette instead, when set
     */
    const auto &palette(widget ? widget->palette() : option->palette);

    // store flags
    const State &flags(option->state);
    const bool enabled(flags & State_Enabled);
    const bool selected(flags & State_Selected);
    const bool mouseOver(enabled && !selected && (flags & State_MouseOver));

    // update animation state
    /*
     * the proper widget ( the toolbox tab ) is not passed as argument by Qt.
     * What is passed is the toolbox directly. To implement animations properly,
     *the painter->device() is used instead
     */
    bool isAnimated(false);
    qreal opacity(AnimationData::OpacityInvalid);
    QPaintDevice *device = painter->device();
    if (enabled && device) {
        _animations->toolBoxEngine().updateState(device, mouseOver);
        isAnimated = _animations->toolBoxEngine().isAnimated(device);
        opacity = _animations->toolBoxEngine().opacity(device);
    }

    // color
    QColor outline;
    if (selected) {
        outline = _helper->focusColor(palette);
    } else {
        outline = _helper->frameOutlineColor(palette, mouseOver, false, opacity, isAnimated ? AnimationHover : AnimationNone);
    }

    // Breeze NG: no frame line across the box. The open section is a soft pill, the others brighten under the pointer.
    Q_UNUSED(outline)
    Q_UNUSED(tabRect)
    qreal veil = selected ? 0.10 : 0.0;
    if (!selected) {
        veil = isAnimated ? 0.07 * opacity : (mouseOver ? 0.07 : 0.0);
    }
    if (veil > 0.0) {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setPen(Qt::NoPen);
        painter->setBrush(_helper->alphaColor(_helper->ink(palette), veil));
        const QRectF pill = QRectF(rect).adjusted(2, 2, -2, -2);
        painter->drawRoundedRect(pill, Metrics::Frame_FrameRadius, Metrics::Frame_FrameRadius);
        painter->restore();
    }

    return true;
}

//___________________________________________________________________________________
bool Style::drawDockWidgetTitleControl(const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    // cast option and check
    const auto dockWidgetOption = qstyleoption_cast<const QStyleOptionDockWidget *>(option);
    if (!dockWidgetOption) {
        return true;
    }

    const auto &palette(option->palette);
    const auto &state(option->state);
    const bool enabled(state & State_Enabled);
    const bool reverseLayout(option->direction == Qt::RightToLeft);

    // cast to v2 to check vertical bar
    const bool verticalTitleBar(dockWidgetOption->verticalTitleBar);

    const auto buttonRect(subElementRect(dockWidgetOption->floatable ? SE_DockWidgetFloatButton : SE_DockWidgetCloseButton, option, widget));

    // get rectangle and adjust to properly accounts for buttons
    auto rect(insideMargin(dockWidgetOption->rect, Metrics::Frame_FrameWidth));
    if (verticalTitleBar) {
        if (buttonRect.isValid()) {
            rect.setTop(buttonRect.bottom() + 1);
        }

    } else if (reverseLayout) {
        if (buttonRect.isValid()) {
            rect.setLeft(buttonRect.right() + 1);
        }
        rect.adjust(0, 0, -4, 0);

    } else {
        if (buttonRect.isValid()) {
            rect.setRight(buttonRect.left() - 1);
        }
        rect.adjust(4, 0, 0, 0);
    }

    // Aurora: the title inside the panel's card, as a group's title: small, uppercase, a little spaced, faint, set in
    // from the card's edge; no line under it
    if (_helper->isAurora() && !verticalTitleBar && ngDockTitleInCard(qobject_cast<const QDockWidget *>(widget))) {
        QFont small = painter->font();
        small.setPointSizeF(qMax(7.0, small.pointSizeF() - 1.5));
        small.setWeight(QFont::DemiBold);
        small.setLetterSpacing(QFont::PercentageSpacing, 106);
        small.setCapitalization(QFont::AllUppercase);
        painter->save();
        painter->setFont(small);
        QColor faint = palette.color(QPalette::WindowText);
        faint.setAlphaF(enabled ? 0.55 : 0.35);
        painter->setPen(faint);
        if (_helper->accentText(palette) == 3 && enabled) {
            painter->setPen(QPen(_helper->accentTitleBrush(palette), 1)); // (AccentText 3: the secondary titles' gradient)
        }
        // (the float and close buttons stand 14 px in from the card's edge: eventFilterDockWidget moves them)
        const QRect text = reverseLayout ? rect.adjusted(14, 0, -12, 0) : rect.adjusted(12, 0, -14, 0);
        const QString shown = QFontMetrics(small).elidedText(dockWidgetOption->title, Qt::ElideRight, text.width(), Qt::TextHideMnemonic);
        painter->drawText(text, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextHideMnemonic, shown);
        painter->restore();
        return true;
    }

    if (!verticalTitleBar) {
        auto rect(option->rect);
        rect.setY(rect.height() - 1);
        rect.setHeight(1);
        auto palette = option->palette;
        palette.setCurrentColorGroup(QPalette::Disabled);
        const auto color(_helper->separatorColor(palette));
        _helper->renderSeparator(painter, rect, color, false);
    }

    QString title(dockWidgetOption->title);
    int titleWidth = dockWidgetOption->fontMetrics.size(_mnemonics->textFlags(), title).width();
    int width = verticalTitleBar ? rect.height() : rect.width();
    if (width < titleWidth) {
        title = dockWidgetOption->fontMetrics.elidedText(title, Qt::ElideRight, width, Qt::TextShowMnemonic);
    }

    if (verticalTitleBar) {
        QSize size = rect.size();
        size.transpose();
        rect.setSize(size);

        painter->save();
        painter->translate(rect.left(), rect.top() + rect.width());
        painter->rotate(-90);
        painter->translate(-rect.left(), -rect.top());
        drawItemText(painter, rect, Qt::AlignLeft | Qt::AlignVCenter | _mnemonics->textFlags(), palette, enabled, title, QPalette::WindowText);
        painter->restore();

    } else {
        drawItemText(painter, rect, Qt::AlignLeft | Qt::AlignVCenter | _mnemonics->textFlags(), palette, enabled, title, QPalette::WindowText);
    }

    return true;
}

//______________________________________________________________
bool Style::drawSplitterControl(const QStyleOption *option, QPainter *painter, [[maybe_unused]] const QWidget *widget) const
{
    // Breeze NG: no line; but between two views (the places and the files of a file dialog) the handle would show
    // the window colour as a lighter strip, so there it takes the colour of the views
    if (auto handle = qobject_cast<const QSplitterHandle *>(widget)) {
        if (const QSplitter *splitter = handle->splitter()) {
            auto isView = [](const QWidget *pane) {
                return pane && (qobject_cast<const QAbstractScrollArea *>(pane) || pane->findChild<QAbstractScrollArea *>(QString(), Qt::FindDirectChildrenOnly));
            };
            for (int i = 1; i < splitter->count(); ++i) {
                if (splitter->handle(i) == handle && isView(splitter->widget(i - 1)) && isView(splitter->widget(i))) {
                    painter->fillRect(option->rect, option->palette.color(QPalette::Base));
                    return true;
                }
            }
        }
    }
    painter->setBrush(_helper->separatorColor(option->palette));
    painter->setPen(Qt::NoPen);
    painter->drawRect(option->rect);
    return true;
}

//______________________________________________________________
bool Style::drawGroupBoxComplexControl(const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget) const
{
    // Breeze NG: a card of a settings page asked for by Qt Quick (Breeze NG's own KCMUtils pages, NgCard.qml: a style
    // item of the group box kind with the property ngPageCard): the page card, Helper::renderAuroraPageCard
    if (isQtQuickControl(option, widget) && option->styleObject && option->styleObject->property("properties").toMap().value(QStringLiteral("ngPageCard")).toBool()) {
        if (_helper->isAurora()) {
            _helper->renderAuroraPageCard(painter, QRectF(option->rect), option->palette, false);
        }
        return true;
    }

    // cast option and check
    const auto groupBoxOption = qstyleoption_cast<const QStyleOptionGroupBox *>(option);
    if (!groupBoxOption) {
        return true;
    }

    // Text for label
    QFont font = widget ? widget->font() : qApp->font("QGroupBox");
    if (groupBoxOption->features == QStyleOptionFrame::Flat && !(groupBoxOption->subControls & SC_GroupBoxCheckBox)) {
        font.setPointSize(font.pointSize() + 1);
        font.setBold(true);
    }
    QFontMetrics fontMetrics(font);

    // Copied from QCommonStyle but change the font of the title
    // Draw frame
    QRect textRect = subControlRect(CC_GroupBox, option, SC_GroupBoxLabel, widget);
    QRect checkBoxRect = subControlRect(CC_GroupBox, option, SC_GroupBoxCheckBox, widget);
    if (groupBoxOption->subControls & QStyle::SC_GroupBoxFrame) {
        QStyleOptionFrame frame;
        frame.QStyleOption::operator=(*groupBoxOption);
        frame.features = groupBoxOption->features;
        frame.lineWidth = groupBoxOption->lineWidth;
        frame.midLineWidth = groupBoxOption->midLineWidth;
        frame.rect = subControlRect(CC_GroupBox, option, SC_GroupBoxFrame, widget);
        BreezePrivate::PainterStateSaver pss(painter);
        QRegion region(groupBoxOption->rect);
        if (!groupBoxOption->text.isEmpty()) {
            bool ltr = groupBoxOption->direction == Qt::LeftToRight;
            QRect finalRect;
            if (groupBoxOption->subControls & QStyle::SC_GroupBoxCheckBox) {
                finalRect = checkBoxRect.united(textRect);
                finalRect.adjust(ltr ? -Metrics::GroupBox_TitleMarginWidth : 0, 0, ltr ? 0 : Metrics::GroupBox_TitleMarginWidth, 0);
            } else {
                finalRect = textRect;
            }
            region -= finalRect;
        }
        painter->setClipRegion(region);
        drawPrimitive(PE_FrameGroupBox, &frame, painter, widget);
    }

    // Draw title
    if ((groupBoxOption->subControls & QStyle::SC_GroupBoxLabel) && !groupBoxOption->text.isEmpty()) {
        BreezePrivate::PainterStateSaver painterStateSaver(painter);

        painter->setFont(font);

        QColor textColor = groupBoxOption->textColor;
        if (textColor.isValid())
            painter->setPen(textColor);
        int alignment = int(groupBoxOption->textAlignment);
        if (!styleHint(QStyle::SH_UnderlineShortcut, option, widget))
            alignment |= Qt::TextHideMnemonic;

        // Aurora, the controls of 2026-11-24: the title of a section is small, uppercase, a little spaced and faint,
        // at the left of its card, so that the card holds the content and the title only names it
        if (_helper->isAurora() && !(groupBoxOption->subControls & QStyle::SC_GroupBoxCheckBox)) {
            QFont small = font;
            small.setPointSizeF(qMax(7.0, font.pointSizeF() - 1.5));
            small.setWeight(QFont::DemiBold);
            small.setLetterSpacing(QFont::PercentageSpacing, 106);
            small.setCapitalization(QFont::AllUppercase);
            painter->setFont(small);
            QColor faint = groupBoxOption->palette.color(QPalette::WindowText);
            faint.setAlphaF(0.55);
            painter->setPen(faint);
            // (AccentText 3: the secondary titles take the titles' gradient too)
            if (_helper->accentText(groupBoxOption->palette) == 3 && (groupBoxOption->state & State_Enabled)) {
                painter->setPen(QPen(_helper->accentTitleBrush(groupBoxOption->palette), 1));
            }
            const QRect left(groupBoxOption->rect.left() + 14, textRect.top(), groupBoxOption->rect.width() - 28, textRect.height());
            painter->drawText(left, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextHideMnemonic, groupBoxOption->text);
            return true;
        }

        drawItemText(painter,
                     textRect,
                     Qt::TextShowMnemonic | Qt::AlignHCenter | alignment,
                     groupBoxOption->palette,
                     groupBoxOption->state & State_Enabled,
                     groupBoxOption->text,
                     textColor.isValid() ? QPalette::NoRole : QPalette::WindowText);

        if (groupBoxOption->state & State_HasFocus) {
            QStyleOptionFocusRect fropt;
            fropt.QStyleOption::operator=(*groupBoxOption);
            fropt.rect = textRect;
            drawPrimitive(PE_FrameFocusRect, &fropt, painter, widget);
        }
    }

    // Draw checkbox
    if (groupBoxOption->subControls & SC_GroupBoxCheckBox) {
        QStyleOptionButton box;
        box.QStyleOption::operator=(*groupBoxOption);
        box.rect = checkBoxRect;
        drawPrimitive(PE_IndicatorCheckBox, &box, painter, widget);
    }

    // do nothing if either label is not selected or groupbox is empty
    if (!(option->subControls & QStyle::SC_GroupBoxLabel) || groupBoxOption->text.isEmpty()) {
        return true;
    }

    // store palette and rect
    const auto &palette(option->palette);

    // check focus state
    const State &state(option->state);
    const bool enabled(state & State_Enabled);
    const bool hasFocus(enabled && (option->state & State_HasFocus));
    if (!hasFocus) {
        return true;
    }

    // alignment
    const int textFlags(groupBoxOption->textAlignment | _mnemonics->textFlags());

    // update animation state
    _animations->widgetStateEngine().updateState(widget, AnimationFocus, hasFocus);
    const bool isFocusAnimated(_animations->widgetStateEngine().isAnimated(widget, AnimationFocus));
    const qreal opacity(_animations->widgetStateEngine().opacity(widget, AnimationFocus));

    // get relevant rect
    textRect = fontMetrics.boundingRect(textRect, textFlags, groupBoxOption->text);

    // focus color
    QColor focusColor;
    if (isFocusAnimated) {
        focusColor = _helper->alphaColor(_helper->focusColor(palette), opacity);
    } else if (hasFocus) {
        focusColor = _helper->focusColor(palette);
    }

    // render focus
    _helper->renderFocusLine(painter, textRect, focusColor);

    return true;
}

//______________________________________________________________
bool Style::drawToolButtonComplexControl(const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget) const
{
    // cast option and check
    const auto toolButtonOption(qstyleoption_cast<const QStyleOptionToolButton *>(option));
    if (!toolButtonOption) {
        return true;
    }

    // need to alter palette for focused buttons
    const bool activeFocus = option->state & QStyle::State_HasFocus;
    const bool hovered = option->state & QStyle::State_MouseOver;
    bool flat = option->state & QStyle::State_AutoRaise;

    // update animation state
    // mouse over takes precedence over focus
    _animations->widgetStateEngine().updateState(widget, AnimationHover, hovered);
    _animations->widgetStateEngine().updateState(widget, AnimationFocus, activeFocus && !hovered);

    // detect buttons in tabbar, for which special rendering is needed
    const bool inTabBar(widget && qobject_cast<const QTabBar *>(widget->parentWidget()));

    // copy option and alter palette
    QStyleOptionToolButton copy(*toolButtonOption);

    const auto menuStyle = BreezePrivate::toolButtonMenuArrowStyle(option);

    const auto buttonRect(subControlRect(CC_ToolButton, option, SC_ToolButton, widget));
    const auto menuRect(subControlRect(CC_ToolButton, option, SC_ToolButtonMenu, widget));

    // Breeze NG: a button with its menu beside it (a split button) is one key, its hover and press over the whole:
    // drawn as two, button and menu part each had their frame, edge and shadow, as if they were two buttons
    const bool oneKey = menuStyle == BreezePrivate::ToolButtonMenuArrowStyle::SubControl && !inTabBar;

    // frame
    if (toolButtonOption->subControls & SC_ToolButton) {
        if (!flat) {
            copy.rect = oneKey ? buttonRect.united(menuRect) : buttonRect;
        }
        if (oneKey && (toolButtonOption->activeSubControls & SC_ToolButtonMenu) && (toolButtonOption->state & State_Sunken)) {
            copy.state |= State_Sunken; // (the menu part pressed: the whole key)
        }
        if (oneKey) {
            // (the panel's own handling of a split button clips it short of the menu part, to join a second frame
            // there: not wanted, the key is drawn whole)
            copy.features &= ~QStyleOptionToolButton::MenuButtonPopup;
        }
        if (inTabBar) {
            drawTabBarPanelButtonToolPrimitive(&copy, painter, widget);
        } else {
            drawPrimitive(PE_PanelButtonTool, &copy, painter, widget);
        }
    }

    // arrow
    copy.features = toolButtonOption->features;
    if (menuStyle == BreezePrivate::ToolButtonMenuArrowStyle::SubControl) {
        copy.rect = menuRect;
        if (!oneKey) {
            drawPrimitive(PE_IndicatorButtonDropDown, &copy, painter, widget);
        }

        copy.state &= ~State_MouseOver;
        copy.state &= ~State_Sunken;
        copy.state &= ~State_On;
        drawPrimitive(PE_IndicatorArrowDown, &copy, painter, widget);

    } else if (menuStyle == BreezePrivate::ToolButtonMenuArrowStyle::InlineSmall || menuStyle == BreezePrivate::ToolButtonMenuArrowStyle::InlineLarge) {
        copy.rect = menuRect;
        copy.state &= ~State_MouseOver;
        copy.state &= ~State_Sunken;
        copy.state &= ~State_On;

        if (menuStyle == BreezePrivate::ToolButtonMenuArrowStyle::InlineSmall) {
            drawIndicatorArrowPrimitive(ArrowDown, &copy, painter, widget);
        } else {
            if (option->direction == Qt::RightToLeft) {
                copy.rect.translate(Metrics::Button_ItemSpacing, 0);
            } else {
                copy.rect.translate(-Metrics::Button_ItemSpacing, 0);
            }
            drawIndicatorArrowPrimitive(ArrowDown, &copy, painter, widget);
        }
    }

    // contents
    {
        // restore state
        copy.state = option->state;

        // define contents rect
        auto contentsRect(buttonRect);

        // detect dock widget title button
        // for dockwidget title buttons, do not take out margins, so that the icons do not get scaled down
        const bool isDockWidgetTitleButton(widget && widget->inherits("QDockWidgetTitleButton"));
        if (isDockWidgetTitleButton) {
            // cast to abstract button
            // adjust state to have correct icon rendered
            const auto button(qobject_cast<const QAbstractButton *>(widget));
            if (button->isChecked() || button->isDown()) {
                copy.state |= State_On;
            }
        }

        copy.rect = contentsRect;

        // render
        drawControl(CE_ToolButtonLabel, &copy, painter, widget);
    }

    return true;
}

//______________________________________________________________
bool Style::drawComboBoxComplexControl(const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget) const
{
    // state
    bool enabled = option->state & QStyle::State_Enabled;
    bool activeFocus = option->state & QStyle::State_HasFocus;
    bool visualFocus = activeFocus && option->state & QStyle::State_KeyboardFocusChange && (widget == nullptr || widget->focusProxy() == nullptr);
    bool hovered = option->state & QStyle::State_MouseOver;
    // Only true if the arrow (SC_ComboBoxArrow) is pressed
    bool down = option->state & QStyle::State_Sunken;
    // Only true if the background (QComboBoxPrivateContainer) is pressed
    bool checked = option->state & QStyle::State_On;
    bool flat = false;
    bool editable = false;
    bool hasNeutralHighlight = hasHighlightNeutral(widget, option);

    // cast option and check
    const auto comboBoxOption = qstyleoption_cast<const QStyleOptionComboBox *>(option);
    if (comboBoxOption) {
        flat = !comboBoxOption->frame;
        editable = comboBoxOption->editable;
    }

    // frame
    if (option->subControls & SC_ComboBoxFrame) {
        // (an editable select joined to its open list: the one shape with it, as a select that is not editable)
        if (editable && _helper->isAurora() && widget && widget->property("_breeze_ng_joined").isValid()) {
            editable = false;
        }
        if (editable) {
            flat |= (option->rect.height() <= 2 * Metrics::Frame_FrameWidth + Metrics::MenuButton_IndicatorWidth);
            if (flat) {
                const auto &background = option->palette.color(QPalette::Base);
                painter->setBrush(background);
                painter->setPen(Qt::NoPen);
                painter->drawRect(option->rect);
            } else {
                drawPrimitive(PE_FrameLineEdit, option, painter, widget);
            }
        } else {
            // NOTE: Using focus animation for bg down because the pressed animation only works on press when enabled for buttons and not on release.
            _animations->widgetStateEngine().updateState(widget, AnimationFocus, (down || checked) && enabled);
            // NOTE: Using hover animation for all pen animations to prevent flickering when closing the menu.
            _animations->widgetStateEngine().updateState(widget, AnimationHover, (hovered || visualFocus || down || checked) && enabled);
            qreal bgAnimation = _animations->widgetStateEngine().opacity(widget, AnimationFocus);
            qreal penAnimation = _animations->widgetStateEngine().opacity(widget, AnimationHover);

            QHash<QByteArray, bool> stateProperties;
            stateProperties["enabled"] = enabled;
            stateProperties["visualFocus"] = visualFocus;
            stateProperties["hovered"] = hovered;
            // See notes for down and checked above.
            stateProperties["down"] = down || checked;
            stateProperties["flat"] = flat;
            stateProperties["hasNeutralHighlight"] = hasNeutralHighlight;
            stateProperties["isActiveWindow"] = widget ? widget->isActiveWindow() : true;

            // (a select of Qt Quick with its list open right under it: the Kirigami plugin says so on the style item,
            // and gives the list the menus' sheet with a square corner where the two meet. The select is the top of
            // that one shape: the pill's round top, a square foot, the same sheet)
            // (the mark is looked for on the style item and on the control it paints for: which of the two the
            // option names depends on the version of the desktop style)
            const QObject *quickControl = isQtQuickControl(option, widget) ? option->styleObject->property("control").value<QObject *>() : nullptr;
            // (Breeze NG's Qt Quick Controls style, org.kde.breezeng, says where the open list lies in its ComboBox's
            // ngJoined: "bottom" or "top", empty when the list is closed. See ng/qqc2-style)
            const QString quickJoined = quickControl ? quickControl->property("ngJoined").toString() : QString();
            if (_helper->isAurora() && !flat && isQtQuickControl(option, widget) && !quickJoined.isEmpty()) {
                painter->save();
                painter->setRenderHint(QPainter::Antialiasing, true);
                // (a whole pixel in from each side, where the list's sheet starts: the Kirigami plugin sets the list a
                // pixel in from each side of the select. Measured on a screenshot: half a pixel in, the select still
                // stood one pixel out on both sides)
                const QRectF r = QRectF(option->rect).adjusted(1, 0, -1, 0);
                const qreal radius = qMin(r.height() / 2.0, 17.0);
                // (which side the list is on: "bottom", the list under the select; "top", turned upwards above it)
                const QString side = quickJoined;
                QPainterPath shape;
                shape.moveTo(r.left(), r.bottom() + 1);
                shape.lineTo(r.left(), r.top() + radius);
                shape.arcTo(QRectF(r.left(), r.top(), 2 * radius, 2 * radius), 180, -90);
                // (r is a QRectF: its right is already past the last pixel. The "+ 1" of a QRect's right, kept here,
                // set the select's right side a pixel beyond its list's)
                shape.lineTo(r.right() - radius, r.top());
                shape.arcTo(QRectF(r.right() - 2 * radius, r.top(), 2 * radius, 2 * radius), 90, -90);
                shape.lineTo(r.right(), r.bottom() + 1);
                shape.closeSubpath();
                if (side == QLatin1String("top")) { // (the same shape upside down: a square top on the list, a round foot)
                    QTransform flip;
                    flip.translate(0, r.top() + r.bottom());
                    flip.scale(1, -1);
                    shape = flip.map(shape);
                }
                painter->fillPath(shape, ngMenuSheetColour());
                painter->restore();
            } else
            // (Aurora: a pill, as every field. With its list open and joined to it, the shape that goes on into the list)
            if (_helper->isAurora() && !flat && !(widget && widget->property("_breeze_ng_joined").isValid())) {
                _helper->renderAuroraPillField(painter, option->rect, option->palette, enabled, hovered || down || checked, visualFocus,
                                               hasNeutralHighlight ? _helper->neutralText(option->palette) : QColor());
            } else {
                _helper->renderButtonFrame(painter, option->rect, option->palette, stateProperties, bgAnimation, penAnimation);
            }
        }
    }

    // arrow
    if (option->subControls & SC_ComboBoxArrow) {
        // detect empty comboboxes, different procedure between QWidgets and QQuickItems
        bool empty = true;
        if (isQtQuickControl(option, widget)) {
            // (a select that does not say how many entries it has is not an empty one: the style item of Qt Quick's
            // ComboBox has no such property, and every select of System Settings had the dimmed arrow of an empty list)
            const QVariant count = option->styleObject->property("count");
            empty = count.isValid() && count.toInt() <= 0;
        } else {
            const auto comboBox = qobject_cast<const QComboBox *>(widget);
            empty = comboBox && !comboBox->count();
        }

        // arrow color
        QColor arrowColor;
        if (editable) {
            if (empty || !enabled) {
                arrowColor = option->palette.color(QPalette::Disabled, QPalette::Text);
            } else {
                // check animation state
                const bool subControlHover(enabled && hovered && option->activeSubControls & SC_ComboBoxArrow);
                _animations->comboBoxEngine().updateState(widget, AnimationHover, subControlHover);

                const bool animated(enabled && _animations->comboBoxEngine().isAnimated(widget, AnimationHover));
                const qreal opacity(_animations->comboBoxEngine().opacity(widget, AnimationHover));

                // color
                const auto normal(_helper->arrowColor(option->palette, QPalette::WindowText));
                const auto hover(_helper->hoverColor(option->palette));

                if (animated) {
                    arrowColor = KColorUtils::mix(normal, hover, opacity);
                } else if (subControlHover) {
                    arrowColor = hover;
                } else {
                    arrowColor = normal;
                }
            }
        } else if (flat) {
            if (empty || !enabled) {
                arrowColor = _helper->arrowColor(option->palette, QPalette::Disabled, QPalette::WindowText);
            } else if (activeFocus && !hovered && down) {
                arrowColor = option->palette.color(QPalette::WindowText);
            } else {
                arrowColor = _helper->arrowColor(option->palette, QPalette::WindowText);
            }
        } else if (empty || !enabled) {
            arrowColor = _helper->arrowColor(option->palette, QPalette::Disabled, QPalette::ButtonText);
        } else if (activeFocus && !hovered) {
            arrowColor = option->palette.color(QPalette::WindowText);
        } else {
            arrowColor = _helper->arrowColor(option->palette, QPalette::ButtonText);
        }

        // arrow rect
        auto arrowRect(subControlRect(CC_ComboBox, option, SC_ComboBoxArrow, widget));

        // (Aurora: the arrow alone, in the colour of the text, as on Dolphin NG's pill buttons (sorting, filters). Until
        // 2026-12-04 it stood in a disc of the accent; the user wanted the bare arrow. Its distance from the round end
        // grows with the end's radius: 7 px on Dolphin's pills of 26, 10 on a select of 34)
        if (_helper->isAurora() && !flat && option->rect.height() >= 26) {
            const qreal side = Metrics::ArrowSize;
            const qreal gap = qBound<qreal>(7.0, option->rect.height() / 2.0 - 7.0, 10.0);
            const QRectF r(option->rect);
            QRectF place(0, 0, side, side);
            place.moveCenter(QPointF(option->direction == Qt::RightToLeft ? r.left() + gap + side / 2 : r.right() + 1 - gap - side / 2, r.center().y() + 0.5));
            arrowRect = place.toAlignedRect();
        }

        // render
        _helper->renderArrow(painter, arrowRect, arrowColor, ArrowDown);
    }
    return true;
}

//______________________________________________________________
bool Style::drawSpinBoxComplexControl(const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget) const
{
    const auto spinBoxOption(qstyleoption_cast<const QStyleOptionSpinBox *>(option));
    if (!spinBoxOption) {
        return true;
    }

    // store palette and rect
    const auto &palette(option->palette);
    const auto &rect(option->rect);

    if (option->subControls & SC_SpinBoxFrame) {
        // detect flat spinboxes
        bool flat(!spinBoxOption->frame);
        flat |= (rect.height() < 2 * Metrics::Frame_FrameWidth + Metrics::SpinBox_ArrowButtonWidth);
        if (flat) {
            const auto &background = palette.color(QPalette::Base);

            painter->setBrush(background);
            painter->setPen(Qt::NoPen);
            painter->drawRect(rect);

        } else {
            drawPrimitive(PE_FrameLineEdit, option, painter, widget);
        }
    }

    if (option->subControls & SC_SpinBoxUp) {
        renderSpinBoxArrow(SC_SpinBoxUp, spinBoxOption, painter, widget);
    }
    if (option->subControls & SC_SpinBoxDown) {
        renderSpinBoxArrow(SC_SpinBoxDown, spinBoxOption, painter, widget);
    }

    return true;
}

//______________________________________________________________
bool Style::drawSliderComplexControl(const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget) const
{
    // cast option and check
    const auto sliderOption(qstyleoption_cast<const QStyleOptionSlider *>(option));
    if (!sliderOption) {
        return true;
    }

    // copy rect and palette
    const auto &rect(option->rect);
    const auto &palette(option->palette);

    // copy state
    const State &state(option->state);
    const bool enabled(state & State_Enabled);
    const bool mouseOver(enabled && (state & State_MouseOver));
    const bool hasFocus(enabled && (state & State_HasFocus));

    // direction
    const bool horizontal(sliderOption->orientation == Qt::Horizontal);

    // retrieve rects of sub controls
    const auto grooveRect(subControlRect(CC_Slider, sliderOption, SC_SliderGroove, widget));
    const auto handleRect(subControlRect(CC_Slider, sliderOption, SC_SliderHandle, widget));

    // Breeze NG Aurora, mock-up B "Pillola piena" (2026-12-04): the slider is a pill of the fields' veil, the accent fills
    // it from its start up to the knob, and the knob is a white disc inside the pill, as the switch's. The user: a
    // switch is a slider of two positions, "inutile avere due cose differenti per la stessa logica": the Qt Quick
    // switch of this style (ng/qqc2-style Switch.qml) is this very slider, drawn here. At the start the accent is not
    // there (a switch that is off, a slider at zero): it comes in over the first half of the knob's way
    if (_helper->isAurora()) {
        const bool dark = Helper::isDark(palette);
        const QColor ink = Helper::ink(palette);
        const qreal thickness = horizontal ? grooveRect.height() : grooveRect.width();
        // The slim slider: a line from knob to knob in the middle of the pill's room, the knob over it. Not for a switch,
        // which stays a pill
        const bool slim = StyleConfigData::sliderStyle() == 2 && !isSwitch(sliderOption);
        const qreal knobSide = slim ? Metrics::Slider_SlimKnob : smallControls() ? Metrics::Slider_SmallKnob : thickness - 6.0;
        QRectF line(grooveRect);
        if (slim) {
            const qreal across = (thickness - Metrics::Slider_SlimGroove) / 2.0;
            const qreal along = (thickness - Metrics::Slider_SlimKnob) / 2.0;
            line.adjust(horizontal ? along : across, horizontal ? across : along, horizontal ? -along : -across, horizontal ? -across : -along);
        }
        const qreal radius = qMin(line.width(), line.height()) / 2.0;
        const bool neutral = hasHighlightNeutral(widget, option, mouseOver, hasFocus);
        // where the knob is at the start: the filled part runs from there to the knob
        QStyleOptionSlider atStart(*sliderOption);
        atStart.sliderPosition = sliderOption->minimum;
        const QRectF start(subControlRect(CC_Slider, &atStart, SC_SliderHandle, widget));
        const QRectF knobPlace(handleRect);
        const qreal travel = horizontal ? std::abs(knobPlace.center().x() - start.center().x()) : std::abs(knobPlace.center().y() - start.center().y());
        const qreal shown = qBound<qreal>(0.0, travel / (thickness / 2.0), 1.0);

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        if (!enabled) {
            painter->setOpacity(painter->opacity() * 0.45); // (as a check box that cannot be used)
        }
        if (sliderOption->subControls & SC_SliderGroove) {
            // the pill: the veil of a field (Helper::renderAuroraPillField), a frost with a fine edge on a light scheme
            QRectF pill(line);
            if (slim) { // (a thin line of frost could not be told from a light window: a veil of ink in both schemes)
                painter->setPen(Qt::NoPen);
                painter->setBrush(_helper->alphaColor(ink, dark ? 0.18 : 0.16));
            } else if (dark) {
                painter->setPen(Qt::NoPen);
                painter->setBrush(QColor(255, 255, 255, 28));
            } else {
                // (the frost of the controls with the edge of an empty check box: white with a hairline of 0.14 of the
                // ink, the empty part of a slider on a card could hardly be seen, 2026-12-21)
                pill.adjust(0.5, 0.5, -0.5, -0.5);
                painter->setPen(QPen(_helper->alphaColor(_helper->auroraInk(palette), 0.30), 1.0));
                painter->setBrush(_helper->auroraControlFrost(palette, 0.85));
            }
            painter->drawRoundedRect(pill, radius, radius);
            if (shown > 0) {
                // (one that cannot be used: a grey of the text, not the accent; all of it is faded above too)
                QColor fill = !enabled ? _helper->alphaColor(ink, 0.35) : neutral ? _helper->neutralText(palette) : _helper->auroraFill(palette);
                if (enabled && mouseOver && !neutral) {
                    fill = fill.lighter(106);
                }
                fill.setAlphaF(fill.alphaF() * shown);
                QRectF part = start.united(knobPlace);
                if (horizontal) {
                    part.setTop(line.top());
                    part.setBottom(line.bottom());
                } else {
                    part.setLeft(line.left());
                    part.setRight(line.right());
                }
                if (slim) {
                    // (to the knob's middle: past it the colour showed on its far side)
                    const QPointF knobAt = knobPlace.center();
                    if (horizontal && knobAt.x() >= start.center().x()) {
                        part.setRight(knobAt.x());
                    } else if (horizontal) {
                        part.setLeft(knobAt.x());
                    } else if (knobAt.y() >= start.center().y()) {
                        part.setBottom(knobAt.y());
                    } else {
                        part.setTop(knobAt.y());
                    }
                    part &= line;
                }
                painter->setPen(Qt::NoPen);
                painter->setBrush(fill);
                if (enabled && !neutral) {
                    // (in the gradient of the two colours, over the filled part only: from where it starts to the knob. Its
                    // direction is the knob's way from the start, not where the middle of the filled part lies: near the
                    // start, with the filled part cut to the groove, the two disagreed and the colours swapped; review)
                    const QPointF from = start.center();
                    const bool forward = horizontal ? knobPlace.center().x() >= from.x() : knobPlace.center().y() >= from.y();
                    const QPointF begin = horizontal ? QPointF(forward ? part.left() : part.right(), from.y()) : QPointF(from.x(), forward ? part.top() : part.bottom());
                    const QPointF end = horizontal ? QPointF(forward ? part.right() : part.left(), from.y()) : QPointF(from.x(), forward ? part.bottom() : part.top());
                    painter->setBrush(_helper->auroraFillBrush(fill, begin, end, palette));
                }
                painter->drawRoundedRect(part, radius, radius);
            }
        }
        // the ticks: dots inside the pill, where the knob's centre stops (light on the filled part)
        if (StyleConfigData::sliderDrawTickMarks() && (sliderOption->subControls & SC_SliderTickmarks) && sliderOption->tickPosition != QSlider::NoTicks) {
            int interval = sliderOption->tickInterval;
            if (interval < 1) {
                interval = sliderOption->pageStep;
            }
            const int span = sliderOption->maximum - sliderOption->minimum;
            const qreal length = horizontal ? grooveRect.width() : grooveRect.height();
            if (interval >= 1 && span > 0 && span / interval <= length / 8) {
                painter->setPen(Qt::NoPen);
                QStyleOptionSlider at(*sliderOption);
                for (int current = sliderOption->minimum; current <= sliderOption->maximum; current += interval) {
                    at.sliderPosition = current;
                    const QPointF centre = QRectF(subControlRect(CC_Slider, &at, SC_SliderHandle, widget)).center();
                    const bool filled = shown > 0 && current <= sliderOption->sliderPosition;
                    painter->setBrush(filled ? QColor(255, 255, 255, 150) : _helper->alphaColor(ink, dark ? 0.40 : 0.32));
                    painter->drawEllipse(centre, 1.6, 1.6);
                }
            }
        }
        // the knob: white in both schemes, 6 px smaller than the pill, lifted by a soft shadow
        if (sliderOption->subControls & SC_SliderHandle) {
            const bool sunken(state & (State_On | State_Sunken));
            QRectF knob(0, 0, knobSide, knobSide);
            knob.moveCenter(knobPlace.center());
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor(0, 0, 0, dark ? 70 : 40));
            painter->drawEllipse(knob.translated(0, 1).adjusted(-0.5, -0.5, 0.5, 0.5));
            painter->setPen(QPen(QColor(0, 0, 0, dark ? 40 : 26), 0.8));
            painter->setBrush(sunken ? QColor(232, 236, 243) : QColor(255, 255, 255));
            painter->drawEllipse(knob);
        }
        painter->restore();
        return true;
    }

    // tickmarks
    if (StyleConfigData::sliderDrawTickMarks() && (sliderOption->subControls & SC_SliderTickmarks)) {
        const bool upsideDown(sliderOption->upsideDown);
        const int tickPosition(sliderOption->tickPosition);
        const int available(pixelMetric(PM_SliderSpaceAvailable, option, widget));
        int interval = sliderOption->tickInterval;
        if (interval < 1) {
            interval = sliderOption->pageStep;
        }
        if (interval >= 1) {
            const int fudge(pixelMetric(PM_SliderLength, option, widget) / 2);
            int current(sliderOption->minimum);

            // store tick lines
            QList<QLine> tickLines;
            if (horizontal) {
                if (tickPosition & QSlider::TicksAbove) {
                    tickLines.append(QLine(rect.left(),
                                           grooveRect.top() - Metrics::Slider_TickMarginWidth,
                                           rect.left(),
                                           grooveRect.top() - Metrics::Slider_TickMarginWidth - Metrics::Slider_TickLength));
                }
                if (tickPosition & QSlider::TicksBelow) {
                    tickLines.append(QLine(rect.left(),
                                           grooveRect.bottom() + Metrics::Slider_TickMarginWidth,
                                           rect.left(),
                                           grooveRect.bottom() + Metrics::Slider_TickMarginWidth + Metrics::Slider_TickLength));
                }

            } else {
                if (tickPosition & QSlider::TicksAbove) {
                    tickLines.append(QLine(grooveRect.left() - Metrics::Slider_TickMarginWidth,
                                           rect.top(),
                                           grooveRect.left() - Metrics::Slider_TickMarginWidth - Metrics::Slider_TickLength,
                                           rect.top()));
                }
                if (tickPosition & QSlider::TicksBelow) {
                    tickLines.append(QLine(grooveRect.right() + Metrics::Slider_TickMarginWidth,
                                           rect.top(),
                                           grooveRect.right() + Metrics::Slider_TickMarginWidth + Metrics::Slider_TickLength,
                                           rect.top()));
                }
            }

            // colors
            const auto reverse(option->direction == Qt::RightToLeft);
            // (not the separators' colour: Breeze NG has no separator lines, it is clear, and the ticks past the
            // handle vanished. A faint shade of the text)
            const auto base(_helper->alphaColor(palette.color(QPalette::WindowText), 0.30));
            const auto &highlight = hasHighlightNeutral(widget, option, mouseOver, hasFocus) ? _helper->neutralText(palette) : palette.color(HighlightColor);

            while (current <= sliderOption->maximum) {
                // adjust color
                const auto color((enabled && current <= sliderOption->sliderPosition) ? highlight : base);
                painter->setPen(color);

                // calculate positions and draw lines
                const int position(sliderPositionFromValue(sliderOption->minimum, sliderOption->maximum, current, available, upsideDown) + fudge);
                for (const QLine &tickLine : std::as_const(tickLines)) {
                    const QLine line = horizontal ? tickLine.translated(reverse ? (rect.width() - position) : position, 0) : tickLine.translated(0, position);
                    if (_helper->isAurora()) {
                        // Aurora, the controls of 2026-11-24: a tick is a dot, not a line
                        painter->save();
                        painter->setRenderHint(QPainter::Antialiasing, true);
                        painter->setPen(Qt::NoPen);
                        painter->setBrush(color);
                        painter->drawEllipse(QPointF(line.p1()) + QPointF(0.5, 0.5), 1.6, 1.6);
                        painter->restore();
                    } else {
                        painter->drawLine(line);
                    }
                }

                // go to next position
                current += interval;
            }
        }
    }

    // groove
    if (sliderOption->subControls & SC_SliderGroove) {
        // base color
        const auto grooveColor(_helper->alphaColor(palette.color(QPalette::WindowText), 0.2));

        if (!enabled) {
            _helper->renderSliderGroove(painter, grooveRect, grooveColor, palette.color(QPalette::Window));
        } else {
            const bool upsideDown(sliderOption->upsideDown);

            // highlight color
            QColor highlight = hasHighlightNeutral(widget, option, mouseOver, hasFocus) ? _helper->neutralText(palette) : palette.color(HighlightColor);
            if (_helper->isAurora() && !hasHighlightNeutral(widget, option, mouseOver, hasFocus) && enabled) {
                highlight = _helper->auroraFill(palette); // (the accent of the mockup, light enough on a dark scheme)
            }

            if (sliderOption->orientation == Qt::Horizontal) {
                auto leftRect(grooveRect);
                leftRect.setRight(handleRect.right() - Metrics::Slider_ControlThickness / 2);

                auto rightRect(grooveRect);
                rightRect.setLeft(handleRect.left() + Metrics::Slider_ControlThickness / 2);

                if (option->direction == Qt::RightToLeft) {
                    std::swap(leftRect, rightRect);
                }

                // Background
                _helper->renderSliderGroove(painter, leftRect.united(rightRect), grooveColor, palette.color(QPalette::Window));
                // Fill
                _helper->renderSliderGroove(painter, upsideDown ? rightRect : leftRect, highlight, palette.color(QPalette::Window));
                if (_helper->isAurora() && !hasHighlightNeutral(widget, option, mouseOver, hasFocus)) {
                    ngSliderGradient(painter, upsideDown ? rightRect : leftRect, leftRect.united(rightRect), palette, true, (option->direction == Qt::RightToLeft) != upsideDown);
                }

            } else {
                auto topRect(grooveRect);
                auto bottomRect(grooveRect);
                topRect.setBottom(handleRect.bottom() - Metrics::Slider_ControlThickness / 2);
                bottomRect.setTop(handleRect.top() + Metrics::Slider_ControlThickness / 2);

                // Background
                _helper->renderSliderGroove(painter, topRect.united(bottomRect), grooveColor, palette.color(QPalette::Window));
                // Fill
                _helper->renderSliderGroove(painter, upsideDown ? bottomRect : topRect, highlight, palette.color(QPalette::Window));
                if (_helper->isAurora() && !hasHighlightNeutral(widget, option, mouseOver, hasFocus)) {
                    // (an ordinary vertical slider is upside down: filled from the bottom, where the gradient starts)
                    ngSliderGradient(painter, upsideDown ? bottomRect : topRect, topRect.united(bottomRect), palette, false, !upsideDown);
                }
            }
        }
    }

    // handle
    if (sliderOption->subControls & SC_SliderHandle) {
        // handle state
        const bool handleActive(sliderOption->activeSubControls & SC_SliderHandle);
        const bool sunken(state & (State_On | State_Sunken));

        // animation state
        _animations->widgetStateEngine().updateState(widget, AnimationHover, handleActive && mouseOver);
        _animations->widgetStateEngine().updateState(widget, AnimationFocus, hasFocus);
        const AnimationMode mode(_animations->widgetStateEngine().buttonAnimationMode(widget));
        const qreal opacity(_animations->widgetStateEngine().buttonOpacity(widget));

        // define colors
        const auto &background = palette.color(QPalette::Button);
        auto outline(_helper->sliderOutlineColor(palette, handleActive && mouseOver, hasFocus, opacity, mode));
        if (hasFocus || (handleActive && mouseOver)) {
            outline = hasHighlightNeutral(widget, option, handleActive && mouseOver, hasFocus)
                ? _helper->neutralText(palette).lighter(mouseOver || hasFocus ? 150 : 100)
                : outline;
        }
        const auto shadow(_helper->shadowColor(palette));

        // render
        // Breeze NG: a disabled slider (or dial) dims its handle
        painter->save();
        if (!(option->state & State_Enabled)) {
            painter->setOpacity(0.4);
        }
        _helper->renderSliderHandle(painter, handleRect, background, outline, shadow, sunken);
        painter->restore();
    }

    return true;
}

//______________________________________________________________
bool Style::drawDialComplexControl(const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget) const
{
    // cast option and check
    const auto sliderOption(qstyleoption_cast<const QStyleOptionSlider *>(option));
    if (!sliderOption) {
        return true;
    }

    const auto &palette(option->palette);
    const State &state(option->state);
    const bool enabled(state & State_Enabled);
    const bool mouseOver(enabled && (state & State_MouseOver));
    const bool hasFocus(enabled && (state & State_HasFocus));

    // do not render tickmarks
    if (sliderOption->subControls & SC_DialTickmarks) { }

    // groove
    if (sliderOption->subControls & SC_DialGroove) {
        // groove rect
        auto grooveRect(subControlRect(CC_Dial, sliderOption, SC_SliderGroove, widget));

        // groove
        const auto grooveColor(KColorUtils::mix(palette.color(QPalette::Window), palette.color(QPalette::WindowText), 0.2));

        // angles
        const qreal first(dialAngle(sliderOption, sliderOption->minimum));
        const qreal last(dialAngle(sliderOption, sliderOption->maximum));

        if (_helper->isAurora()) {
            // Aurora: the ring of the settings (AuroraRing: plain, gradient, glow or ticks), as System Monitor's gauges
            const qreal second = dialAngle(sliderOption, sliderOption->sliderPosition);
            const QColor accent = palette.color(QPalette::Active, QPalette::Highlight);
            const bool dark = _helper->isDark(palette);
            const qreal hue = accent.hslHueF() < 0 ? 0.58 : accent.hslHueF();
            // (a second accent with next to no colour stays as it is, like the first: only one not set gets the hue
            // next to the accent's)
            const QColor chosen = StyleConfigData::auroraSecondAccent().isEmpty() ? QColor() : QColor(StyleConfigData::auroraSecondAccent());
            const bool grey2 = chosen.isValid() && (chosen.hslHueF() < 0 || chosen.hslSaturationF() < 0.15);
            const qreal hue2 = chosen.isValid() && !grey2 ? chosen.hslHueF() : std::fmod(hue + 0.17, 1.0);
            const bool grey = accent.hslSaturationF() < 0.15;
            const QColor a1 = grey ? accent : QColor::fromHslF(hue, dark ? 0.90 : 0.80, dark ? 0.66 : 0.50);
            // (a chosen second accent keeps its hue also next to a colourless first one)
            const QColor a2 = grey2 ? chosen : ((grey && !chosen.isValid()) ? accent : QColor::fromHslF(hue2, dark ? 0.88 : 0.68, dark ? 0.72 : 0.56));
            const qreal span = (last - first) * 180 / M_PI;
            BreezeNg::paintAuroraRing(painter, QRectF(grooveRect), Metrics::Slider_GrooveThickness, first * 180 / M_PI, span,
                                      (enabled && last != first) ? (second - first) / (last - first) : 0.0, qBound(0, StyleConfigData::auroraRing(), 3), a1, a2,
                                      _helper->alphaColor(palette.color(QPalette::WindowText), dark ? 0.16 : 0.13));
        } else {
        // render groove
        _helper->renderDialGroove(painter, grooveRect, grooveColor, palette.color(QPalette::Window), first, last);
        }

        if (enabled && !_helper->isAurora()) {
            // highlight
            const auto &highlight = palette.color(HighlightColor);

            // angles
            const qreal second(dialAngle(sliderOption, sliderOption->sliderPosition));

            // render contents
            _helper->renderDialGroove(painter, grooveRect, highlight, palette.color(QPalette::Window), first, second);
        }
    }

    // handle
    if (sliderOption->subControls & SC_DialHandle) {
        // get handle rect
        auto handleRect(subControlRect(CC_Dial, sliderOption, SC_DialHandle, widget));
        handleRect = centerRect(handleRect, Metrics::Slider_ControlThickness, Metrics::Slider_ControlThickness);

        // handle state
        const bool handleActive(mouseOver && handleRect.contains(_animations->dialEngine().position(widget)));
        const bool sunken(state & (State_On | State_Sunken));

        // animation state
        _animations->dialEngine().setHandleRect(widget, handleRect);
        _animations->dialEngine().updateState(widget, AnimationHover, handleActive && mouseOver);
        _animations->dialEngine().updateState(widget, AnimationFocus, hasFocus);
        const auto mode(_animations->dialEngine().buttonAnimationMode(widget));
        const qreal opacity(_animations->dialEngine().buttonOpacity(widget));

        // define colors
        const auto &background = palette.color(QPalette::Button);
        const auto outline(_helper->sliderOutlineColor(palette, handleActive && mouseOver, hasFocus, opacity, mode));
        const auto shadow(_helper->shadowColor(palette));

        // render
        // Breeze NG: a disabled slider (or dial) dims its handle
        painter->save();
        if (!(option->state & State_Enabled)) {
            painter->setOpacity(0.4);
        }
        _helper->renderSliderHandle(painter, handleRect, background, outline, shadow, sunken);
        painter->restore();
    }

    return true;
}

//______________________________________________________________
bool Style::drawScrollBarComplexControl(const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget) const
{
    if (!option) {
        qCWarning(BREEZE) << "Style::drawScrollBarComplexControl: Style can't draw scrollbar without options";
        return true;
    }

    QRect separatorRect;
    if (option->state & State_Horizontal) {
        separatorRect = QRect(0, 0, option->rect.width(), PenWidth::Frame);
    } else {
        separatorRect = alignedRect(option->direction, Qt::AlignLeft, QSize(PenWidth::Frame, option->rect.height()), option->rect);
    }

    _helper->renderScrollBarBorder(painter, separatorRect, _helper->alphaColor(option->palette.color(QPalette::Text), _helper->frameIntensityBias()));

    // call base class primitive
    ParentStyleClass::drawComplexControl(CC_ScrollBar, option, painter, widget);

    return true;
}

//______________________________________________________________
bool Style::drawTitleBarComplexControl(const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget) const
{
    // cast option and check
    const auto titleBarOption(qstyleoption_cast<const QStyleOptionTitleBar *>(option));
    if (!titleBarOption) {
        return true;
    }

    // store palette and rect
    auto palette(option->palette);
    const auto &rect(option->rect);

    const State &flags(option->state);
    const bool enabled(flags & State_Enabled);
    const bool active(enabled && (titleBarOption->titleBarState & Qt::WindowActive));

    if (titleBarOption->subControls & SC_TitleBarLabel) {
        // render background
        painter->setClipRect(rect);
        const auto outline(active ? QColor() : _helper->frameOutlineColor(palette, false, false));
        const auto background(_helper->titleBarColor(active));
        _helper->renderTabWidgetFrame(painter, rect.adjusted(-1, -1, 1, 3), background, outline, CornersTop);

        const bool useSeparator(active && _helper->titleBarColor(active) != palette.color(QPalette::Window)
                                && !(titleBarOption->titleBarState & Qt::WindowMinimized));

        if (useSeparator) {
            painter->setRenderHint(QPainter::Antialiasing, false);
            painter->setBrush(Qt::NoBrush);
            painter->setPen(palette.color(HighlightColor));
            painter->drawLine(rect.bottomLeft(), rect.bottomRight());
        }

        // render text
        palette.setColor(QPalette::WindowText, _helper->titleBarTextColor(active));
        const auto textRect(subControlRect(CC_TitleBar, option, SC_TitleBarLabel, widget));
        ParentStyleClass::drawItemText(painter, textRect, Qt::AlignCenter, palette, active, titleBarOption->text, QPalette::WindowText);
    }

    // buttons
    static const QList<SubControl> subControls = {SC_TitleBarMinButton,
                                                  SC_TitleBarMaxButton,
                                                  SC_TitleBarCloseButton,
                                                  SC_TitleBarNormalButton,
                                                  SC_TitleBarSysMenu};

    // loop over supported buttons
    for (const SubControl &subControl : subControls) {
        // skip if not requested
        if (!(titleBarOption->subControls & subControl)) {
            continue;
        }

        // find matching icon
        QIcon icon;
        switch (subControl) {
        case SC_TitleBarMinButton:
            icon = standardIcon(SP_TitleBarMinButton, option, widget);
            break;
        case SC_TitleBarMaxButton:
            icon = standardIcon(SP_TitleBarMaxButton, option, widget);
            break;
        case SC_TitleBarCloseButton:
            icon = standardIcon(SP_TitleBarCloseButton, option, widget);
            break;
        case SC_TitleBarNormalButton:
            icon = standardIcon(SP_TitleBarNormalButton, option, widget);
            break;
        case SC_TitleBarSysMenu:
            icon = titleBarOption->icon;
            break;
        default:
            break;
        }

        // check icon
        if (icon.isNull()) {
            continue;
        }

        // define icon rect
        auto iconRect(subControlRect(CC_TitleBar, option, subControl, widget));
        if (iconRect.isEmpty()) {
            continue;
        }

        // active state
        const bool subControlActive(titleBarOption->activeSubControls & subControl);

        // mouse over state
        const bool mouseOver(!subControlActive && widget && iconRect.translated(widget->mapToGlobal(QPoint(0, 0))).contains(QCursor::pos()));

        // adjust iconRect
        const int iconWidth(pixelMetric(PM_SmallIconSize, option, widget));
        const QSize iconSize(iconWidth, iconWidth);
        iconRect = centerRect(iconRect, iconSize);

        // set icon mode and state
        QIcon::Mode iconMode;
        QIcon::State iconState;

        if (!enabled) {
            iconMode = QIcon::Disabled;
            iconState = QIcon::Off;

        } else {
            if (mouseOver) {
                iconMode = QIcon::Active;
            } else if (active) {
                iconMode = QIcon::Selected;
            } else {
                iconMode = QIcon::Normal;
            }

            iconState = subControlActive ? QIcon::On : QIcon::Off;
        }

        // get pixmap and render
        const qreal dpr = painter->device() ? painter->device()->devicePixelRatioF() : qApp->devicePixelRatio();
        const QPixmap pixmap = _helper->coloredIcon(icon, option->palette, iconSize, dpr, iconMode, iconState);
        drawItemPixmap(painter, iconRect, Qt::AlignCenter, pixmap);
    }

    return true;
}

//____________________________________________________________________________________________________
void Style::renderSpinBoxArrow(const SubControl &subControl, const QStyleOptionSpinBox *option, QPainter *painter, const QWidget *widget) const
{
    const auto &palette(option->palette);
    const State &state(option->state);

    // enable state
    bool enabled(state & State_Enabled);

    // check steps enable step
    const bool atLimit((subControl == SC_SpinBoxUp && !(option->stepEnabled & QAbstractSpinBox::StepUpEnabled))
                       || (subControl == SC_SpinBoxDown && !(option->stepEnabled & QAbstractSpinBox::StepDownEnabled)));

    // update enabled state accordingly
    enabled &= !atLimit;

    // update mouse-over effect
    const bool mouseOver(enabled && (state & State_MouseOver));

    // check animation state
    const bool subControlHover(enabled && mouseOver && (option->activeSubControls & subControl));
    _animations->spinBoxEngine().updateState(widget, subControl, subControlHover);

    const bool animated(enabled && _animations->spinBoxEngine().isAnimated(widget, subControl));
    const qreal opacity(_animations->spinBoxEngine().opacity(widget, subControl));

    auto color = _helper->arrowColor(palette, QPalette::Text);
    if (animated) {
        auto highlight = _helper->hoverColor(palette);
        color = KColorUtils::mix(color, highlight, opacity);

    } else if (subControlHover) {
        color = _helper->hoverColor(palette);

    } else if (atLimit) {
        color = _helper->arrowColor(palette, QPalette::Disabled, QPalette::Text);
    }

    // arrow orientation
    ArrowOrientation orientation((subControl == SC_SpinBoxUp) ? ArrowUp : ArrowDown);

    // arrow rect
    const auto arrowRect(subControlRect(CC_SpinBox, option, subControl, widget));

    if (_helper->isAurora() && option->frame && option->rect.height() >= 26) {
        // (Aurora: a round button with a minus or a plus; under the pointer it fills with the accent)
        const QColor glyph = _helper->renderAuroraPillButton(painter, QRectF(arrowRect), palette, enabled, subControlHover);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        QPen pen(glyph, 1.7);
        pen.setCapStyle(Qt::RoundCap);
        painter->setPen(pen);
        const QPointF c = QRectF(arrowRect).center();
        painter->drawLine(c + QPointF(-4.0, 0), c + QPointF(4.0, 0));
        if (subControl == SC_SpinBoxUp) {
            painter->drawLine(c + QPointF(0, -4.0), c + QPointF(0, 4.0));
        }
        painter->restore();
        return;
    }

    // render
    _helper->renderArrow(painter, arrowRect, color, orientation);
}

//______________________________________________________________________________
qreal Style::dialAngle(const QStyleOptionSlider *sliderOption, int value) const
{
    // calculate angle at which handle needs to be drawn
    qreal angle(0);
    if (sliderOption->maximum == sliderOption->minimum) {
        angle = M_PI / 2;
    } else {
        qreal fraction(qreal(value - sliderOption->minimum) / qreal(sliderOption->maximum - sliderOption->minimum));
        if (!sliderOption->upsideDown) {
            fraction = 1 - fraction;
        }

        if (sliderOption->dialWrapping) {
            angle = 1.5 * M_PI - fraction * 2 * M_PI;
        } else {
            angle = (M_PI * 8 - fraction * 10 * M_PI) / 6;
        }
    }

    return angle;
}

//______________________________________________________________________________
const QWidget *Style::scrollBarParent(const QWidget *widget) const
{
    // check widget and parent
    if (!(widget && widget->parentWidget())) {
        return nullptr;
    }

    // try cast to scroll area. Must test both parent and grandparent
    QAbstractScrollArea *scrollArea;
    if (!(scrollArea = qobject_cast<QAbstractScrollArea *>(widget->parentWidget()))) {
        scrollArea = qobject_cast<QAbstractScrollArea *>(widget->parentWidget()->parentWidget());
    }

    // check scrollarea
    if (scrollArea && (widget == scrollArea->verticalScrollBar() || widget == scrollArea->horizontalScrollBar())) {
        return scrollArea;

    } else if (widget->parentWidget()->inherits("KTextEditor::View")) {
        return widget->parentWidget();

    } else {
        return nullptr;
    }
}

//______________________________________________________________________________
QColor Style::scrollBarArrowColor(const QStyleOptionSlider *option, const SubControl &control, const QWidget *widget) const
{
    const auto &rect(option->rect);
    const auto &palette(option->palette);
    auto color(_helper->arrowColor(palette, QPalette::WindowText));

    if ((control == SC_ScrollBarSubLine && option->sliderValue == option->minimum)
        || (control == SC_ScrollBarAddLine && option->sliderValue == option->maximum)) {
        // manually disable arrow, to indicate that scrollbar is at limit
        return _helper->arrowColor(palette, QPalette::Disabled, QPalette::WindowText);
    }

    const bool mouseOver(_animations->scrollBarEngine().isHovered(widget, control));
    const bool animated(_animations->scrollBarEngine().isAnimated(widget, AnimationHover, control));
    const qreal opacity(_animations->scrollBarEngine().opacity(widget, control));

    // retrieve mouse position from engine
    QPoint position(mouseOver ? _animations->scrollBarEngine().position(widget) : QPoint(-1, -1));
    if (mouseOver && rect.contains(position)) {
        /*
         * need to update the arrow controlRect on fly because there is no
         * way to get it from the styles directly, outside of repaint events
         */
        _animations->scrollBarEngine().setSubControlRect(widget, control, rect);
    }

    if (rect.intersects(_animations->scrollBarEngine().subControlRect(widget, control))) {
        auto highlight = _helper->hoverColor(palette);
        if (animated) {
            color = KColorUtils::mix(color, highlight, opacity);

        } else if (mouseOver) {
            color = highlight;
        }

    } else if (option->state & State_MouseOver) {
        const bool activeIsSub = option->activeSubControls & SC_ScrollBarSubLine;
        const bool activeIsAdd = option->activeSubControls & SC_ScrollBarAddLine;
        const bool drawingSub = control == SC_ScrollBarSubLine;
        const bool drawingAdd = control == SC_ScrollBarAddLine;

        if ((activeIsSub && drawingSub) || (activeIsAdd && drawingAdd)) {
            const auto highlight = _helper->hoverColor(palette);

            color = highlight;
        }
    }

    return color;
}

//____________________________________________________________________________________
void Style::setTranslucentBackground(QWidget *widget) const
{
    widget->setAttribute(Qt::WA_TranslucentBackground);

#ifdef Q_OS_WIN
    // FramelessWindowHint is needed on windows to make WA_TranslucentBackground work properly
    widget->setWindowFlags(widget->windowFlags() | Qt::FramelessWindowHint);
#endif
}

//____________________________________________________________________________________
QIcon Style::toolBarExtensionIcon(StandardPixmap standardPixmap, const QStyleOption *option, const QWidget *widget) const
{
    // store palette
    // due to Qt, it is not always safe to assume that either option, nor widget are defined
    QPalette palette;
    if (option) {
        palette = option->palette;
    } else if (widget) {
        palette = widget->palette();
    } else {
        palette = QApplication::palette();
    }

    const auto direction = option ? option->direction : QGuiApplication::layoutDirection();

    // convenience class to map color to icon mode
    struct IconData {
        QColor _color;
        QIcon::Mode _mode;
        QIcon::State _state;
    };

    // map colors to icon states
    const QList<IconData> iconTypes = {{palette.color(QPalette::Active, QPalette::WindowText), QIcon::Normal, QIcon::Off},
                                       {palette.color(QPalette::Active, QPalette::WindowText), QIcon::Selected, QIcon::Off},
                                       {palette.color(QPalette::Active, QPalette::WindowText), QIcon::Active, QIcon::Off},
                                       {palette.color(QPalette::Disabled, QPalette::WindowText), QIcon::Disabled, QIcon::Off},

                                       {palette.color(QPalette::Active, QPalette::HighlightedText), QIcon::Normal, QIcon::On},
                                       {palette.color(QPalette::Active, QPalette::HighlightedText), QIcon::Selected, QIcon::On},
                                       {palette.color(QPalette::Active, QPalette::WindowText), QIcon::Active, QIcon::On},
                                       {palette.color(QPalette::Disabled, QPalette::WindowText), QIcon::Disabled, QIcon::On}};

    // default icon sizes
    static const QList<int> iconSizes = {8, 16, 22, 32, 48};

    // decide arrow orientation
    const ArrowOrientation orientation(standardPixmap == SP_ToolBarHorizontalExtensionButton ? (direction == Qt::RightToLeft ? ArrowLeft : ArrowRight)
                                                                                             : ArrowDown);

    // create icon and fill
    QIcon icon;
    for (const IconData &iconData : iconTypes) {
        for (const int &iconSize : iconSizes) {
            // create pixmap
            QPixmap pixmap(iconSize, iconSize);
            pixmap.fill(Qt::transparent);

            // render
            QPainter painter(&pixmap);

            // icon size
            const int fixedIconSize(pixelMetric(QStyle::PM_SmallIconSize, option, widget));
            const QRect fixedRect(0, 0, fixedIconSize, fixedIconSize);

            painter.setWindow(fixedRect);
            painter.translate(standardPixmap == SP_ToolBarHorizontalExtensionButton ? QPoint(1, 0) : QPoint(0, 1));
            _helper->renderArrow(&painter, fixedRect, iconData._color, orientation);
            painter.end();

            // add to icon
            icon.addPixmap(pixmap, iconData._mode, iconData._state);
        }
    }

    return icon;
}

//____________________________________________________________________________________
QIcon Style::titleBarButtonIcon(StandardPixmap standardPixmap, const QStyleOption *option, const QWidget *widget) const
{
    // map standardPixmap to button type
    ButtonType buttonType;
    switch (standardPixmap) {
    case SP_TitleBarNormalButton:
        buttonType = ButtonRestore;
        break;
    case SP_TitleBarMinButton:
        buttonType = ButtonMinimize;
        break;
    case SP_TitleBarMaxButton:
        buttonType = ButtonMaximize;
        break;
    case SP_TitleBarCloseButton:
    case SP_DockWidgetCloseButton:
        buttonType = ButtonClose;
        break;

    default:
        return QIcon();
    }

    // store palette
    // due to Qt, it is not always safe to assume that either option, nor widget are defined
    QPalette palette;
    if (option) {
        palette = option->palette;
    } else if (widget) {
        palette = widget->palette();
    } else {
        palette = QApplication::palette();
    }

    const bool isCloseButton(buttonType == ButtonClose && StyleConfigData::outlineCloseButton());

    palette.setCurrentColorGroup(QPalette::Active);
    const auto base(palette.color(QPalette::WindowText));
    const auto selected(palette.color(QPalette::HighlightedText));
    const auto negative(buttonType == ButtonClose ? _helper->negativeText(palette) : base);
    const auto negativeSelected(buttonType == ButtonClose ? _helper->negativeText(palette) : selected);

    const bool invertNormalState(isCloseButton);

    // convenience class to map color to icon mode
    struct IconData {
        QColor _color;
        bool _inverted;
        QIcon::Mode _mode;
        QIcon::State _state;
    };

    // map colors to icon states
    const QList<IconData> iconTypes = {

        // state off icons
        {KColorUtils::mix(palette.color(QPalette::Window), base, 0.5), invertNormalState, QIcon::Normal, QIcon::Off},
        {KColorUtils::mix(palette.color(QPalette::Window), base, 0.5), invertNormalState, QIcon::Selected, QIcon::Off},
        {KColorUtils::mix(palette.color(QPalette::Window), negative, 0.5), true, QIcon::Active, QIcon::Off},
        {KColorUtils::mix(palette.color(QPalette::Window), base, 0.2), invertNormalState, QIcon::Disabled, QIcon::Off},

        // state on icons
        {KColorUtils::mix(palette.color(QPalette::Window), negative, 0.7), true, QIcon::Normal, QIcon::On},
        {KColorUtils::mix(palette.color(QPalette::Window), negativeSelected, 0.7), true, QIcon::Selected, QIcon::On},
        {KColorUtils::mix(palette.color(QPalette::Window), negative, 0.7), true, QIcon::Active, QIcon::On},
        {KColorUtils::mix(palette.color(QPalette::Window), base, 0.2), invertNormalState, QIcon::Disabled, QIcon::On}

    };

    // default icon sizes
    static const QList<int> iconSizes = {8, 16, 22, 32, 48};

    // output icon
    QIcon icon;

    for (const IconData &iconData : iconTypes) {
        for (const int &iconSize : iconSizes) {
            // create pixmap
            QPixmap pixmap(iconSize, iconSize);
            pixmap.fill(Qt::transparent);

            // create painter and render
            QPainter painter(&pixmap);
            _helper->renderDecorationButton(&painter, pixmap.rect(), iconData._color, buttonType, iconData._inverted);

            painter.end();

            // store
            icon.addPixmap(pixmap, iconData._mode, iconData._state);
        }
    }

    return icon;
}

//____________________________________________________________________
bool Style::isQtQuickControl(const QStyleOption *option, const QWidget *widget) const
{
#if BREEZE_HAVE_QTQUICK
    if (!widget && option) {
        if (const auto item = qobject_cast<QQuickItem *>(option->styleObject)) {
            _windowManager->registerQuickItem(item);
            _animations->registerWidget(item);
            return true;
        }
    }
#else
    Q_UNUSED(widget);
    Q_UNUSED(option);
#endif
    return false;
}

//____________________________________________________________________
bool Style::showIconsInMenuItems() const
{
    return !QApplication::testAttribute(Qt::AA_DontShowIconsInMenus);
}

//____________________________________________________________________
bool Style::showIconsOnPushButtons() const
{
    const KConfigGroup g(KSharedConfig::openConfig(), QStringLiteral("KDE"));
    return g.readEntry("ShowIconsOnPushButtons", true);
}

//____________________________________________________________________
bool Style::hasAlteredBackground(const QWidget *widget) const
{
    // check widget
    if (!widget) {
        return false;
    }

    // check property
    const QVariant property(widget->property(PropertyNames::alteredBackground));
    if (property.isValid()) {
        return property.toBool();
    }

    // check if widget is of relevant type
    bool hasAlteredBackground(false);
    if (const auto groupBox = qobject_cast<const QGroupBox *>(widget)) {
        hasAlteredBackground = !groupBox->isFlat();
    } else if (const auto tabWidget = qobject_cast<const QTabWidget *>(widget)) {
        hasAlteredBackground = !tabWidget->documentMode();
    } else if (qobject_cast<const QMenu *>(widget)) {
        hasAlteredBackground = true;
    } else if (StyleConfigData::dockWidgetDrawFrame() && qobject_cast<const QDockWidget *>(widget)) {
        hasAlteredBackground = true;
    }

    if (widget->parentWidget() && !hasAlteredBackground) {
        hasAlteredBackground = this->hasAlteredBackground(widget->parentWidget());
    }
    const_cast<QWidget *>(widget)->setProperty(PropertyNames::alteredBackground, hasAlteredBackground);
    return hasAlteredBackground;
}

bool Style::hasHighlightNeutral(const QObject *widget, const QStyleOption *option, [[maybe_unused]] bool mouseOver, [[maybe_unused]] bool focus) const
{
    if (!widget && (!option || !option->styleObject)) {
        return false;
    }

    const QObject *styleObject = widget;
    if (!styleObject) {
        styleObject = option->styleObject;
    }

    const QVariant property(styleObject->property(PropertyNames::highlightNeutral));
    if (property.isValid()) {
        return property.toBool();
    }
    return false;
}

}

// Breeze NG Aurora: a slider's fill in a gradient from the accent to the second colour of the lights, across the filled
// part only (both colours show at any value), as the Kirigami plugin draws the sliders of Qt Quick and Plasma (SliderGradient)
void Breeze::Style::ngSliderGradient(QPainter *painter, const QRectF &fill, const QRectF &groove, const QPalette &palette, bool horizontal, bool reversed) const
{
    if (fill.width() < 1 || fill.height() < 1) {
        return;
    }
    const QColor first = _helper->auroraFill(palette);
    float h, s, l;
    first.getHslF(&h, &s, &l);
    qreal hue = std::fmod((h < 0 ? 0.58 : h) + 0.17, 1.0);
    // (the second colour chosen, unless it is the accent's own hue: a gradient from a colour to itself shows nothing)
    if (const QColor chosen(StyleConfigData::auroraSecondAccent()); !StyleConfigData::auroraSecondAccent().isEmpty() && chosen.isValid() && chosen.hslHueF() >= 0) {
        const qreal apart = std::abs(chosen.hslHueF() - (h < 0 ? 0.58 : h));
        if (std::min(apart, 1.0 - apart) > 0.05) {
            hue = chosen.hslHueF();
        }
    }
    const QColor second = QColor::fromHslF(hue, s, l);
    Q_UNUSED(groove)
    QLinearGradient gradient = horizontal ? QLinearGradient(fill.topLeft(), fill.topRight()) : QLinearGradient(fill.bottomLeft(), fill.topLeft());
    gradient.setColorAt(reversed ? 1 : 0, first);
    gradient.setColorAt(reversed ? 0 : 1, second);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);
    painter->setBrush(gradient);
    const QRectF shape = fill.adjusted(0.5, 0.5, -0.5, -0.5);
    const qreal radius = qMin(shape.width(), shape.height()) / 2.0;
    painter->drawRoundedRect(shape, radius, radius);
    painter->restore();
}

void Breeze::Style::ngPaintSideCard(QPainter *painter, const QRectF &rect, const QPalette &palette) const
{
    _helper->renderAuroraSideCard(painter, rect, palette);
}

QList<QRect> Breeze::Style::ngFormCards(const QWidget *widget) const
{
    QList<QRect> cards;
    if (!widget->isVisible() || !widget->layout()) {
        return cards;
    }
    // not inside a group box or a tab's page (their frames are cards already), not in a menu or a tool tip
    for (const QWidget *up = widget->parentWidget(); up; up = up->parentWidget()) {
        // (a tab widget's pages included: Aurora draws no frame round them, CDDB's and CD Audio's forms were bare)
        if (qobject_cast<const QGroupBox *>(up) || up->inherits("QMenu") || up->inherits("QToolTip")) {
            return cards;
        }
        if (up->isWindow()) {
            break;
        }
    }
    // the forms: the widget's own layout, or forms right inside it (a column of forms with headings between)
    // (a grid counts as a form when it is laid out as one: labels down its first column, CDDB's and CD Audio's pages)
    auto formLike = [](const QLayout *layout) -> bool {
        if (auto form = qobject_cast<const QFormLayout *>(layout)) {
            return form->rowCount() >= 3; // (a form of a few rows is a small dialog's, a name and a password)
        }
        auto grid = qobject_cast<const QGridLayout *>(layout);
        if (!grid || grid->rowCount() < 3 || grid->columnCount() < 2) {
            return false;
        }
        int labels = 0;
        for (int row = 0; row < grid->rowCount(); ++row) {
            QLayoutItem *first = grid->itemAtPosition(row, 0);
            labels += (first && qobject_cast<const QLabel *>(first->widget())) ? 1 : 0;
        }
        return labels * 2 >= grid->rowCount();
    };
    QList<const QLayout *> forms;
    if (formLike(widget->layout())) {
        forms.append(widget->layout());
    } else {
        for (int i = 0; i < widget->layout()->count(); ++i) {
            if (const QLayout *inner = widget->layout()->itemAt(i)->layout(); inner && formLike(inner)) {
                forms.append(inner);
            }
        }
    }
    for (const QLayout *form : std::as_const(forms)) {
        QRect area;
        for (int i = 0; i < form->count(); ++i) {
            QLayoutItem *item = form->itemAt(i);
            const QWidget *field = item ? item->widget() : nullptr;
            if ((field && field->isVisible()) || (item && item->layout())) {
                area = area.united(item->geometry());
            }
        }
        if (area.isEmpty()) {
            continue;
        }
        // a form laid out to the page's very edges has no room for a card round it: left bare (a card inside it, with
        // the rows running over its sides, was worse: Konsole's Thumbnails page, 2026-12-21)
        if (!widget->rect().adjusted(10, 6, -10, -6).contains(area)) {
            continue;
        }
        // 16 px round the rows, kept 8 px inside the page, and short of what lies above and under the form in the
        // page's layout (a row of tabs over the form: Window Behaviour's tab names ran onto the card)
        // (as wide as the page, 12 px in from each side, whatever the form's own width: all the cards alike)
        QRect card = area.adjusted(-16, -12, 16, 12) & widget->rect().adjusted(8, 8, -8, -8);
        card.setLeft(widget->rect().left() + 12);
        card.setRight(widget->rect().right() - 12);
        if (form != widget->layout()) {
            for (int i = 0; i < widget->layout()->count(); ++i) {
                QLayoutItem *other = widget->layout()->itemAt(i);
                if (!other || other->layout() == form || other->isEmpty()) {
                    continue;
                }
                const QRect beside = other->geometry();
                if (beside.isEmpty() || beside.right() < card.left() || beside.left() > card.right()) {
                    continue;
                }
                if (beside.bottom() <= area.top()) {
                    card.setTop(qMax(card.top(), beside.bottom() + 6));
                } else if (beside.top() >= area.bottom()) {
                    card.setBottom(qMin(card.bottom(), beside.top() - 6));
                }
            }
        }
        // (the page's other children, laid out by hand or by a parent: tabs, a title, over the form)
        const auto children = widget->findChildren<QWidget *>(Qt::FindDirectChildrenOnly);
        for (const QWidget *child : children) {
            const QRect beside = child->geometry();
            if (!child->isVisible() || child->isWindow() || beside.right() < card.left() || beside.left() > card.right() || area.intersects(beside)) {
                continue;
            }
            if (beside.bottom() <= area.top()) {
                card.setTop(qMax(card.top(), beside.bottom() + 6));
            } else if (beside.top() >= area.bottom()) {
                card.setBottom(qMin(card.bottom(), beside.top() - 6));
            }
        }
        if (card.width() > 60 && card.height() > 40) {
            cards.append(card);
        }
    }
    return cards;
}

// whether a window is the one a Qt Quick view (QQuickWidget) draws in off screen. The style does not link Qt Quick Widgets:
// QQuickWidget::quickWindow() is looked up in the library the view itself comes from. Should it not be there, the view on
// screen of the window's size, as ngGlassQuick
static bool ngIsWindowOf(const QWidget *view, const QWindow *window)
{
    using QuickWindow = QWindow *(*)(const QWidget *);
    static const QuickWindow quickWindow = [] {
        void *library = dlopen("libQt6QuickWidgets.so.6", RTLD_LAZY | RTLD_NOLOAD);
        return library ? reinterpret_cast<QuickWindow>(dlsym(library, "_ZNK12QQuickWidget11quickWindowEv")) : nullptr;
    }();
    return quickWindow ? quickWindow(view) == window : view->isVisible() && view->size() == window->size();
}

void Breeze::Style::ngQuickCardsChanged(QObject *window)
{
    auto *shown = qobject_cast<QWindow *>(window);
    if (!shown) {
        return;
    }
    // which view is it? Views of one size in a stack each have their own window: the one asked by its size alone showed
    // another's cards. (A QPointer: the window may go before a view that holds it)
    QWidget *view = nullptr;
    const auto widgets = QApplication::allWidgets();
    for (QWidget *widget : widgets) {
        if (widget->inherits("QQuickWidget") && widget->parentWidget() && ngIsWindowOf(widget, shown)) {
            view = widget;
            break;
        }
    }
    if (view) {
        view->setProperty("_breeze_ng_quick_cards_window", QVariant::fromValue(QPointer<QObject>(window)));
        QWidget *host = view->parentWidget();
        if (qEnvironmentVariableIsSet("BREEZE_NG_DEBUG_KCM")) {
            qWarning("breeze-ng kcm style: %d cards for a view %dx%d at %d,%d in %s", int(window->property("_breeze_ng_quick_cards").toList().size()), view->width(), view->height(), view->x(), view->y(),
                     host->metaObject()->className());
        }
        if (!host->property("_breeze_ng_card_host").toBool()) {
            host->setProperty("_breeze_ng_card_host", true);
            addEventFilter(host);
        }
        host->update(view->geometry());
    }
}

QImage Breeze::Style::ngGlassUnder(QObject *window)
{
    return _ownGlass->picture(window); // (another look than Aurora: none, and the view goes back on top)
}

void Breeze::Style::ngGlassUnderWanted(QObject *window)
{
    if (_helper->isAurora()) {
        _ownGlass->wanted(window);
    }
}

void Breeze::Style::ngGlassUnderRefuse(QObject *window)
{
    _ownGlass->refuse(window);
}

void Breeze::Style::ngPaintCard(QPainter *painter, const QRectF &rect, const QPalette &palette) const
{
    if (_helper->isAurora()) {
        _helper->renderAuroraPageCard(painter, rect, palette, false); // (a Qt Quick item cannot paint out of itself: no shadow)
    }
}

QColor Breeze::Style::ngMenuSelectionColour() const
{
    return _helper->isAurora() ? _helper->auroraSelection(QApplication::palette(), 0.0) : _helper->alphaColor(QApplication::palette().color(QPalette::Highlight), 0.26);
}

QColor Breeze::Style::ngMenuSelectionTextColour() const
{
    return _helper->isAurora() ? _helper->auroraSelectionText(QApplication::palette()) : QApplication::palette().color(QPalette::WindowText);
}

QColor Breeze::Style::ngMenuSheetColour() const
{
    QColor sheet = _helper->menuSheet(QApplication::palette(), true, nullptr, true);
    sheet.setAlpha(255); // (a menu of Qt Quick is an item of its window, with no blur of its own behind it)
    return sheet;
}

void Breeze::Style::ngPaintJoinedSheet(QPainter *painter, const QRectF &rect, QWidget *button) const
{
    // the colour the button was told when its menu opened (see eventFilterNgMenu); before that, or for a button
    // nobody told, the one a joined menu would have now
    QColor sheet = button ? button->property("_breeze_ng_joined_bg").value<QColor>() : QColor();
    if (!sheet.isValid()) {
        // (the application's palette: a button drawn by a style sheet has a palette of its own making, and the sheet
        // worked out from it was a see-through pale blue. Solid, as a joined menu's)
        sheet = _helper->menuSheet(QApplication::palette(), true, nullptr, true);
        sheet.setAlpha(255);
    }
    painter->fillRect(rect, sheet);
    QPainterPath shape;
    shape.addRect(rect);
    _helper->joinedGrain(painter, shape);
}

void Breeze::Style::ngPaintSideCardEdges(QPainter *painter, const QRectF &rect, const QPalette &palette, int edges) const
{
    _helper->renderAuroraSideCard(painter, rect, palette, _helper->sidebarFlush() ? Qt::Edges(edges) : Qt::Edges());
}
