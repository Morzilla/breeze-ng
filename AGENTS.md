# AGENTS.md

Guidance for coding agents (and people) working on Breeze NG.

## What this is

Breeze NG is a fork of KDE's Breeze (the widget style and the KWin window decoration, Qt 6) with three looks:
**Soft**, **Glass** and **Aurora Glass**, each with a dark and a light colour scheme. It installs next to the stock
Breeze under its own names (style `BreezeNG`, decoration `org.kde.breezeng`) and leaves Breeze untouched. It is part
of the NG desktop with [Dolphin NG](https://github.com/Morzilla/dolphin-ng), Dialog NG and the NeoLine icons, and
this repository also holds the NG desktop's installers. What the user sees is described in `NG.md`.

The development branch is `ng`. Upstream is Breeze from invent.kde.org.

## Layout

```
kstyle/                     the widget style
├── breezestyle.cpp         drawing of every control, polish rules, event filters
├── breezeownglass.cpp      Aurora with the system's Qt: the glass under Qt Quick views
├── breezehelper.cpp        colours and shapes: the looks, Aurora's veils, lights and selections, glass layers
└── config/                 the settings window (breezengrc; Look, Glass, Lights and colour, Controls, Sidebars and views, Windows, Program start, Desktop, About)
kdecoration/                the KWin window decoration (title bar, buttons, Aurora's lights behind the window)
ng/
├── breeze-ng               build, env, use soft|glass|aurora, relogin, status (see its header)
├── kirigami-platform/      Aurora for Qt Quick applications: Kirigami's platform plugin (see its README)
├── launch/                 the first NG Launch, history only: the effect is in github.com/Morzilla/kwin-ng (see its README)
├── install-desktop.sh      the NG desktop installer (into the home folder), install-gui.py its graphical front
├── install-system.sh       the same, system-wide under /opt/ng
├── look-and-feel/          the global themes (one per look and colour scheme)
├── plasma-style/           builds the Plasma styles from Plasma's default one
└── color-schemes/          BreezeNG.colors (dark) and BreezeNGLight.colors
packaging/breeze-ng.spec    the Fedora package (COPR morzilla/desktop-ng)
```

Code changed or added in Breeze's files is marked with a `Breeze NG` comment.

## Build and run

```sh
ng/breeze-ng build          # build and install into ~/.local/breeze-ng, Kirigami plugin included
ng/breeze-ng env            # once: put the plugins in the session's path (next login)
ng/breeze-ng use aurora     # select a look: soft, glass or aurora
ng/breeze-ng relogin        # says whether KWin needs a new login to show the current decoration
```

KWin loads the decoration once per session: a rebuilt decoration shows only after logging out and in, and a running
`plasmashell` keeps the Kirigami plugin it loaded. Applications started after a build get the new style.
`BREEZE_NG_DEBUG_QUICK=1` (or `2`) makes the Kirigami plugin log what it does to a Qt Quick window.

### Glass and the compositor's blur

Glass and Aurora windows are translucent sheets that rely on KWin's blur behind them (the stock Blur effect or a
replacement such as Better Blur, which announce the same protocol). KWin announces it only once an application's event
loop has turned: asked while the first window is polished, `KWindowEffects::isEffectAvailable` says no. So windows are
made glass as soon as they are polished, and 1.5 s after the first window the style checks once per application;
without blur it sets `Helper::setBareGlass()` and the application property `_breeze_ng_bare_glass`, and the sheet
(`Helper::windowSheetAlpha()`) is painted solid. The property is read too, since an application may hold more than one
instance of the style (Dolphin NG puts a proxy style on its window) and may lay glass of its own.
`BREEZE_NG_DEBUG_BLUR=1` prints what the check found; `BREEZE_NG_ASSUME_BLUR=1` skips it.

Text on glass can get a shadow (`TextShadow`: Never, LowContrast, Always; `Helper::textShadow()`), drawn in
`drawItemText` and, for icons, `drawItemPixmap`: copies of the text in the opposite tone, mostly below it. LowContrast
reckons the worst case (a white window behind light text, a black one behind dark text, through the sheet's colour
and opacity) against 4.5:1: what is behind a window cannot be seen. KWin 6.8 offers no background contrast (the
protocol is not announced), so the shadow is the way to keep text readable. Dolphin NG reads the same setting for the
text it draws itself: keep the two in step. In Qt Quick windows (Aurora) the Kirigami plugin sets QtQuick's own
`Text.Raised` with a `styleColor` on every `QQuickText` (`textShadows()` in ng/kirigami-platform/plugin.cpp), with
the same choice and reckoning; `BREEZE_NG_QUICK_NO_SHADOW=1` switches it off for one application.

### Qt Quick views inside windows of widgets, and the system's Qt

