# SPDX-License-Identifier: MIT
%global commit      c224d7d1be96f461ef2e55ad87e7d32da789fea7
%global shortcommit %(c=%{commit}; echo ${c:0:7})
%global snapdate    202612251702
# snapdate: date and time of the commit (YYYYMMDDHHMM), so that two snapshots of one day sort in order

# Which build of Fedora's Qt the libraries are made from: version_release of qt6-qtbase. Each build of Qt needs
# a build of this package: until it is there the desktop goes on with Fedora's libraries, nothing is held back.
#
# To follow a new Qt, the same spec is sent again for that Fedora alone with the new tag put before it, for example
#     %%global qtbuilt .qt6.12.2_1
# and the source package made with --define "fedora 45" --define "dist .fc45" (its source is named after them);
# packaging/qt-ng/next-build.sh says which tag a Fedora needs. It must be a fixed text: a release read from the build's
# system would change the name of the source package between two steps of the build. Without the tag the source package
# holds the sources for all of these, and does for every Fedora:
%global qt44        6.11.3_1
%global qt45        6.12.1_1
%if %{undefined qtbuilt}
%global every       1
%global qtbuilt     .qt%{expand:%%{?qt%{?fedora}}}
%endif
# (a part of such a tag: %%{nvr NUMBER TAG})
%define nvr() %(echo '%2' | sed 's/^\.qt//' | cut -s -d_ -f%1)
%global qtver       %{nvr 1 %{qtbuilt}}
%global qtrel       %{nvr 2 %{qtbuilt}}
%global koji        https://kojipkgs.fedoraproject.org/packages

# in a folder of their own, where the system's loader does not look
%global ourdir      %{_libdir}/qt-ng
# Nobody may take these for Fedora's Qt, so they offer nothing. And they ask for nothing: "libQt6Core.so.6(Qt_6.12.1...)"
# would hold back an update of Qt until this package followed. The session looks at login whether everything fits (the
# checksums of the installed Qt and "ldd"), and uses Fedora's libraries when it does not
%global __provides_exclude_from ^%{ourdir}/.*$
%global __requires_exclude_from ^%{ourdir}/.*$
# (two libraries out of a build that is made by another spec file)
%global debug_package %{nil}

Name:           qt-ng
Version:        1.0^%{snapdate}git%{shortcommit}
Release:        1%{?qtbuilt}%{?dist}
Summary:        Developer option: Qt with two corrections for see-through windows
# the libraries as qt6-qtbase, the scripts MIT
License:        (LGPL-3.0-only OR GPL-3.0-only WITH Qt-GPL-exception-1.0) AND MIT
URL:            https://github.com/Morzilla/breeze-ng
Source0:        %{url}/archive/%{commit}/breeze-ng-%{shortcommit}.tar.gz
# Fedora's own source package: the same sources, patches, features and flags
%if %{defined every}
Source44:       %{koji}/qt6-qtbase/%{nvr 1 %{qt44}}/%{nvr 2 %{qt44}}.fc44/src/qt6-qtbase-%{nvr 1 %{qt44}}-%{nvr 2 %{qt44}}.fc44.src.rpm
Source45:       %{koji}/qt6-qtbase/%{nvr 1 %{qt45}}/%{nvr 2 %{qt45}}.fc45/src/qt6-qtbase-%{nvr 1 %{qt45}}-%{nvr 2 %{qt45}}.fc45.src.rpm
%else
Source1:        %{koji}/qt6-qtbase/%{qtver}/%{qtrel}%{?dist}/src/qt6-qtbase-%{qtver}-%{qtrel}%{?dist}.src.rpm
%endif

ExclusiveArch:  x86_64 aarch64

BuildRequires:  binutils
BuildRequires:  cmake
BuildRequires:  cpio
BuildRequires:  gcc-c++
BuildRequires:  patch
BuildRequires:  procps-ng
BuildRequires:  qt6-qtbase-gui
BuildRequires:  qt6-qtbase-private-devel
BuildRequires:  qt6-rpm-macros
BuildRequires:  rpm-build
# (the rest is what Fedora's source package asks for: %%generate_buildrequires)

# what the session's script uses. No package of Qt here, and no version of anything: see above
Requires:       bash
Requires:       coreutils
Requires:       glibc-common
Requires:       grep
Requires:       kde-filesystem
Requires:       procps-ng
Requires:       sed
Requires:       util-linux
Recommends:     libnotify

%description
A developer option. Breeze NG looks right with Fedora's own Qt, and nothing of
the NG desktop needs this package. It is for developers, and for trying the rare
cases it still helps with: see-through widgets lying over a Qt Quick view, views
under a fade effect, programs that paint under the scene themselves (video), and
Vulkan when it is set by hand.

Two libraries of Fedora's Qt, Qt Gui and the Wayland client, built from Fedora's
own source packages with two small corrections that Qt itself does not have yet:
what a Qt Quick view paints see-through is blended over the window under it, not
added to it as solid grey, and a window that becomes see-through after it was made is no
longer taken for an opaque one.

They lie in %{ourdir}, beside Fedora's, which stay as they are. Plasma's session
uses them from the next login, and only while the installed Qt is the very build
they were made from (%{qtver}-%{qtrel}%{?dist}): after an update of Qt, Fedora's libraries are
used again until this package follows. "qt-ng off" switches them off and "qt-ng
on" on again; a login that does not stay up switches them off by itself.

