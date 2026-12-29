#!/bin/bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Morzilla
#
# The NG desktop installer: Dolphin NG, the Breeze NG style and window decoration, the NeoLine icons,
# the NG file dialog, Recent Files (what happened lately to your files), KWin NG (three effects of KWin's), Settings NG
# (System Settings reorganised, Plasma 6.8 or later), System Monitor NG (what is using the computer), Menu NG (an
# application menu), Notify NG (the notifications in a column, Plasma 6.8 or later), and optional: the system service that
# tells Recent Files what programs change anywhere in the home, a third-party KWin effect, and speech to text on this
# computer for Dolphin NG's "Transcribe". For developers: the distribution's Qt with two corrections for see-through
# windows (--dev).
#
#   ng/install-desktop.sh                 from a clone of breeze-ng
#   bash <(curl -fsSL https://raw.githubusercontent.com/Morzilla/breeze-ng/ng/ng/install-desktop.sh)
#
# Run without options it asks what to install (everything but the optional parts is preselected) and whether to switch
# the desktop to it. Nothing of your distribution is replaced: its Dolphin and its Breeze stay as they are.
#
# Options (any of them skips the matching question):
#   --yes                  no questions: install every part but the optional ones, do not switch the desktop
#   --only LIST            parts to install, comma separated:
#                          dolphin,breeze,icons,dialog,recent,fsevents,kwin,settings,monitor,menu,notify,effects,transcribe
#                          and, for developers, qt
#                          (kwin = KWin NG, three effects of KWin's: NG Launch, the pre-screen of a starting program
#                          in place of the icon that bounces by the pointer, NG Title Tone, the title bar
#                          that continues the window, and NG Edge Light, the light round the window in front:
#                          Wayland sessions only, left out where Plasma is older than 6.8, in your home folder; "launch", the
#                          part's name until 2026-12, is still understood;
#                          recent = ng-recent, in your home folder; settings = Settings NG, a program of its own
#                          beside System Settings (left out where Plasma is older than 6.8), in your home folder;
#                          monitor = System Monitor NG, a program of its own beside System Monitor, in your home
#                          folder (without its helper for the system's own processes, which runs as root);
#                          menu = Menu NG, a widget for the panel beside KDE's application menu (left out where KDE
#                          Frameworks are older than 6.33), in your home folder;
#                          notify = Notify NG, a bell for the panel that opens the notifications and their history in a
#                          column; it takes the place of Plasma's own while it is in a panel, where you put it (left out
#                          where Plasma is older than 6.8), in your home folder;
#                          fsevents = ng-fsevents, a system service that runs as root and is installed outside the
#                          home folder, under /usr/local and /etc: opt-in;
#                          effects = Better Blur DX, a third-party project: see --licence;
#                          transcribe = whisper.cpp and a 550 MB speech model, run on this computer: see --licence;
#                          qt [dev] = the distribution's own Qt with two corrections for see-through windows. Not
#                          needed for the normal look: for developers, and for trying the rare cases (see NG.md).
#                          Built from the distribution's source package, or from Qt's own release where that cannot
#                          be had (a quarter of an hour or more, 3 GB), and used from your home folder, only while the
#                          installed Qt is the one it was built for: see ng/qt-ng)
#   --dev                  show the developer options in the list of the parts too, not ticked (they also show when
#                          they are installed). Without questions they are installed only by name: --only qt
#   --apply [soft|glass|aurora]  switch the desktop to Breeze NG (default aurora) and to the chosen icons
#   --icons NAME           icon theme used when applying: NeoLine, NeoLine-White (default), NeoLine-Yellow,
#                          Aurora-Filo, Aurora-Vetro, Aurora-Gemma, Aurora-Pieno, Aurora-Velo
#   --icon-themes LIST     the icon themes to install, comma separated (default: all eight); the others, if they
#                          are there from an earlier run and not in use, are removed
#   --icon-accent          Aurora Pieno and Aurora Velo, the one-colour themes, with a tinge of the accent colour
#   --no-deps              do not install build dependencies (no sudo)
#   --update-system        with --yes (no questions): if the build dependencies need newer packages of the system,
#                          update the whole system first. Without it nothing of the system is upgraded unasked.
#   --src DIR              keep the sources in DIR instead of ~/.local/src
#   --jobs N               parallel compile jobs (default: half of the processors)
#   --preset NAME          Dolphin NG settings preset: classic, soft, glass or aurora
#   --uninstall            remove everything and go back to Breeze; with --only LIST, those parts alone
#   --setup                nothing is downloaded or built: the desktop is switched (--apply, --icons, --preset) to what
#                          the packages installed (this is what the package desktop-ng's setup window runs)
#   --deps-only            only install the build dependencies (this is what the graphical installer runs as root)
#   --licence              print the licence and the notices, then exit
#   --uninstall            remove everything this installer put in your home folder and go back to Breeze
#                          (with --yes: without asking). Your settings files are kept. The file change service,
#                          when it was installed, is removed too (that asks for your password).
#
# This script is MIT licensed (text below, in notices()). The software it builds has its own licences.

# For tests, not for use: NG_SOURCES builds a part from another branch of its repository, or from a clone on this
# computer (its last commit: what is not committed is not built, and the clone is only read). By the repository's name,
# comma separated:
#   NG_SOURCES="settings-ng=session-page,system-monitor-ng=/path/to/a/clone" ng/install-desktop.sh --only settings,monitor
set -euo pipefail

SRC="$HOME/.local/src" UNINSTALL=0 DEPS=1 APPLY="" APPLY_SET=0 ICONS="NeoLine-White" ICON_THEMES="" ICON_ACCENT=0 ONLY="" YES=0 PRESET="" DEPS_ONLY=0 SETUP=0
# as root (pkexec from the graphical installer) there is nothing to elevate
SUDO="sudo"; [ "$(id -u)" = 0 ] && SUDO=""
JOBS="${JOBS:-$(( ($(nproc 2>/dev/null || echo 4) + 1) / 2 ))}"
DEV=0 # (--dev: the developer options are in the list)

# The parts, by the names --only takes. A new one goes here and, at the same place, in NAMES, NOTES and PICK below
KEYS=(dolphin breeze icons dialog recent fsevents kwin settings monitor menu notify effects transcribe qt)
# The developer options among them: at the end, never ticked by default nor by "all", and in the list only with --dev or
# when they are installed. By name (--only, --uninstall --only) they are parts like the others
is_dev() { [ "$1" = qt ]; }
qt_installed() { [ -x "$HOME/.local/qt-ng/qt-ng" ]; }
qt_state() { # of the installed one: "yes" (built for the installed Qt), "off" (the same, but switched off), "stale" (for another Qt) or "unknown"
    local said
    said=$("$HOME/.local/qt-ng/qt-ng" status 2>/dev/null) || { echo unknown; return; }
    case "$said" in
        *"built:    for another Qt"*) echo stale ;;
        *"built:    yes, for the installed Qt"*"session:  off"*|*"built:    yes, for the installed Qt"*"session:  switched off"*) echo off ;;
        *"built:    yes, for the installed Qt"*"session:  on"*) echo yes ;;
        *) echo unknown ;;
    esac
}
qt_running() { # the desktop that is running has it loaded: what is switched off meanwhile it keeps until the next login
    local p
    for p in $(pgrep -u "$(id -u)" -x plasmashell 2>/dev/null); do
        if grep -qs '/\.local/qt-ng/' "/proc/$p/maps"; then return 0; fi
    done
    return 1
}
KEYS_TEXT=""
for w in "${KEYS[@]}"; do KEYS_TEXT+="${KEYS_TEXT:+, }$w"; if is_dev "$w"; then KEYS_TEXT+=" [dev]"; fi; done

# ---- colours, only on a terminal
if [ -t 1 ]; then
    B=$'\e[1m' D=$'\e[2m' R=$'\e[0m' CY=$'\e[36m' GR=$'\e[32m' YE=$'\e[33m' RE=$'\e[31m' MA=$'\e[35m'
else
    B="" D="" R="" CY="" GR="" YE="" RE="" MA=""
fi
say() { printf '\n%s==>%s %s%s%s\n' "$CY" "$R" "$B" "$*" "$R"; }
ok() { printf '  %s✓%s %s\n' "$GR" "$R" "$*"; }
warn() { printf '  %s!%s %s\n' "$YE" "$R" "$*"; }
die() { printf '%s✗ %s%s\n' "$RE" "$*" "$R" >&2; exit 1; }

notices() {
    cat <<'END'
NOTICES

  This installer                MIT License, Copyright (c) 2026 Morzilla
  NeoLine icons                 MIT License, Copyright (c) 2026 Morzilla
  Dolphin NG                    GPL-2.0-or-later: a fork of Dolphin, Copyright (c) the KDE community
  Breeze NG                     GPL-2.0-or-later: a fork of Breeze, Copyright (c) the KDE community
  Settings NG                   GPL-2.0-or-later, with files under LGPL-2.0-only and GPL-2.0-only: a fork of
                                System Settings, Copyright (c) the KDE community
  System Monitor NG             GPL-2.0-or-later, Copyright (c) 2026 Morzilla; it reads the figures with KDE's
                                library libksysguard
  Menu NG                       GPL-2.0-or-later, Copyright (c) 2026 Morzilla
  Notify NG                     GPL-2.0-or-later, with files under other licences of KDE's: parts of it come from Plasma's
                                notifications applet, Copyright (c) the KDE community
  Qt (developer option "qt")    LGPL-3.0-only or GPL-2.0-only or GPL-3.0-only, Copyright (c) The Qt Company Ltd. and
                                others: your distribution's sources (Qt's own release where they cannot be had),
                                built on this computer with the two patches in ng/qt; not affiliated with The Qt Company

  Dolphin NG, Breeze NG and Settings NG are derivative works of KDE software. They stay under the GNU General Public
  License and cannot be relicensed: their sources, with the full licence texts, are in the repositories this
  script downloads. They are independent forks, not affiliated with or endorsed by KDE e.V.; "KDE", "Plasma",
  "Dolphin", "Breeze" and "System Settings" are names and trademarks of their respective owners.

  The quick actions of Dolphin NG call programs that must be installed separately and have their own licences
  (ImageMagick, FFmpeg, Poppler, Ark, bsdtar). Package repositories of some distributions ship FFmpeg builds
  without patented codecs.

  TRANSCRIPTION (the optional part "transcribe")

  whisper.cpp                   https://github.com/ggml-org/whisper.cpp                   MIT
  Whisper large-v3-turbo        OpenAI's speech model, MIT licence; downloaded as ggml-large-v3-turbo-q5_0.bin
                                from https://huggingface.co/ggerganov/whisper.cpp (converted by whisper.cpp)

  This part builds whisper.cpp in ~/.local/src and downloads the model (about 550 MB) into
  ~/.local/share/ng-transcribe. Transcription runs only on this computer: nothing is uploaded. Its output can
  be wrong (names, numbers, technical terms) and it may write words that were never said, on silence or music:
  check transcripts before relying on them and do not use them where a mistake matters (legal, medical,
  financial). Recording or transcribing other people may require their consent where you live. Neither
  project is written by or affiliated with the authors of this installer; there is no warranty of any kind.

  EXTERNAL PROJECT (the optional part "effects")

  Better Blur DX                https://github.com/xarblu/kwin-effects-better-blur-dx    GPL-3.0
                                (the maintained continuation of Better Blur by taj-ny, which does not build on Plasma 6.8)

  This KWin effect gives the look of the screenshots (blur behind translucent windows). It is NOT part of
  this project and is not written or maintained by its authors: this script only takes it from a package or
  downloads it from its own repository and builds it the way its README describes. It is a KWin plugin, so
  unlike everything else here it is installed system-wide (under /usr, as root), it must match your KWin
  version and it needs rebuilding after a KWin update. (KDE Rounded Corners, which this installer offered
  until 2026-12-01, is no longer installed: Breeze NG rounds the windows itself, and the two together broke
  the windows' outline at the corners.) For anything about them - a
  build that fails, a bug, a newer Plasma - refer to their repositories, not to this one.

  What this script does to your system: it installs build dependencies with your package manager (that step
  asks for sudo), downloads sources into ~/.local/src and installs into ~/.local. With "apply" it changes the
  widget style, window decoration, colours and icons of your session. Two optional parts, off unless you choose
  them, also run as root and install outside your home folder: "effects" (the two KWin plugins above, under
  /usr; on Fedora their COPR repositories are enabled and stay enabled) and "fsevents" (the file change
  service: a program that runs as root, under /usr/local and /etc, with its journal in /var/lib/ng-fsevents).

MIT License

  Permission is hereby granted, free of charge, to any person obtaining a copy of this software and
  associated documentation files (the "Software"), to deal in the Software without restriction, including
  without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
  copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the
  following conditions:

  The above copyright notice and this permission notice shall be included in all copies or substantial
  portions of the Software.

  THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT
  LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO
  EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
  IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR
  THE USE OR OTHER DEALINGS IN THE SOFTWARE.

CREDITS

  Morzilla                      idea, direction, design decisions and every "no, not like that"
  Claude (Anthropic)            code, drawings and this installer, written with Claude Code
  The KDE community             Dolphin, Breeze, KWin, Plasma and the frameworks all of this stands on
END
}

# Can the file change service work on this computer? Prints nothing when it can; otherwise why not, as
# "kernel" (no fanotify as the service uses it: /proc/sys/fs/fanotify is there from Linux 5.13 with fanotify built
# in) or "fs:<type>" (the home folder is on a filesystem that cannot be watched as a whole: the live systems'
# overlay, network and FUSE filesystems). NG_FSEVENTS_CHECK stands in for the answer, to try the installer.
fsevents_cannot() {
    local fs
    if [ -n "${NG_FSEVENTS_CHECK+x}" ]; then echo "$NG_FSEVENTS_CHECK"; return; fi
    [ -d /proc/sys/fs/fanotify ] || { echo kernel; return; }
    fs=$(findmnt -no FSTYPE -T "$HOME" 2>/dev/null | head -n1) || fs=""
    [ -n "$fs" ] || fs=$(stat -f -c %T "$HOME" 2>/dev/null) || fs=""
    case "$fs" in overlay|overlayfs|nfs*|cifs|smb*|fuse*|9p|ecryptfs|squashfs|ceph|afs|ncpfs|virtiofs) echo "fs:$fs" ;; esac
}
fsevents_why() { # the same, in words
    case "$1" in
        kernel) echo "this kernel does not offer what it needs (fanotify, Linux 5.13 or later)" ;;
        fs:*) echo "the home folder is on ${1#fs:}, a filesystem that cannot be watched as a whole" ;;
    esac
}

while [ $# -gt 0 ]; do
    case "$1" in
        --yes|-y) YES=1 ;;
        --setup) SETUP=1; YES=1 ;;
        --check-fsevents) FSE_NO=$(fsevents_cannot); [ -z "$FSE_NO" ] && exit 0; echo "$FSE_NO"; exit 1 ;;
        --apply) APPLY=aurora; APPLY_SET=1; case "${2:-}" in soft|glass|aurora) APPLY="$2"; shift ;; esac ;;
        --icons) ICONS="$2"; shift ;;
        --icon-themes) ICON_THEMES="$2"; shift ;;
        --icon-accent) ICON_ACCENT=1 ;;
        --no-deps) DEPS=0 ;;
        --deps-only) DEPS_ONLY=1; YES=1 ;;
        --update-system) UPDATE_SYSTEM=1 ;;
        --preset) PRESET="$2"; shift ;;
        --only) ONLY="$2"; shift ;;
        --dev) DEV=1 ;;
        --src) SRC="$2"; shift ;;
        --jobs) JOBS="$2"; shift ;;
        --licence|--license) notices; exit 0 ;;
        --uninstall) UNINSTALL=1 ;;
        -h|--help) awk 'NR < 5 { next } !/^#/ { exit } { sub(/^# ?/, ""); print }' "${BASH_SOURCE[0]}"; exit 0 ;;
        *) die "unknown option: $1 (see --help)" ;;
    esac
    shift
done

# The first NG Launch (a session program, a script and an effect of KWin's in JavaScript) is no longer part of the NG
# desktop: the pre-screen is drawn by KWin NG. It is taken away at every run of this installer, whatever is being
# installed or updated: a copy in the home folder is removed, one that a Breeze NG package installed (it leaves with
# the package's next update) is stopped and kept from starting for this user. Left running beside KWin NG it drew its
# own pre-screen under the new one, two sheets of glass and the lower one not blurred (2026-12-15).
launch_old_out() {
    local share="${XDG_DATA_HOME:-$HOME/.local/share}" found=0 dir before
    pgrep -u "$(id -u)" -x ng-launch >/dev/null 2>&1 && found=1
    { [ -d "$HOME/.local/ng-launch" ] || [ -e "$share/kwin/scripts/nglaunch" ] || [ -e "$share/kwin/effects/nglauncheffect" ]; } && found=1
    pkill -u "$(id -u)" -x ng-launch 2>/dev/null || true
    rm -rf "$HOME/.local/ng-launch" "$share/applications/ng-launch.desktop" "$HOME/.config/autostart/ng-launch.desktop" "$share/kwin/scripts/nglaunch" "$share/kwin/effects/nglauncheffect" "$SRC/ng-launch-build"
    if command -v kwriteconfig6 >/dev/null; then
        kwriteconfig6 --file kwinrc --group Plugins --key nglaunchEnabled --delete 2>/dev/null || true
        kwriteconfig6 --file kwinrc --group Plugins --key nglauncheffectEnabled --delete 2>/dev/null || true
        # (it turned the busy cursor off in the settings in its first days: given back. The folder stays: KWin NG
        # keeps there where each program's window was)
        if [ -f "$HOME/.config/ng-launch/busy-cursor-before" ]; then
            before=$(cat "$HOME/.config/ng-launch/busy-cursor-before" 2>/dev/null || true)
            if [ -n "$before" ]; then kwriteconfig6 --file klaunchrc --group FeedbackStyle --key BusyCursor "$before" 2>/dev/null || true
            else kwriteconfig6 --file klaunchrc --group FeedbackStyle --key BusyCursor --delete 2>/dev/null || true; fi
            rm -f "$HOME/.config/ng-launch/busy-cursor-before"
        fi
    fi
    local dirs="${XDG_CONFIG_DIRS:-}" # (not set in every session: the script stops at a variable that is not there)
    for dir in /etc/xdg ${dirs//:/ }; do
        if [ -f "$dir/autostart/ng-launch.desktop" ]; then
            mkdir -p "$HOME/.config/autostart"
            printf '[Desktop Entry]\nType=Application\nName=NG Launch\nHidden=true\n' > "$HOME/.config/autostart/ng-launch.desktop"
            systemctl --user stop 'app-ng\x2dlaunch@autostart.service' 2>/dev/null || true
            found=1
            break
        fi
    done
    [ "$found" = 1 ] && ok "the first NG Launch, no longer part of the NG desktop, was taken away (the pre-screen is KWin NG's: part \"kwin\")"
    return 0
}
# ---- from the packages (--setup): everything is installed already, in the system's folders; only the desktop is
# switched to it. The look (widget style, window decoration, their variant), the icon theme, the preset of Dolphin NG.
if [ "$SETUP" = 1 ]; then
    HERE_SETUP="$(cd "$(dirname "$0")" && pwd)"
    launch_old_out
    say "Switching the desktop"
    if [ -n "$PRESET" ] && command -v kwriteconfig6 >/dev/null; then
        key() { if [ -n "$2" ]; then kwriteconfig6 --file dolphinrc --group DolphinNG --key "$1" "$2"; else kwriteconfig6 --file dolphinrc --group DolphinNG --key "$1" --delete; fi; }
        for k in SIDEBAR DEVICES SIDEBAR_FILTERS LIST ICONS TILES GLASS_RIM CARDS_MARK RowStyle; do key "$k" ""; done
        case "$PRESET" in
            classic) key SIDEBAR plain; key DEVICES show; key SIDEBAR_FILTERS hide; key LIST columns; key ICONS show; key TILES off; key RowStyle stripe ;;
            soft) key SIDEBAR plain; key DEVICES show ;;
            glass|aurora) key GLASS_RIM diagonal ;;
        esac
        ok "Dolphin NG preset: $PRESET"
    fi
    if [ -n "$APPLY" ]; then
        # the global theme first (colours, Plasma style), then the look's own keys
        command -v plasma-apply-lookandfeel >/dev/null && plasma-apply-lookandfeel -a "org.morzilla.breezeng.$APPLY" >/dev/null 2>&1 || true
        if NG_NO_RELOGIN_NOTE=1 bash "$HERE_SETUP/breeze-ng" use "$APPLY" >/dev/null; then ok "Breeze NG $APPLY"
        else warn "the desktop was not switched to Breeze NG; by hand: System Settings > Global Theme"; fi
        if [ -x /usr/libexec/plasma-changeicons ] && /usr/libexec/plasma-changeicons "$ICONS" >/dev/null 2>&1; then ok "icons: $ICONS"
        elif kwriteconfig6 --file kdeglobals --group Icons --key Theme "$ICONS" 2>/dev/null; then ok "icons: $ICONS (from the next login)"
        else warn "the desktop was not switched to the icons; by hand: System Settings > Icons > $ICONS"; fi
        warn "applications already open pick the style up when you start them again"
        # (the Qt Quick style of Aurora and the Kirigami plugin come with the session: from the next login)
        echo "NG-RELOGIN"
    fi
    printf '\n%s%sDone.%s\n' "$GR" "$B" "$R"
    exit 0
