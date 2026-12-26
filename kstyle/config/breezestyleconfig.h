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
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QSlider;
class QFormLayout;
class QStackedWidget;

namespace Breeze
{
class NgLookTile;
class NgOpacityPreview;
class NgEffectCard;

//* Breeze NG: the settings of the style, in pages (look, transparency, controls, windows, KWin effects, about)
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
    QWidget *pageTransparency();
    QWidget *pageAurora();
    QWidget *pageControls();
    QWidget *pageWindows();
    QWidget *pageEffects();
    QWidget *pageAbout();
    void refreshEffects();
    int animationIndex() const;

    QListWidget *m_nav = nullptr;
    QPushButton *m_applyButton = nullptr; // added to System Settings' dialog, see showEvent()
    QStackedWidget *m_pages = nullptr;

    // look
    NgLookTile *m_soft = nullptr;
    NgLookTile *m_glass = nullptr;
    NgLookTile *m_aurora = nullptr;
    QCheckBox *m_applyDecoration = nullptr;
    QCheckBox *m_applyColours = nullptr;

    // transparency
    NgOpacityPreview *m_preview = nullptr;
    QFormLayout *m_transparencyForm = nullptr; // its opacity rows follow the look chosen
    QSlider *m_auroraSidebar = nullptr;
    QLabel *m_auroraSidebarValue = nullptr;
    QComboBox *m_textShadow = nullptr; // Breeze NG: a soft shadow around text on glass (never, low contrast, always)
    QSlider *m_windowOpacity = nullptr;
    QSlider *m_menuOpacity = nullptr;
    QLabel *m_windowOpacityValue = nullptr;
    QLabel *m_menuOpacityValue = nullptr;
    // Aurora: body, panels, buttons, lights, and KWin's blur strength
    QSlider *m_auroraBody = nullptr;
    QSlider *m_auroraPanel = nullptr;
    QSlider *m_auroraButton = nullptr;
    QSlider *m_auroraLights = nullptr;
    QSlider *m_auroraAccentStrength = nullptr; // the accent's lights and the second light, each on its own
    QSlider *m_auroraSecondStrength = nullptr;
    QSlider *m_auroraMenuAccent = nullptr; // how much of the accent in the menus' sheet
    QLabel *m_auroraMenuAccentValue = nullptr;
    QSlider *m_blurStrength = nullptr;
    QSlider *m_auroraGrain = nullptr;
    QLabel *m_auroraGrainValue = nullptr;
    QCheckBox *m_auroraFloatingPanel = nullptr;
    QComboBox *m_auroraRing = nullptr;
    QSlider *m_auroraPlasmaPanel = nullptr;
    QLabel *m_auroraPlasmaPanelValue = nullptr;
    int m_savedAuroraGrain = 30;
    QLabel *m_auroraBodyValue = nullptr;
    QLabel *m_auroraPanelValue = nullptr;
    QLabel *m_auroraButtonValue = nullptr;
    QLabel *m_auroraLightsValue = nullptr;
    QLabel *m_auroraAccentStrengthValue = nullptr;
    QLabel *m_auroraSecondStrengthValue = nullptr;
    QLabel *m_blurStrengthValue = nullptr;
    QWidget *m_auroraGroup = nullptr;
    int m_savedAuroraBody = 52;
    QCheckBox *m_auroraLight = nullptr;
    QCheckBox *m_auroraDim = nullptr;
    QCheckBox *m_auroraFull = nullptr;
    QCheckBox *m_accentTint = nullptr; // Breeze NG: text and Aurora's light surfaces tinged by the accent
    QComboBox *m_accentText = nullptr; // Breeze NG: titles and labels in the accent (AccentText)
    QCheckBox *m_sidebarFlush = nullptr; // Breeze NG Aurora: the sidebars' card against the window's edges
    QCheckBox *m_sidebarCompact = nullptr; // Breeze NG: compact rows in every application's sidebar
    QCheckBox *m_auroraCorners = nullptr; // Breeze NG Aurora: the coloured lights in the window's corners
    QCheckBox *m_auroraAccentRight = nullptr; // the accent's light on the right, the second on the left
    QCheckBox *m_iconAccent = nullptr; // the one-colour icon themes (Aurora Pieno, Aurora Velo) tinged by the accent
    bool m_savedIconAccent = false;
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
    int m_savedAuroraLights = 100;
    int m_savedAccentStrength = 100, m_savedSecondStrength = 100;

    // controls and animations
    QCheckBox *m_animations = nullptr;
    QSlider *m_animationSpeed = nullptr;
    QLabel *m_animationSpeedValue = nullptr;
    QCheckBox *m_transitions = nullptr;
    QComboBox *m_mnemonics = nullptr;
    QComboBox *m_scrollTop = nullptr;
    QComboBox *m_scrollBottom = nullptr;
    QCheckBox *m_centeredTabs = nullptr;
    QCheckBox *m_tickMarks = nullptr;
    QCheckBox *m_focusGlow = nullptr;
    QCheckBox *m_menuJoin = nullptr;
    QCheckBox *m_viewFocus = nullptr;
    QCheckBox *m_toolbarSeparators = nullptr;

    // windows
    QComboBox *m_drag = nullptr;
    QComboBox *m_shadowSize = nullptr;
    QSlider *m_shadowStrength = nullptr;
    QLabel *m_shadowStrengthValue = nullptr;
    QCheckBox *m_dockFrame = nullptr;
    QCheckBox *m_sideFrame = nullptr;
    QCheckBox *m_branchLines = nullptr;
    QCheckBox *m_strongFocus = nullptr;
    QCheckBox *m_splitterProxy = nullptr;

    // KWin effects
    NgEffectCard *m_blurCard = nullptr;
    NgEffectCard *m_cornersCard = nullptr;

    bool m_loading = false;
};

}
