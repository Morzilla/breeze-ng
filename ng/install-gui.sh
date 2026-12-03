#!/bin/bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Morzilla
#
# Starts the graphical installer of the NG desktop (Dolphin NG, Breeze NG, NeoLine, Dialog NG).
#
#   ng/install-gui.sh              from a clone of breeze-ng
#   bash <(curl -fsSL https://raw.githubusercontent.com/Morzilla/breeze-ng/ng/ng/install-gui.sh)
#
# It needs Python 3 with PyQt6 or PySide6. If they are missing it offers to install them, and if that is not
# possible it falls back to the text installer (install-desktop.sh), which needs nothing but a terminal.
set -euo pipefail
RAW="https://raw.githubusercontent.com/Morzilla/breeze-ng/ng/ng"
HERE="$(cd "$(dirname "${BASH_SOURCE[0]:-/nonexistent}")" 2>/dev/null && pwd || true)"
if [ -n "$HERE" ] && [ -f "$HERE/install-gui.py" ]; then
    DIR="$HERE"
else
    # started from the web: fetch the installer into the cache, fresh every time
    DIR="${XDG_CACHE_HOME:-$HOME/.cache}/ng-installer"
    mkdir -p "$DIR/screenshots"
    # Each file is downloaded beside its place and moved there only when it came whole: a transfer cut short leaves
    # no half script behind (the two scripts are then run, one of them as root). The two scripts must be the ones
    # just downloaded: a copy from an earlier run is not run in their place. The pictures can be missing.
    for f in install-gui.py install-desktop.sh logo.png screenshots/gallery-1-cards-light.jpg screenshots/gallery-2-cards-dark.jpg screenshots/gallery-3-recent-light.jpg screenshots/gallery-4-recent-dark.jpg screenshots/icons-NeoLine.png screenshots/icons-NeoLine-White.png screenshots/icons-NeoLine-Yellow.png screenshots/icons-Aurora-Filo.png screenshots/icons-Aurora-Vetro.png screenshots/icons-Aurora-Gemma.png screenshots/icons-NeoLine-more.png screenshots/icons-NeoLine-White-more.png screenshots/icons-NeoLine-Yellow-more.png screenshots/icons-Aurora-Filo-more.png screenshots/icons-Aurora-Vetro-more.png screenshots/icons-Aurora-Gemma-more.png screenshots/icons-Aurora-Pieno.png screenshots/icons-Aurora-Velo.png screenshots/icons-Aurora-Pieno-more.png screenshots/icons-Aurora-Velo-more.png; do
        rm -f "$DIR/$f.part"
        if curl -fsSL "$RAW/$f" -o "$DIR/$f.part" && [ -s "$DIR/$f.part" ]; then
            mv -f "$DIR/$f.part" "$DIR/$f"
        else
            rm -f "$DIR/$f.part"
            case "$f" in
                install-gui.py|install-desktop.sh) echo "Could not download the installer ($f): no network?" >&2; exit 1 ;;
            esac
        fi
    done
    # (whole, as far as the shell and Python can tell: a file that ends in the middle does not parse)
    bash -n "$DIR/install-desktop.sh" 2>/dev/null || { echo "The installer that was downloaded is damaged (install-desktop.sh): try again." >&2; exit 1; }
fi

has_qt() { python3 -c 'import PyQt6.QtWidgets' 2>/dev/null || python3 -c 'import PySide6.QtWidgets' 2>/dev/null; }
text_installer() { echo "Starting the text installer instead."; exec bash "$DIR/install-desktop.sh" "$@"; }

command -v python3 >/dev/null || text_installer "$@"
if ! has_qt; then
    if command -v dnf >/dev/null; then PKG="python3-pyqt6"; INSTALL="dnf install -y $PKG"
    elif command -v apt-get >/dev/null; then PKG="python3-pyqt6"; INSTALL="apt-get install -y $PKG"
    elif command -v pacman >/dev/null; then PKG="python-pyqt6"; INSTALL="pacman -S --needed --noconfirm $PKG"
    elif command -v zypper >/dev/null; then PKG="python3-PyQt6"; INSTALL="zypper install -y $PKG"
    else PKG=""; fi
    QUESTION="The graphical installer needs the package $PKG (Qt for Python). Install it now?"
    if [ -n "$PKG" ] && command -v kdialog >/dev/null && command -v pkexec >/dev/null && [ -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ]; then
        kdialog --title "NG desktop installer" --yesno "$QUESTION" && pkexec sh -c "$INSTALL" || true
    elif [ -n "$PKG" ] && [ -t 0 ]; then
        printf '%s [Y/n] ' "$QUESTION"; read -r answer
        case "${answer:-y}" in y*|Y*|s*|S*) sudo sh -c "$INSTALL" || true ;; esac
    fi
    has_qt || text_installer "$@"
fi
exec python3 "$DIR/install-gui.py" "$@"