fi
export JOBS

# a command as root: sudo on a terminal, the graphical prompt when there is none (the graphical installer)
as_root() {
    if [ -z "$SUDO" ]; then "$@"
    elif [ ! -t 0 ] && command -v pkexec >/dev/null; then pkexec "$@"
    else $SUDO "$@"; fi
}

# ---- uninstall: everything the parts put in the home folder, and the desktop back to Breeze
# With --only LIST the uninstall takes away those parts alone (--uninstall --only kwin); without it, everything.
# The service that keeps the history of the settings (Settings NG): off until its page switches it on, which makes a link
# to the unit in our prefix. Only that link is acted on: the unit of a package of Settings NG is the package's.
history_service() { # restart (after an update, where it runs) | remove
    local units="${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user" unit=ng-settings-history.service link ours=()
    for link in "$units/$unit" "$units"/*.wants/"$unit"; do
        [ -L "$link" ] || continue
        # (the page writes the path with the links in it resolved: a home folder reached through one)
        case "$(readlink "$link")" in "$HOME/.local/settings-ng/"*|"$(readlink -f "$HOME")/.local/settings-ng/"*) ours+=("$link") ;; esac
    done
    # (the first of them is what gives the name to our unit: without it systemd knows another one by that name, or none)
    if [ "${ours[0]:-}" = "$units/$unit" ]; then
        if [ "$1" = restart ]; then systemctl --user daemon-reload 2>/dev/null && systemctl --user try-restart "$unit" 2>/dev/null
        else systemctl --user disable --now "$unit" >/dev/null 2>&1; fi
    fi
    if [ "$1" = remove ] && [ "${#ours[@]}" -gt 0 ]; then
        rm -f "${ours[@]}" # (without a session of systemd's to ask they are still there, and would point to nothing)
        systemctl --user daemon-reload 2>/dev/null
    fi
    return 0
}
# Notify NG's service (ng-notifyd, which the session bus starts when the bell calls it): ended when it is taken away, only
# the one that runs from our prefix
notify_service_stop() {
    local pid program home
    home=$(readlink -f "$HOME")
    for pid in $(pgrep -u "$(id -u)" -x ng-notifyd 2>/dev/null); do
        program=$(readlink "/proc/$pid/exe" 2>/dev/null) || continue
        # (".old": started before an update, whose files are gone)
        case "$program" in "$HOME/.local/notify-ng/"*|"$home/.local/notify-ng/"*|"$HOME/.local/notify-ng.old/"*|"$home/.local/notify-ng.old/"*) kill "$pid" 2>/dev/null || true ;; esac
    done
    return 0
}
gone() { [ -z "$ONLY" ] && return 0; case ",$ONLY," in *",$1,"*) return 0 ;; esac; return 1; }
uninstall() {
    if [ -z "$ONLY" ]; then say "Uninstalling the NG desktop"; else say "Uninstalling: $ONLY"; fi
    local laf scheme base
    if gone breeze; then
    # 1. the look first, while the NG pieces are still there to switch away from
    laf=$(kreadconfig6 --file kdeglobals --group KDE --key LookAndFeelPackage 2>/dev/null || true)
    scheme=$(kreadconfig6 --file kdeglobals --group General --key ColorScheme 2>/dev/null || true)
    base=org.kde.breezedark.desktop
    case "$laf$scheme" in *light*|*grey*|*Light*|*Grey*) base=org.kde.breeze.desktop ;; esac
    if [[ "$laf" == org.morzilla.breezeng.* ]] && command -v plasma-apply-lookandfeel >/dev/null; then
        plasma-apply-lookandfeel -a "$base" >/dev/null 2>&1 && ok "global theme: back to Breeze" || warn "could not switch the global theme back: System Settings > Global Theme > Breeze"
    fi
    # (whatever the global theme left: style, decoration, colours, icons, Plasma style)
    [ "$(kreadconfig6 --file kdeglobals --group KDE --key widgetStyle 2>/dev/null)" = BreezeNG ] && kwriteconfig6 --file kdeglobals --group KDE --key widgetStyle Breeze
    if [ "$(kreadconfig6 --file kwinrc --group org.kde.kdecoration2 --key library 2>/dev/null)" = org.kde.breezeng ]; then
        kwriteconfig6 --file kwinrc --group org.kde.kdecoration2 --key library org.kde.breeze
        kwriteconfig6 --file kwinrc --group org.kde.kdecoration2 --key theme Breeze
    fi
    scheme=$(kreadconfig6 --file kdeglobals --group General --key ColorScheme 2>/dev/null || true)
    if [[ "$scheme" == BreezeNG* ]]; then
        if [ "$base" = org.kde.breeze.desktop ]; then plasma-apply-colorscheme BreezeLight >/dev/null 2>&1 || true
        else plasma-apply-colorscheme BreezeDark >/dev/null 2>&1 || true; fi
        # (without Plasma's tool: the name at least, the colours follow at the next login)
        if [[ "$(kreadconfig6 --file kdeglobals --group General --key ColorScheme 2>/dev/null)" == BreezeNG* ]]; then
            kwriteconfig6 --file kdeglobals --group General --key ColorScheme "$([ "$base" = org.kde.breeze.desktop ] && echo BreezeLight || echo BreezeDark)"
        fi
    fi
    fi
    gone icons && [[ "$(kreadconfig6 --file kdeglobals --group Icons --key Theme 2>/dev/null)" == @(NeoLine*|Aurora-Filo|Aurora-Vetro|Aurora-Gemma|Aurora-Pieno|Aurora-Velo) ]] && kwriteconfig6 --file kdeglobals --group Icons --key Theme --delete
    gone breeze && [[ "$(kreadconfig6 --file plasmarc --group Theme --key name 2>/dev/null)" == breeze-ng* ]] && kwriteconfig6 --file plasmarc --group Theme --key name --delete
    dbus-send --session --type=signal /KWin org.kde.KWin.reloadConfig 2>/dev/null || true
    dbus-send --session --type=signal /KGlobalSettings org.kde.KGlobalSettings.notifyChange int32:2 int32:0 2>/dev/null || true
    if [ -z "$ONLY" ]; then ok "style, window decoration, colours and icons: Breeze"
    else { gone breeze && ok "style, window decoration and colours: Breeze"; gone icons && ok "icons: the desktop's default"; } || true; fi

    # 2. the parts
    local share="$HOME/.local/share"
    if gone dolphin; then
    rm -rf "$HOME/.local/dolphin-ng" "$share/applications/dolphin-ng.desktop" "$HOME/.local/bin/dolphin-ng" \
        "$HOME/.local/bin/ng-transcribe" "$HOME/.local/bin/ng-job" "$share/icons/hicolor/scalable/apps/dolphin-ng.svg" "$share/icons/hicolor/scalable/apps/dolphinng.svg"
    # Dolphin NG's toolbar file: the stock Dolphin would go on using it (it is a newer version than its own)
    grep -qs '<gui name="dolphin" version="51"' "$share/kxmlgui5/dolphin/dolphinui.rc" && rm -f "$share/kxmlgui5/dolphin/dolphinui.rc"
    ok "Dolphin NG removed"
    fi
    if gone breeze; then
    rm -rf "$HOME/.local/breeze-ng" "$HOME/.config/plasma-workspace/env/breeze-ng.sh" "$share/kstyle/themes/breezeng.themerc" \
        "$share"/color-schemes/BreezeNG*.colors "$share"/plasma/look-and-feel/org.morzilla.breezeng.* "$share"/plasma/desktoptheme/breeze-ng-*
    ok "Breeze NG removed"
    fi
    if gone icons; then
    rm -rf "$share"/icons/NeoLine* "$share/icons/Aurora-Filo" "$share/icons/Aurora-Vetro" "$share/icons/Aurora-Gemma" "$share/icons/Aurora-Pieno" "$share/icons/Aurora-Velo"
    ok "NeoLine and Aurora icons removed"
    fi
    if gone dialog; then
    rm -rf "$HOME/.local/dialog-ng" "$HOME/.config/plasma-workspace/env/dialog-ng.sh"
    ok "Dialog NG removed (the stock file dialog is back from the next login)"
    fi
    if gone recent && [ -d "$HOME/.local/ng-recent" ]; then
        rm -rf "$HOME/.local/ng-recent" "$HOME/.config/plasma-workspace/env/ng-recent.sh" "$share/dbus-1/services/org.ng.Recent1.service" \
            "$share/icons/hicolor/scalable/apps/ngfsevents.svg" "$share/icons/hicolor/scalable/apps/ngfseventserror.svg" \
            "$share/icons/hicolor/scalable/apps/ngfseventswarning.svg" \
            "$HOME/.config/autostart/ng-recent-status.desktop"
        ok "Recent Files removed (KDE's own list is back from the next login)"
    fi
    if gone settings; then
        # (the link to its categories and its launcher also when the prefix was removed by other means: a launcher left
        # in the menu would point to a program that is not there)
        history_service remove || true
        # (a real folder of that name is not ours: it stays, and must not stop the rest)
        [ ! -L "$share/ng-settings" ] || rm -f "$share/ng-settings"
        rm -f "$share/applications/org.ng.settings.desktop"
        if [ -d "$HOME/.local/settings-ng" ]; then
            rm -rf "$HOME/.local/settings-ng"
            ok "Settings NG removed (System Settings was never touched)"
            [ ! -d "${XDG_STATE_HOME:-$HOME/.local/state}/ng-settings" ] || ok "its history of the settings that changed stays in ${XDG_STATE_HOME:-$HOME/.local/state}/ng-settings"
        fi
    fi
    if gone monitor; then
        # (the launcher only when it is ours: one that starts a copy installed elsewhere stays)
        grep -qsF ".local/system-monitor-ng/bin/ng-system-monitor" "$share/applications/org.ng.systemmonitor.desktop" && rm -f "$share/applications/org.ng.systemmonitor.desktop"
        if [ -d "$HOME/.local/system-monitor-ng" ]; then
            rm -rf "$HOME/.local/system-monitor-ng"
            ok "System Monitor NG removed (KDE's System Monitor was never touched)"
        fi
    fi
    if gone menu && { [ -d "$HOME/.local/menu-ng" ] || [ -e "$HOME/.config/plasma-workspace/env/menu-ng.sh" ]; }; then
        rm -rf "$HOME/.local/menu-ng" "$HOME/.config/plasma-workspace/env/menu-ng.sh"
        ok "Menu NG removed (KDE's application menu was never touched)"
        # (the panel is Plasma's own file, which a running Plasma writes over: said, not done)
        if grep -qsx 'plugin=org.morzilla.ngmenu' "${XDG_CONFIG_HOME:-$HOME/.config}/plasma-org.kde.plasma.desktop-appletsrc"; then
            warn "it is still in your panel: before you log out, right click on it > Show Alternatives > Application Launcher"
        fi
    fi
    if gone notify && { [ -d "$HOME/.local/notify-ng" ] || [ -e "$HOME/.config/plasma-workspace/env/notify-ng.sh" ]; }; then
        notify_service_stop
        rm -rf "$HOME/.local/notify-ng" "$HOME/.config/plasma-workspace/env/notify-ng.sh"
        # (the service's file only when it is ours: one that starts a copy installed elsewhere stays)
        grep -qsF ".local/notify-ng/bin/ng-notifyd" "$share/dbus-1/services/org.ng.Notify1.service" && rm -f "$share/dbus-1/services/org.ng.Notify1.service"
        ok "Notify NG removed (Plasma's own notifications are back from the next login)"
        [ ! -d "${XDG_STATE_HOME:-$HOME/.local/state}/ng-notify" ] || ok "its history of the notifications stays in ${XDG_STATE_HOME:-$HOME/.local/state}/ng-notify"
        if grep -qsx 'plugin=org.morzilla.ngnotify' "${XDG_CONFIG_HOME:-$HOME/.config}/plasma-org.kde.plasma.desktop-appletsrc"; then
            warn "its bell is still in your panel: before you log out, right click on the panel > Show Panel Configuration, and remove it there"
        fi
    fi
    if gone qt && [ -x "$HOME/.local/qt-ng/qt-ng" ]; then
        if SRC="$SRC/qt-ng" "$HOME/.local/qt-ng/qt-ng" remove >/dev/null; then ok "corrected Qt removed (the distribution's was never touched)"
        else warn "the corrected Qt could not be removed; by hand: $HOME/.local/qt-ng/qt-ng remove"; fi
    elif gone qt; then
        # (what a build that failed or was stopped left: the sources, in a folder that is marked as ours)
        if [ -e "$SRC/qt-ng/.qt-ng" ]; then rm -rf "$SRC/qt-ng"; ok "what was left of building the corrected Qt removed"; fi
        rmdir "$HOME/.local/qt-ng" 2>/dev/null || true
    fi
    if gone kwin && { [ -d "$HOME/.local/ng-launch" ] || [ -d "$HOME/.local/kwin-ng" ]; }; then
        # (the first NG Launch too, a session program with a script and an effect of KWin's in JavaScript)
        pkill -u "$(id -u)" -x ng-launch 2>/dev/null || true
        rm -rf "$HOME/.local/ng-launch" "$HOME/.local/kwin-ng" "$share/applications/ng-launch.desktop" "$HOME/.config/autostart/ng-launch.desktop" \
            "$share/kwin/scripts/nglaunch" "$share/kwin/effects/nglauncheffect" "$SRC/ng-launch-build" "$SRC/kwin-ng-build" "$SRC/kwin-ng"
        rm -f "$HOME/.config/plasma-workspace/env/kwin-ng.sh"
        for k in nglaunchEnabled nglauncheffectEnabled ng_launchEnabled ng_titletoneEnabled ng_edgelightEnabled; do
            kwriteconfig6 --file kwinrc --group Plugins --key "$k" --delete 2>/dev/null || true
        done
        dbus-send --session --dest=org.kde.KWin /KWin org.kde.KWin.reconfigure 2>/dev/null || true
        # (the first NG Launch turned the busy cursor off in the settings in its first days: given back)
        before=$(cat "$HOME/.config/ng-launch/busy-cursor-before" 2>/dev/null || true)
        if [ -f "$HOME/.config/ng-launch/busy-cursor-before" ]; then
            if [ -n "$before" ]; then kwriteconfig6 --file klaunchrc --group FeedbackStyle --key BusyCursor "$before" 2>/dev/null || true
            else kwriteconfig6 --file klaunchrc --group FeedbackStyle --key BusyCursor --delete 2>/dev/null || true; fi
        fi
        rm -rf "$HOME/.config/ng-launch"
        dbus-send --session --dest=org.kde.KWin /KWin org.kde.KWin.reconfigure 2>/dev/null || true
        ok "KWin NG removed (the launch feedback and the title bars are as they were, from the next login)"
    fi
    # the file change service is the one thing of ours outside the home folder: removed as root, with its journal
    # (a file that could not be removed makes the whole step fail: then the sources stay for the command below)
    if gone fsevents && { [ -e /usr/local/libexec/ng-fseventsd ] || [ -e /etc/systemd/system/ng-fsevents.service ]; }; then
        if as_root sh -c 'left=0; systemctl disable --now ng-fsevents 2>/dev/null; if systemctl is-active --quiet ng-fsevents 2>/dev/null; then echo "the service ng-fsevents could not be stopped: nothing of it was removed" >&2; exit 3; fi; rm -f /usr/local/libexec/ng-fseventsd /etc/systemd/system/ng-fsevents.service /etc/dbus-1/system.d/org.ng.FsEvents1.conf || left=1; rm -rf /var/lib/ng-fsevents /etc/ng-fsevents || left=1; systemctl daemon-reload; exit $left'; then
            ok "file change service removed, with its journal"
        else
            warn "the file change service is still installed; to remove it: sudo $SRC/ng-fsevents/packaging/try-here.sh remove"
            keep_fsevents=1 # (its sources stay, or that command would have nothing to run)
        fi
    fi
    if gone transcribe && { [ -d "$SRC/whisper.cpp" ] || [ -d "$share/ng-transcribe" ]; }; then
        rm -rf "$SRC/whisper.cpp" "$share/ng-transcribe"
        ok "transcription removed (whisper.cpp and its speech model)"
    fi
    if [ -z "$ONLY" ]; then
        rm -rf "$SRC/breeze-ng" "$SRC/dolphin-ng" "$SRC/neoline-icons" "$SRC/dialog-ng" "$SRC/dialog-ng-src" "$SRC/ng-recent" "$SRC/settings-ng" "$SRC/system-monitor-ng" "$SRC/menu-ng" "$SRC/notify-ng" "$SRC/logs"
        [ "${keep_fsevents:-0}" = 1 ] || rm -rf "$SRC/ng-fsevents"
        rm -rf "${XDG_CACHE_HOME:-$HOME/.cache}/ng-installer"
        ok "sources and logs removed"
    else
        # (each part's own sources)
        gone dolphin && rm -rf "$SRC/dolphin-ng"
        gone icons && rm -rf "$SRC/neoline-icons"
        gone dialog && rm -rf "$SRC/dialog-ng" "$SRC/dialog-ng-src"
        gone recent && rm -rf "$SRC/ng-recent"
        gone settings && rm -rf "$SRC/settings-ng"
        gone monitor && rm -rf "$SRC/system-monitor-ng"
        gone menu && rm -rf "$SRC/menu-ng"
        gone notify && rm -rf "$SRC/notify-ng"
        gone fsevents && [ "${keep_fsevents:-0}" != 1 ] && rm -rf "$SRC/ng-fsevents"
        gone breeze && rm -rf "$SRC/breeze-ng"
        gone recent && [ -e /usr/local/libexec/ng-fseventsd ] && ! gone fsevents && warn "the file change service is still installed and has no use without Recent Files: --uninstall --only fsevents removes it"
        true
    fi

    # 3. what is not in the home folder
    local manifests=() m
    for m in "$SRC"/external/*/build/install_manifest.txt; do [ -f "$m" ] && manifests+=("$m"); done
    if [ ${#manifests[@]} -gt 0 ] && gone effects; then
        warn "The KWin effects built here (Better Blur DX; KDE Rounded Corners from an earlier run) are system files and stay installed; to remove them:"
        for m in "${manifests[@]}"; do printf '      sudo xargs rm -f < %s\n' "$m"; done
    fi
    if [ -z "$ONLY" ]; then printf '\n  Your settings (dolphinrc, breezengrc) are kept. Log out and in once to finish.\n'
    else printf '\n  The other parts stay as they are. Log out and in once to finish.\n'; fi
}
ONLY=$(printf '%s' "$ONLY" | sed 's/\blaunch\b/kwin/g') # (the part's name until 2026-12)
if [ "$UNINSTALL" = 1 ]; then
    if [ -n "$ONLY" ]; then
        IFS=',' read -ra asked <<<"$ONLY"
        for w in "${asked[@]}"; do
            case " ${KEYS[*]} " in *" $w "*) ;; *) die "unknown part: $w ($KEYS_TEXT)" ;; esac
        done
    fi
    if [ "$YES" != 1 ]; then
        # (asked on the terminal even when the input is a pipe; with no terminal at all nothing is removed unasked)
        if [ -t 0 ]; then exec 4<&0; elif ! { exec 4</dev/tty; } 2>/dev/null; then
            echo "Nothing removed: there is no terminal to ask on. To remove without being asked: --uninstall --yes"
            exit 1
        fi
        if [ -n "$ONLY" ]; then printf '%sRemove these parts of the NG desktop: %s? [y/N]%s ' "$B" "$ONLY" "$R"
        else printf '%sRemove Dolphin NG, Breeze NG, the NeoLine icons, Dialog NG, Recent Files, KWin NG, Settings NG, System Monitor NG, Menu NG, Notify NG, the corrected Qt and their sources, and go back to Breeze? [y/N]%s ' "$B" "$R"; fi
        read -r -u 4 answer || answer=""
        exec 4<&-
        case "$answer" in y|Y|yes|s|S|si|sì) ;; *) echo "Nothing removed."; exit 0 ;; esac
    fi
    uninstall
    exit 0
