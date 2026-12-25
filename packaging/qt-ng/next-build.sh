#!/bin/bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Morzilla
#
# next-build.sh FEDORA [ARCH]: which build of the package qt-ng a Fedora is waiting for. Prints the tag of the Qt that
# Fedora ships now (to be put before the spec as "%global qtbuilt TAG") when the COPR project has no qt-ng for it, and
# nothing when it has. Exit 1 when the repositories could not be read. For the daily check that rebuilds the packages
# after an update of Qt: this one must follow every build of Qt, not only each minor version. Needs dnf 5, no root.
#   REPO=url   another folder of packages than the COPR project's (for tests; "none" for an empty one)
set -euo pipefail
v=${1:?release of Fedora}; arch=${2:-x86_64}
REPO="${REPO:-https://download.copr.fedorainfracloud.org/results/morzilla/desktop-ng/fedora-$v-$arch/}"
query() { dnf -q --releasever="$v" --forcearch="$arch" "$@"; }
qt=$(query --repo=fedora --repo=updates --refresh repoquery --latest-limit=1 --arch="$arch" --qf '%{sourcerpm}\n' qt6-qtbase-gui | tail -n1 |
    sed -n "s/^qt6-qtbase-\([^-]*\)-\(.*\)\.fc$v\.src\.rpm\$/\1_\2/p")
[ -n "$qt" ] || { echo "next-build: no qt6-qtbase found for Fedora $v" >&2; exit 1; }
tag=".qt$qt"
have=""
[ "$REPO" = none ] || have=$(query --repofrompath="ngcheck,$REPO" --repo=ngcheck --refresh --no-gpgchecks repoquery --qf '%{release}\n' qt-ng)
grep -qF -- "$tag." <<<"$have" || echo "$tag"