%prep
%setup -q -n breeze-ng-%{commit}
[ -n "%{qtver}" ] && [ -n "%{qtrel}" ] || { echo "no Qt is named in this spec for Fedora %{?fedora}: see qt%{?fedora} and qtbuilt"; exit 1; }
mkdir -p fedora/build
rpm2cpio %{_sourcedir}/qt6-qtbase-%{qtver}-%{qtrel}%{?dist}.src.rpm | cpio -idm --quiet -D fedora
# (only our two libraries are built, and none of the examples)
sed -i -e 's/^%%cmake_build[[:space:]]*$/%%cmake_build --target Gui WaylandClient/' -e 's/^%%global examples 1/%%dnl &/' fedora/qt6-qtbase.spec
grep -q '^%%cmake_build --target' fedora/qt6-qtbase.spec || { echo "Fedora's spec file builds in another way than expected"; exit 1; }
cat >nested.sh <<'EOT'
# rpmbuild on Fedora's spec file, in a folder of this build
nested() {
    rpmbuild --nodeps --define "_topdir $PWD/fedora" --define "_sourcedir $PWD/fedora" --define "_specdir $PWD/fedora" \
        --define "_builddir $PWD/fedora/build" --define "_vpath_builddir build" --define "dist %{?dist}" "$@" fedora/qt6-qtbase.spec
}
EOT
. ./nested.sh
nested -bp
gui=src/gui/painting/qbackingstoredefaultcompositor.cpp
tree=$(find "$PWD/fedora/build" -path "*/$gui")
ln -s "${tree%%/$gui}" qtbase
# (no fuzz: a correction is taken only where it fits exactly)
patch -F0 qtbase/$gui ng/qt/gui-glass-blend.patch
patch -F0 qtbase/src/plugins/platforms/wayland/qwaylandwindow.cpp ng/qt/wayland-opaque-region.patch

%generate_buildrequires
rpmspec -q --buildrequires --define "dist %{?dist}" fedora/qt6-qtbase.spec | grep -v '^rpmlib(' | sort -u

%build
. ./nested.sh
# The installed Qt must be the one the sources are of, or the result would be of use to nobody
for l in libQt6Core.so.6 libQt6Gui.so.6 libQt6WaylandClient.so.6; do
    have=$(rpm -qf --qf '%%{SOURCERPM}\n' "$(readlink -f "%{_libdir}/$l")")
    [ "$have" = "qt6-qtbase-%{qtver}-%{qtrel}%{?dist}.src.rpm" ] || { echo "$l here is of $have, and this is for %{qtver}-%{qtrel}%{?dist}: send it again with the tag qtbuilt of that build"; exit 1; }
done
# (what this rpmbuild set for its own build is not for Fedora's)
unset CFLAGS CXXFLAGS FFLAGS FCFLAGS VALAFLAGS RUSTFLAGS LDFLAGS LT_SYS_LIBRARY_PATH
nested -bc --short-circuit

%install
mkdir -p %{buildroot}%{ourdir}
for l in libQt6Gui.so.6 libQt6WaylandClient.so.6; do
    f=$(find qtbase/build -name $l -not -path '*/CMakeFiles/*')
    [ "$(echo "$f" | wc -l)" = 1 ] && [ -e "$f" ]
    install -m755 "$(readlink -f "$f")" %{buildroot}%{ourdir}/$l
    strip --strip-unneeded %{buildroot}%{ourdir}/$l
    echo "file(RPATH_REMOVE FILE \"%{buildroot}%{ourdir}/$l\")" >rpath.cmake
    cmake -P rpath.cmake
done
# the Qt they belong to: by the contents of its libraries
(cd %{_libdir} && sha256sum libQt6Core.so.6 libQt6Gui.so.6 libQt6WaylandClient.so.6) >%{buildroot}%{ourdir}/for
echo "qt6-qtbase-%{qtver}-%{qtrel}%{?dist}" >%{buildroot}%{ourdir}/source
install -d %{buildroot}%{_bindir}
sed 's#@LIBDIR@#%{_libdir}#g' packaging/qt-ng/qt-ng >%{buildroot}%{_bindir}/qt-ng
chmod 755 %{buildroot}%{_bindir}/qt-ng
install -Dm644 packaging/qt-ng/qt-ng.sh %{buildroot}%{_sysconfdir}/xdg/plasma-workspace/env/qt-ng.sh
install -Dm755 packaging/qt-ng/left.sh %{buildroot}%{_sysconfdir}/xdg/plasma-workspace/shutdown/qt-ng.sh
mkdir licenses
cp qtbase/LICENSES/{LGPL-3.0-only,GPL-3.0-only,Qt-GPL-exception-1.0}.txt licenses/

%check
packaging/qt-ng/check-build.sh %{buildroot}%{ourdir} %{_libdir} "$PWD/qtbase" "$PWD/check" %{qtver} ng/qt-ng

%files
%license licenses/*
%{_bindir}/qt-ng
%{ourdir}
%{_sysconfdir}/xdg/plasma-workspace/env/qt-ng.sh
%{_sysconfdir}/xdg/plasma-workspace/shutdown/qt-ng.sh

%changelog
* Fri Dec 25 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 1.0^202612251702gitc224d7d-1
- First package