fi

# ---- the parts (in the order of KEYS, at the top)
NAMES=("Dolphin NG" "Breeze NG" "NeoLine icons" "Dialog NG" "Recent Files" "  in real time" "KWin NG" "Settings NG" "System Monitor NG" "Menu NG" "Notify NG" "Blur" "Transcription" "Corrected Qt [dev]")
NOTES=("the file manager: cards view, two-line list, glass sidebar, previews" "widget style and window decoration: Soft, Glass and Aurora Glass" "outline icon themes: NeoLine (colour, white, yellow) and Aurora (Filo, Vetro, Gemma)"
       "the file dialog of every KDE app, like Dolphin NG: rows, quick preview, filters, glass sidebar"
       "what happened lately to your files, and with which application; for Dolphin NG and Dialog NG"
       "a SYSTEM SERVICE (root, outside the home folder) that sees what changes anywhere in the home; needs Recent Files"
       "three effects of KWin's (Wayland): a starting program shows its window's shape at once, title bars continue the window, a light runs round the window in front"
       "System Settings reorganised: nine categories, a home page and redrawn pages (Plasma 6.8 or later)"
       "what is using the computer, app by app; close it or slow it down (not the system's own processes)"
       "an application menu for the panel: pinned programs, last files, plain groups, one search (KDE Frameworks 6.33 or later)"
       "a bell for the panel: the notifications, the jobs and their history in a column at the side (Plasma 6.8 or later)"
       "Better Blur DX, the blur behind the glass: a THIRD-PARTY project, installed system-wide (sudo)"
       "speech to text for Dolphin NG, offline (whisper.cpp): a 550 MB model download"
       "not needed for the normal look: for developers, and for trying the rare cases; a quarter of an hour or more, 3 GB")
PICK=(1 1 1 1 1 0 1 1 1 1 1 0 0 0) # the system service, the third-party effects, the transcription (a large download) and the developer options are opt-in
SHOWN=() # the places in KEYS of the parts that are in the list
for i in "${!KEYS[@]}"; do if ! is_dev "${KEYS[$i]}" || [ "$DEV" = 1 ] || qt_installed; then SHOWN+=("$i"); fi; done
if qt_installed; then
    still=""; if qt_running; then still=" (the running desktop keeps the corrected one until the next login)"; fi
    case "$(qt_state)" in
        yes) note="INSTALLED, stays as it is" ;;
        off) note="INSTALLED, but switched off$still; tick it to switch it on again" ;;
        stale) note="INSTALLED for another Qt, so the distribution's is used$still; tick it to build it again" ;;
        *) note="INSTALLED, but its state could not be read (~/.local/qt-ng/qt-ng status); tick it to put it right" ;;
    esac
    for i in "${!KEYS[@]}"; do if [ "${KEYS[$i]}" = qt ]; then NOTES[$i]="$note. Not needed for the normal look: for developers"; fi; done
fi
pick() { local i; for i in "${!KEYS[@]}"; do [ "${KEYS[$i]}" = "$1" ] && { [ "${PICK[$i]}" = 1 ]; return; }; done; return 1; }
unpick() { local i; for i in "${!KEYS[@]}"; do [ "${KEYS[$i]}" = "$1" ] && PICK[$i]=0; done; return 0; }
any_pick() { local p; for p in "${PICK[@]}"; do [ "$p" = 1 ] && return 0; done; return 1; }
if [ -n "$ONLY" ]; then
    for i in "${!KEYS[@]}"; do PICK[$i]=0; done
    IFS=',' read -ra wanted <<<"$ONLY"
    for w in "${wanted[@]}"; do
        found=0
        for i in "${!KEYS[@]}"; do [ "${KEYS[$i]}" = "$w" ] && PICK[$i]=1 && found=1; done
        [ "$found" = 1 ] || die "unknown part: $w ($KEYS_TEXT)"
    done
fi

# questions are read from the terminal, also when the script itself comes from a pipe
TTY=""
if [ "$YES" = 0 ] && { exec 3</dev/tty; } 2>/dev/null; then TTY=1; fi

