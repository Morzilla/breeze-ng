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

Log out and in again afterwards. The same repository has the rest of the NG desktop: `breeze-ng`, `dolphin-ng`, `dialog-ng`, `neoline-icons` ([project page](https://copr.fedorainfracloud.org/coprs/morzilla/desktop-ng/)).

**Kubuntu 26.04: there are packages in a PPA too**:

```
sudo add-apt-repository ppa:mori-daniele/desktop-ng
sudo apt install breeze-ng
```

The same PPA has `breeze-ng`, `dolphin-ng`, `dialog-ng`, `neoline-icons`, `ng-recent` and `ng-fsevents` ([project page](https://launchpad.net/~mori-daniele/+archive/ubuntu/desktop-ng)).

**Try it with the graphical installer: [what it does, step by step](#everything-at-once).** Pick the parts of the NG
desktop (Breeze NG, [Dolphin NG](https://github.com/Morzilla/dolphin-ng), the NeoLine icons, Dialog NG, Recent
Files), pick a look, and watch it build. Everything goes into your home folder, next to the stock applications, and nothing is replaced:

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
white veils, a pale sheet of the accent for what is selected). A page of its own in the settings sets how
see-through the glass is, how much the surfaces on it stand out, the lights, the grain and the blur, and whether
selections use a light sheet of the accent or the full accent with white text.

Qt Quick applications built with Kirigami (System Settings' modules, Info Centre, System Monitor, Discover) get the
same glass through a small platform plugin that comes with Breeze NG ([how it works](ng/kirigami-platform/README.md)):
their pages, cards and inline messages are sheets of the same glass, and System Monitor's gauges are drawn as the
style's own rings.

Plasma follows too. The panel is frosted glass with the same lights (how dense is a setting, and it floats by
default), and its popups, the launcher, the network and volume lists, look like any other Aurora window.

A few things are options of the look, all on the Aurora page of the settings:

- **Rings** (dials, gauges): plain, a gradient from the accent to the second light, a glow, or ticks.
- **Titles**: the text colour, the accent, or a gradient of the two lights (page titles; also the secondary ones).
- **The Plasma panel**: how dense its glass is, and whether it floats.

| Dark | Light |
|---|---|
| <img src="ng/screenshots/aurora-controls-dark.png" width="420" alt="The common controls in Aurora Glass, dark"> | <img src="ng/screenshots/aurora-controls-light.png" width="420" alt="The common controls in Aurora Glass, light"> |
| <img src="ng/screenshots/aurora-settings-dark.png" width="420" alt="Breeze NG's settings in Aurora Glass, dark"> | <img src="ng/screenshots/aurora-settings-light.png" width="420" alt="Breeze NG's settings in Aurora Glass, light"> |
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
- [Aurora icons](https://github.com/Morzilla/neoline-icons#aurora-icons-new) – five new icon themes drawn for the Aurora look (Filo, Vetro, Gemma, Pieno, Velo), in the NeoLine repository and in the installer; not in the packages yet
- [Dialog NG](https://github.com/Morzilla/dialog-ng) – the Open/Save window of every KDE app in Dolphin NG's look: drawn rows, a quick preview on hover, filters with their counts, the glass sidebar
- Breeze NG on the KDE Store: https://store.kde.org/p/2381557/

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
settings of the style, in pages:

- **Look** – Soft, Glass or Aurora, and the accent colour; choosing a look also applies the Breeze NG window decoration and the BreezeNG colour
  scheme (each can be left out).
- **Transparency** – how see-through windows (Glass) and menus are, with a live preview; and the **text shadow**: on
  glass, text (and the icons beside it) can get a soft shadow of the opposite tone, as on macOS, so that it stays
  readable over a white or black window behind. *When the contrast may be low* (the default) puts it where the glass
  is see-through enough for that to happen (an application cannot see what is behind its window: the worst case is
  reckoned from the glass's colour and opacity); *Always* and *Never* do what they say. Qt Quick applications in
  Aurora (System Settings, Discover…) get it too, from the Kirigami plugin. Without the compositor's blur,
  glass windows are painted solid instead.
- **Aurora** – the glass, the surfaces on it, the lights, the grain, the blur, and the colour of selections.
- **Controls and animations** – animation speed, keyboard shortcut underlines, scroll bar arrows, centred tabs, the
  glow inside the focused field or button (off: a thin outline), menus joining the button they open from.
- **Windows** – where windows can be dragged from, the shadow of menus and tooltips, frames and tree lines.
- **KWin effects** – whether Better Blur DX, the external effect the screenshots rely on for the blur, is installed
  and on; and whether KDE Rounded Corners is: that one is better off, it breaks the windows' outline at the corners
  (Breeze NG rounds the windows itself).

**Apply** saves without closing the window (System Settings' own dialog has only OK, Cancel and Defaults: Breeze NG
adds the button). **Defaults** brings back Breeze NG's values on every page; the look you chose stays.

Everything is stored in `breezengrc`. The variant follows the decoration theme chosen in KWin (`Breeze NG Soft` or
`Breeze NG Glass`), which is what the global themes and the Look page set; `[Common] Variant=Soft|Glass` is the
fallback.

<img src="ng/screenshots/settings-look.png" width="640" alt="Breeze NG settings: Look (Soft, Glass or Aurora, the accent colour, with the decoration and the colour scheme)">

| Transparency | Aurora |
|---|---|
| <img src="ng/screenshots/settings-transparency.png" width="400" alt="Breeze NG settings: Transparency, with a live preview"> | <img src="ng/screenshots/settings-aurora.png" width="400" alt="Breeze NG settings: Aurora (the glass, the surfaces on it, the lights, the grain, the blur, the colour of selections)"> |
| **Controls and animations** | **Windows** |
| <img src="ng/screenshots/settings-controls.png" width="400" alt="Breeze NG settings: Controls and animations"> | <img src="ng/screenshots/settings-windows.png" width="400" alt="Breeze NG settings: Windows"> |
| **KWin effects** | |
| <img src="ng/screenshots/settings-effects.png" width="400" alt="Breeze NG settings: whether the two external KWin effects are installed and on"> | |

## Everything at once

[`ng/install-desktop.sh`](ng/install-desktop.sh) installs the whole desktop this style belongs to: [Dolphin NG](https://github.com/Morzilla/dolphin-ng),
Breeze NG, the [NeoLine icons](https://github.com/Morzilla/neoline-icons), the [NG file dialog](https://github.com/Morzilla/dialog-ng) and [Recent Files](https://github.com/Morzilla/ng-recent), dependencies included. It asks what to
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
| **In real time** | A system service that sees what changes anywhere in the home folder, also with every program closed ([repository](https://github.com/Morzilla/ng-fsevents)). It needs Recent Files | outside the home folder, as root: asks for the password a second time | no |
| **Blur** | [Better Blur DX](https://github.com/xarblu/kwin-effects-better-blur-dx), the KWin effect the screenshots rely on. A third-party project | system-wide | no (recommended) |
| **Transcription** | Speech to text, offline, for Dolphin NG's "Transcribe": [whisper.cpp](https://github.com/ggml-org/whisper.cpp) and a 550 MB speech model. Third-party projects | `~/.local/src`, `~/.local/share/ng-transcribe` | no |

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

To remove it, press **Uninstall** on the wizard's first page: every installed part is ticked, untick what you want to keep. In the terminal, `--uninstall` removes everything and `--uninstall --only launch,recent` only those parts (`dolphin`, `breeze`, `icons`, `dialog`, `recent`, `launch`, `fsevents`, `transcribe`).
It deletes what the parts put in your home folder (programs, themes, icons, the file dialog, Recent Files, sources
and logs) and switches the desktop back to Breeze; your settings files stay. The real-time service is removed as
root, with its journal. The two KWin effects are system files: it prints the command that removes them.

Tested from a fresh install, as a normal user with sudo, in November 2026, with the parts it picked by default then
(Dolphin NG, Breeze NG, NeoLine, Dialog NG): Fedora 44, Arch, openSUSE Tumbleweed, Debian sid and Ubuntu 26.10 all
build, install, and open the wizard. Recent Files and the real-time service were added later and tried on Kubuntu
26.04 (install, start, uninstall). On Debian and Ubuntu it switches on the source repositories (deb-src) to read
the build dependencies of Breeze and KIO, and says so. They need KDE Frameworks 6.23 or newer, so older releases
(Debian stable, Ubuntu LTS) cannot build them yet.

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
the NeoLine icons (MIT), Dialog NG (LGPL-2.0-or-later, a patch on KDE's KIO), and, only if you choose it, Better Blur DX
(GPL-3.0, an external project not written or maintained here). `bash ~/.local/src/breeze-ng/ng/install-desktop.sh --licence`
prints all the notices.

Breeze NG, Dolphin NG and Dialog NG are not affiliated with or endorsed by KDE e.V.; "KDE", "Plasma", "Dolphin" and
"Breeze" are names and trademarks of their respective owners. The software comes with no warranty of any kind, as
the GPL and MIT licences say.

The mockups the Soft and Glass work follows are in the repository history of the sibling project
[dolphin-ng](https://github.com/Morzilla/dolphin-ng).
