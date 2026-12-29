# Breeze NG

<img src="ng/logo.png" width="96" align="right" alt="Breeze NG logo">

A fork of KDE's [Breeze](https://invent.kde.org/plasma/breeze) widget style and window decoration with three looks
that go further than the original: **Soft**, **Glass** and **Aurora Glass**. It installs next to the stock Breeze,
under its own names, and leaves it untouched.

**Fedora 44 and 45: there are ready-made packages on COPR**, no building needed:

```
sudo dnf copr enable morzilla/desktop-ng
sudo dnf install breeze-ng
```

Log out and in again afterwards. The same repository has the rest of the NG desktop: `dolphin-ng`, `kwin-ng`, `settings-ng`, `dialog-ng`, `ng-recent`, `ng-fsevents` and `neoline-icons` ([project page](https://copr.fedorainfracloud.org/coprs/morzilla/desktop-ng/)).

**Kubuntu 26.04: there are packages in a PPA too**:

```
sudo add-apt-repository ppa:mori-daniele/desktop-ng
sudo apt install breeze-ng
```

The same PPA has `breeze-ng`, `dolphin-ng`, `dialog-ng`, `neoline-icons`, `ng-recent` and `ng-fsevents` ([project page](https://launchpad.net/~mori-daniele/+archive/ubuntu/desktop-ng)).

**Try it with the graphical installer: [what it does, step by step](#everything-at-once).** Pick the parts of the NG
desktop (Breeze NG, [Dolphin NG](https://github.com/Morzilla/dolphin-ng), the NeoLine icons, Dialog NG, Recent
Files, [KWin NG](https://github.com/Morzilla/kwin-ng)), pick a look, and watch it build. Everything goes into your home folder, next to the stock applications, and nothing is replaced:

```sh
bash <(curl -fsSL https://raw.githubusercontent.com/Morzilla/breeze-ng/ng/ng/install-gui.sh)
```

| | Soft | Glass |
|---|---|---|
| surfaces | told apart by tone, no outlines at rest | translucent sheets the compositor blurs behind |
| controls | 9 px radii, a tone that fades in on hover and press | the same, with a faint edge and a lit top hairline |
| selection | the accent colour in content views, a tone in side panels | a pale sheet of light |
| windows | opaque, 14 px corners, title on the left, disc buttons | 70 % opaque with blur, same frame |

Both looks share: no separator lines anywhere, menus with padded rounded panels and a light sheet of the accent on
the item under the pointer, tabs that are one sheet with their panel, a neon glow inside fields and buttons that have the focus,
and a menu opened from a button that joins it into one shape.

### Aurora Glass

Glass pushed further: no rims, soft lights in the accent colour behind each window, veils instead of outlines,
pill tabs. It works with the dark and with the light colour scheme (on the light one the glass turns to frost:
white veils, a pale sheet of the accent for what is selected). Two pages of the settings are about it: *Glass* sets
how see-through the glass is, how much the surfaces on it stand out and the blur, *Lights and colour* the lights, the
grain, and whether selections use a light sheet of the accent or the full accent with white text. *Aurora Airy*, a
lighter glass on the dark scheme, is a variant of its own beside Aurora, in the settings as among the global themes.

A window has its look from the first frame: one just opened is painted with the lights of the active window until
it is known whether it has the focus (they used to come up dimmed for a moment, under a title bar already lit), in
widget applications and in Qt Quick ones.

Qt Quick applications built with Kirigami (System Settings' modules, Info Centre, System Monitor, Discover) get the
same glass through a small platform plugin that comes with Breeze NG ([how it works](ng/kirigami-platform/README.md)):
their pages, cards and inline messages are sheets of the same glass, and System Monitor's gauges are drawn as the
style's own rings. Their windows are glass from the first frame too, not a solid dark sheet that turns into glass
a moment later.

Sidebars are alike from one application to the other. Every sidebar drawn as a card follows the *Sidebar* opacity
of the settings (`AuroraSidebarOpacity`), which only Dolphin NG read before: System Settings' sidebar is no longer
the window's own glass beside Dolphin NG's panel. And the selected row of a Qt Quick sidebar inside a window of
widgets (System Settings again) has the colour of the same row in Dolphin NG's sidebar; it came out darker and of
another hue. The selection that slides from one row of a list to the next no longer covers the names it crosses on
the way (it showed in the page list of Breeze NG's settings).

<img src="ng/screenshots/aurora-sidebars.jpg" width="420" alt="System Settings (Italian labels) in Aurora Glass, dark: its sidebar as a card of glass with the selected row in a light sheet of the accent; behind it, the top of a Dolphin NG window">

Plasma follows too. The panel is frosted glass with the same lights (how dense is a setting, and it floats by
default), and its popups, the launcher, the network and volume lists, look like any other Aurora window.

A few things are options of the look:

- **Rings** (dials, gauges): plain, a gradient from the accent to the second light, a glow, or ticks (*Lights and
  colour*).
- **Titles**: the text colour, the accent, or a gradient of the two lights (page titles; also the secondary ones;
  *Lights and colour*).
- **The Plasma panel**: how dense its glass is (*Glass* and *Desktop*), and whether it floats (*Desktop*).

| Dark | Light |
|---|---|
| <img src="ng/screenshots/aurora-controls-dark.png" width="420" alt="The common controls in Aurora Glass, dark"> | <img src="ng/screenshots/aurora-controls-light.png" width="420" alt="The common controls in Aurora Glass, light"> |
| <img src="ng/screenshots/aurora-qtquick-dark.png" width="420" alt="System Monitor (Qt Quick, Kirigami) in Aurora Glass, dark, with ring gauges"> | <img src="ng/screenshots/aurora-qtquick-light.png" width="420" alt="System Monitor (Qt Quick, Kirigami) in Aurora Glass, light, with ring gauges"> |
| <img src="ng/screenshots/aurora-plasma-dark.png" width="420" alt="Plasma's floating panel and launcher in Aurora Glass, dark"> | <img src="ng/screenshots/aurora-plasma-light.png" width="420" alt="Plasma's floating panel and launcher in Aurora Glass, light"> |

### Soft and Glass

![Dolphin NG and, on the right, a small demo window with the common controls in Breeze NG Soft (ng/demo-controls.py)](ng/screenshots/desktop.png)

![Dolphin NG in Breeze NG, its glass sidebar showing the compositor's blur of the desktop](ng/screenshots/dolphin-live-blur.png)

### The global themes

Nine global themes (System Settings › Global Theme) set the widget style, the window decoration, the colours and the
Plasma style together. Each colour scheme has the same name as the themes that use it:

| Global theme | Colour scheme | What it looks like |
|---|---|---|
| Breeze NG Soft | Breeze NG | opaque, dark |
| Breeze NG Soft Light | Breeze NG Light | opaque, light |
| Breeze NG Grey | Breeze NG Grey | opaque, a soft grey ground with white fields and a white sidebar |
| Breeze NG Glass | Breeze NG | see-through, dark |
| Breeze NG Glass Light | Breeze NG Light | see-through, light |
| Breeze NG Aurora | Breeze NG | glass lit by the accent colour, dark |
| Breeze NG Aurora Light | Breeze NG Light | glass lit by the accent colour, light |
| Breeze NG Aurora Airy | Breeze NG | lighter glass on the dark scheme |
| Breeze NG Aurora Code | Breeze NG Code | the dark greys of VS Code |

![Dolphin NG in each of the nine global themes](ng/screenshots/themes.png)

## Part of the NG desktop

- [Dolphin NG](https://github.com/Morzilla/dolphin-ng) – the file manager with cards and drawn rows, groups and filters one click away, quick actions and work in progress shown on the files ([KDE Store](https://store.kde.org/p/2381561/))
- [NeoLine](https://github.com/Morzilla/neoline-icons) – the outline icon theme in the screenshots ([KDE Store](https://store.kde.org/p/2381562/))
- NeoLine Accent Light and Accent Dark – the same outlines in one colour, the accent: deeper for light looks, lighter for dark ones, the system tray included; they take the new colour when an accent is applied in Breeze NG's settings
- [Aurora icons](https://github.com/Morzilla/neoline-icons#aurora-icons-new) – five new icon themes drawn for the Aurora look (Filo, Vetro, Gemma, Pieno, Velo), in the NeoLine repository and in the installer; not in the packages yet
- [Dialog NG](https://github.com/Morzilla/dialog-ng) – the Open/Save window of every KDE app in Dolphin NG's look: drawn rows, a quick preview on hover, filters with their counts, the glass sidebar
- [KWin NG](https://github.com/Morzilla/kwin-ng) – three effects of KWin's (Wayland): *NG Launch*, the pre-screen of a starting program in place of the icon that bounces by the pointer, *NG Title Tone*, which lets Breeze NG's title bar continue the window, and *NG Edge Light*, the light round the window in front; see [below](#kwin-ng-the-pre-screen-and-the-title-tone)
- Breeze NG on the KDE Store: https://store.kde.org/p/2381557/

### KWin NG: the pre-screen and the title tone

NG Launch began in this repository as a program of the session with a script of KWin's (taken out on 2026-12-15: the installer removes it where it finds it).
It is now an effect inside the compositor, and lives with NG Title Tone in a repository of its own,
[kwin-ng](https://github.com/Morzilla/kwin-ng): refer to it for how they work and how they are built.

- **NG Launch**: a moment after a program is started, a pre-screen opens where that program's window was last and as
  large, with the title bar of a real window and the shapes of the kind of program it stands for. When the program's
  window has something to show, the pre-screen dissolves into it. In the Aurora look its sheet is the glass of an
  Aurora window.
- **NG Title Tone**: Breeze NG's title bar takes the colour of the top of the program under it (the settings name
  Slack, VS Code and Elisa as examples), so that the bar continues the window.
- **NG Edge Light**: with the look Aurora a soft light runs round the edge of the window in front.

What they do is set in Breeze NG's settings: the pages [*Program start* and *Windows*](#settings), and a switch for
each on *Desktop*. The installer's part **KWin NG** builds them ([below](#the-graphical-installer)).

<img src="ng/screenshots/launch-prescreen.jpg" width="640" alt="NG Launch's pre-screen of Discover in the Aurora look: a glass window with its title bar, an empty sidebar shape and a grid of empty cards, over a Dolphin NG window and the wallpaper">

## Parts

- `kstyle/` – the widget style, plugin key `BreezeNG`
- `kdecoration/` – the KWin decoration `org.kde.breezeng`, themes `Breeze NG Soft`, `Breeze NG Glass` and `Breeze NG Aurora`
- [`ng/breeze-ng`](ng/breeze-ng) – build, install and switch script
- [`ng/kirigami-platform/`](ng/kirigami-platform/) – Aurora for Qt Quick applications (Kirigami's platform plugin)
- [`ng/look-and-feel/`](ng/look-and-feel/) – the global themes (System Settings › Global Theme), one per look and colour scheme: widget style, window
  decoration, colours and Plasma style together
- [`ng/plasma-style/make-plasma-style.py`](ng/plasma-style/make-plasma-style.py) – builds the Plasma styles `Breeze NG Soft` and
  `Breeze NG Glass` from Plasma's default one: what Plasma draws itself (the panel's popups, the launcher, their buttons,
  lists and fields) in the same tones, radii and rims as the widget style
- [`ng/color-schemes/BreezeNG.colors`](ng/color-schemes/BreezeNG.colors) – the colour scheme both looks were designed on
- [`ng/demo-controls.py`](ng/demo-controls.py) – a small window with the common controls, to see the style at a glance

The installers keep the sources in `~/.local/src/breeze-ng`, so the commands below use that path.

## Settings

System Settings › Appearance › Application Style › Breeze NG › Configure (or `~/.local/src/breeze-ng/ng/breeze-ng settings`) opens the
settings of the style: a list of pages on the left, and on each page titled sections with a line under every option
that says what it does. Choices among looks are tiles with a small picture, and each page scrolls on its own. The
window was rebuilt in December 2026; every option of the old one is still there, on the same keys.

- **Look** – the variant, as four tiles: Soft, Glass, Aurora and Aurora Airy; the accent colour (tried at once on the
  desktop, kept with Apply); in Aurora the second colour and which side the accent's light is on. Choosing a variant
  also applies the Breeze NG window decoration and the BreezeNG colour scheme (each can be left out).
- **Glass** – how see-through each surface is, with a live preview: one row for the windows of Glass and Aurora
  (each variant keeps its own value), the sidebar, menus and tooltips, the Plasma panel; the blur and how much of
  the window decoration is blurred behind (bar and borders, the whole window, none); the veils under the surfaces
  and the controls on Aurora's glass; and the **text shadow**: on glass, text (and the icons beside it) can get a
  soft shadow of the opposite tone, as on macOS, so that it stays readable over a white or black window behind.
  *If the contrast is low* (the default) puts it where the glass is see-through enough for that to happen (an
  application cannot see what is behind its window: the worst case is reckoned from the glass's colour and
  opacity); *Always* and *Never* do what they say. Qt Quick applications in Aurora (System Settings, Discover…) get
  it too, from the Kirigami plugin. Without the compositor's blur, glass windows are painted solid instead.
- **Lights and colour** – Aurora's lights (on or off, their strength, the grain, whether windows in the background
  dim theirs) and how much the accent colours the rest: tinged text and surfaces, selections in the full accent or
  as a light sheet of it, the accent in the menus, page titles, rings.
- **Controls** – the glow inside the focused field or button (or a thin outline), menus joining the button they
  open from, animations and their speed, keyboard shortcut underlines, scroll bar arrows, centred tabs.
- **Sidebars and views** – how sidebars are drawn in every application, not only in Dolphin NG (compact or roomy,
  as a card or against the window's edges, or as each application has them), frames around panels, branch lines in
  trees.
- **Windows** – the title bar (whether it continues the window, which needs NG Title Tone, or always has the theme's
  colour; title alignment, button size), borders and shadows, and where windows can be dragged from. The window
  decoration's options are on this page now: its settings module is no longer a second module of this window, where
  it saved its own, older, values over this page's when both had changes. A button opens it for the per-window
  exceptions and the shadow colour.
- **Program start** – what shows while a program starts: NG Launch's pre-screen, Plasma's bouncing icon, or
  nothing; for the pre-screen, its kind (skeleton, the program's screen, tile, from the panel, outline, discreet)
  and what moves on it (gleam, breath, build-up, line, wave, living Aurora, or nothing), each as a tile with a small
  picture, after how long it shows, how it dissolves into the real window, whether places are remembered and whether the window is waited for until it has drawn its content;
  a list of programs that get no pre-screen, and a button that forgets the remembered places. The pre-screen needs
  NG Launch, an effect of KWin's from [kwin-ng](https://github.com/Morzilla/kwin-ng).
- **Desktop** – the Plasma panel (floating, how dense), and KWin's effects as cards: Better Blur DX, NG Launch,
  NG Title Tone and KDE Rounded Corners, each with whether it is installed, a switch that acts at once, and links
  to how to install it. Rounded Corners is better off: it breaks the windows' outline at the corners (Breeze NG
  rounds the windows itself). At the bottom, *Breeze NG's defaults* and *Back to Breeze*.
- **About**.

**Apply** saves without closing the window (System Settings' own dialog has only OK, Cancel and Defaults: Breeze NG
adds the button). **Defaults** brings back Breeze NG's values on every page; the look you chose stays.

Everything is stored in `breezengrc`. The variant follows the decoration theme chosen in KWin (`Breeze NG Soft`,
`Breeze NG Glass`, `Breeze NG Aurora`, and `Breeze NG Aurora Light` for Aurora Airy), which is what the global
themes and the Look page set. Under another window decoration, `[Common] Variant=Soft|Glass|Aurora` and, beside it,
`[Common] AuroraAiry` are read instead: Aurora Airy used to be only the end of the theme's name, and could not be
kept without Breeze NG's decoration. The new pages write a few keys more: `[Common] DecorationBlur`
(`frame`, `full`, `off`), `TitleTone` and `TitleToneFresh` (the programs whose title bar NG Title Tone always reads anew;
`org.kde.elisa` unless changed), and the group `[Launch]`, which NG Launch reads: `Feedback` (`prescreen`,
`bounce`, `none`), `Kind` (`skeleton`, `splash`, `tile`, `grow`, `outline`, `discreet`), `Style` (`shimmer`,
`pulse`, `build`, `line`, `wave`, `aurora`, `still`; it replaces `Shimmer`, the older key, still read when there is
no `Style`: `Shimmer=false` is `still`), `Delay` (milliseconds, 150 unless changed), `Dissolve` (`instant`, `quick`, `soft`), `Entrance` (`fade`, or `zoom`: the pre-screen grows out of the icon the program was started from),
`RememberPlaces`, `WaitForContent`, `Exclude` (the programs without a pre-screen).

The pictures show the window in Aurora Glass on the dark scheme, with Italian labels (the window is in English or
Italian, like the session).

| Look | Glass |
|---|---|
| <img src="ng/screenshots/settings-look.jpg" width="400" alt="Breeze NG settings, Look: the variants Soft, Glass, Aurora and Aurora Airy as tiles with a small picture, the accent colour and the second colour as rows of swatches"> | <img src="ng/screenshots/settings-glass.jpg" width="400" alt="Breeze NG settings, Glass: a preview with a window and a menu over a gradient, and the opacity sliders of windows (70 %), sidebar (65 %), menus and tooltips (85 %) and the Plasma panel"> |
| **Lights and colour** | **Windows** |
| <img src="ng/screenshots/settings-lights.jpg" width="400" alt="Breeze NG settings, Lights and colour: a preview of Aurora's lights, a switch for the coloured lights in the corners, sliders for their strength and for the grain"> | <img src="ng/screenshots/settings-windows.jpg" width="400" alt="Breeze NG settings, Windows: two tiles for the title bar, one that continues the window and one always in the theme's colour, then title alignment, button size and two switches"> |
| **Program start** | **Desktop** |
| <img src="ng/screenshots/settings-program-start.jpg" width="400" alt="Breeze NG settings, Program start: three tiles, pre-screen, bouncing icon or nothing, and the pre-screen's options (gleam, a delay of 150 ms, how it dissolves, remembered places)"> | <img src="ng/screenshots/settings-desktop.jpg" width="400" alt="Breeze NG settings, Desktop: the Plasma panel (floating, density) and the cards of KWin's effects, here Better Blur DX, NG Launch and NG Title Tone, each marked as not installed, with its switch and two links"> |

## Everything at once

[`ng/install-desktop.sh`](ng/install-desktop.sh) installs the whole desktop this style belongs to: [Dolphin NG](https://github.com/Morzilla/dolphin-ng),
Breeze NG, the [NeoLine icons](https://github.com/Morzilla/neoline-icons), the [NG file dialog](https://github.com/Morzilla/dialog-ng), [Recent Files](https://github.com/Morzilla/ng-recent), [KWin NG](https://github.com/Morzilla/kwin-ng),
[Settings NG](https://github.com/Morzilla/settings-ng), [System Monitor NG](https://github.com/Morzilla/system-monitor-ng), [Menu NG](https://github.com/Morzilla/menu-ng) and [Notify NG](https://github.com/Morzilla/notify-ng), dependencies included. It asks what to
install and whether to switch the desktop to it; `--yes` runs it without questions, `--help` lists the options,
`--licence` prints the notices (the installer is MIT; Breeze NG and Dolphin NG stay GPL).

```
bash <(curl -fsSL https://raw.githubusercontent.com/Morzilla/breeze-ng/ng/ng/install-gui.sh)      # graphical
bash <(curl -fsSL https://raw.githubusercontent.com/Morzilla/breeze-ng/ng/ng/install-desktop.sh)  # in the terminal
```

### The graphical installer

A small wizard in four pages: welcome, what to install, the look, the installation. It is light or dark like your
desktop, and on a small screen its pages scroll while the buttons stay in reach. It needs Python with PyQt6 or
PySide6 and offers to install them; without them it falls back to the terminal one.

| Welcome (dark desktop) | Welcome (light desktop) |
|---|---|
| <img src="ng/screenshots/installer-welcome.png" width="420" alt="The installer's first page on a dark desktop: a gallery of what gets installed, and three things worth knowing"> | <img src="ng/screenshots/installer-welcome-light.png" width="420" alt="The same page on a light desktop, the gallery on the Recent Files picture"> |

The first page shows what you are about to install, in a gallery that moves by itself (a click on either half of the
picture, the dots or the wheel move it by hand), and says the three things that matter: everything goes into your
home folder, you choose the parts, and **Uninstall** on this same page takes it all away again.

| What to install | With the service ticked |
|---|---|
| <img src="ng/screenshots/installer-parts.png" width="420" alt="The parts as tiles, each with a drawing, a tick box and what kind of thing it is"> | <img src="ng/screenshots/installer-service.png" width="420" alt="The same page with the real-time service ticked: a panel says what is being switched on"> |

Each part is a tile with a tick box. The small labels say where it goes (*in your home*, *system-wide*), whether it is
somebody else's project (*third party*, with links to it), and which ones are *recommended*. The line beside the
buttons counts what goes into the home folder, what goes into the system, and how many times the password will be
asked. With nothing ticked there is no going on.

| Part | What it is | Where it goes | Ticked at the start |
|---|---|---|---|
| **Dolphin NG** | The file manager: cards, quick actions, previews ([repository](https://github.com/Morzilla/dolphin-ng)) | `~/.local/dolphin-ng`, beside the distribution's Dolphin | yes |
| **Breeze NG** | The style of the controls and of the windows: Soft, Glass, Aurora Glass | `~/.local/breeze-ng` | yes (recommended) |
| **NeoLine icons** | Icon themes: NeoLine in three variants, and the five Aurora themes (Filo, Vetro, Gemma, Pieno, Velo) ([repository](https://github.com/Morzilla/neoline-icons)) | `~/.local/share/icons` | yes |
| **Dialog NG** | The Open/Save window of every KDE application ([repository](https://github.com/Morzilla/dialog-ng)); builds one KIO library | `~/.local/dialog-ng` | yes |
| **Recent Files** | What happened to your files, and with which application, shown by Dolphin NG and Dialog NG ([repository](https://github.com/Morzilla/ng-recent)) | `~/.local/ng-recent` | yes |
| **KWin NG** | Three effects of KWin's: NG Launch, a starting program shows the shape of its window at once, NG Title Tone, title bars continue the window, and NG Edge Light, a light round the window in front ([repository](https://github.com/Morzilla/kwin-ng)). Plasma 6.8 or later, Wayland sessions only: elsewhere the tile is off | `~/.local/kwin-ng`, and one file in `~/.config/plasma-workspace/env` | yes |
| **Settings NG** | System Settings reorganised: nine categories, a home page and redrawn pages ([repository](https://github.com/Morzilla/settings-ng)). Plasma 6.8 or later: elsewhere the tile is off | `~/.local/settings-ng`, beside System Settings | yes |
| **System Monitor NG** | What is using the computer, app by app; close it or slow it down ([repository](https://github.com/Morzilla/system-monitor-ng)). Not the system's own processes: [why](#settings-ng-and-system-monitor-ng) | `~/.local/system-monitor-ng`, beside KDE's System Monitor | yes |
| **Menu NG** | An application menu for the panel: pinned programs, last files, plain groups, one search ([repository](https://github.com/Morzilla/menu-ng)). KDE Frameworks 6.33 or later: elsewhere the tile is off | `~/.local/menu-ng`, beside KDE's application menu | yes |
| **Notify NG** | A bell for the panel: notifications, jobs and their history in a column at the side of the screen ([repository](https://github.com/Morzilla/notify-ng)). Plasma 6.8 or later: elsewhere the tile is off | `~/.local/notify-ng`, one file in `~/.config/plasma-workspace/env` and one in `~/.local/share/dbus-1/services` | yes |
| **In real time** | A system service that sees what changes anywhere in the home folder, also with every program closed ([repository](https://github.com/Morzilla/ng-fsevents)). It needs Recent Files | outside the home folder, as root: asks for the password a second time | no |
| **Blur** | [Better Blur DX](https://github.com/xarblu/kwin-effects-better-blur-dx), the KWin effect the screenshots rely on. A third-party project | system-wide | no (recommended) |
| **Transcription** | Speech to text, offline, for Dolphin NG's "Transcribe": [whisper.cpp](https://github.com/ggml-org/whisper.cpp) and a 550 MB speech model. Third-party projects | `~/.local/src`, `~/.local/share/ng-transcribe` | no |

**Developer options** are a group of their own at the end of the page, closed, with a *DEV* badge. It opens by itself where
one of them is installed. In the terminal they are in the list only with `--dev`, or when they are installed, marked
`[dev]`; `--only qt` works in any case. Nothing ticks them for you, and none is needed for the normal look.

| Developer option | What it is | Where it goes | Ticked at the start |
|---|---|---|---|
| **Corrected Qt** | Your distribution's own Qt with two corrections for see-through windows, for developers and for trying the rare cases: [when it helps, and how it works](#the-corrected-qt-a-developer-option). Qt 6.10 to 6.12; a quarter of an hour or more, and 3 GB | `~/.local/qt-ng` | no |

**In real time** is the one part of ours that is not in your home folder, so the installer says what you are
switching on before you go on: it adds lines such as "Modified with GIMP" and "Downloaded with Firefox" to Recent
Files; it sees the *names* of the files that change, never what is in them; its journal lasts 14 days and each user
gets only their own; it runs all the time, as administrator. Without it Recent Files works all the same, from the
dates of the files. It is offered only where it can work: the installer looks at the kernel (fanotify, Linux 5.13 or
later) and at the filesystem of the home folder (the overlay of live systems, network and FUSE filesystems cannot be
watched as a whole), and where it cannot work the tile is off and says why.

| Choose a look |
|---|
| <img src="ng/screenshots/installer-look.png" width="420" alt="The third page: four looks (Classic, Soft, Glass, Aurora Glass) and the row of icon themes"> |

The third page picks a starting point, Classic, Soft, Glass or Aurora Glass, and the icons. The icon themes stand
in a row that scrolls sideways (three NeoLine variants and five Aurora themes: Filo, Vetro, Gemma, Pieno, Velo): tick
one or more to install them, click a card to see a larger sample of its theme under the row, then choose which of
the ticked ones to use. The one-colour themes, Pieno and Velo, can take a tinge of the accent colour. As for the look,
every detail can be changed later from the settings. The desktop is switched to it at the end only if you tick the
box under the icons. The last page shows the progress, with the full log behind "Show details"; if a part fails the
others go on, and a button opens a report already filled in with your versions and the end of the log.

To remove it, press **Uninstall** on the wizard's first page: every installed part is ticked, untick what you want to keep. In the terminal, `--uninstall` removes everything and `--uninstall --only kwin,recent` only those parts (`dolphin`, `breeze`, `icons`, `dialog`, `recent`, `kwin`, `settings`, `monitor`, `menu`, `notify`, `fsevents`, `transcribe` and the developer option `qt`; `launch`, the name of the part `kwin` until December 2026, is still understood).
It deletes what the parts put in your home folder (programs, themes, icons, the file dialog, Recent Files, KWin NG's
effects, Settings NG, System Monitor NG, Menu NG, Notify NG, the corrected Qt, sources and logs) and switches the desktop back to Breeze; your settings files stay. The real-time service is removed as
root, with its journal. The two KWin effects are system files: it prints the command that removes them.

Tested from a fresh install, as a normal user with sudo, in November 2026, with the parts it picked by default then
(Dolphin NG, Breeze NG, NeoLine, Dialog NG): Fedora 44, Arch, openSUSE Tumbleweed, Debian sid and Ubuntu 26.10 all
build, install, and open the wizard. Recent Files and the real-time service were added later and tried on Kubuntu
26.04 (install, start, uninstall). On Debian and Ubuntu it switches on the source repositories (deb-src) to read
the build dependencies of Breeze and KIO, and says so. They need KDE Frameworks 6.23 or newer, so older releases
(Debian stable, Ubuntu LTS) cannot build them yet. On Fedora, when `dnf builddep` fails (on a remix, Ultramarine
45, it installed nothing: it reads the distribution's source packages), the same dependencies are asked for by
what CMake looks for, as `cmake(…)` names, which need the ordinary repositories only.

**KWin NG** (the part was called `launch`, "Launch screen", and installed the first NG Launch: a program of the
session with a script and an effect of KWin's in JavaScript) fetches [kwin-ng](https://github.com/Morzilla/kwin-ng),
builds NG Launch, NG Title Tone and NG Edge Light against the KWin that is installed, puts them into `~/.local/kwin-ng`
and switches them on. KWin finds them, from the next login, through a small script, `~/.config/plasma-workspace/env/kwin-ng.sh`,
which leaves them out when KWin is no longer the version they were built for: after an update of Plasma, run the
installer again with `--only kwin`. Installing it takes the first NG Launch away. Tried on Fedora 45 with KWin
6.8.4: `--only kwin` builds, installs and enables both; the session had not been restarted with them when this was
written.

#### Settings NG and System Monitor NG

Both are programs of their own in the menu, beside KDE's, which stay as they are; each is in a folder of its own
(`~/.local/settings-ng`, `~/.local/system-monitor-ng`) and adds its launcher to `~/.local/share/applications`.

**Settings NG** needs Plasma 6.8, Qt 6.11 and KDE Frameworks 6.30 or later: on an older system it is left out, and the
installer says so. The history of the settings that change is a small service of your session, off until you switch it on
in its page *Check-up*; uninstalling stops it and takes it away, and keeps the history itself, in
`~/.local/state/ng-settings`.

**System Monitor NG** shows the system's own processes, but installed this way it has no *Administrator* button to
manage them. That takes a small helper that runs as root, and in your home folder any program you run could change it
and wait for the next time you type the password. So the installer leaves it out. To have it, install the monitor in a
folder that belongs to root, as its [README](https://github.com/Morzilla/system-monitor-ng#building) says.

#### Menu NG

From the next login: right click on the application menu in the panel > *Show Alternatives* > *Menu NG*. KDE's own menu
stays installed and comes back the same way. The installer does not touch the panel, neither to put it there nor to
take it away: before uninstalling it, choose *Application Launcher* again.

#### Notify NG

From the next login: right click on the panel > *Add or Manage Widgets* > *Notify NG*, and drag it to the panel. While its
bell is there it takes the place of Plasma's notifications, bell and popups; taken away, they are back at once. As for the
menu, the installer does not touch the panel: before uninstalling it, remove the bell (*Show Panel Configuration*).

It needs Plasma 6.8, Qt 6.10 and KDE Frameworks 6.30 or later, and it is built for the installed version of Plasma, whose
library of the notifications it uses. After an update of Plasma it is not loaded, and Plasma's notifications are back,
until the installer is run again: `ng/install-desktop.sh --only notify`. The history stays on this computer, in
`~/.local/state/ng-notify`, also after uninstalling.

#### The corrected Qt (a developer option)

Breeze NG looks right with your distribution's own Qt: System Settings, Settings NG and Info Center, whose windows mix
ordinary controls with Qt Quick pages, do not need this part. Qt adds what such a page paints see-through to the window
under it instead of blending it over, which came out grey; Breeze NG now paints the glass under the page itself.

The corrected Qt puts that right in Qt itself, with a small patch; a second one is about windows that turn to glass after
they were made, on Wayland ([ng/qt](ng/qt)). It is for developers, and still helps in a few rare cases, which stay grey
without it:

- see-through widgets lying over a Qt Quick view;
- views under a fade effect;
- programs that paint under the scene themselves (video);
- Vulkan, when it is set by hand.

It stays installed where it is until you remove it, and an update does not build it again unless you ask for it.

[`ng/qt-ng`](ng/qt-ng) builds only the two libraries concerned, Qt Gui and the Wayland client, from the source package
of the very Qt that is installed (from Qt's own release of that version where the package cannot be had: `status` says
which) and with the same features; compares them with the system's (name, symbols, features), tries
them with a small program, and only then puts them in `~/.local/qt-ng`. It takes a quarter of an hour or more and 3 GB
while it builds. The session loads them from the next login, and

- only while the installed Qt is the one they were built for: after an update of Qt the system's is used again, until you
  build this part again;
- a login that does not stay up for a minute and a half with them switches them off by itself, and says so;
- by hand: `~/.local/qt-ng/qt-ng off`, `on`, `status`, `remove`; from a text console too (Ctrl+Alt+F3).

One limit: the session's libraries come before those a program brings with it. A program with a Qt 6 of its own (some
downloaded from their maker's site, some in Python) may not start while the correction is on: start it with
`env -u LD_LIBRARY_PATH program`, or switch the correction off.

It is new, tried on a few machines, and off until you tick it.

For every user of the computer instead of only yourself, there is a third script. It builds as you and copies into
the system with sudo: the style and Dolphin NG under `/opt/ng`, icons, colour scheme and global themes under
`/usr/local/share`, and one file in `/etc/xdg/plasma-workspace/env` that tells every Plasma session where the style
is. Nothing of the distribution is overwritten, and `--uninstall` removes it all.

```sh
bash <(curl -fsSL https://raw.githubusercontent.com/Morzilla/breeze-ng/ng/ng/install-system.sh)
```

Both can also install [Better Blur DX](https://github.com/xarblu/kwin-effects-better-blur-dx), the KWin effect the
screenshots rely on for the blur. That part is off unless you tick it: it is an external project, not part of this one.
The installer takes it from a package where there is one, so that it follows the updates of KWin (an effect built on
your machine stops loading at the next KWin update, until it is built again): on Fedora the project's COPR repository
is enabled, on Arch and its relatives the distribution's repositories or the AUR (through `paru` or `yay`) are used.
Where there is no package it is built from its own repository, the way its README describes, and built again each time
the installer runs with that part. KDE Rounded Corners, which the installer offered until 2026-12-01, is no longer
installed, and is switched off where it is on: Breeze NG rounds the windows itself, and the two together broke the
windows' outline at the corners. Either way
Better Blur DX is installed system-wide (the one step outside your home folder). For anything about it, refer to its
repository.

`python3 ~/.local/src/breeze-ng/ng/demo-controls.py` opens the small window of the first screenshot, with the common controls, to see the style at a
glance.

## Build and install

Build dependencies are those of Breeze itself (`sudo dnf builddep breeze`, `sudo apt build-dep breeze`,
`sudo pacman -S --needed base-devel extra-cmake-modules kdecoration kwindowsystem …`). Then, with the sources where
the installers keep them:

```
git clone --branch ng https://github.com/Morzilla/breeze-ng.git ~/.local/src/breeze-ng
~/.local/src/breeze-ng/ng/breeze-ng build        # cmake + install into ~/.local/breeze-ng, plus the global themes
~/.local/src/breeze-ng/ng/breeze-ng env          # QT_PLUGIN_PATH for the session: log out and in once
~/.local/src/breeze-ng/ng/breeze-ng use glass    # or: use soft — style, decoration and colours, applied at once
~/.local/src/breeze-ng/ng/breeze-ng off          # back to Breeze
```

`~/.local/src/breeze-ng/ng/breeze-ng now` applies the plugin path to the running session without logging out (X11: it restarts KWin
and Plasma). Applications already open keep their style until restarted. Choosing a global theme from System
Settings also works: pick *Breeze NG Soft* or *Breeze NG Glass*.

## Limits

Qt Widgets applications take the full look (Dolphin, Kate, Konsole, Okular…). QML applications built with Kirigami
(System Settings, Discover, System Monitor) draw their own pages: in Aurora they get the glass, the lights and the
titles through the platform plugin, in Soft and Glass only the controls. An application that paints its own
background keeps it (Gwenview's view has solid bands). Applications that bundle their own Qt (Telegram) or are not Qt at all cannot use it.

`BREEZE_NG_DEBUG=1` prints a trace of the button-to-menu joining logic.

## What the installers change on your system

- **Build dependencies** are installed with your distribution's package manager. That step asks for root (sudo, or
  pkexec in the graphical installer); besides the two optional system-wide parts below, it is the only one that runs
  as root.
- **Sources** go into `~/.local/src`, and **everything is installed into `~/.local`**, next to the stock Breeze and
  Dolphin, which stay as they are. Nothing of your distribution is overwritten.
- **KWin NG** adds one file for the session, `~/.config/plasma-workspace/env/kwin-ng.sh` (where KWin finds the two
  effects), and switches them on in `kwinrc`. Uninstall removes both.
- **Applying a look** (only if you choose it) changes the widget style, window decoration, colours and icons of your
  session; `~/.local/src/breeze-ng/ng/breeze-ng off` goes back to Breeze.
- **The two optional KWin effects** (off unless you tick them) are an exception: they are built from their own
  repositories and installed system-wide, under `/usr`.
- **The real-time service of Recent Files** (off unless you tick it) is the other: a program under `/usr/local`, a
  systemd unit and a D-Bus policy under `/etc`, and its journal in `/var/lib/ng-fsevents`. Uninstall removes them.
- [`install-system.sh`](ng/install-system.sh) (for every user of the computer) is an exception by design: it copies into `/opt/ng`,
  `/usr/local/share` and one file in `/etc/xdg`, and `--uninstall` removes them.

## Licence

Breeze NG is an independent fork of KDE's [Breeze](https://invent.kde.org/plasma/breeze) and keeps its licences.
Every file states its own in an SPDX header, and the full texts are in [`LICENSES/`](LICENSES/):

| What | Licence |
|---|---|
| The widget style and the window decoration (`kstyle/`, `kdecoration/`), as in Breeze | mostly GPL-2.0-or-later; a few files GPL-2.0-only OR GPL-3.0-only OR a later version accepted by KDE e.V., or MIT, as they came from Breeze |
| The Soft and Glass work, by Morzilla | the licence of the file it is in; new files GPL-2.0-or-later |
| [`ng/breeze-ng`](ng/breeze-ng), the global themes and the colour scheme | GPL-2.0-or-later |
| The installers ([`ng/install-gui.sh`](ng/install-gui.sh), [`install-gui.py`](ng/install-gui.py), [`install-desktop.sh`](ng/install-desktop.sh), [`install-system.sh`](ng/install-system.sh)) | MIT |

The installers build other projects, each under its own licence: Dolphin NG (GPL-2.0-or-later, a fork of Dolphin),
the NeoLine icons (MIT), Dialog NG (LGPL-2.0-or-later, a patch on KDE's KIO), Settings NG (GPL-2.0-or-later, with files
under LGPL-2.0-only and GPL-2.0-only, a fork of System Settings), System Monitor NG, Menu NG and Notify NG (GPL-2.0-or-later, the last with parts of Plasma's own applet under their licences), and, only if you choose them, your distribution's Qt with two patches (LGPL-3.0-only or GPL-2.0-only or GPL-3.0-only) and Better Blur DX
(GPL-3.0, an external project not written or maintained here). `bash ~/.local/src/breeze-ng/ng/install-desktop.sh --licence`
prints all the notices.

Breeze NG, Dolphin NG and Dialog NG are not affiliated with or endorsed by KDE e.V.; "KDE", "Plasma", "Dolphin" and
"Breeze" are names and trademarks of their respective owners. The software comes with no warranty of any kind, as
the GPL and MIT licences say.

The mockups the Soft and Glass work follows are in the repository history of the sibling project
[dolphin-ng](https://github.com/Morzilla/dolphin-ng).