lib_version() { # library base name -> its version, from the installed library's file name
    # (one path at a time: Ubuntu 26.04's readlink, of the Rust coreutils, prints nothing at all when the first of them is
    # not there, and every version was unknown)
    local file
    for file in /usr/lib*/"$1".so.[0-9] /usr/lib/*/"$1".so.[0-9]; do
        [ -e "$file" ] || continue
        basename "$(readlink -f "$file")" | sed -n 's/.*\.so\.//p'
        return 0
    done
    return 0
}
older() { [ -n "$1" ] && [ "$1" != "$2" ] && [ "$(printf '%s\n%s\n' "$1" "$2" | sort -V | head -n1)" = "$1" ]; }
HAVE_QT=$(lib_version libQt6Core); HAVE_KF=$(lib_version libKF6CoreAddons); HAVE_PLASMA=$(lib_version libPlasma)
too_old_for() { # the lowest Plasma, Qt and KDE Frameworks a part needs: what is missing, in words; nothing when it can be built
    if older "$HAVE_PLASMA" "$1"; then echo "it needs Plasma $1 or later, this system has Plasma $HAVE_PLASMA"
    elif older "$HAVE_QT" "$2"; then echo "it needs Qt $2 or later, this system has Qt $HAVE_QT"
    elif older "$HAVE_KF" "$3"; then echo "it needs KDE Frameworks $3 or later, this system has $HAVE_KF"; fi
}
# What this computer cannot have, and why: not offered, and left out with a word when it was asked for (by name, or by
# --yes). The file change service only where it can work; Settings NG starts from System Settings 6.8 and has Plasma
# 6.8's screens page: an older Plasma cannot build it (the numbers are those of its CMakeLists.txt)
# (System Monitor NG asks for less than the threshold for every part, NEED_QT and NEED_KF below: Qt 6.8, KDE Frameworks
# 6.20, and libksysguard and KWayland, which come with Plasma; it builds on Plasma 6.6)
declare -A CANNOT=()
FSE_NO=$(fsevents_cannot)
[ -z "$FSE_NO" ] || CANNOT[fsevents]=$(fsevents_why "$FSE_NO")
CANNOT[kwin]=$(too_old_for 6.8 6.10 6.23) # (KWin's own library changes with every version: these are made for the one of 6.8)
CANNOT[settings]=$(too_old_for 6.8 6.11 6.30)
CANNOT[menu]=$(too_old_for 6.0 6.8 6.33)
CANNOT[notify]=$(too_old_for 6.8 6.10 6.30) # (Plasma's library of the notifications as it is in 6.8)
# (the corrections are made for these versions; what else can stand in the way is told by "qt-ng can", when it is there)
if [ -e /run/ostree-booted ]; then CANNOT[qt]="this is an image-based system, where the tools to build Qt cannot simply be installed"
elif [ -z "$HAVE_QT" ] || older "$HAVE_QT" 6.10 || ! older "$HAVE_QT" 6.13; then CANNOT[qt]="the corrections are made for Qt 6.10 to 6.12, this system has ${HAVE_QT:-none}"; fi
cannot_out() { local i; for i in "${!KEYS[@]}"; do [ -z "${CANNOT[${KEYS[$i]}]:-}" ] || PICK[$i]=0; done; }
for i in "${!KEYS[@]}"; do
    why="${CANNOT[${KEYS[$i]}]:-}"
    [ -n "$why" ] || continue
    NOTES[$i]="NOT AVAILABLE HERE: $why"
    if [ "${KEYS[$i]}" = qt ] && qt_installed; then
        if [ "$(qt_state)" = yes ]; then NOTES[$i]+=". The one that is installed stays as it is: --uninstall --only qt removes it"
        else NOTES[$i]+=". The one that is installed is not used: --uninstall --only qt removes it"; fi
    fi
    # (with the list of the parts on the screen, its line there says it)
    if [ "${PICK[$i]}" = 1 ] && { [ -z "$TTY" ] || [ -n "$ONLY" ]; }; then
        name="${NAMES[$i]}"; [ "${KEYS[$i]}" = fsevents ] && name="Recent Files in real time"
        warn "$name is left out: $why"
    fi
done
cannot_out
if [ "$DEV" = 1 ] && ! pick qt && [ -z "${CANNOT[qt]:-}" ] && { [ -z "$TTY" ] || [ -n "$ONLY" ]; }; then warn "--dev only shows the developer options in the list; the corrected Qt is installed by its name: --only qt"; fi
any_pick || { echo "Nothing else was selected: nothing to do."; exit 0; }

banner() {
    printf '\n%s' "$MA"
    cat <<'END'
   _  _  ___     _        _   _
  | \| |/ __|   __| |___ __| |_| |_ ___ _ __
  | .` | (_ |  / _` / -_|_-< / /  _/ _ \ '_ \
  |_|\_|\___|  \__,_\___/__/_\_\\__\___/ .__/
                                       |_|
END
    printf '%s  %sDolphin NG · Breeze NG · NeoLine%s\n' "$R" "$B" "$R"
    printf '  %sby Morzilla, built with Claude (Anthropic) on top of KDE software%s\n' "$D" "$R"
}

# what the transcription part is, and what it is not: shown before it is installed
transcribe_notice() {
    printf '\n%sTranscription%s (optional): speech to text for the "Transcribe" quick action of Dolphin NG.\n' "$B" "$R"
    printf '  · It builds %swhisper.cpp%s (MIT, github.com/ggml-org/whisper.cpp) in ~/.local/src and downloads the speech\n' "$B" "$R"
    printf '    model %sggml-large-v3-turbo-q5_0%s from Hugging Face: about %s550 MB%s, about 1 GB of disk with the build.\n' "$B" "$R" "$B" "$R"
    printf '    The model is OpenAI'"'"'s Whisper large-v3-turbo (MIT licence), converted by the whisper.cpp project.\n'
    printf '  · It runs only on this computer: your recordings are not uploaded anywhere.\n'
    printf '  · It uses the processor: a recording takes about as long as it lasts to transcribe (half of the\n'
    printf '    cores, low priority, so the desktop stays usable). No graphics card is needed or used.\n'
    printf '  · Transcripts can be wrong: names, numbers and technical words especially, and on silence or music it\n'
    printf '    can write words nobody said. Check them before you rely on them; do not use them where a mistake\n'
    printf '    matters (legal, medical, financial).\n'
    printf '  · Recording or transcribing other people may need their consent where you live: that is up to you.\n'
    printf '  · Not affiliated with OpenAI or with the whisper.cpp project. No warranty of any kind.\n'
}

# a checklist: arrows or j/k move, space toggles, a = all, n = none, enter confirms
checklist() {
    local cur=0 key rest n=${#SHOWN[@]} i line # (cur: the line in the list, i: the place in KEYS)
    printf '\n%sWhat do you want to install?%s  %s↑/↓ move · space toggle · a all · n none · enter confirm%s\n' "$B" "$R" "$D" "$R"
    while :; do
        for line in "${!SHOWN[@]}"; do
            i=${SHOWN[$line]}
            local mark="[ ]" pointer="  "
            [ "${PICK[$i]}" = 1 ] && mark="${GR}[x]${R}"
            [ "$line" = "$cur" ] && pointer="${CY}> ${R}"
            printf '\r\e[K%s%s %s%-18s%s %s%s%s\n' "$pointer" "$mark" "$B" "${NAMES[$i]}" "$R" "$D" "${NOTES[$i]}" "$R"
        done
        IFS= read -rsn1 -u 3 key || key=""
        case "$key" in
            $'\e') read -rsn2 -t 0.05 -u 3 rest || rest=""
                   case "$rest" in '[A') cur=$(( (cur + n - 1) % n )) ;; '[B') cur=$(( (cur + 1) % n )) ;; esac ;;
            k) cur=$(( (cur + n - 1) % n )) ;;
            j) cur=$(( (cur + 1) % n )) ;;
            ' ') i=${SHOWN[$cur]}; PICK[$i]=$(( 1 - PICK[$i] )) ;;
            a) for i in "${!KEYS[@]}"; do is_dev "${KEYS[$i]}" || PICK[$i]=1; done ;; # (every part, however many there are; not the developer options)
            n) for i in "${!KEYS[@]}"; do PICK[$i]=0; done ;;
            '') break ;;
        esac
        cannot_out
        printf '\e[%dA' "$n"
    done
}

ask() { # question default(y/n)
    local answer hint="[Y/n]"
    [ "$2" = n ] && hint="[y/N]"
    printf '%s%s%s %s ' "$B" "$1" "$R" "$hint"
    IFS= read -r -u 3 answer || answer=""
    answer="${answer:-$2}"
    case "$answer" in y*|Y*|s*|S*) return 0 ;; *) return 1 ;; esac
}

choose() { # prompt option...  -> sets CHOICE
    local prompt="$1" answer i
    shift
    printf '%s%s%s\n' "$B" "$prompt" "$R"
    i=1
    for option in "$@"; do printf '  %s%d%s  %s\n' "$CY" "$i" "$R" "$option"; i=$((i + 1)); done
    printf '  choice [1]: '
    IFS= read -r -u 3 answer || answer=""
    case "$answer" in ''|*[!0-9]*) answer=1 ;; esac
    [ "$answer" -ge 1 ] && [ "$answer" -le $# ] || answer=1
    CHOICE=$answer
}

banner
if [ -n "$TTY" ]; then
    printf '\n%sBefore you start%s\n' "$B" "$R"
    printf '  · Everything goes into %s~/.local%s; your distribution'"'"'s Dolphin and Breeze are not touched.\n' "$B" "$R"
    printf '  · Build dependencies are installed with your package manager: that step asks for %ssudo%s.\n' "$B" "$R"
    printf '  · This installer and NeoLine are MIT; Dolphin NG and Breeze NG are GPL forks of KDE software,\n'
    printf '    not affiliated with KDE. No warranty of any kind. Full notices: %s--licence%s\n' "$B" "$R"
    [ -z "$ONLY" ] && checklist
    any_pick || { echo; echo "Nothing selected: nothing to do."; exit 0; }
    if pick effects; then
        printf '\n%sBlur%s is an external project, not part of this one: Better Blur DX (xarblu). It is installed\n' "$B" "$R"
        printf 'system-wide with sudo: from a package where there is one (on Fedora its COPR repository is enabled,\n'
        printf 'on Arch the AUR is used), else built from its repository. Problems with it belong to that project.\n'
        printf 'Details: %s--licence%s\n' "$B" "$R"
    fi
    if pick transcribe; then
        transcribe_notice
        ask "Install the transcription part, with the notes above?" n || unpick transcribe
    fi
    if [ "$DEPS" = 1 ] && ! ask $'\nInstall the build dependencies now (sudo)?' y; then DEPS=0; fi
    if [ "$APPLY_SET" = 0 ] && { pick breeze || pick icons; }; then
        if ask "Switch the desktop to it when done (style, decoration, colours, icons)?" n; then
            APPLY=aurora
            if pick breeze; then
                choose "Which look of Breeze NG?" "Aurora Glass: glass lit by the accent colour, soft lights and veils" "Soft: opaque sheets told apart by tone" "Glass: translucent windows blurred by the compositor"
                case "$CHOICE" in 2) APPLY=soft ;; 3) APPLY=glass ;; esac
            fi
            if pick icons; then
                choose "Which icons?" "NeoLine White: white places, file types in colour" "NeoLine: everything in the colour of its kind" "NeoLine Yellow: yellow places, file types in colour" \
                    "Aurora Filo: one hairline, one detail in Aurora's colours" "Aurora Vetro: outlines with a veil of Aurora's colours" "Aurora Gemma: bodies filled in the colour of their kind" \
                    "Aurora Pieno: one colour, filled, details cut out" "Aurora Velo: one colour, filled, details as a veil" \
                    "NeoLine Accent Light: outlines in the accent, for a light desktop" "NeoLine Accent Dark: outlines in the accent, for a dark desktop"
                case "$CHOICE" in 2) ICONS=NeoLine ;; 3) ICONS=NeoLine-Yellow ;; 4) ICONS=Aurora-Filo ;; 5) ICONS=Aurora-Vetro ;; 6) ICONS=Aurora-Gemma ;; 7) ICONS=Aurora-Pieno ;; 8) ICONS=Aurora-Velo ;; 9) ICONS=NeoLine-Accent-Light ;; 10) ICONS=NeoLine-Accent-Dark ;; *) ICONS=NeoLine-White ;; esac
                if [ -z "$ICON_THEMES" ] && ! ask "Install the other icon themes too (to switch later in System Settings)?" y; then
                    ICON_THEMES="$ICONS"
                fi
                case "$ICONS" in Aurora-Pieno|Aurora-Velo) ask "Give these one-colour icons a tinge of the accent colour?" n && ICON_ACCENT=1 ;; esac
            fi
        fi
    fi
    printf '\n%sSummary%s\n' "$B" "$R"
    for i in "${!KEYS[@]}"; do [ "${PICK[$i]}" = 1 ] && printf '  %s•%s %s\n' "$GR" "$R" "${NAMES[$i]}"; done
    printf '  dependencies: %s   switch the desktop: %s   compile jobs: %s\n' "$([ "$DEPS" = 1 ] && echo yes || echo no)" "${APPLY:-no}${APPLY:+ + $ICONS}" "$JOBS"
    ask $'\nGo?' y || { echo "Nothing was changed."; exit 0; }
fi
SESSION="${XDG_SESSION_TYPE:-}"; [ -n "$SESSION" ] || { [ -n "${WAYLAND_DISPLAY:-}" ] && SESSION=wayland || SESSION=x11; }
want() { local i; for i in "${!KEYS[@]}"; do [ "${KEYS[$i]}" = "$1" ] && [ "${PICK[$i]}" = 1 ] && return 0; done; return 1; }

# KWin NG's effects are plugins of the Wayland compositor (kwin_wayland): there is no such thing on X11. Left out
# there, with a word.
if [ "$SESSION" != wayland ] && want kwin; then
    [ -n "$ONLY" ] && warn "KWin NG is left out: its effects work in a Wayland session only (this one is $SESSION)"
    unpick kwin
fi

# ---- 1. dependencies
# A package transaction is never run blindly. It is simulated first, and if it would remove packages, downgrade
# them, or upgrade the desktop itself (Plasma, KWin, KDE Frameworks, Qt, the display stack), it does not go
# ahead: from a terminal you see what would change and decide (default: no), otherwise the step is skipped with
# a warning. (On Fedora, installing kwin-devel once pulled a whole newer Plasma that no longer has the X11
# session, and removed the X11 packages of the running desktop.)
CORE='^(plasma|kwin|kf6-|libkf6|kf5-|qt6|libqt6|qt5|libqt5|libplasma|kdecoration|libkdecorations|libkworkspace|kscreen|powerdevil|sddm|breeze|kde-|xorg|xwayland|mesa|systemd|glibc|dbus)'
risky_changes() { # manager, simulated output -> one "name  what" line per change that needs a decision
    case "$1" in
        dnf) awk -v core="$CORE" '
                /^[A-Z][A-Za-z ]*:$/ { sec = $0; next }
                /^$/ { sec = ""; next }
                /^ [^ ]/ && sec != "" {
                    name = $1
                    if (sec ~ /^(Removing|Downgrading|Replacing)/) print name "  " tolower(substr(sec, 1, length(sec) - 1))
                    else if (sec ~ /^Upgrading/ && name ~ core) print name "  upgrading"
                }' <<<"$2" ;;
        apt) awk -v core="$CORE" '
                /^Remv / { print $2 "  removing" }
                /^Inst [^ ]+ \[/ && $2 ~ core { print $2 "  upgrading" }' <<<"$2" ;;
    esac
}
SYSTEM_UPDATED=0
PKGS_WHY="" # why safe_pkgs last said no: "declined" (a plan seen and refused), "unknown" (no plan could be made)
update_system() { # manager: bring the whole system up to date (once per run)
    [ "$SYSTEM_UPDATED" = 1 ] && return 1
    SYSTEM_UPDATED=1
    say "Updating the system first"
    if [ "$1" = dnf ]; then
        $SUDO dnf upgrade --refresh -y || return 1
    else
        $SUDO apt-get update && $SUDO env DEBIAN_FRONTEND=noninteractive apt-get -y full-upgrade || return 1
    fi
    ok "system updated (if Plasma or KDE Frameworks were among the updates, log out and in once at the end)"
}
simulate() { # manager, command and packages -> the changes that need a decision
    local manager="$1" sim
    shift
    # (a simulation that did not give a plan says nothing about the plan: "SIMULATION-FAILED" instead of an empty,
    # reassuring list. dnf --assumeno ends with an error also after a good plan: told apart by what it printed)
    local status=0
    if [ "$manager" = dnf ]; then
        sim=$(LC_ALL=C $SUDO dnf "$@" --assumeno 2>&1) || status=$?
        if [ "$status" != 0 ] && ! grep -qE 'Transaction Summary|Nothing to do|Operation aborted|already installed' <<<"$sim"; then
            echo "SIMULATION-FAILED"; printf '%s\n' "$sim" | tail -n 4; return 0
        fi
        risky_changes dnf "$sim"
    else
        sim=$(LC_ALL=C $SUDO apt-get -s "$@" 2>&1) || status=$?
        if [ "$status" != 0 ]; then echo "SIMULATION-FAILED"; printf '%s\n' "$sim" | tail -n 4; return 0; fi
        risky_changes apt "$sim"
    fi
}
safe_pkgs() { # manager (dnf or apt-get), command and packages (without -y)
    local manager="$1" changes
    shift
    changes=$(simulate "$manager" "$@")
    PKGS_WHY=""
    if [ "$(head -n1 <<<"$changes")" = SIMULATION-FAILED ]; then
        warn "\"$manager $*\" could not be worked out (nothing was changed):"
        tail -n +2 <<<"$changes" | sed 's/^/      /'
        PKGS_WHY=unknown
        return 1
    fi
    # Only upgrades of the system's own packages: the system is behind the repositories (a live image, a machine
    # not updated in a while). The way out is to update it as a whole, not to stop: from a terminal it is asked
    # (default yes); without questions (--yes, the graphical installer) only when --update-system says so, which
    # the graphical installer passes when its own box for it is ticked. Then the step is simulated again.
    if [ -n "$changes" ] && ! grep -qvE '  upgrading$' <<<"$changes"; then
        local update=1
        # (an X11 session and an update of Plasma or KWin: newer Plasma has no X11 session any more, the next login
        # would be Wayland. Never done without asking; from a terminal it is explained, default no)
        if [ "$SESSION" = x11 ] && grep -qE '^(plasma|kwin|libkwin|libplasma)' <<<"$changes"; then
            warn "you are in an X11 session, and updating would bring a newer Plasma: it may have no X11 session any more,"
            warn "and the next login would be Wayland."
            if [ -n "$TTY" ] && [ "$YES" = 0 ]; then
                ask "  Update the whole system anyway?" n || update=0
            else
                update=0
            fi
        elif [ -n "$TTY" ] && [ "$YES" = 0 ]; then
            warn "\"$manager $*\" needs a newer version of packages of your system:"
            printf '%s\n' "$changes" | head -n 12 | sed 's/^/      /'
            ask "  Update the whole system now (recommended)?" y || update=0
        elif [ "${UPDATE_SYSTEM:-0}" != 1 ]; then
            warn "\"$manager $*\" needs a newer version of packages of your system:"
            printf '%s\n' "$changes" | head -n 12 | sed 's/^/      /'
            update=0
        fi
        [ "$update" = 0 ] && { warn "the system was not updated (that is never done unasked): update it by hand, run the installer from a terminal to be asked, or allow it (--update-system; in the graphical installer, the box under the dependencies)"; }
        if [ "$update" = 1 ] && update_system "$manager"; then
            changes=$(simulate "$manager" "$@")
        fi
    fi
    if [ -n "$changes" ]; then
        warn "\"$manager $*\" would change packages of the desktop itself:"
        printf '%s\n' "$changes" | head -n 25 | sed 's/^/      /'
        [ "$(printf '%s\n' "$changes" | wc -l)" -gt 25 ] && echo "      ..."
        if [ -n "$TTY" ] && [ "$YES" = 0 ]; then
            printf '  It would remove or downgrade packages of your desktop: safer to install by hand.\n'
            ask "  Go on with this anyway?" n || { warn "skipped: $manager $*"; PKGS_WHY=declined; return 1; }
        else
            PKGS_WHY=declined
            warn "skipped (nothing was changed): it would remove or downgrade packages. Run the installer from a terminal to decide."
            return 1
        fi
    fi
    # (apt works its plan out again now: when the one just looked at removed nothing, this one may not either)
    if [ "$manager" = dnf ]; then $SUDO dnf "$@" -y
    elif [ -z "$changes" ]; then $SUDO apt-get "$@" -y --no-remove
    else $SUDO apt-get "$@" -y; fi
}

# The parts that are built (Dolphin NG, Breeze NG, Dialog NG, the KWin effects) need a recent Qt and KDE Frameworks:
# on a system with older ones the build cannot succeed, however complete its development files. Said here, before
# anything is installed or downloaded, and those parts are left out (no failure, no report to send). The numbers are
# the highest of the lowest the sources ask for (their CMakeLists.txt; Dolphin NG's 6.23 for KDE Frameworks, Breeze NG
# would do with 6.22): one threshold for all, raise them here when those are raised.
NEED_QT=6.10 NEED_KF=6.23
if older "$HAVE_QT" "$NEED_QT" || older "$HAVE_KF" "$NEED_KF"; then
    say "This system is too old for the parts that are built"
    printf '  It has Qt %s and KDE Frameworks %s; they need Qt %s and KDE Frameworks %s or later\n' "${HAVE_QT:-?}" "${HAVE_KF:-?}" "$NEED_QT" "$NEED_KF"
    printf '  (%s).\n' "$(. /etc/os-release 2>/dev/null; echo "${PRETTY_NAME:-this distribution}")"
    printf '  Dolphin NG, Breeze NG, Dialog NG, Recent Files with its service, KWin NG, Settings NG, System Monitor NG,\n'
    printf '  Menu NG, Notify NG, the blur and the developer options are left out:\n'
    printf '  nothing of them is downloaded or built.\n'
    printf '  They should work on Kubuntu 26.04, Fedora 44 and later, and rolling distributions with a current Plasma.\n'
    # (everything but the icons, which are not built. Recent Files is shown by Dolphin NG and Dialog NG: without them it
    # and its service have no use)
    for i in "${!KEYS[@]}"; do [ "${KEYS[$i]}" = icons ] || PICK[$i]=0; done
    if ! any_pick; then
        echo
        echo "Nothing else was selected: nothing to do. (The NeoLine icons can be installed on their own: --only icons.)"
        exit 0
    fi
    DEPS=0 # (what is left, the icons, is not built: no development packages to install)
fi

# The icons alone are not built: they are drawn by a Python script. No development packages for them, only git and
# Python, which are checked for and asked of the user when missing
only_icons() { local i; for i in "${!KEYS[@]}"; do [ "${KEYS[$i]}" = icons ] || [ "${PICK[$i]}" = 0 ] || return 1; done; want icons; }
if [ "$DEPS" = 1 ] && only_icons; then
    DEPS=0
    [ "$DEPS_ONLY" = 1 ] && { ok "the icons need no build dependencies"; exit 0; }
    command -v git >/dev/null && command -v python3 >/dev/null || die "the icons need git and python3: install them with your package manager and run this again."
fi

# What Settings NG, System Monitor NG, Menu NG and Notify NG are built with, as their CMakeLists.txt ask for it (Settings NG's list is that of
# its redrawn pages too, which are coming one after the other): CMake packages, and pkg-config's modules. Checked before
# building; dnf and zypper install them by these names, "cmake(...)" and "pkgconfig(...)", apt and pacman by the packages'
SETTINGS_NEEDS=(Qt6QuickWidgets Qt6Quick Qt6Qml KF6Auth KF6Crash KF6ItemViews KF6ItemModels KF6KCMUtils KF6I18n KF6KIO KF6Service KF6IconThemes
    KF6WidgetsAddons KF6WindowSystem KF6XmlGui KF6DBusAddons KF6Config KF6GuiAddons KF6Kirigami KF6KirigamiPlatform KF6JobWidgets KF6Runner
    KF6ColorScheme KF6CoreAddons KF6NetworkManagerQt KNightTime PlasmaActivities PlasmaActivitiesStats KF6Screen PlasmaQuick
    module:xkbcommon module:xkbregistry module:libcanberra module:icu-i18n)
MONITOR_NEEDS=(Qt6Quick Qt6QuickControls2 Qt6Qml Qt6Widgets Qt6Network KF6Config KF6CoreAddons KF6DBusAddons KF6I18n KF6Kirigami KF6Service
    KF6WindowSystem KSysGuard KWayland module:libudev)
MENU_NEEDS=(Qt6Quick Qt6Qml Qt6Widgets KF6Config KF6CoreAddons KF6GuiAddons KF6IconThemes KF6KIO KF6Notifications KF6Runner KF6Service KF6Svg
    KF6WindowSystem Plasma PlasmaQuick PlasmaActivities PlasmaActivitiesStats LibKWorkspace)
NOTIFY_NEEDS=(Qt6Quick Qt6Qml Qt6Sql Qt6Widgets Qt6WaylandClient Qt6WaylandScannerTools KF6Auth KF6Config KF6CoreAddons KF6GlobalAccel KF6GuiAddons KF6ItemModels
    KF6I18n KF6JobWidgets KF6KIO KF6Notifications KF6Service KF6Svg KF6WindowSystem Plasma PlasmaQuick LayerShellQt LibNotificationManager
    PlasmaWaylandProtocols module:wayland-client)
capabilities() { # CMake packages and "module:name" of pkg-config: as rpm capabilities, into the array CAPS
    local name
    CAPS=('cmake(Qt6GuiPrivate)') # (Qt's private headers, not asked for by either: with them a window opens where it was left)
    for name in "$@"; do
        case "$name" in module:*) CAPS+=("pkgconfig(${name#module:})") ;; *) CAPS+=("cmake($name)") ;; esac
    done
}
# What a part only uses when it runs. Asked for only where it is not there: naming an installed package can upgrade it,
# and with it Plasma. Without one of them the part works, less what that one gives: a warning, not a failure.
run_time() { # title, package manager, packages
    local title="$1" manager="$2" name absent=()
    shift 2
    for name in "$@"; do
        case "$manager" in
            dnf|zypper) rpm -q --whatprovides "$name" ;;
            apt-get) dpkg-query -W -f '${Status}' "$name" | grep -q 'ok installed' ;;
            pacman) pacman -T "$name" ;;
        esac >/dev/null 2>&1 || absent+=("$name")
    done
    [ "${#absent[@]}" -gt 0 ] || return 0
    case "$manager" in
        pacman) pac_safe "${absent[@]}" ;;
        zypper) zyp_safe "${absent[@]}" ;;
        *) safe_pkgs "$manager" install "${absent[@]}" ;;
    esac || warn "$title: not installed, and used by it when it runs: ${absent[*]}"
    return 0
}

DEPS_MISSING=0 # (a required set of packages that could not be installed: --deps-only then says so with its status)
if [ "$DEPS" = 1 ]; then
    say "Build dependencies (sudo)"
    if command -v dnf >/dev/null; then
        safe_pkgs dnf install git cmake gcc-c++ extra-cmake-modules 'dnf-command(builddep)' python3 \
            poppler-utils qt6-qtmultimedia-devel qt6-qtsvg-devel kf6-frameworkintegration-devel ImageMagick || { warn "some build tools were not installed"; DEPS_MISSING=1; }
        # ffmpeg is only a runtime helper, and ffmpeg-free conflicts with the RPM Fusion ffmpeg many people have
        command -v ffmpeg >/dev/null || safe_pkgs dnf install ffmpeg-free || echo "ffmpeg not installed: video thumbnails in the preview may be missing"
        # "dnf builddep" reads the source packages of the distribution: where their repositories are missing or cannot
        # be reached (a Fedora remix: Ultramarine 45, dialog-ng#3) it installs nothing. The same set is then asked
        # for by what the CMakeLists look for, as cmake() capabilities, which need the binary repositories only
        if safe_pkgs dnf builddep dolphin breeze || safe_pkgs dnf builddep dolphin plasma-breeze; then
            :
        elif [ "$PKGS_WHY" != declined ] && safe_pkgs dnf install 'cmake(Qt6Core)' 'cmake(Qt6Concurrent)' 'cmake(Qt6Widgets)' 'cmake(Qt6Gui)' 'cmake(Qt6DBus)' \
            'cmake(Qt6GuiPrivate)' 'cmake(Qt6Multimedia)' 'cmake(Qt6MultimediaWidgets)' 'cmake(Qt6Quick)' 'cmake(Qt6Svg)' 'cmake(Qt6Qml)' \
            'cmake(KF6KCMUtils)' 'cmake(KF6NewStuff)' 'cmake(KF6CoreAddons)' 'cmake(KF6I18n)' 'cmake(KF6DBusAddons)' 'cmake(KF6Bookmarks)' \
            'cmake(KF6Config)' 'cmake(KF6KIO)' 'cmake(KF6Parts)' 'cmake(KF6Solid)' 'cmake(KF6IconThemes)' 'cmake(KF6Completion)' \
            'cmake(KF6TextWidgets)' 'cmake(KF6Notifications)' 'cmake(KF6Crash)' 'cmake(KF6WindowSystem)' 'cmake(KF6WidgetsAddons)' \
            'cmake(KF6Codecs)' 'cmake(KF6GuiAddons)' 'cmake(KF6ColorScheme)' 'cmake(KF6FileMetaData)' 'cmake(KF6Baloo)' 'cmake(KF6BalooWidgets)' \
            'cmake(KF6FrameworkIntegration)' 'cmake(KDecoration3)' 'cmake(KF6XmlGui)' 'cmake(KF6DocTools)' 'cmake(Phonon4Qt6)'; then
            :
        else
            warn "the build dependencies of Dolphin and Breeze were not installed"
            DEPS_MISSING=1
        fi
        want breeze && { safe_pkgs dnf install kf6-kirigami-devel || warn "Kirigami's development files were not installed: Aurora for Qt Quick applications will be left out"; }
        # (the same way out for KIO, the library of Dialog NG: without it the build stopped at the first package CMake
        # did not find, KF6Crash)
        if want dialog; then
            if safe_pkgs dnf builddep kf6-kio; then
                :
            elif [ "$PKGS_WHY" != declined ] && safe_pkgs dnf install 'cmake(Qt6Network)' 'cmake(Qt6Xml)' 'cmake(Qt6Test)' 'cmake(Qt6Core5Compat)' 'cmake(Qt6UiPlugin)' \
                'cmake(Qt6Qml)' 'cmake(KF6Archive)' 'cmake(KF6Auth)' 'cmake(KF6Bookmarks)' 'cmake(KF6ColorScheme)' 'cmake(KF6Completion)' 'cmake(KF6Config)' \
                'cmake(KF6ConfigWidgets)' 'cmake(KF6CoreAddons)' 'cmake(KF6Crash)' 'cmake(KF6DBusAddons)' 'cmake(KF6DocTools)' 'cmake(KF6GuiAddons)' \
                'cmake(KF6I18n)' 'cmake(KF6IconThemes)' 'cmake(KF6ItemViews)' 'cmake(KF6JobWidgets)' 'cmake(KF6KDED)' 'cmake(KF6Notifications)' \
                'cmake(KF6Service)' 'cmake(KF6Solid)' 'cmake(KF6Wallet)' 'cmake(KF6WidgetsAddons)' 'cmake(KF6WindowSystem)' 'cmake(KF6XmlGui)' \
                'pkgconfig(mount)' libacl-devel; then
                :
            else
                warn "dialog: could not install the build dependencies of KIO"
            fi
        fi
        want recent && { safe_pkgs dnf install kf6-kio-devel kf6-kstatusnotifieritem-devel || warn "recent: KIO's or KStatusNotifierItem's development files were not installed"; }
        if want settings; then
            capabilities "${SETTINGS_NEEDS[@]}"
            safe_pkgs dnf install "${CAPS[@]}" || { warn "settings: Settings NG's development files were not installed"; DEPS_MISSING=1; }
            run_time "Settings NG" dnf plasma-pa plasma-nm kf6-prison kf6-bluez-qt kf6-kitemmodels kf6-kirigami kf6-kcmutils kf6-qqc2-desktop-style plasma5support \
                kscreen plasma-workspace plasma-desktop kwin knighttime kscreenlocker powerdevil bluedevil upower kde-cli-tools kf6-kservice \
                xkeyboard-config iso-codes tzdata ocean-sound-theme
        fi
        if want monitor; then
            capabilities "${MONITOR_NEEDS[@]}"
            safe_pkgs dnf install "${CAPS[@]}" || { warn "monitor: System Monitor NG's development files were not installed"; DEPS_MISSING=1; }
            run_time "System Monitor NG" dnf kf6-kirigami kf6-qqc2-desktop-style ksystemstats
        fi
        if want menu; then
            capabilities "${MENU_NEEDS[@]}"
            safe_pkgs dnf install "${CAPS[@]}" || { warn "menu: Menu NG's development files were not installed"; DEPS_MISSING=1; }
            # (optional: with it a program can be uninstalled from its menu)
            safe_pkgs dnf install 'cmake(AppStreamQt)' || true
        fi
        if want notify; then
            capabilities "${NOTIFY_NEEDS[@]}"
            safe_pkgs dnf install "${CAPS[@]}" || { warn "notify: Notify NG's development files were not installed"; DEPS_MISSING=1; }
            # (Qt's SQLite driver, for the captures in the clipboard's history, is in Qt's own package here)
            run_time "Notify NG" dnf qt6-qt5compat plasma-pa kf6-kdeclarative kf6-kcmutils kf6-kirigami plasma-workspace
        fi
        # (what the distribution builds Qt Gui and the Wayland client with, less the databases and the rest of Qt)
        want qt && { safe_pkgs dnf install cmake ninja-build gcc-c++ patch perl rpm-build 'dnf-command(download)' procps-ng binutils xz qt6-qtbase-private-devel \
            vulkan-headers vulkan-loader-devel libxkbcommon-devel libxkbcommon-x11-devel xcb-util-devel xcb-util-cursor-devel xcb-util-image-devel \
            xcb-util-keysyms-devel xcb-util-renderutil-devel xcb-util-wm-devel libX11-devel libSM-devel libICE-devel dbus-devel glib2-devel harfbuzz-devel \
            freetype-devel fontconfig-devel libpng-devel libjpeg-turbo-devel libglvnd-devel mesa-libgbm-devel libdrm-devel wayland-devel at-spi2-core-devel \
            double-conversion-devel libb2-devel pcre2-devel libicu-devel zlib-devel libzstd-devel systemd-devel mtdev-devel \
            || { warn "qt: what Qt is built with was not installed"; DEPS_MISSING=1; }; }
        want kwin && { safe_pkgs dnf install kwin-devel kdecoration-devel libepoxy-devel libdrm-devel wayland-devel vulkan-loader-devel qt6-qtdeclarative-devel kf6-kconfig-devel kf6-kcoreaddons-devel kf6-kservice-devel kf6-kwindowsystem-devel || warn "KWin NG: its development files were not installed (KWin's, which must match the installed KWin, and KDecoration, epoxy)"; }
        if want effects; then
            # what the two READMEs list for Fedora; the X11 session needs the X11 flavour of the KWin headers.
            # (kwin-devel must match the installed KWin: if it needs a newer one, safe_pkgs stops here)
            safe_pkgs dnf install kwin-devel libepoxy-devel wayland-devel libdrm-devel plasma-workspace-devel libplasma-devel kdecoration-devel \
                qt6-qtbase-private-devel kf6-kwindowsystem-devel kf6-kconfigwidgets-devel kf6-kcmutils-devel kf6-ki18n-devel kf6-kio-devel \
                kf6-kcrash-devel kf6-kguiaddons-devel kf6-kglobalaccel-devel kf6-knotifications-devel kf6-kdeclarative-devel || true
            [ "$SESSION" = x11 ] && command -v kwin_x11 >/dev/null && { safe_pkgs dnf install kwin-x11-devel || true; }
        fi
    elif command -v apt-get >/dev/null; then
        $SUDO apt-get update
        safe_pkgs apt-get install git cmake g++ extra-cmake-modules python3 poppler-utils qt6-multimedia-dev qt6-svg-dev imagemagick ffmpeg || { warn "some build tools were not installed"; DEPS_MISSING=1; }
        if safe_pkgs apt-get build-dep dolphin breeze; then
            :
        elif [ "$PKGS_WHY" = declined ]; then
            # (a plan that was looked at and refused: the sources of the system are not touched to try it again)
            warn "the build dependencies of dolphin and breeze were not installed: the plan above was not accepted"
            DEPS_MISSING=1
        else
            # "apt build-dep" reads the build dependencies from the source packages, and the list of sources is
            # off on a fresh Ubuntu or Debian: switch it on (it only adds the source index) and try again
            warn "the source repositories are off: enabling them (deb-src) to read the build dependencies"
            for list in /etc/apt/sources.list.d/*.sources; do
                [ -f "$list" ] && $SUDO sed -i 's/^Types: deb$/Types: deb deb-src/' "$list"
            done
            if [ -f /etc/apt/sources.list ] && ! grep -q '^deb-src ' /etc/apt/sources.list; then
                $SUDO sh -c "sed -n 's/^deb /deb-src /p' /etc/apt/sources.list >> /etc/apt/sources.list"
            fi
            $SUDO apt-get update
            safe_pkgs apt-get build-dep dolphin breeze || { [ "$PKGS_WHY" = declined ] && DEPS_MISSING=1; } || die "the build dependencies of dolphin and breeze were not installed (apt-get build-dep dolphin breeze)."
        fi
        want breeze && { safe_pkgs apt-get install libkirigami-dev || safe_pkgs apt-get install libkf6kirigami-dev || warn "Kirigami's development files were not installed: Aurora for Qt Quick applications will be left out"; }
        want recent && { safe_pkgs apt-get install libkf6kio-dev libkf6statusnotifieritem-dev || warn "recent: KIO's or KStatusNotifierItem's development files were not installed"; }
        want kwin && { safe_pkgs apt-get install kwin-dev libkdecorations3-dev libepoxy-dev libdrm-dev libwayland-dev libvulkan-dev qt6-declarative-dev libkf6config-dev libkf6coreaddons-dev libkf6service-dev libkf6windowsystem-dev || warn "KWin NG: its development files were not installed (KWin's, which must match the installed KWin, and KDecoration, epoxy)"; }
        if want settings; then
            safe_pkgs apt-get install pkgconf qt6-base-dev qt6-base-private-dev qt6-declarative-dev libkf6auth-dev libkf6crash-dev libkf6itemviews-dev \
                libkf6itemmodels-dev libkf6kcmutils-dev libkf6i18n-dev libkf6kio-dev libkf6service-dev libkf6iconthemes-dev libkf6widgetsaddons-dev \
                libkf6windowsystem-dev libkf6xmlgui-dev libkf6dbusaddons-dev libkf6config-dev libkf6guiaddons-dev libkirigami-dev libkf6jobwidgets-dev \
                libkf6runner-dev libkf6colorscheme-dev libkf6coreaddons-dev libkf6networkmanagerqt-dev knighttime-dev libplasmaactivities-dev \
                libplasmaactivitiesstats-dev libkscreen-dev libplasma-dev libxkbcommon-dev libxkbregistry-dev libcanberra-dev libicu-dev \
                || { warn "settings: Settings NG's development files were not installed"; DEPS_MISSING=1; }
            run_time "Settings NG" apt-get plasma-pa plasma-nm qml6-module-org-kde-prison qml6-module-org-kde-bluezqt qml6-module-org-kde-kitemmodels \
                qml6-module-org-kde-kcmutils qml6-module-org-kde-kirigami qml6-module-org-kde-desktop qml6-module-org-kde-plasma-plasma5support \
                qml6-module-qtcore qml6-module-qtquick-dialogs qml6-module-qtquick-shapes kscreen plasma-workspace plasma-desktop kwin-wayland knighttime \
                libkscreenlocker6 powerdevil bluedevil upower kde-cli-tools libkf6service-bin xkb-data iso-codes tzdata ocean-sound-theme
        fi
        if want monitor; then
            safe_pkgs apt-get install pkgconf qt6-base-dev qt6-base-private-dev qt6-declarative-dev libkf6config-dev libkf6coreaddons-dev libkf6dbusaddons-dev \
                libkf6i18n-dev libkirigami-dev libkf6service-dev libkf6windowsystem-dev libksysguard-dev kwayland-dev libudev-dev \
                || { warn "monitor: System Monitor NG's development files were not installed"; DEPS_MISSING=1; }
            run_time "System Monitor NG" apt-get qml6-module-org-kde-kirigami qml6-module-org-kde-desktop qml6-module-qtcore qml6-module-qtquick-controls \
                qml6-module-qtquick-dialogs qml6-module-qtquick-layouts qml6-module-qtquick-shapes ksystemstats
        fi
        if want menu; then
            safe_pkgs apt-get install qt6-base-dev qt6-declarative-dev libkf6config-dev libkf6coreaddons-dev libkf6guiaddons-dev libkf6iconthemes-dev \
                libkf6kio-dev libkf6notifications-dev libkf6runner-dev libkf6service-dev libkf6svg-dev libkf6windowsystem-dev libplasma-dev libplasmaactivities-dev \
                libplasmaactivitiesstats-dev plasma-workspace-dev || { warn "menu: Menu NG's development files were not installed"; DEPS_MISSING=1; }
            safe_pkgs apt-get install libappstreamqt-dev || true
        fi
        if want notify; then
            safe_pkgs apt-get install pkgconf qt6-base-dev qt6-declarative-dev qt6-wayland-dev libkf6auth-dev libkf6config-dev libkf6coreaddons-dev \
                libkf6globalaccel-dev libkf6guiaddons-dev libkf6i18n-dev libkf6itemmodels-dev libkf6jobwidgets-dev libkf6kio-dev libkf6notifications-dev libkf6service-dev \
                libkf6svg-dev libkf6windowsystem-dev libplasma-dev liblayershellqtinterface-dev plasma-workspace-dev plasma-wayland-protocols libwayland-dev \
                || { warn "notify: Notify NG's development files were not installed"; DEPS_MISSING=1; }
            run_time "Notify NG" apt-get libqt6sql6-sqlite qml6-module-qt5compat-graphicaleffects qml6-module-qtquick-effects qml6-module-qtquick-shapes plasma-pa \
                qml6-module-org-kde-kquickcontrolsaddons qml6-module-org-kde-coreaddons qml6-module-org-kde-config qml6-module-org-kde-kcmutils \
                qml6-module-org-kde-kirigami plasma-workspace
        fi
        want qt && { safe_pkgs apt-get install ca-certificates curl cmake ninja-build g++ patch perl dpkg-dev pkgconf procps xz-utils qt6-base-private-dev \
            qt6-wayland-dev qt6-wayland-private-dev libvulkan-dev libxkbcommon-dev libxkbcommon-x11-dev libxcb1-dev libxcb-cursor-dev libxcb-glx0-dev \
            libxcb-icccm4-dev libxcb-image0-dev libxcb-keysyms1-dev libxcb-randr0-dev libxcb-render-util0-dev libxcb-render0-dev libxcb-shape0-dev \
            libxcb-shm0-dev libxcb-sync-dev libxcb-util-dev libxcb-xfixes0-dev libxcb-xinerama0-dev libxcb-xinput-dev libxcb-xkb-dev libx11-dev \
            libx11-xcb-dev libsm-dev libice-dev libdbus-1-dev libglib2.0-dev libharfbuzz-dev libfreetype-dev libfontconfig-dev libpng-dev libjpeg-dev \
            libgl-dev libegl-dev libgbm-dev libdrm-dev libwayland-dev libatspi2.0-dev libdouble-conversion-dev libb2-dev libpcre2-dev libicu-dev \
            zlib1g-dev libzstd-dev libmtdev-dev libmd4c-dev libmd4c-html0-dev || { warn "qt: what Qt is built with was not installed"; DEPS_MISSING=1; }; }
        want dialog && { safe_pkgs apt-get install qt6-base-dev-tools; safe_pkgs apt-get build-dep kf6-kio || safe_pkgs apt-get build-dep kio || warn "dialog: could not install the build dependencies of KIO"; }
        if want effects; then
            safe_pkgs apt-get install kwin-dev qt6-base-private-dev qt6-base-dev-tools qt6-tools-dev libkf6kcmutils-dev libkf6configwidgets-dev libdrm-dev \
                gettext libkf6crash-dev libkf6globalaccel-dev libkf6kio-dev libkf6service-dev libkf6notifications-dev || true
            [ "$SESSION" = x11 ] && command -v kwin_x11 >/dev/null && { safe_pkgs apt-get install kwin-x11-dev || true; }
        fi
    elif command -v pacman >/dev/null; then
        # pacman --needed says "warning: X is up to date -- skipping" for every package already there: not a warning
        # for us, and the installer's log was full of them. Its own status is kept.
        # (grep finds nothing to print when everything is there: that is not a failure, under set -e and pipefail)
        pac() {
            local status=0
            $SUDO env LC_ALL=C pacman "$@" 2>&1 | { grep -v -E '^warning: .+ is up to date -- skipping$' || true; } || status=$?
            return "$status"
        }
        # What asking for these packages would upgrade of what is installed. "--needed" leaves alone what is up to
        # date, but a package the local lists know a newer version of is upgraded on its own: a partial upgrade.
        pac_upgrades() {
            local n v cur
            LC_ALL=C pacman -Sp --needed --print-format '%n %v' "$@" 2>/dev/null | while read -r n v; do
                cur=$(LC_ALL=C pacman -Q "$n" 2>/dev/null | awk '{print $2}') || cur=""
                [ -n "$cur" ] && [ "$cur" != "$v" ] && echo "$n  upgrading ($cur -> $v)"
            done
            return 0
        }
        # Installed only when nothing already there is upgraded by it; else the whole system is updated first, when
        # that is agreed to (asked on a terminal; --update-system without questions), or nothing is done
        pac_safe() {
            local up
            up=$(pac_upgrades "$@")
            if [ -n "$up" ]; then
                warn "installing these would upgrade packages of your system on their own (a partial upgrade, which can break the desktop):"
                printf '%s\n' "$up" | head -n 15 | sed 's/^/      /'
                if { [ -n "$TTY" ] && [ "$YES" = 0 ] && ask "  Update the whole system first (pacman -Syu)?" y; } || { [ -z "$TTY" ] && [ "${UPDATE_SYSTEM:-0}" = 1 ]; }; then
                    $SUDO pacman -Syu --noconfirm || return 1
                else
                    warn "nothing was installed: update the system (sudo pacman -Syu) and run this again"
                    return 1
                fi
            fi
            pac -S --needed --noconfirm "$@"
        }
        # Arch has no "build-dep", but its packages carry their headers: installing Dolphin and Breeze themselves
        # brings every library they are built on. The rest are the tools and the few build-only libraries.
        # No "-Sy": refreshing the package lists without upgrading is a partial upgrade, which can break the desktop.
        # If a package is not found, update the system first (sudo pacman -Syu) and run this again.
        pac_safe git cmake base-devel extra-cmake-modules kdoctools qt6-tools python poppler qt6-multimedia qt6-svg imagemagick ffmpeg \
            dolphin breeze \
            kio kxmlgui kparts knewstuff kcmutils baloo baloo-widgets kfilemetadata kuserfeedback phonon-qt6 ktextwidgets kcompletion kcodecs kcrash kdbusaddons \
            kbookmarks knotifications solid kwidgetsaddons kitemviews kjobwidgets kservice ktexteditor kwallet plasma-activities packagekit-qt6 \
            kdecoration kwindowsystem kconfigwidgets kguiaddons ki18n kiconthemes kcoreaddons kcolorscheme frameworkintegration kirigami \
            || { warn "the build dependencies were not installed"; DEPS_MISSING=1; }
        want recent && { pac_safe kstatusnotifieritem || true; }
        if want settings; then
            pac_safe qt6-base qt6-declarative kauth kcrash kitemviews kitemmodels kcmutils ki18n kio kservice kiconthemes kwidgetsaddons kwindowsystem kxmlgui \
                kdbusaddons kconfig kguiaddons kirigami kjobwidgets krunner kcolorscheme kcoreaddons networkmanager-qt knighttime plasma-activities \
                plasma-activities-stats libkscreen libplasma libxkbcommon libcanberra icu || { warn "settings: Settings NG's packages were not installed"; DEPS_MISSING=1; }
            run_time "Settings NG" pacman plasma-pa plasma-nm prison bluez-qt qqc2-desktop-style plasma5support kscreen plasma-workspace plasma-desktop kwin \
                kscreenlocker powerdevil bluedevil upower kde-cli-tools xkeyboard-config iso-codes tzdata ocean-sound-theme
        fi
        if want monitor; then
            pac_safe qt6-base qt6-declarative kconfig kcoreaddons kdbusaddons ki18n kirigami kservice kwindowsystem libksysguard kwayland systemd-libs \
                || { warn "monitor: System Monitor NG's packages were not installed"; DEPS_MISSING=1; }
            run_time "System Monitor NG" pacman qqc2-desktop-style ksystemstats
        fi
        want menu && { pac_safe qt6-base qt6-declarative kconfig kcoreaddons kguiaddons kiconthemes kio knotifications krunner kservice ksvg kwindowsystem libplasma \
            plasma-activities plasma-activities-stats plasma-workspace appstream-qt || { warn "menu: Menu NG's packages were not installed"; DEPS_MISSING=1; }; }
        if want notify; then
            pac_safe qt6-base qt6-declarative kauth kconfig kcoreaddons kglobalaccel kguiaddons ki18n kitemmodels kjobwidgets kio knotifications kservice ksvg kwindowsystem \
                libplasma layer-shell-qt plasma-workspace plasma-wayland-protocols wayland || { warn "notify: Notify NG's packages were not installed"; DEPS_MISSING=1; }
            run_time "Notify NG" pacman qt6-5compat plasma-pa kdeclarative kcmutils kirigami
        fi
        want qt && { pac_safe base-devel cmake ninja git curl procps-ng qt6-base vulkan-headers libxkbcommon-x11 xcb-util-cursor xcb-util-image xcb-util-keysyms \
            xcb-util-renderutil xcb-util-wm mtdev wayland mesa libglvnd at-spi2-core renderdoc || { warn "qt: what Qt is built with was not installed"; DEPS_MISSING=1; }; }
        want kwin && { pac_safe kwin kdecoration libepoxy libdrm wayland vulkan-headers qt6-declarative kconfig kcoreaddons kservice kwindowsystem || true; }
        if want effects; then
            pac_safe qt6-tools vulkan-headers kwin || true
            [ "$SESSION" = x11 ] && command -v kwin_x11 >/dev/null && { pac_safe kwin-x11 || true; }
        fi
    elif command -v zypper >/dev/null; then
        # Simulated first: a named install goes to the newest version, and may upgrade Plasma's or KDE Frameworks' own
        # libraries without asking. Then the whole system is updated first, when that is agreed to (asked once on a
        # terminal; --update-system without questions), and the step is simulated again: what would still upgrade or
        # remove something is not installed
        ZYP_ASKED=0
        zyp_plan() { # packages; into "plan": what installing them would upgrade or remove. Fails when it cannot be known
            local out status=0
            out=$($SUDO env LC_ALL=C zypper --non-interactive install --dry-run "$@" 2>&1) || status=$?
            # (read whatever the status is: with one repository out of reach it is 106, and the plan is good)
            plan=$(grep -iE -A2 "going to be (upgraded|downgraded|removed)" <<<"$out") || plan=""
            # (from 100 on zypper's status is news, not a failure)
            if [ -z "$plan" ] && [ "$status" -ge 1 ] && [ "$status" -lt 100 ]; then
                warn "zypper could not work out how to install these (status $status; nothing was changed):"
                # (from the first "Problem:" on, where there is one: the end of it is only what zypper proposes)
                if grep -q "Problem:" <<<"$out"; then
                    sed -n '/Problem:/,$p' <<<"$out" | head -n 40 | sed 's/^/      /' || true
                else
                    tail -n 12 <<<"$out" | sed 's/^/      /'
                fi
                PKGS_WHY=unknown
                return 1
            fi
        }
        zyp_safe() {
            local plan="" update=up
            PKGS_WHY=""
            zyp_plan "$@" || return 1
            if [ -n "$plan" ]; then
                warn "installing these would upgrade or remove packages of your system:"
                printf '%s\n' "$plan" | sed -n '1,12s/^/      /p'
                grep -qiE 'tumbleweed|slowroll' /etc/os-release && update=dup
                if { [ -n "$TTY" ] && [ "$YES" = 0 ] && [ "$ZYP_ASKED" = 0 ] && ZYP_ASKED=1 && ask "  Update the whole system first (zypper $update)?" y; } \
                    || { [ -z "$TTY" ] && [ "${UPDATE_SYSTEM:-0}" = 1 ] && [ "$ZYP_ASKED" = 0 ] && ZYP_ASKED=1; }; then
                    # (from 100 on zypper's status is news, a restart is needed for one, not a failure)
                    $SUDO zypper --non-interactive "$update" || [ $? -ge 100 ] || { warn "the system could not be updated (see above): nothing was installed"; return 1; }
                    zyp_plan "$@" || return 1
                    if [ -n "$plan" ]; then
                        PKGS_WHY=declined
                        warn "nothing was installed: with the system updated, these would still upgrade or remove packages:"
                        printf '%s\n' "$plan" | sed -n '1,12s/^/      /p'
                        return 1
                    fi
                else
                    PKGS_WHY=declined
                    warn "nothing was installed: update the system (sudo zypper $update) and run this again"
                    return 1
                fi
            fi
            # (installed, with news: a restart is needed, a repository was out of reach, a package's own script failed)
            $SUDO zypper install -y "$@" || case $? in 102|103|106|107) return 0 ;; *) return 1 ;; esac
        }
        zyp_safe git cmake gcc-c++ extra-cmake-modules python3 poppler-tools qt6-multimedia-devel qt6-svg-devel ImageMagick ffmpeg \
            || { warn "some build tools were not installed"; DEPS_MISSING=1; }
        # what the CMakeLists of Dolphin and Breeze ask for, as cmake() capabilities: "zypper source-install" would need the
        # source repositories, which are off by default
        zyp_safe 'cmake(Qt6Core)' 'cmake(Qt6Concurrent)' 'cmake(Qt6Widgets)' 'cmake(Qt6Gui)' 'cmake(Qt6DBus)' \
            'cmake(Qt6GuiPrivate)' 'cmake(Qt6Multimedia)' 'cmake(Qt6MultimediaWidgets)' 'cmake(Qt6Quick)' 'cmake(Qt6Svg)' \
            'cmake(KF6KCMUtils)' 'cmake(KF6NewStuff)' 'cmake(KF6CoreAddons)' 'cmake(KF6I18n)' 'cmake(KF6DBusAddons)' 'cmake(KF6Bookmarks)' \
            'cmake(KF6Config)' 'cmake(KF6KIO)' 'cmake(KF6Parts)' 'cmake(KF6Solid)' 'cmake(KF6IconThemes)' 'cmake(KF6Completion)' \
            'cmake(KF6TextWidgets)' 'cmake(KF6Notifications)' 'cmake(KF6Crash)' 'cmake(KF6WindowSystem)' 'cmake(KF6WidgetsAddons)' \
            'cmake(KF6Codecs)' 'cmake(KF6GuiAddons)' 'cmake(KF6ColorScheme)' 'cmake(KF6FileMetaData)' 'cmake(KF6Baloo)' 'cmake(KF6BalooWidgets)' \
            'cmake(KF6FrameworkIntegration)' 'cmake(KDecoration3)' 'cmake(KF6KirigamiPlatform)' 'cmake(Qt6Qml)' \
            || { [ "$PKGS_WHY" = declined ] && warn "the build dependencies of Dolphin and Breeze were not installed: the plan above was not accepted" && DEPS_MISSING=1; } \
            || die "the build dependencies of Dolphin and Breeze were not installed (see above)."
        for optional in 'cmake(KF6DocTools)' 'cmake(KF6UserFeedback)' 'cmake(PackageKitQt6)'; do
            zyp_safe "$optional" || true
        done
        # the KIO library of Dialog NG
        want dialog && { zyp_safe 'cmake(Qt6Network)' 'cmake(Qt6Xml)' 'cmake(Qt6Test)' 'cmake(KF6KDED)' 'cmake(KF6Service)' \
            'cmake(KF6ItemViews)' 'cmake(KF6JobWidgets)' 'cmake(KF6DocTools)' 'pkgconfig(mount)' libacl-devel \
            || warn "dialog: could not install the build dependencies of KIO"; }
        want recent && { zyp_safe 'cmake(KF6StatusNotifierItem)' || warn "recent: KStatusNotifierItem's development files were not installed (the tray icon is left out)"; }
        if want settings; then
            capabilities "${SETTINGS_NEEDS[@]}"
            zyp_safe "${CAPS[@]}" || { warn "settings: Settings NG's development files were not installed"; DEPS_MISSING=1; }
            run_time "Settings NG" zypper plasma6-pa plasma6-nm kf6-prison-imports kf6-bluez-qt-imports kf6-kitemmodels-imports kf6-kirigami-imports \
                kf6-kcmutils-imports kf6-qqc2-desktop-style plasma5support6 kscreen6 plasma6-workspace plasma6-desktop kwin6 knighttime6 kscreenlocker6 \
                powerdevil6 bluedevil6 upower kde-cli-tools6 kf6-kservice xkeyboard-config iso-codes timezone ocean-sound-theme6
        fi
        if want monitor; then
            capabilities "${MONITOR_NEEDS[@]}"
            zyp_safe "${CAPS[@]}" || { warn "monitor: System Monitor NG's development files were not installed"; DEPS_MISSING=1; }
            run_time "System Monitor NG" zypper kf6-kirigami-imports kf6-qqc2-desktop-style ksystemstats6
        fi
        if want menu; then
            capabilities "${MENU_NEEDS[@]}"
            zyp_safe "${CAPS[@]}" || { warn "menu: Menu NG's development files were not installed"; DEPS_MISSING=1; }
            zyp_safe 'cmake(AppStreamQt)' || true
        fi
        if want notify; then
            capabilities "${NOTIFY_NEEDS[@]}"
            zyp_safe "${CAPS[@]}" || { warn "notify: Notify NG's development files were not installed"; DEPS_MISSING=1; }
            run_time "Notify NG" zypper qt6-sql-sqlite qt6-qt5compat-imports plasma6-pa kf6-kdeclarative-imports kf6-kcmutils-imports kf6-kirigami-imports plasma6-workspace
        fi
        want qt && { zyp_safe cmake ninja gcc-c++ patch perl rpm-build procps binutils xz curl qt6-gui-private-devel qt6-waylandclient-private-devel \
            'cmake(VulkanHeaders)' 'pkgconfig(vulkan)' 'pkgconfig(xkbcommon)' 'pkgconfig(xkbcommon-x11)' 'pkgconfig(xcb-util)' 'pkgconfig(xcb-cursor)' \
            'pkgconfig(xcb-image)' 'pkgconfig(xcb-keysyms)' 'pkgconfig(xcb-renderutil)' 'pkgconfig(xcb-icccm)' 'pkgconfig(x11)' 'pkgconfig(x11-xcb)' \
            'pkgconfig(sm)' 'pkgconfig(ice)' 'pkgconfig(dbus-1)' 'pkgconfig(glib-2.0)' 'pkgconfig(harfbuzz)' 'pkgconfig(freetype2)' 'pkgconfig(fontconfig)' \
            'pkgconfig(libpng)' 'pkgconfig(libjpeg)' 'pkgconfig(gl)' 'pkgconfig(egl)' 'pkgconfig(glesv2)' 'pkgconfig(gbm)' 'pkgconfig(libdrm)' \
            'pkgconfig(wayland-client)' 'pkgconfig(wayland-server)' 'pkgconfig(atspi-2)' double-conversion-devel 'pkgconfig(libb2)' 'pkgconfig(libpcre2-16)' \
            'pkgconfig(icu-i18n)' 'pkgconfig(zlib)' 'pkgconfig(libzstd)' 'pkgconfig(libudev)' 'pkgconfig(mtdev)' 'pkgconfig(md4c)' \
            || { warn "qt: what Qt is built with was not installed"; DEPS_MISSING=1; }; }
        want kwin && { zyp_safe 'cmake(KWin)' 'cmake(KDecoration3)' 'pkgconfig(epoxy)' 'cmake(Qt6Quick)' 'cmake(KF6Config)' 'cmake(KF6CoreAddons)' 'cmake(KF6Service)' 'cmake(KF6WindowSystem)' || warn "KWin NG: its development files were not installed"; }
        want effects && warn "effects: install the KWin development packages listed in the two projects' READMEs if the build fails"
    else
        die "No known package manager (dnf, apt, pacman, zypper): install the build dependencies of Dolphin and Breeze by hand, then use --no-deps."
    fi
    if [ "$DEPS_MISSING" = 1 ]; then
        warn "not every build dependency was installed (see above): the parts that need them will say what is missing"
    else
        ok "dependencies installed"
    fi
fi
# (--deps-only: 3 when a required set could not be installed. The graphical installer goes on to the parts, each of
# which checks for what it needs; a script that only wanted the dependencies knows they are not all there)
if [ "$DEPS_ONLY" = 1 ]; then [ "$DEPS_MISSING" = 0 ] && exit 0; exit 3; fi
command -v git >/dev/null || die "git is needed to download the sources."

launch_old_out

# ---- 2. sources
shell_word() { printf "'%s'" "$(printf '%s' "$1" | sed "s/'/'\\\\''/g")"; } # a path as a literal for a shell script, whatever is in it
FETCH_OLD="," # the sources that could not be brought up to date: the older copy is used
fetch() { # name branch
    # the sources here are the installer's own copy: brought to the branch's last commit whatever happened to them (a
    # "git pull --ff-only" that failed left the old copy in place, and the old version was built again without a word)
    local dir="$SRC/$1" from=",${NG_SOURCES:-},"
    # (another branch, or a clone, for tests: see NG_SOURCES at the top. One that cannot be had is a failure: what was
    # there before is not what was asked for)
    case "$from" in
        *",$1="*)
            from="${from#*",$1="}"; from="${from%%,*}"
            [ -d "$dir/.git" ] || { git init --quiet "$dir" && git -C "$dir" remote add origin "https://github.com/Morzilla/$1.git"; } || return 1
            case "$from" in
                /*) git -C "$dir" fetch --quiet --depth 1 "$from" HEAD ;;
                *) git -C "$dir" fetch --quiet --depth 1 origin "$from" ;;
            esac && git -C "$dir" reset --quiet --hard FETCH_HEAD || { FETCH_OLD+="$1,"; warn "$1: $from (asked for with NG_SOURCES) could not be fetched"; return 1; }
            ok "$1 from $from (NG_SOURCES): $(git -C "$dir" log -1 --format='%h (%cd)' --date=format:'%Y-%m-%d %H:%M')"
            return 0 ;;
    esac
    if [ -d "$dir/.git" ]; then
        if git -C "$dir" fetch --quiet --depth 1 origin "$2" && git -C "$dir" reset --quiet --hard FETCH_HEAD; then
            ok "$1 updated to $(git -C "$dir" log -1 --format='%h (%cd)' --date=format:'%Y-%m-%d %H:%M')"
        else
            FETCH_OLD+="$1,"
            warn "$1 could NOT be updated: building the copy already there, $(git -C "$dir" log -1 --format='%h (%cd)' --date=format:'%Y-%m-%d %H:%M' 2>/dev/null)"
        fi
    else
        mkdir -p "$SRC"
        git clone --quiet --depth 1 --branch "$2" "https://github.com/Morzilla/$1.git" "$dir" \
            && ok "$1 downloaded into $dir: $(git -C "$dir" log -1 --format='%h (%cd)' --date=format:'%Y-%m-%d %H:%M')"
    fi
}
# this script may be running from a clone of breeze-ng: use it instead of downloading another
HERE="$(cd "$(dirname "${BASH_SOURCE[0]:-/nonexistent}")" 2>/dev/null && pwd || true)"
BREEZE="$SRC/breeze-ng"
[ -n "$HERE" ] && [ -f "$HERE/breeze-ng" ] && BREEZE="$(cd "$HERE/.." && pwd)"
# (a clone is its owner's working copy: built as it is, never reset. Which commit that is gets said where it is built)
breeze_commit() { git -C "$BREEZE" log -1 --format='%h (%cd)' --date=format:'%Y-%m-%d %H:%M' 2>/dev/null || echo "unknown commit"; }

# Each part is built on its own: one that fails (a library too old on this distribution, say) is reported at the
# end with its log, and the others are installed all the same.
DONE=()
FAILED=()
failed() { local f; for f in "${FAILED[@]:-}"; do case "$f" in "$1"*) return 0 ;; esac; done; return 1; }
LOGS="$SRC/logs"
mkdir -p "$LOGS"
rm -f "$LOGS/issues.txt"   # one "title<TAB>link" line per part that fails: the graphical installer offers them

# A pre-filled GitHub issue for a part that failed: system versions and the end of its log. The home folder and
# the user name are taken out. The text is in the link itself: nothing leaves this computer until the link is
# opened, and opening it gives that text to GitHub (as part of the address) before the form is submitted.
issue_url() { # title log
    local repo=breeze-ng
    case "$1" in "Dolphin NG"*|"Transcription"*) repo=dolphin-ng ;; "NeoLine"*) repo=neoline-icons ;; "Dialog NG"*) repo=dialog-ng ;; "Settings NG"*) repo=settings-ng ;; "System Monitor NG"*) repo=system-monitor-ng ;; "Menu NG"*) repo=menu-ng ;; "Notify NG"*) repo=notify-ng ;; esac
    command -v python3 >/dev/null || { echo "https://github.com/Morzilla/$repo/issues/new"; return; }
    local distro plasma kf qt
    distro=$(. /etc/os-release 2>/dev/null; echo "${PRETTY_NAME:-unknown}")
    plasma=$(plasmashell --version 2>/dev/null | awk '{print $2}')
    kf=$(lib_version libKF6CoreAddons)
    qt=$(qtpaths6 --qt-version 2>/dev/null || qtpaths --qt-version 2>/dev/null)
    TITLE="$1" LOGFILE="$2" REPO="$repo" DISTRO="$distro" PLASMA="${plasma:-?}" KF="${kf:-?}" QT="${qt:-?}" SESS="${XDG_SESSION_TYPE:-?}" python3 - <<'END'
import os, urllib.parse
home, user = os.path.expanduser('~'), os.environ.get('USER', '')
try:
    tail = open(os.environ['LOGFILE'], errors='replace').read().splitlines()[-60:]
except OSError:
    tail = ['(no log)']
log = '\n'.join(tail).replace(home, '~')
if len(user) > 2:
    log = log.replace(user, 'user')
body = (f"**What failed:** {os.environ['TITLE']}, installed with `ng/install-desktop.sh`\n\n"
        f"| | |\n|---|---|\n| Distribution | {os.environ['DISTRO']} |\n| Session | {os.environ['SESS']} |\n"
        f"| Plasma | {os.environ['PLASMA']} |\n| KDE Frameworks | {os.environ['KF']} |\n| Qt | {os.environ['QT']} |\n\n"
        f"**End of the log** (home folder and user name removed):\n\n```\n{log[-5000:]}\n```\n\n"
        "**Anything else** (what you were doing, what you expected):\n\n")
title = f"Installer: {os.environ['TITLE']} did not install on {os.environ['DISTRO']}"
print(f"https://github.com/Morzilla/{os.environ['REPO']}/issues/new?" + urllib.parse.urlencode({'title': title, 'body': body}))
END
}
part() { # title, log name, command...: runs it, keeps the full output in a log, shows the end of it on failure
    local title="$1" log="$LOGS/$2.log"
    shift 2
    # in the background, with a sign of life every half minute: a build says nothing for a long while
    "$@" >"$log" 2>&1 &
    local pid=$! waited=0
    while kill -0 "$pid" 2>/dev/null; do
        sleep 1
        waited=$((waited + 1))
        [ $((waited % 30)) -eq 0 ] && printf '  %s… still working on %s (%d min %02d s)%s\n' "$D" "$title" $((waited / 60)) $((waited % 60)) "$R"
    done
    if wait "$pid"; then
        return 0
    fi
    printf '%s' "$RE"; tail -n 12 "$log" | sed 's/^/    /'; printf '%s' "$R"
    warn "$title did not install; the rest goes on. Full log: $log"
    FAILED+=("$title   log: $log")
    printf '%s\t%s\n' "$title" "$(issue_url "$title" "$log")" >> "$LOGS/issues.txt"
    return 1
}
# Before building a part: are its development files there? When the dependency step was skipped (it does not install
# anything that would upgrade the running desktop: the system is not fully up to date) or failed, the build would stop
# much later with a cryptic CMake error. Then the part stops here and says what is missing and what to do.
missing_cmake() { # CMake package names, and pkg-config modules as "module:name": prints those not found on the system
    local name dir found
    for name in "$@"; do
        found=0
        case "$name" in
            module:*) pkg-config --exists "${name#module:}" 2>/dev/null || printf '%s ' "${name#module:}"; continue ;;
        esac
        for dir in /usr/lib64/cmake /usr/lib/cmake /usr/lib/*/cmake /usr/share/cmake /usr/local/lib64/cmake /usr/local/lib/cmake; do
            [ -d "$dir/$name" ] && { found=1; break; }
        done
        [ "$found" = 1 ] || printf '%s ' "$name"
    done
}
update_command() {
    if command -v dnf >/dev/null; then echo "sudo dnf upgrade --refresh"
    elif command -v apt-get >/dev/null; then echo "sudo apt update && sudo apt full-upgrade"
    elif command -v pacman >/dev/null; then echo "sudo pacman -Syu"
    elif command -v zypper >/dev/null; then echo "sudo zypper dup"
    else echo "your distribution's system update"; fi
}
ready() { # title, log name, CMake package names: true when they are all there; otherwise the part fails with the reason
    local title="$1" log="$LOGS/$2.log" miss
    shift 2
    miss=$(missing_cmake "$@")
    [ -z "$miss" ] && return 0
    if [ -e /run/ostree-booted ]; then
        # (an image-based system, Bazzite, Silverblue, Kinoite: the development files cannot be added to it, and the
        # update this message gave elsewhere was no answer there; breeze-ng issue #32, 2026-12-21)
        {
            echo "Missing development files: ${miss% }"
            echo
            echo "This is an image-based system (rpm-ostree): the installer cannot add development files to it, so it cannot"
            # (named apart: a package that is not in the repository would stop the whole command below)
            if [ "$title" = "System Monitor NG" ] || [ "$title" = "Menu NG" ] || [ "$title" = "Notify NG" ]; then
                echo "build this part, and there is no package of it yet. The others have one: add the COPR repository, layer"
                echo "them, and restart:"
            else
                echo "build this part. Use the packages instead: add the COPR repository, layer them, and restart:"
            fi
            echo
            echo "    sudo curl -Lo /etc/yum.repos.d/morzilla-desktop-ng.repo \\"
            echo "        https://copr.fedorainfracloud.org/coprs/morzilla/desktop-ng/repo/fedora-\$(rpm -E %fedora)/morzilla-desktop-ng-fedora-\$(rpm -E %fedora).repo"
            echo "    sudo rpm-ostree install kwin-ng breeze-ng dolphin-ng neoline-icons settings-ng"
            echo "    systemctl reboot"
            echo
            echo "KWin NG's package is built for Fedora's KWin: with another KWin build it stays off by itself."
        } > "$log"
        printf '%s' "$RE"; sed 's/^/    /' "$log"; printf '%s' "$R"
        warn "$title was not built: on an image-based system, use the packages (see above)."
        FAILED+=("$title   log: $log")
        return 1
    fi
    {
        echo "Missing development files: ${miss% }"
        echo
        echo "The build dependencies were not installed. Most often the dependency step skipped them on purpose: installing"
        echo "them would also have upgraded parts of the running desktop (Plasma, KDE Frameworks, Qt), which happens when"
        echo "the system is not fully up to date. Update it, restart, and run the installer again:"
        echo
        echo "    $(update_command)"
    } > "$log"
    printf '%s' "$RE"; sed 's/^/    /' "$log"; printf '%s' "$R"
    warn "$title was not built: its development files are missing (see above)."
    FAILED+=("$title   log: $log")
    printf '%s\t%s\n' "$title" "$(issue_url "$title" "$log")" >> "$LOGS/issues.txt"
    return 1
}

