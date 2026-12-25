#!/bin/bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Morzilla
#
# check-build.sh NEW SYSTEM TREE WORK VERSION SCRIPT: the package's %check. The libraries in NEW must be able to take the
# place of those in SYSTEM (Fedora's): same name, no path of the build, every symbol with its version and size, the same
# features, both corrections in them, and a small program that runs with them. The checks are those of the per-user
# build, taken from its SCRIPT (ng/qt-ng). TREE holds the build in "build"; WORK is a folder for the test program.
set -uo pipefail
# (SRC is what the functions of the script call it)
# shellcheck disable=SC2034
new="$1" system="$2" SRC="$3" work="$4" VERSION="$5" script="$6"
GUI=libQt6Gui.so.6
WAY=libQt6WaylandClient.so.6
part() { sed -n "/^# ---- $1/,/^# ---- $2/p" "$script"; }
functions="$(part 'what is needed' 'the sources')
$(part 'the features' 'the build')"
eval "$functions"
libdir() { echo "$system"; }
for f in headers features different_features check_library check_program; do
    declare -F "$f" >/dev/null || { echo "check-build: $script has no $f any more" >&2; exit 1; }
done
fail() { echo "check-build: $*" >&2; exit 1; }

differ=$(different_features qconfig qtcore qtgui qtwaylandclient)
[ -z "$differ" ] || fail "built with other features than Fedora's: $differ"
why=$(check_library "$new/$GUI" "$system/$GUI" ng_qt_glass_blend) || fail "$why"
why=$(check_library "$new/$WAY" "$system/$WAY" ng_qt_wayland_opaque) || fail "$why"
missing=$(LC_ALL=C LD_LIBRARY_PATH="$new" ldd -r "$new/$GUI" "$new/$WAY" 2>&1 | grep -E 'not found|undefined symbol')
[ -z "$missing" ] || fail "$missing"
mkdir -p "$work"
why=$(check_program "$new" "$work") || fail "$why"
(cd "$system" && sha256sum --strict -c "$new/for") || fail "the checksums are not those of the installed Qt"
echo "check-build: the libraries can take the place of Fedora's Qt $VERSION"