Qt adds the opacity of a see-through view (`QQuickWidget`: System Settings' pages and sidebar, Info Center) to the
window's instead of blending it over, so what such a view painted see-through came out grey and too solid. In Aurora the
view therefore has nothing under it and paints its own piece of the glass: `GlassUnder` (ng/kirigami-platform/plugin.cpp),
an item at the very bottom of the view, shows the picture that `OwnGlass` (kstyle/breezeownglass.cpp, through
`Style::ngGlassUnder`) makes by rendering the widgets under the view, and `OwnGlass` watches them for changes. The
picture is made before the view draws its frame, never during it: rendering a widget sends the window's waiting resizes
first, and a second view would begin a frame inside the first (`QQuickRenderControl: Attempted to beginFrame()` in the
log means just that). On the view's offscreen window, `_breeze_ng_glass_right` says that see-through paint comes out
right there (`glassRight()`): cards, rows and text go by it. A view stays stacked on top of the window, grey as before,
with Vulkan, when its program paints under the scene itself, in a window that is not glass, and in the cases of
`OwnGlass::mustStack()`: a see-through widget lying over the view, a graphics effect, a native child window. With a
corrected Qt Gui (`ng/qt-ng`, a developer option of the installers; symbol `ng_qt_glass_blend`) none of this runs. `BREEZE_NG_NO_OWN_GLASS=1` switches it off for one application, `BREEZE_NG_DEBUG_GLASSUNDER=1` logs
each picture and what it cost, and why a view stays on top. The text of these views has no sub-pixel smoothing with any Qt
(`greyView()` in the plugin).

### The settings window

`kstyle/config/breezestyleconfig.cpp` builds the nine pages by hand (`pageLook()` … `pageAbout()`), each in a scroll
area of its own; its texts are in English and Italian side by side (`ngText`), picked by the session's language.
Most options are the style's own (`StyleConfigData`, `kstyle/breeze.kcfg`). A few are kept outside it, as one list
of values (`enum Extra`, `extraSaved()`, `extraSave()`): `[Common] DecorationBlur`, `TitleTone` and `TitleToneFresh`, the group
`[Launch]` that NG Launch reads (`Feedback`, `Kind`, `Style`, `Delay`, `Dissolve`, `RememberPlaces`, `WaitForContent`,
`Exclude`; `Style` replaces the older `Shimmer`, read when there is no `Style` and deleted when the page saves),
and the window decoration's options, saved through the decoration's own settings class. The decoration's
settings module must not be added to `breezeng-settings` as a second module again (`kstyle/config/main.cpp`): it
saved its older values over the Windows page's when both had changes. The look is read from the name of the
decoration's theme when that is one of Breeze NG's, otherwise from `[Common] Variant` and `AuroraAiry`: the style,
the decoration and the settings must agree on that order.

NG Launch and NG Title Tone, the effects those keys are for, are not in this repository:
[kwin-ng](https://github.com/Morzilla/kwin-ng). A change to a key or to its values is a change for both.

## Conventions

- **Rules, not exceptions.** The style serves every application: fix a look with a rule that holds for all of them
  (a kind of widget, a role, a property), not with a check on an application's name.
- **Keep upstream recognisable.** Mark NG code, do not reformat what you do not change.
- **Comments say why**, in plain English sentences. A guard that looks removable says what it prevents.
- **Colours come from the palette.** The accent is the palette's Highlight; never hard-code a blue. A nearly
  colourless accent (saturation under 0.15) must stay neutral: do not lift its saturation.
- **Check every combination you touch**: Soft, Glass, Aurora; dark and light; widget applications and Qt Quick ones
  (System Settings, Discover); the decoration against the window body (they must match at the edge); a theme switched
  while windows are open; and, for glass, KWin's blur effect on and off (`qdbus6 org.kde.KWin /Effects
  org.kde.kwin.Effects.unloadEffect blur`, wait a couple of seconds: KWin withdraws it after a delay).
- **Narrow changes.** Fix what was asked, where the cause is.

## Checking a change

There are no unit tests: a change is checked by building it and looking at windows on screen. Never send synthetic
input to someone's desktop; use a test machine or session. Useful: `ng/demo-controls.py` (a window with the common
controls), `QT_STYLE_OVERRIDE=breeze` or `-style fusion` to compare with another style. Report what you built and
looked at, and what you could not check.

For the settings window: `BREEZE_NG_SETTINGS_PAGE=N` opens it on page N, 0 to 8 in the order of the list (Look,
Glass, Lights and colour, Controls, Sidebars and views, Windows, Program start, Desktop, About);
`BREEZE_NG_SETTINGS_SHOTS=folder` saves a picture of every page, whole, into that folder
(`impostazioni-breeze-<page>.png`) and ends the program, also without a screen (`QT_QPA_PLATFORM=offscreen`), with
`BREEZE_NG_SETTINGS_SHOTS_LOOK=0..3` to choose a variant in the page first (not applied);
`BREEZE_NG_SETTINGS_GEOMETRY=1` logs the sizes of the window's pieces a moment after it opens (a page that does
not fill the window).

## Commits and packages

- Commit on `ng`. The subject says what changed for the user; the body says why, and what was wrong before.
- `packaging/breeze-ng.spec` builds a snapshot: after the code is pushed, set `commit` and `snapdate`
  (`YYYYMMDDHHMM` of that commit) and add a changelog line. Publishing packages and releases is the maintainer's
  decision: ask first.
- The installers download and build from this repository's `ng` branch: a change to them reaches users at once.
  They reset their copy of each part's sources to the last commit of its branch and print the commit they build (with
  a `git pull` that failed, the old copy was built again without a word); keep it that way.
- Keep secrets and personal details out of code, commits and logs.