if want dolphin; then
    say "Dolphin NG (the longest part: several minutes)"
    if ready "Dolphin NG" dolphin-ng KF6KIO KF6Parts KF6NewStuff KF6TextWidgets KF6KCMUtils KF6Bookmarks KF6Notifications \
        && part "Dolphin NG" dolphin-ng env SRC="$SRC" bash -c "$(declare -f fetch ok warn); GR='' R=''; "'fetch dolphin-ng ng && bash "$SRC/dolphin-ng/ng/install.sh" --no-deps --no-theme'; then
        ok "Dolphin NG installed"
        DONE+=("Dolphin NG   start it from the menu or with: dolphin-ng   (cards view: Ctrl+4)")
    fi
fi
if want breeze; then
    say "Breeze NG"
    # (a download that fails is this part's failure, told at the end: the other parts go on)
    if [ "$BREEZE" = "$SRC/breeze-ng" ]; then fetch breeze-ng ng || true; else ok "Breeze NG from this clone, as it is: $BREEZE at $(breeze_commit)"; fi
    if ready "Breeze NG" breeze-ng KDecoration3 KF6FrameworkIntegration KF6KCMUtils KF6ColorScheme \
        && part "Breeze NG" breeze-ng env BREEZE="$BREEZE" bash -c '"$BREEZE/ng/breeze-ng" build && "$BREEZE/ng/breeze-ng" env'; then
        ok "Breeze NG installed"
        DONE+=("Breeze NG    log out and in once, then System Settings > Global Theme > Breeze NG Soft / Glass / Aurora")
        DONE+=("             or: $BREEZE/ng/breeze-ng use soft|glass|aurora   (without logging out: ... now)")
    fi
