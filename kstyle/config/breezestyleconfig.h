/*
 * SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
 * SPDX-FileCopyrightText: 2026 Morzilla
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <QProcess>
#include <QPointer>
#include <QAbstractButton>
#include <QList>
#include <QPushButton>
#include <QStringList>
#include <QWidget>

class QCheckBox;
class QLabel;
class QListWidget;
class QSlider;
class QStackedWidget;
class QVBoxLayout;

namespace Breeze
{
class NgChoice;
class NgOpacityPreview;
class NgLightsPreview;
class NgEffectCard;

//* Breeze NG: the settings of the style, in pages (look, glass, lights and colour, controls, sidebars and views,
//* windows, program start, desktop, about)
class StyleConfig : public QWidget
{
    Q_OBJECT

public:
    //* constructor
    explicit StyleConfig(QWidget *);

    //* destructor
    ~StyleConfig() override;

Q_SIGNALS:

    //* emitted whenever one option is changed.
    void changed(bool);

public Q_SLOTS:

    //* load setup from config data
    void load();

    //* save current state
    void save();

    //* restore all default values
    void defaults();

    //* reset to saved configuration
    void reset();

protected:
    void showEvent(QShowEvent *event) override;

protected Q_SLOTS:

    //* update modified state when option is checked/unchecked
    void updateChanged();

private:
    QWidget *pageLook();
    QWidget *pageGlass();
    QWidget *pageLights();
    QWidget *pageControls();
    QWidget *pageViews();
    QWidget *pageWindows();
    QWidget *pageLaunch();
    QWidget *pageDesktop();
    QWidget *pageAbout();
    void refreshEffects();
    int animationIndex() const;

    // the pieces the pages are made of: a row with a label, a description and a control, which tells of its changes
    QWidget *row(QVBoxLayout *section, const QString &label, const QString &description, QWidget *control, const QString &tip = QString());
    QCheckBox *toggle(QVBoxLayout *section, const QString &label, const QString &description = QString(), const QString &tip = QString());
    QSlider *sliderIn(QVBoxLayout *section, const QString &label, const QString &description, int minimum, int maximum, QLabel **value, const QString &tip = QString());
    NgChoice *segment(QVBoxLayout *section, const QString &label, const QString &description, const QStringList &options, const QString &tip = QString());
    void watch(QCheckBox *control);
    void watch(QSlider *control);
    void watch(NgChoice *control);

    // the look chosen in the tiles (Aurora Airy is Aurora on a lighter glass)
    int chosenLook() const;
    bool auroraChosen() const;
    bool glassChosen() const;

    // What is not among the style's own settings (StyleConfigData): the decoration's blurred area and title tone, NG
    // Launch, the options of the window decoration. As a list of values, in the order of the enumeration in the .cpp:
    // as the page shows them, and shown from a list (the saved ones, the defaults).
    QStringList extraShown() const;
    void showExtra(const QStringList &values);
    void addExcluded(const QString &program);
    void refreshPlaces();

    QListWidget *m_nav = nullptr;
    QPushButton *m_applyButton = nullptr; // added to System Settings' dialog, see showEvent()
    QStackedWidget *m_pages = nullptr;
    int m_desktopIndex = -1; // the page with the effects' cards
    bool m_built = false; // every page is there (a control may tell of a change before)

    // look
    NgChoice *m_look = nullptr; // Soft, Glass, Aurora, Aurora Airy
    QWidget *m_secondGroup = nullptr; // the second colour: Aurora's
    QCheckBox *m_applyDecoration = nullptr;
    QCheckBox *m_applyColours = nullptr;
    NgChoice *m_auroraAccentRight = nullptr; // the accent's light on the left (0) or on the right (1)
    QCheckBox *m_iconAccent = nullptr; // the one-colour icon themes (Aurora Pieno, Aurora Velo) tinged by the accent
    bool m_savedIconAccent = false;
    NgChoice *m_iconRound = nullptr; // the corners of the NeoLine and Aurora icons: as drawn, or one of three steps rounder
    QLabel *m_iconRoundNote = nullptr;
    int m_savedIconRound = 0;
    bool m_roundStale = false; // the last writing failed for some

    // glass
    NgOpacityPreview *m_preview = nullptr;
    QSlider *m_windowOpacity = nullptr; // Glass's windows; Aurora's are m_auroraBody: one row shows the look's own
    QSlider *m_auroraBody = nullptr;
    QSlider *m_auroraSidebar = nullptr;
    QSlider *m_menuOpacity = nullptr;
    QSlider *m_auroraPlasmaPanel = nullptr;
    QSlider *m_plasmaPanelDesktop = nullptr; // the same setting once more, on the Desktop page
    QSlider *m_blurStrength = nullptr; // KWin's
    NgChoice *m_decorationBlur = nullptr; // [Common] DecorationBlur: frame, full, off
    NgChoice *m_textShadow = nullptr; // a soft shadow around text on glass (never, low contrast, always)
    QSlider *m_auroraPanel = nullptr; // the two veils
    QSlider *m_auroraButton = nullptr;
    QLabel *m_windowOpacityValue = nullptr;
    QLabel *m_auroraBodyValue = nullptr;
    QLabel *m_auroraSidebarValue = nullptr;
    QLabel *m_menuOpacityValue = nullptr;
    QLabel *m_auroraPlasmaPanelValue = nullptr;
    QLabel *m_plasmaPanelDesktopValue = nullptr;
    QLabel *m_blurStrengthValue = nullptr;
    QLabel *m_auroraPanelValue = nullptr;
    QLabel *m_auroraButtonValue = nullptr;
    QList<QWidget *> m_auroraOnly; // rows that mean something only in Aurora
    QList<QWidget *> m_glassOnly; // and only on glass (Glass and Aurora)

    // lights and colour
    NgLightsPreview *m_lightsPreview = nullptr;
    QWidget *m_auroraGroup = nullptr; // Aurora's lights
    QCheckBox *m_auroraCorners = nullptr; // the coloured lights in the window's corners
    QSlider *m_auroraLights = nullptr;
    QSlider *m_auroraAccentStrength = nullptr; // the accent's lights and the second light, each on its own
    QSlider *m_auroraSecondStrength = nullptr;
    QSlider *m_auroraGrain = nullptr;
    QSlider *m_auroraThickness = nullptr;
    QCheckBox *m_auroraDim = nullptr;
    QCheckBox *m_accentTint = nullptr; // text and light surfaces tinged by the accent (every look)
    QCheckBox *m_auroraFull = nullptr;
    QSlider *m_auroraMenuAccent = nullptr; // how much of the accent in the menus' sheet
    NgChoice *m_accentText = nullptr; // titles in the accent (AccentText, every look)
    NgChoice *m_auroraRing = nullptr;
    QLabel *m_auroraLightsValue = nullptr;
    QLabel *m_auroraAccentStrengthValue = nullptr;
    QLabel *m_auroraSecondStrengthValue = nullptr;
    QLabel *m_auroraGrainValue = nullptr;
    QLabel *m_auroraThicknessValue = nullptr;
    QLabel *m_auroraMenuAccentValue = nullptr;
    int m_savedAuroraGrain = 30;
    int m_savedAuroraThickness = 0;
    int m_savedAuroraBody = 52;
    int m_savedAuroraLights = 100;
    int m_savedAccentStrength = 100, m_savedSecondStrength = 100;

    // an accent picked in the page shows at once but is a trial until Apply (see dropTrial)
    void dropTrial(bool leaving);
    void tryAccent(const QString &accent);
    QProcess *applyAccent(const QString &accent);
    void settleAccent();
    bool m_accentTried = false;
    QString m_triedAccent; // the accent on trial (#rrggbb; empty: the scheme's own)
    QString m_savedAccent, m_savedSecond; // the accent set (empty: the scheme's own) and the second colour, as last applied
    QPointer<QProcess> m_accentProcess; // the tool that is writing an accent, or wrote the last one
    bool m_bodyAuto = true, m_sidebarAuto = true; // the window's and the sidebar's opacity left at the scheme's preset
    bool m_iconsStale = false; // the icons' tinge could not be written: Apply tries again
    QString m_auroraSecond; // the second light's colour (#rrggbb), empty: next to the accent
    QList<QAbstractButton *> m_auroraSecondButtons;

    // controls
    NgChoice *m_focusGlow = nullptr; // a glow inside (0) or a thin outline (1)
    QCheckBox *m_viewFocus = nullptr;
    NgChoice *m_menuJoin = nullptr; // joined to the button (0) or apart (1)
    QCheckBox *m_strongFocus = nullptr;
    QCheckBox *m_animations = nullptr;
    NgChoice *m_animationSpeed = nullptr;
    QCheckBox *m_transitions = nullptr;
    NgChoice *m_mnemonics = nullptr;
    NgChoice *m_scrollTop = nullptr;
    NgChoice *m_scrollBottom = nullptr;
    QCheckBox *m_centeredTabs = nullptr;
    QCheckBox *m_tickMarks = nullptr;
    NgChoice *m_sliderStyle = nullptr; // [Style] SliderStyle: 0 full, 1 small, 2 slim sliders
    QCheckBox *m_toolbarSeparators = nullptr;

    // sidebars and views
    NgChoice *m_sidebarTiles = nullptr; // the two switches under them, as pictures
    QCheckBox *m_sidebarCompact = nullptr; // compact rows in every application's sidebar
    QCheckBox *m_sidebarFlush = nullptr; // Aurora: the sidebars' card against the window's edges
    QCheckBox *m_dockFrame = nullptr;
    QCheckBox *m_sideFrame = nullptr;
    QCheckBox *m_branchLines = nullptr;
    QCheckBox *m_splitterProxy = nullptr;

    // windows
    NgChoice *m_titleTone = nullptr; // [Common] TitleTone: the bar continues the window (0) or is the theme's (1)
    NgChoice *m_titleAlignment = nullptr; // the window decoration's own options
    NgChoice *m_buttonSize = nullptr;
    QCheckBox *m_outlineClose = nullptr;
    QCheckBox *m_backgroundGradient = nullptr;
    NgChoice *m_shadowSize = nullptr;
    QSlider *m_shadowStrength = nullptr;
    QLabel *m_shadowStrengthValue = nullptr;
    QCheckBox *m_outline = nullptr;
    QCheckBox *m_roundedCorners = nullptr;
    QCheckBox *m_borderMaximized = nullptr;
    NgChoice *m_edgeLightKind = nullptr; // NG Edge Light (KWin's effect): off, still, animated
    bool m_edgeLightAnimatedKept = true; // (the animation as saved, kept while the glow is off)
    QCheckBox *m_edgeLightPulse = nullptr;
    QSlider *m_edgeLightStrength = nullptr;
    QLabel *m_edgeLightStrengthValue = nullptr;
    QSlider *m_edgeLightSoftness = nullptr;
    QLabel *m_edgeLightSoftnessValue = nullptr;
    NgChoice *m_edgeLightColours = nullptr; // accent, window
    NgChoice *m_panelCorners = nullptr; // Aurora's Plasma panel: 14, 9 or 6 px corners (AuroraPanelCorners)
    NgChoice *m_drag = nullptr;

    // program start (NG Launch)
    NgChoice *m_launchFeedback = nullptr; // pre-screen, bouncing icon, nothing
    QList<QWidget *> m_launchPrescreen; // what is about the pre-screen only
    NgChoice *m_launchKind = nullptr; // skeleton, the program's screen, tile, from the panel, outline, discreet
    NgChoice *m_launchStyle = nullptr; // what moves on it: gleam, breath, build-up, line, wave, living Aurora, still
    QWidget *m_launchStyleSection = nullptr; // (not for the discreet kind, which has no window)
    QSlider *m_launchDelay = nullptr;
    QLabel *m_launchDelayValue = nullptr;
    NgChoice *m_launchDissolve = nullptr;
    QCheckBox *m_launchRemember = nullptr;
    QCheckBox *m_launchWait = nullptr;
    QCheckBox *m_launchZoom = nullptr;
    QListWidget *m_launchExclude = nullptr;
    QLabel *m_placesCount = nullptr;
    QPushButton *m_placesForget = nullptr;

    // desktop
    QCheckBox *m_auroraFloatingPanel = nullptr;
    QList<NgEffectCard *> m_effectCards;

    bool m_loading = false;
};

}