fi
if want icons; then
    say "NeoLine icons"
    AURORA_FLAGS=""
    [ "$ICON_ACCENT" = 1 ] && AURORA_FLAGS="--accent"
    if part "NeoLine icons" neoline env SRC="$SRC" AURORA_FLAGS="$AURORA_FLAGS" bash -c "$(declare -f fetch ok warn); GR='' R=''; "'fetch neoline-icons master && python3 "$SRC/neoline-icons/make-icons.py" && python3 "$SRC/neoline-icons/make-aurora.py" $AURORA_FLAGS && python3 "$SRC/neoline-icons/make-accent.py" --accent desktop --out "$HOME/.local/share/icons"'; then
        # only the themes asked for (--icon-themes; the one to use is always kept): the scripts write them all, the
        # others are taken away again, unless one of them is the theme in use
        if [ -n "$ICON_THEMES" ]; then
            inuse=$(kreadconfig6 --file kdeglobals --group Icons --key Theme 2>/dev/null || true)
            for theme in NeoLine NeoLine-White NeoLine-Yellow NeoLine-Accent-Light NeoLine-Accent-Dark Aurora-Filo Aurora-Vetro Aurora-Gemma Aurora-Pieno Aurora-Velo; do
                case ",$ICON_THEMES,$ICONS," in *",$theme,"*) continue ;; esac
                [ "$theme" = "$inuse" ] && continue
                rm -rf "$HOME/.local/share/icons/$theme"
            done
            ok "icon themes installed: ${ICON_THEMES//,/, }"
        else
            ok "NeoLine and the Aurora icons installed"
        fi
        DONE+=("Icons        System Settings > Icons > NeoLine (five variants) or Aurora (Filo, Vetro, Gemma, Pieno, Velo)")
    fi
fi

if want dialog; then
    say "Dialog NG (builds one KIO library: a few minutes)"
    if ready "Dialog NG" dialog-ng KF6KIO KF6Service KF6ItemViews KF6JobWidgets \
        && part "Dialog NG" dialog-ng env SRC="$SRC" JOBS="$JOBS" bash -c "$(declare -f fetch ok warn); GR='' R=''; "'fetch dialog-ng main && SRC="$SRC/dialog-ng-src" "$SRC/dialog-ng/dialog-ng" build && "$SRC/dialog-ng/dialog-ng" on'; then
        ok "Dialog NG installed"
        DONE+=("Dialog NG    active from the next login in every KDE app's file dialog; off with: $SRC/dialog-ng/dialog-ng off")
        DONE+=("             after an update of KDE Frameworks the stock dialog is back until: $SRC/dialog-ng/dialog-ng build")
    fi
fi

# Recent Files: in a prefix of its own in the home folder. The list is a KIO plugin, found by every application
# through QT_PLUGIN_PATH (set for the session from the next login); ng-recentd is started by the session bus when
# something calls it, the tray icon with the session.
build_recent() {
    # (every step is checked by hand: this runs where the shell's "stop at the first error" is switched off)
    fetch ng-recent main || return 1
    local prefix="$HOME/.local/ng-recent" build="$SRC/ng-recent/build"
    cmake -S "$SRC/ng-recent" -B "$build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" -DKDE_INSTALL_USE_QT_SYS_PATHS=OFF -DBUILD_TESTING=OFF || return 1
    cmake --build "$build" -j"$JOBS" || return 1
    # installed beside and swapped in: programs that have the old plugin open keep their copy until they end
    rm -rf "$prefix.new" "$prefix.old"
    cmake --install "$build" --prefix "$prefix.new" >/dev/null || return 1
    # (looked at before the one in use is moved away: an install without the list's plugin replaces nothing)
    [ -n "$(find "$prefix.new" -name ngrecent.so | head -n1)" ] || { echo "the list's plugin (ngrecent.so) was not installed"; rm -rf "$prefix.new"; return 1; }
    if [ -d "$prefix" ]; then mv "$prefix" "$prefix.old" || return 1; fi
    if ! mv "$prefix.new" "$prefix"; then
        [ -d "$prefix.old" ] && mv "$prefix.old" "$prefix" # (the one that was in use, back in its place)
        return 1
    fi
    rm -rf "$prefix.old"
    local plugin plugins
    plugin=$(find "$prefix" -name ngrecent.so | head -n1)
    [ -n "$plugin" ] || { echo "the list's plugin (ngrecent.so) was not installed"; return 1; }
    plugins=$(dirname "$(dirname "$(dirname "$plugin")")")
    mkdir -p "$HOME/.config/plasma-workspace/env" "$HOME/.local/share/dbus-1/services" "$HOME/.config/autostart" || return 1
    printf 'export QT_PLUGIN_PATH=%s"${QT_PLUGIN_PATH:+:$QT_PLUGIN_PATH}"\n' "$(shell_word "$plugins")" > "$HOME/.config/plasma-workspace/env/ng-recent.sh" \
        || { echo "the session could not be told where the list's plugin is ($HOME/.config/plasma-workspace/env/ng-recent.sh)"; return 1; }
    printf '[D-BUS Service]\nName=org.ng.Recent1\nExec=%s/bin/ng-recentd\n' "$prefix" > "$HOME/.local/share/dbus-1/services/org.ng.Recent1.service" \
        || { echo "the service of the list could not be registered ($HOME/.local/share/dbus-1/services/org.ng.Recent1.service)"; return 1; }
    # (the tray's icon, where the desktop looks for icons: the prefix is not among those folders)
    for icon in "$SRC"/ng-recent/data/icons/ngfsevents*.svg; do
        [ -f "$icon" ] && install -Dm644 "$icon" "$HOME/.local/share/icons/hicolor/scalable/apps/$(basename "$icon")"
    done
    # (the running desktop is told that there are new icons: asked for before, a name stays "not there" for it)
    dbus-send --session --type=signal /KIconLoader org.kde.KIconLoader.iconChanged int32:0 2>/dev/null || true
    if [ -x "$prefix/bin/ng-recent-status" ]; then
        sed "s|^Exec=.*|Exec=$prefix/bin/ng-recent-status|" "$SRC/ng-recent/data/ng-recent-status.desktop" > "$HOME/.config/autostart/ng-recent-status.desktop"
    else
        echo "the tray icon was not built (KStatusNotifierItem's development files are missing): the list works without it"
    fi
}
if want recent; then
    say "Recent Files"
    if ready "Recent Files" ng-recent KF6KIO && part "Recent Files" ng-recent build_recent; then
        ok "Recent Files installed"
        DONE+=("Recent Files  from the next login \"Recent Files\" in Dolphin NG and Dialog NG tells what happened to your files")
        DONE+=("              KDE's own list back: Dolphin NG's settings, NG > Sidebar")
        echo "NG-RELOGIN"
    fi
fi

# Two steps of the programs that have a prefix of their own in the home folder (every step is checked by hand: these run
# where the shell's "stop at the first error" is switched off).
# Installed beside, in "<prefix>.new": through a folder of its own (DESTDIR) and not with "cmake --install --prefix",
# which would write the name of the ".new" folder, gone a moment later, in the files that hold a path (the unit of
# Settings NG's history did not start).
install_beside() { # build folder, prefix
    rm -rf "$2.new" "$2.old" "$2.stage" || return 1
    if ! DESTDIR="$2.stage" cmake --install "$1" >/dev/null || ! mv "$2.stage$2" "$2.new"; then
        rm -rf "$2.stage" "$2.new"
        return 1
    fi
    rm -rf "$2.stage"
}
# Swapped in: what runs from the old one keeps its files until it ends. If it fails the one that was in use is put back.
swap_in() { # prefix
    if [ -d "$1" ]; then mv "$1" "$1.old" || return 1; fi
    if ! mv "$1.new" "$1"; then
        [ -d "$1.old" ] && mv "$1.old" "$1"
        return 1
    fi
    rm -rf "$1.old"
    return 0
}
# The launcher in the menu. (the program's path quoted as desktop entries want it, \ " ` $ escaped inside the quotes;
# and for sed's own replacement & | \ escaped: a home folder with any of them in its name keeps a launcher that starts)
launcher() { # desktop file, program, arguments
    local exec quoted
    quoted=$(printf '%s' "$2" | sed 's/[\\"`$]/\\&/g')
    exec=$(printf 'Exec="%s"%s' "$quoted" "${3:+ $3}" | sed 's/[&|\\]/\\&/g')
    mkdir -p "$HOME/.local/share/applications" || return 1
    sed "s|^Exec=.*|$exec|" "$1" > "$HOME/.local/share/applications/$(basename "$1")" || { echo "the launcher could not be written"; return 1; }
    command -v kbuildsycoca6 >/dev/null && kbuildsycoca6 >/dev/null 2>&1
    return 0
}

# Settings NG (github.com/Morzilla/settings-ng): System Settings reorganised, a program of its own (ng-settings) beside
# the system's System Settings, in a prefix of its own in the home folder. Its own pages are in a plugin folder that
# the program finds by itself; its categories are found where the desktop keeps an application's data
# (~/.local/share/ng-settings, a link into the prefix); its launcher in the menu. The service that keeps the history of
# the settings is installed beside it, off: its page switches it on, from where it is.
build_settings() {
    fetch settings-ng main || return 1
    local prefix="$HOME/.local/settings-ng" build="$SRC/settings-ng/build" unit program
    cmake -S "$SRC/settings-ng" -B "$build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" -DKDE_INSTALL_PLUGINDIR=lib/plugins \
        -DKDE_INSTALL_USE_QT_SYS_PATHS=OFF -DBUILD_TESTING=OFF || return 1
    cmake --build "$build" -j"$JOBS" || return 1
    install_beside "$build" "$prefix" || return 1
    [ -x "$prefix.new/bin/ng-settings" ] || { echo "the program (ng-settings) was not installed"; rm -rf "$prefix.new"; return 1; }
    [ -n "$(find "$prefix.new" -name kcm_ngsettingshome.so | head -n1)" ] || { echo "the home page (kcm_ngsettingshome.so) was not installed"; rm -rf "$prefix.new"; return 1; }
    # (the unit names its program by the whole path: it must be where it says once the new tree is in its place)
    unit=$(find "$prefix.new" -name ng-settings-history.service | head -n1)
    if [ -n "$unit" ]; then
        program=$(sed -n 's/^ExecStart="\{0,1\}\([^"]*\)"\{0,1\}$/\1/p' "$unit")
        [ "${program#"$prefix/"}" != "$program" ] && [ -x "$prefix.new/${program#"$prefix/"}" ] || { echo "the history's service names a program that is not there: $program"; rm -rf "$prefix.new"; return 1; }
    fi
    # (the launchers KDE's build makes for each page would open them in the system's System Settings)
    rm -f "$prefix.new"/share/applications/kcm_ng*.desktop
    # (a real folder of that name is not taken for the link's parent, -T below; it is reported instead)
    if [ -d "$HOME/.local/share/ng-settings" ] && [ ! -L "$HOME/.local/share/ng-settings" ]; then
        echo "$HOME/.local/share/ng-settings is a folder of its own, not the installer's link: move it away and run this again"; rm -rf "$prefix.new"; return 1
    fi
    swap_in "$prefix" || return 1
    mkdir -p "$HOME/.local/share" || return 1
    ln -sfnT "$prefix/share/ng-settings" "$HOME/.local/share/ng-settings" || { echo "the categories could not be linked ($HOME/.local/share/ng-settings)"; return 1; }
    launcher "$prefix/share/applications/org.ng.settings.desktop" "$prefix/bin/ng-settings" %u || return 1
    history_service restart
}
if want settings; then
    say "Settings NG"
    if ready "Settings NG" settings-ng "${SETTINGS_NEEDS[@]}" && part "Settings NG" settings-ng build_settings; then
        ok "Settings NG installed"
        DONE+=("Settings NG   \"Settings NG\" in the menu, beside System Settings, which stays as it is")
    fi
fi

# System Monitor NG (github.com/Morzilla/system-monitor-ng): what is using the computer, a program of its own
# (ng-system-monitor) beside KDE's System Monitor, in a prefix of its own in the home folder, its launcher in the menu.
# An older KWin tells which windows are open only to the program an installed desktop file names (by its Exec, links
# resolved, with X-KDE-Wayland-Interfaces): the launcher in ~/.local/share/applications is one.
# Its helper for the system's own processes is left out, with its polkit description. pkexec runs it as root: in a
# folder of the user's any program of theirs could change it, and have the computer with the next password. The monitor
# refuses such a helper by itself and hides the button (src/admin.cpp); polkit reads descriptions from /usr/share only.
build_monitor() {
    fetch system-monitor-ng main || return 1
    local prefix="$HOME/.local/system-monitor-ng" build="$SRC/system-monitor-ng/build"
    cmake -S "$SRC/system-monitor-ng" -B "$build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" \
        -DKDE_INSTALL_USE_QT_SYS_PATHS=OFF -DBUILD_TESTING=OFF || return 1
    cmake --build "$build" -j"$JOBS" || return 1
    install_beside "$build" "$prefix" || return 1
    [ -x "$prefix.new/bin/ng-system-monitor" ] || { echo "the program (ng-system-monitor) was not installed"; rm -rf "$prefix.new"; return 1; }
    find "$prefix.new" -name ng-system-monitor-helper -delete && rm -rf "$prefix.new/share/polkit-1" || { rm -rf "$prefix.new"; return 1; }
    swap_in "$prefix" || return 1
    launcher "$prefix/share/applications/org.ng.systemmonitor.desktop" "$prefix/bin/ng-system-monitor"
}
if want monitor; then
    say "System Monitor NG"
    if ready "System Monitor NG" system-monitor-ng "${MONITOR_NEEDS[@]}" && part "System Monitor NG" system-monitor-ng build_monitor; then
        ok "System Monitor NG installed"
        DONE+=("System Monitor NG   in the menu, beside KDE's System Monitor, which stays as it is")
        DONE+=("              it shows the system's own processes and does not manage them: that takes a helper run as root,")
        DONE+=("              which is not safe in a home folder and is left out")
    fi
fi

# Menu NG (github.com/Morzilla/menu-ng): an application menu for the panel, in a prefix of its own in the home folder.
# Plasma finds it through QT_PLUGIN_PATH, set for the session from the next login. It is not put in the panel: that is
# the user's own, and KDE's menu stays there until they choose the other.
build_menu() {
    fetch menu-ng main || return 1
    local prefix="$HOME/.local/menu-ng" build="$SRC/menu-ng/build" plugin plugins
    cmake -S "$SRC/menu-ng" -B "$build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" -DKDE_INSTALL_USE_QT_SYS_PATHS=OFF \
        -DBUILD_TESTING=OFF || return 1
    cmake --build "$build" -j"$JOBS" || return 1
    install_beside "$build" "$prefix" || return 1
    plugin=$(find "$prefix.new" -path '*/plasma/applets/org.morzilla.ngmenu.so' | head -n1)
    [ -n "$plugin" ] || { echo "the widget (org.morzilla.ngmenu.so) was not installed"; rm -rf "$prefix.new"; return 1; }
    plugins="${plugin%/plasma/applets/org.morzilla.ngmenu.so}"
    plugins="$prefix${plugins#"$prefix.new"}"
    swap_in "$prefix" || return 1
    mkdir -p "$HOME/.config/plasma-workspace/env" || return 1
    printf '# Menu NG (the NG desktop'"'"'s installer): Plasma finds the widget here\nexport QT_PLUGIN_PATH=%s"${QT_PLUGIN_PATH:+:$QT_PLUGIN_PATH}"\n' "$(shell_word "$plugins")" \
        > "$HOME/.config/plasma-workspace/env/menu-ng.sh" || { echo "the session could not be told where the widget is"; return 1; }
}
if want menu; then
    say "Menu NG"
    if ready "Menu NG" menu-ng "${MENU_NEEDS[@]}" && part "Menu NG" menu-ng build_menu; then
        ok "Menu NG installed"
        echo "NG-RELOGIN"
        DONE+=("Menu NG      from the next login: right click on the application menu in the panel > Show Alternatives > Menu NG")
        DONE+=("             (KDE's own menu stays installed, and comes back the same way)")
    fi
fi

# Notify NG (github.com/Morzilla/notify-ng): a bell for the panel that opens the notifications, the jobs and their history
# in a column, and the service that keeps the history, in a prefix of their own in the home folder. It is not put in the
# panel: that is the user's own. Until the bell is there Plasma's notifications are as they were; while it is there it
# stops Plasma's own in the tray by itself, and writes nothing of it.
# It uses Plasma's library of the notifications, which changes with Plasma's versions: the session is told of the widget
# only while the library is the one it was built for. After an update of Plasma its own notifications are back until this
# part is built again.
build_notify() {
    fetch notify-ng main || return 1
    local prefix="$HOME/.local/notify-ng" build="$SRC/notify-ng/build" plugin plugins version services="$HOME/.local/share/dbus-1/services"
    version=$(lib_version libnotificationmanager)
    [ -n "$version" ] || { echo "Plasma's library of the notifications (libnotificationmanager) was not found"; return 1; }
    cmake -S "$SRC/notify-ng" -B "$build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" -DKDE_INSTALL_USE_QT_SYS_PATHS=OFF \
        -DBUILD_TESTING=OFF || return 1
    cmake --build "$build" -j"$JOBS" || return 1
    install_beside "$build" "$prefix" || return 1
    plugin=$(find "$prefix.new" -path '*/plasma/applets/org.morzilla.ngnotify.so' | head -n1)
    [ -n "$plugin" ] || { echo "the widget (org.morzilla.ngnotify.so) was not installed"; rm -rf "$prefix.new"; return 1; }
    [ -x "$prefix.new/bin/ng-notifyd" ] || { echo "the service of the history (ng-notifyd) was not installed"; rm -rf "$prefix.new"; return 1; }
    plugins="${plugin%/plasma/applets/org.morzilla.ngnotify.so}"
    plugins="$prefix${plugins#"$prefix.new"}"
    swap_in "$prefix" || return 1
    mkdir -p "$HOME/.config/plasma-workspace/env" "$services" || return 1
    # (the session bus looks for services in ~/.local/share, not in the prefix. One that runs from the version before stays
    # with the bell that called it, until the logout)
    printf '[D-BUS Service]\nName=org.ng.Notify1\nExec=%s\n' "$(shell_word "$prefix/bin/ng-notifyd")" > "$services/org.ng.Notify1.service" \
        || { echo "the service of the history could not be registered ($services/org.ng.Notify1.service)"; return 1; }
    {
        echo "# Notify NG (the NG desktop's installer): Plasma finds the widget here, as long as its library of the notifications is"
        echo "# the one the widget was built for"
        echo 'for ng_lib in /usr/lib64/libnotificationmanager.so.[0-9] /usr/lib/libnotificationmanager.so.[0-9] /usr/lib/*/libnotificationmanager.so.[0-9]; do'
        printf '    if [ "$(basename "$(readlink -f "$ng_lib")")" = "libnotificationmanager.so.%s" ]; then\n' "$version"
        printf '        export QT_PLUGIN_PATH=%s"${QT_PLUGIN_PATH:+:$QT_PLUGIN_PATH}"\n' "$(shell_word "$plugins")"
        echo '        break'
        echo '    fi'
        echo 'done'
        echo 'unset ng_lib'
    } > "$HOME/.config/plasma-workspace/env/notify-ng.sh" || { echo "the session could not be told where the widget is"; return 1; }
}
if want notify; then
    say "Notify NG"
    if ready "Notify NG" notify-ng "${NOTIFY_NEEDS[@]}" && part "Notify NG" notify-ng build_notify; then
        ok "Notify NG installed"
        echo "NG-RELOGIN"
        DONE+=("Notify NG    from the next login: right click on the panel > Add or Manage Widgets > Notify NG, and drag it to the panel")
        DONE+=("             (while its bell is there it takes the place of Plasma's notifications; taken away, they are back)")
        DONE+=("             built for Plasma $(lib_version libPlasma): after an update of Plasma run the installer again with --only notify")
    fi
fi

# The corrected Qt (ng/qt-ng, which says what it does and how it keeps a login safe): only libQt6Gui and the Wayland
# client, from the distribution's source package (or Qt's own release). Built again only when the installed Qt or the corrections changed.
build_qt() {
    local tool="$BREEZE/ng/qt-ng" own="$HOME/.local/qt-ng" why f same=1
    [ -x "$tool" ] || { echo "the sources of Breeze NG, which hold the corrections, are not in $BREEZE"; return 1; }
    why=$(SRC="$SRC/qt-ng" "$tool" can) || { echo "$why"; return 1; }
    for f in "$BREEZE"/ng/qt/*.patch; do cmp -s "$f" "$own/qt/${f##*/}" || same=0; done
    if [ "$same" = 1 ] && "$own/qt-ng" status 2>/dev/null | grep -x 'built:    yes, for the installed Qt' >/dev/null; then
        echo "already built for the installed Qt"
        # (the script itself may be a newer one; not when the sources are an older copy)
        case "$FETCH_OLD" in
            *,breeze-ng,*) ;;
            *) cp "$tool" "$own/.qt-ng.new" && chmod 755 "$own/.qt-ng.new" && mv -f "$own/.qt-ng.new" "$own/qt-ng" || return 1 ;;
        esac
    else
        SRC="$SRC/qt-ng" JOBS="$JOBS" "$tool" build || return 1
    fi
    "$own/qt-ng" on
}
if want qt; then
    say "Corrected Qt (a quarter of an hour or more)"
    if ! want breeze && [ "$BREEZE" = "$SRC/breeze-ng" ]; then fetch breeze-ng ng || true; fi
    if part "Corrected Qt" qt-ng build_qt; then
        ok "corrected Qt in place and switched on"
        echo "NG-RELOGIN"
        DONE+=("Corrected Qt  from the next login. After an update of Qt the distribution's is used again, until this part is built again: --only qt")
        DONE+=("              off: ~/.local/qt-ng/qt-ng off   (a login that does not stay up switches it off by itself)")
        DONE+=("              a program that brings a Qt 6 of its own may not start with it: env -u LD_LIBRARY_PATH program")
    fi
elif qt_installed; then
    # Installed earlier and not asked for now: it stays, and is not built again unasked. Only its script, which looks after
    # the login, follows this version, when it is one for the same corrections; and what state it is in is said at the end
    tool="$BREEZE/ng/qt-ng" own="$HOME/.local/qt-ng"
    # (the sources only when they are this run's: an older copy of them would bring an older script)
    if { want breeze || [ "$BREEZE" != "$SRC/breeze-ng" ]; } && [[ "$FETCH_OLD" != *,breeze-ng,* ]] && [ -f "$tool" ] && bash -n "$tool" 2>/dev/null && ! cmp -s "$tool" "$own/qt-ng"; then
        same=1
        for f in "$BREEZE"/ng/qt/*.patch; do cmp -s "$f" "$own/qt/${f##*/}" || same=0; done
        if [ "$same" = 1 ] && cp "$tool" "$own/.qt-ng.new" && chmod 755 "$own/.qt-ng.new" && mv -f "$own/.qt-ng.new" "$own/qt-ng"; then ok "corrected Qt [dev]: its script updated"; fi
    fi
    # (an older Breeze NG still needs it: "no longer" is said only when this run installed the current one)
    if want breeze && ! failed "Breeze NG" && [[ "$FETCH_OLD" != *,breeze-ng,* ]]; then need="Breeze NG no longer needs it"
    else need="Once Breeze NG is up to date it is not needed"; fi
    used="so not used now: the distribution's is"
    if qt_running; then used="so from the next login the desktop uses the distribution's (until then the running one keeps it)"; fi
    case "$(qt_state)" in
        yes) DONE+=("Corrected Qt  [dev] installed earlier, stays as it is. $need: --uninstall --only qt removes it") ;;
        off)
            DONE+=("Corrected Qt  [dev] installed earlier, but switched off, $used. $need:")
            DONE+=("              --uninstall --only qt removes it, ~/.local/qt-ng/qt-ng status says more, ~/.local/qt-ng/qt-ng on switches it on again") ;;
        stale)
            DONE+=("Corrected Qt  [dev] installed earlier for another Qt, $used. $need:")
            if [ -z "${CANNOT[qt]:-}" ]; then DONE+=("              --uninstall --only qt removes it, --only qt builds it again")
            else DONE+=("              --uninstall --only qt removes it"); fi ;;
        *)
            DONE+=("Corrected Qt  [dev] installed earlier, but its state could not be read: ~/.local/qt-ng/qt-ng status. $need:")
            DONE+=("              --uninstall --only qt removes it") ;;
    esac
fi

# KWin NG (github.com/Morzilla/kwin-ng): three effects of KWin's, plugins built against the installed KWin, in a prefix of
# their own in the home folder. NG Launch is the pre-screen of a starting program; NG Title Tone hands the colours of
# a window's top to Breeze NG's title bar; NG Edge Light is the light round the window in front (Aurora).
# KWin finds them through QT_PLUGIN_PATH, set for the session from the next
# login by a small script, which leaves them out when KWin is no longer the version they were built for (after an
# update of Plasma: run the installer again). Their settings are in Breeze NG's settings ("Program start", "Windows",
# "Desktop"). The first NG Launch, a session program with a script and an effect of KWin's in JavaScript, is taken
# away when these are installed.
build_kwin() {
    fetch kwin-ng main || return 1
    local source="$SRC/kwin-ng" prefix="$HOME/.local/kwin-ng" build="$SRC/kwin-ng-build" plugin plugins version
    [ -f "$source/CMakeLists.txt" ] || { echo "the sources of KWin NG are not in $source"; return 1; }
    version=$(kwin_wayland --version 2>/dev/null | awk '{print $NF}')
    [ -n "$version" ] || { echo "kwin_wayland did not tell its version: these are effects of KWin's on Wayland"; return 1; }
    cmake -S "$source" -B "$build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" || return 1
    cmake --build "$build" -j"$JOBS" || return 1
    rm -rf "$prefix.new"
    cmake --install "$build" --prefix "$prefix.new" >/dev/null || return 1
    plugin=$(find "$prefix.new" -path '*/kwin/effects/plugins/ng_launch.so' | head -n1)
    [ -n "$plugin" ] || { echo "the effects were not installed"; rm -rf "$prefix.new"; return 1; }
    plugins="${plugin%/kwin/effects/plugins/ng_launch.so}"
    plugins="$prefix${plugins#"$prefix.new"}"
    rm -rf "$prefix" && mv "$prefix.new" "$prefix" || return 1
    mkdir -p "$HOME/.config/plasma-workspace/env" || return 1
    {
        echo "# KWin NG (the NG desktop's installer): KWin finds the effects here, as long as it is the KWin they were built for"
        printf 'if [ "$(kwin_wayland --version 2>/dev/null | awk %s)" = "%s" ]; then\n' "'{print \$NF}'" "$version"
        printf '    export QT_PLUGIN_PATH=%s"${QT_PLUGIN_PATH:+:$QT_PLUGIN_PATH}"\n' "$(shell_word "$plugins")"
        echo "fi"
    } > "$HOME/.config/plasma-workspace/env/kwin-ng.sh" || return 1
    kwriteconfig6 --file kwinrc --group Plugins --key ng_launchEnabled true || return 1
    kwriteconfig6 --file kwinrc --group Plugins --key ng_titletoneEnabled true || return 1
    # (NG Edge Light is on by its own default, and stays off for who switched it off)
    return 0
}
if want kwin; then
    say "KWin NG"
    if ready "KWin NG" kwin-ng KWin KDecoration3 KF6Service KF6WindowSystem && part "KWin NG" kwin-ng build_kwin; then
        ok "KWin NG installed"
        echo "NG-RELOGIN" # (the effects come with the next login: the graphical installer offers the logout)
        DONE+=("KWin NG      from the next login: a starting program shows the shape of its window at once (NG Launch),")
        DONE+=("             Breeze NG's title bars continue the window (NG Title Tone), and with Aurora a light runs round")
        DONE+=("             the window in front (NG Edge Light)")
        DONE+=("             their options, and the bouncing icon instead, are in Breeze NG's settings")
        DONE+=("             built for KWin $(kwin_wayland --version 2>/dev/null | awk '{print $NF}'): after an update of Plasma run the installer again with --only kwin")
    fi
fi

# The file change service: built as you; only the copying into /usr/local and /etc and the start of the service run
# as root (ng-fsevents' own packaging/try-here.sh, which also removes it).
build_fsevents() {
    fetch ng-fsevents main || return 1
    cmake -S "$SRC/ng-fsevents" -B "$SRC/ng-fsevents/build-local" -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX=/usr/local \
        -DSYSTEMD_SYSTEM_UNIT_DIR=/etc/systemd/system -DDBUS_SYSTEM_POLICY_DIR=/etc/dbus-1/system.d || return 1
    cmake --build "$SRC/ng-fsevents/build-local" -j"$JOBS" || return 1
}
if want fsevents; then
    say "Recent Files in real time (a system service: asks for your password)"
    want recent || [ -d "$HOME/.local/ng-recent" ] || warn "this service is only used by Recent Files, which is not being installed"
    if part "File change service" ng-fsevents build_fsevents; then
        # (in the foreground: the password is asked here, on the terminal or by the desktop's own prompt)
        if as_root bash "$SRC/ng-fsevents/packaging/try-here.sh" >"$LOGS/ng-fsevents-root.log" 2>&1; then
            ok "file change service installed and started"
            DONE+=("Real time     the service ng-fsevents runs from now on; its state: the clock icon in the system tray")
            DONE+=("              what it leaves out: ~/.config/ng-fsevents/exclude   remove it: sudo $SRC/ng-fsevents/packaging/try-here.sh remove")
        else
            printf '%s' "$RE"; tail -n 8 "$LOGS/ng-fsevents-root.log" | sed 's/^/    /'; printf '%s' "$R"
            warn "the file change service was built but not installed (no password given, or it did not start); Recent Files works without it. Log: $LOGS/ng-fsevents-root.log"
            FAILED+=("File change service   log: $LOGS/ng-fsevents-root.log")
            printf '%s\t%s\n' "File change service" "$(issue_url "File change service" "$LOGS/ng-fsevents-root.log")" >> "$LOGS/issues.txt"
        fi
    fi
fi

if want transcribe; then
    say "Transcription (builds whisper.cpp and downloads a 550 MB speech model: a while)"
    [ -n "$TTY" ] || transcribe_notice
    # the script lives in Dolphin NG's sources; whisper.cpp goes where ng-transcribe looks for it (~/.local/src)
    if part "Transcription" whisper env SRC="$SRC" JOBS="$JOBS" bash -c "$(declare -f fetch ok warn); GR='' R=''; "'[ -x "$SRC/dolphin-ng/ng/ng-transcribe" ] || fetch dolphin-ng ng
            mkdir -p "$HOME/.local/bin"
            ln -sf "$SRC/dolphin-ng/ng/ng-transcribe" "$HOME/.local/bin/ng-transcribe"
            ln -sf "$SRC/dolphin-ng/ng/ng-job" "$HOME/.local/bin/ng-job"
            "$SRC/dolphin-ng/ng/ng-transcribe" --setup'; then
        ok "Transcription installed"
        DONE+=("Transcription  in Dolphin NG, on an audio or video file: Transcribe (the text is written next to it)")
        DONE+=("               runs on this computer; check what it writes. Remove: ~/.local/src/whisper.cpp, ~/.local/share/ng-transcribe")
    fi
fi

# ---- the two external KWin effects. From a package where there is one (it follows the updates of KWin: an effect
# built here stops loading at the next KWin update, until it is built again), else built the way their own READMEs
# say and installed system-wide
effect_present() { # file name pattern of the plugin
    # (not a pipeline: find fails on the folders that do not exist, and with pipefail that read as "not installed")
    local found
    found=$(find /usr/lib /usr/lib64 /usr/local/lib /usr/local/lib64 -path '*kwin*/effects/plugins/*' -name "$1" -print -quit 2>/dev/null || true)
    [ -n "$found" ]
}
effect_packaged() { # file name pattern of the plugin: true when the file there belongs to a package
    local file
    file=$(find /usr/lib /usr/lib64 -path '*kwin*/effects/plugins/*' -name "$1" -print -quit 2>/dev/null || true)
    [ -n "$file" ] || return 1
    if command -v rpm >/dev/null; then rpm -qf "$file" >/dev/null 2>&1
    elif command -v pacman >/dev/null; then pacman -Qo "$file" >/dev/null 2>&1
    elif command -v dpkg >/dev/null; then dpkg -S "$file" >/dev/null 2>&1
    else return 1; fi
}
# blur | corners: installed from a package, where one is known. Fedora: the COPR each project points to (rebuilt for
# every KWin). Arch and its relatives: the distribution's repositories when they carry it (CachyOS has the corners),
# else the AUR through paru or yay when one is there. Elsewhere, or when that fails: false, and it is built here
effect_from_package() {
    local which="$1" pkg="" copr="" helper
    EFFECT_FROM=""
    if command -v dnf >/dev/null; then
        case "$which" in
            blur) copr=infinality/kwin-effects-better-blur-dx; pkg=kwin-effects-better-blur-dx ;;
            corners) copr=matinlotfali/KDE-Rounded-Corners; pkg=kwin-effect-roundcorners ;;
        esac
        [ "$SESSION" = x11 ] && pkg="$pkg-x11"
        # (the "copr" command of dnf is a package of its own: with --no-deps it is not installed, and without it
        # this way is not taken)
        if ! dnf copr --help >/dev/null 2>&1; then
            [ "$DEPS" = 1 ] || return 1
            $SUDO dnf install -y 'dnf-command(copr)' >/dev/null 2>&1 || return 1
        fi
        $SUDO dnf copr enable -y "$copr" >/dev/null 2>&1 || return 1
        COPR_ENABLED+=("$copr")
        safe_pkgs dnf install "$pkg" || return 1
        EFFECT_FROM="the package $pkg (COPR $copr)"
        return 0
    elif command -v pacman >/dev/null; then
        case "$which" in
            blur) pkg=kwin-effects-better-blur-dx ;;
            corners) pkg=kwin-effect-rounded-corners ;;
        esac
        if [ "$SESSION" = x11 ]; then
            case "$which" in blur) pkg="$pkg-x11" ;; corners) pkg="$pkg-x11-git" ;; esac
        fi
        # (--overwrite: a copy built by an earlier run of this installer has the same files, and they belong to nobody)
        if pacman -Si "$pkg" >/dev/null 2>&1; then
            $SUDO pacman -S --needed --noconfirm --overwrite '*' "$pkg" || return 1
            EFFECT_FROM="the package $pkg"
            return 0
        fi
        # (from the graphical installer, with no terminal of its own, the helper's sudo asked for the password on the
        # terminal the installer was started from, unseen behind its window: ten minutes of a stalled "Sources are
        # ready" for a tester on CachyOS, 2026-12-20. There it asks through the graphical prompt, as as_root does)
        local elevate=()
        if [ -n "$SUDO" ] && [ ! -t 0 ] && command -v pkexec >/dev/null; then elevate=(--sudo pkexec); fi
        for helper in paru yay; do
            command -v "$helper" >/dev/null || continue
            "$helper" -S --needed --noconfirm --overwrite '*' "${elevate[@]}" "$pkg" || return 1
            EFFECT_FROM="the AUR package $pkg (built here by $helper: after a KWin update, build it again with $helper -S $pkg)"
            return 0
        done
    fi
    return 1
}
build_effect() { # which (blur | corners), title, repository, plugin pattern, kwinrc key, cmake options...
    local which="$1" title="$2" repo="$3" pattern="$4" key="$5" dir="$SRC/external/$(basename "$3")"
    shift 5
    if effect_packaged "$pattern"; then
        ok "$title is installed as a package: left to the package manager"
    elif say "$title: looking for a package"; effect_from_package "$which" && effect_present "$pattern"; then
        ok "$title installed from $EFFECT_FROM"
    else
        # (built again at every run: a copy built for an older KWin is still there, and does not load)
        mkdir -p "$SRC/external"
        # (not a report to this project: an external project, its log and its repository are named)
        if [ -d "$dir/.git" ]; then git -C "$dir" pull --ff-only --quiet || true; else git clone --quiet --depth 1 "$repo" "$dir" || { warn "$title: could not download $repo"; FAILED+=("$title   could not be downloaded from $repo"); return 1; }; fi
        if ! { cmake -S "$dir" -B "$dir/build" "$@" >"$dir/build.log" 2>&1 && cmake --build "$dir/build" -j"$JOBS" >>"$dir/build.log" 2>&1; }; then
            warn "$title did not build (log: $dir/build.log). It is an external project: see $repo"
            FAILED+=("$title   did not build; an external project, see $repo   log: $dir/build.log")
            return 1
        fi
        say "$title: installing system-wide (asks for your password)"
        as_root cmake --install "$dir/build" || { warn "$title was built but not installed"; FAILED+=("$title   was built but not installed (no password given?)"); return 1; }
        ok "$title built and installed from $repo (no package for it here)"
        EFFECTS_BUILT=1
    fi
    kwriteconfig6 --file kwinrc --group Plugins --key "${key}Enabled" true 2>/dev/null || true
    return 0
}
if want effects; then
    say "Blur (an external project)"
    printf '  %sBetter Blur DX is not part of this project. Problems with it: its repository.%s\n' "$D" "$R"
    # (each on its own: one that fails does not stop the other, and only what is there is called installed)
    BLUR_OK=0 COPR_ENABLED=()
    if [ "$SESSION" = x11 ]; then
        build_effect blur "Better Blur DX" https://github.com/xarblu/kwin-effects-better-blur-dx 'better_blur_dx*.so' better_blur_dx -DCMAKE_INSTALL_PREFIX=/usr -DBBDX_X11=ON && BLUR_OK=1
    else
        build_effect blur "Better Blur DX" https://github.com/xarblu/kwin-effects-better-blur-dx 'better_blur_dx*.so' better_blur_dx -DCMAKE_INSTALL_PREFIX=/usr && BLUR_OK=1
    fi
    # KDE Rounded Corners is no longer installed, and is switched off where it is on (this installer switched it on
    # until 2026-12-01): Breeze NG's decoration rounds the windows and draws their outline through KWin itself, and the
    # effect cut that outline away at the corners, also with its own outlines off and the same radius (seen on KWin
    # 6.6.7; a tester's picture on CachyOS). The effect stays installed: who wants it back ticks it again.
    if [ "$(kreadconfig6 --file kwinrc --group Plugins --key kwin4_effect_shapecornersEnabled 2>/dev/null)" = true ]; then
        kwriteconfig6 --file kwinrc --group Plugins --key kwin4_effect_shapecornersEnabled false 2>/dev/null || true
        qdbus=$(command -v qdbus6 || command -v qdbus-qt6 || command -v qdbus || true)
        [ -z "$qdbus" ] || "$qdbus" org.kde.KWin /Effects org.kde.kwin.Effects.unloadEffect kwin4_effect_shapecorners >/dev/null 2>&1 || true
        warn "KDE Rounded Corners was on and is now switched off: with Breeze NG it broke the windows' outline at the corners (Breeze NG rounds the windows itself). It stays installed; to have it back: System Settings > Window Management > Desktop Effects"
        DONE+=("Effects      KDE Rounded Corners switched off (it broke the windows' outline at the corners); back on: System Settings > Desktop Effects")
    fi
    # KWin's own blur and Better Blur do not go together: KWin's is switched off only when Better Blur was installed
    # or found as a package in this run (it was switched off always: where Better Blur did not build, nothing blurred
    # any more, and the glass showed the windows behind it sharp. And not because a file is there: a copy built for an
    # older KWin stays on the disk and does not load)
    if [ "$BLUR_OK" = 1 ]; then
        kwriteconfig6 --file kwinrc --group Plugins --key blurEnabled false 2>/dev/null || true
    else
        kwriteconfig6 --file kwinrc --group Plugins --key better_blur_dxEnabled false 2>/dev/null || true
        kwriteconfig6 --file kwinrc --group Plugins --key blurEnabled true 2>/dev/null || true
        warn "Better Blur DX is not installed: KWin's own blur stays on"
    fi
    if [ "$BLUR_OK" = 1 ]; then
        local_done="Better Blur DX"
        DONE+=("Effects      $local_done: log out and in (or restart KWin); settings in System Settings > Window Management > Desktop Effects")
        [ -z "${EFFECTS_BUILT:-}" ] || DONE+=("             built here: after a KWin update run this installer again with --only effects")
    fi
    # (said, because it outlives this installer: uninstalling does not undo it)
    for copr in "${COPR_ENABLED[@]:-}"; do
        [ -n "$copr" ] && DONE+=("             the COPR repository $copr was enabled and stays so; to undo: sudo dnf copr remove $copr")
    done
fi

# ---- a preset for the settings of Dolphin NG (the three of its settings page; Aurora Glass starts from Glass)
case "$PRESET" in ""|classic|soft|glass|aurora) ;; *) warn "unknown preset: $PRESET (classic, soft, glass, aurora): the settings of Dolphin NG are left as they are"; PRESET="" ;; esac
if [ -n "$PRESET" ] && want dolphin && ! failed "Dolphin NG"; then
    say "Dolphin NG preset: $PRESET"
    key() { if [ -n "$2" ]; then kwriteconfig6 --file dolphinrc --group DolphinNG --key "$1" "$2"; else kwriteconfig6 --file dolphinrc --group DolphinNG --key "$1" --delete; fi; }
    for k in SIDEBAR DEVICES SIDEBAR_FILTERS LIST ICONS TILES GLASS_RIM CARDS_MARK RowStyle; do key "$k" ""; done
    case "$PRESET" in
        classic) key SIDEBAR plain; key DEVICES show; key SIDEBAR_FILTERS hide; key LIST columns; key ICONS show; key TILES off; key RowStyle stripe ;;
        soft) key SIDEBAR plain; key DEVICES show ;;
        glass|aurora) key GLASS_RIM diagonal ;;
    esac
    ok "settings written (change them later in Dolphin NG > Configure > NG)"
fi

if [ -n "$APPLY" ]; then
    say "Switching the desktop"
    # (what is installed stays installed: a look that could not be switched to is said, with the way to do it by hand)
    if want breeze && ! failed "Breeze NG"; then
        if NG_NO_RELOGIN_NOTE=1 "$BREEZE/ng/breeze-ng" use "$APPLY"; then ok "Breeze NG $APPLY"
        else warn "Breeze NG is installed, but the desktop was not switched to it; by hand: $BREEZE/ng/breeze-ng use $APPLY"; fi
    fi
    if want icons && ! failed "NeoLine"; then
        if [ -x /usr/libexec/plasma-changeicons ] && /usr/libexec/plasma-changeicons "$ICONS" >/dev/null 2>&1; then ok "icons: $ICONS"
        elif kwriteconfig6 --file kdeglobals --group Icons --key Theme "$ICONS" 2>/dev/null; then ok "icons: $ICONS (from the next login)"
        else warn "the icons are installed, but the desktop was not switched to them; by hand: System Settings > Icons > $ICONS"; fi
    fi
    want breeze && warn "applications already open pick the style up when you start them again"
fi
# KWin shows a new or rebuilt window decoration only after a new login: say so when that is the case
# (the line NG-RELOGIN tells the graphical installer to offer the logout)
if want breeze && ! failed "Breeze NG" && why=$("$BREEZE/ng/breeze-ng" relogin 2>/dev/null); then
    warn "log out and in to see the new window title bars ($why)"
    echo "NG-RELOGIN"
fi

if [ "${#FAILED[@]}" -gt 0 ]; then
    printf '\n%s%sDone, but not everything installed.%s\n' "$YE" "$B" "$R"
else
    printf '\n%s%sDone.%s\n' "$GR" "$B" "$R"
fi
for line in "${DONE[@]:-}"; do [ -n "$line" ] && printf '  %s\n' "$line"; done
if [ "${#FAILED[@]}" -gt 0 ]; then
    printf '\n  %sNot installed:%s\n' "$B" "$R"
    for line in "${FAILED[@]}"; do printf '  %s✗%s %s\n' "$RE" "$R" "$line"; done
    printf '\n  %sA report for each, already filled in with the versions and the end of the log (your home folder and\n  user name are taken out). Nothing has been sent. The text is inside the link: opening it gives the\n  versions and that end of the log to GitHub, where you read the form and decide whether to submit it: %s/issues.txt%s\n' "$D" "$LOGS" "$R"
    printf '  %sEvery report helps the NG desktop grow and get better: it is how problems on other systems get found and fixed.%s\n' "$B" "$R"
    if [ -n "$TTY" ] && command -v xdg-open >/dev/null && ask "Open the report in the browser? (this gives GitHub the versions and the end of the log shown above)" y; then
        while IFS=$'\t' read -r title url; do xdg-open "$url" >/dev/null 2>&1 & done < "$LOGS/issues.txt"
    fi
fi
printf '\n  %sRun this again at any time to update. Licence and credits: --licence%s\n' "$D" "$R"
printf '  %sMade by Morzilla with Claude (Anthropic), on the shoulders of the KDE community.%s\n\n' "$D" "$R"
[ "${#FAILED[@]}" -eq 0 ]
