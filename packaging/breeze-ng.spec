# SPDX-License-Identifier: GPL-2.0-or-later
%global commit      9ab6a882068e63ee3d1f217964629082a65680ea
%global shortcommit %(c=%{commit}; echo ${c:0:7})
%global snapdate    202612301834
# snapdate: date and time of the commit (YYYYMMDDHHMM), so that two snapshots of one day sort in order
# installed apart from the system, next to Fedora's own Breeze
%global ngprefix    /opt/ng/breeze-ng
# its plugins have names of their own (breezeng6, org.kde.breezeng...), so links to them go in Qt's plugin folder,
# where every application and KWin find them at once, with no change to the session
%global __brp_check_rpaths %{nil}
# the files keep the time of the build: rpm would set them all to the day of the last changelog entry, and Plasma
# keeps the measures of a style's drawings for as long as their file has the same time. Two builds in one day then
# left the old measures on new drawings (a panel's shadow away from the panel) until its cache was cleared
%global clamp_mtime_to_source_date_epoch 0

Name:           breeze-ng
Version:        6.7.5^%{snapdate}git%{shortcommit}
Release:        1%{?dist}
Summary:        Breeze widget style and window decoration with three looks: Soft, Glass and Aurora Glass
License:        GPL-2.0-or-later AND MIT AND LGPL-2.0-or-later
URL:            https://github.com/Morzilla/breeze-ng
Source0:        %{url}/archive/%{commit}/breeze-ng-%{shortcommit}.tar.gz

BuildRequires:  cmake
BuildRequires:  qt6-rpm-macros
# the Plasma styles are drawn from Plasma's default style
BuildRequires:  libplasma
BuildRequires:  python3
BuildRequires:  extra-cmake-modules
BuildRequires:  gcc-c++
BuildRequires:  gettext
BuildRequires:  cmake(Qt6Core)
BuildRequires:  cmake(Qt6DBus)
BuildRequires:  cmake(Qt6Gui)
BuildRequires:  cmake(Qt6Quick)
BuildRequires:  cmake(Qt6Svg)
BuildRequires:  cmake(Qt6Widgets)
BuildRequires:  cmake(KF6ColorScheme)
BuildRequires:  cmake(KF6Config)
BuildRequires:  cmake(KF6CoreAddons)
BuildRequires:  cmake(KF6FrameworkIntegration)
BuildRequires:  cmake(KF6GuiAddons)
BuildRequires:  cmake(KF6I18n)
BuildRequires:  cmake(KF6IconThemes)
BuildRequires:  cmake(KF6KCMUtils)
BuildRequires:  cmake(KF6WindowSystem)
BuildRequires:  cmake(KDecoration3)
BuildRequires:  cmake(Qt6Qml)
BuildRequires:  cmake(KF6KirigamiPlatform)
# (the Aurora gradient of page titles in Kirigami applications and Plasma: without it they keep a plain colour)
Recommends:     qt6-qt5compat

%description
Breeze NG is a fork of KDE's Breeze widget style and window decoration with
two looks: Soft (surfaces told apart by tone, no separator lines) and Glass
(translucent windows and menus blurred by the compositor). It installs under
%{ngprefix}, next to the stock Breeze, which stays untouched, with links
to its plugins in Qt's plugin folder.

It also brings two Plasma styles in the same looks, for what Plasma draws
itself: the panel's popups, the launcher, their buttons, lists and fields.

After installing, pick "Breeze NG Soft" or "Breeze NG Glass" in System
Settings > Global Theme: it sets the widget style, the window decoration,
the colours and the Plasma style together. Applications already open keep their old style
until restarted.

%package -n desktop-ng
Summary:        The whole NG desktop, and the window where its look is chosen
BuildArch:      noarch
Requires:       breeze-ng = %{version}-%{release}
Requires:       dolphin-ng
Requires:       neoline-icons
Requires:       dialog-ng
Requires:       ng-recent
Requires:       ng-fsevents
Requires:       kwin-ng
Requires:       python3-pyqt6
Requires:       libnotify

%description -n desktop-ng
Installs every part of the NG desktop: Breeze NG (style, window decoration,
settings), KWin NG (the pre-screen of a starting program), Dolphin NG, Dialog NG, the NeoLine and Aurora icons, Recent
Files and its file change service.

Right after it is installed a notification offers to open the window where the
look of the desktop is chosen (Soft, Glass or Aurora, and the icon theme) and
applied; the same window is "Desktop NG Setup" in the applications menu. Whoever
was not logged in gets the notification once at the next login.

%prep
%autosetup -n breeze-ng-%{commit}

%build
%set_build_flags
cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX=%{ngprefix} \
      -DBUILD_QT5=OFF -DBUILD_QT6=ON -DWITH_WALLPAPERS=OFF -DBUILD_CURSOR=OFF -DBUILD_TESTING=OFF
cmake --build build -j%{?_smp_build_ncpus}
# Aurora for Kirigami applications: a platform plugin in a directory of its own (ng/kirigami-platform/README.md)
cmake -S ng/kirigami-platform -B build-kirigami -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX=%{ngprefix} \
      -DCMAKE_INSTALL_LIBDIR=%{_lib}
cmake --build build-kirigami -j%{?_smp_build_ncpus}

%install
DESTDIR=%{buildroot} cmake --install build
DESTDIR=%{buildroot} cmake --install build-kirigami
# the Kirigami plugin has to come before the desktop style's own in the plugin path: for the whole session, from the
# next login (the widget style and the decoration need neither this nor a login)
mkdir -p %{buildroot}%{_sysconfdir}/xdg/plasma-workspace/env
cat > %{buildroot}%{_sysconfdir}/xdg/plasma-workspace/env/breeze-ng-kirigami.sh <<'EOT'
# Breeze NG: Aurora for Kirigami applications (see %{ngprefix}/share/doc or ng/kirigami-platform/README.md)
export QT_PLUGIN_PATH="%{ngprefix}/%{_lib}/breeze-ng-kirigami${QT_PLUGIN_PATH:+:$QT_PLUGIN_PATH}"
# Aurora's Qt Quick Controls style (the selects joined to their lists): only when Aurora is the look of the user
export QML_IMPORT_PATH="%{ngprefix}/%{_lib}/breeze-ng-qml${QML_IMPORT_PATH:+:$QML_IMPORT_PATH}"
# Chosen with a file in the session's runtime folder and not with QT_QUICK_CONTROLS_STYLE: a Flatpak application is
# handed the variable too, has no such style inside, and did not start (issue 37); the file it cannot see is passed over
if [ -z "$QT_QUICK_CONTROLS_STYLE$QT_QUICK_CONTROLS_CONF" ] && [ -n "$XDG_RUNTIME_DIR" ] && grep -qs "^Variant=Aurora" "${XDG_CONFIG_HOME:-$HOME/.config}/breezengrc" && printf '[Controls]\nStyle=org.kde.breezeng\n' > "$XDG_RUNTIME_DIR/breeze-ng-controls.conf"; then export QT_QUICK_CONTROLS_CONF="$XDG_RUNTIME_DIR/breeze-ng-controls.conf"; fi
EOT
# desktop-ng: the window where the look is chosen (the installer's own page, with what it needs), its notification
install -Dm755 ng/setup/desktop-ng-setup %{buildroot}%{_bindir}/desktop-ng-setup
install -Dm755 ng/setup/desktop-ng-notify %{buildroot}%{_libexecdir}/desktop-ng-notify
install -Dm644 ng/setup/desktop-ng-setup.desktop %{buildroot}%{_datadir}/applications/desktop-ng-setup.desktop
install -Dm644 ng/setup/desktop-ng-notify.desktop %{buildroot}%{_sysconfdir}/xdg/autostart/desktop-ng-notify.desktop
install -Dm644 -t %{buildroot}%{_datadir}/desktop-ng ng/install-gui.py ng/install-desktop.sh ng/breeze-ng ng/logo.png
install -Dm644 -t %{buildroot}%{_datadir}/desktop-ng/screenshots ng/screenshots/icons-*.png
install -Dm644 -t %{buildroot}%{_datadir}/desktop-ng/translations/installer ng/translations/installer/*.po
# the Plasma styles (panel popups, launcher, their buttons and lists), from Fedora's default style
for v in soft glass aurora; do
    python3 ng/plasma-style/make-plasma-style.py $v %{buildroot}%{_datadir}/plasma/desktoptheme/breeze-ng-$v
done
install -Dm644 -t %{buildroot}%{_datadir}/color-schemes ng/color-schemes/BreezeNG.colors ng/color-schemes/BreezeNGLight.colors ng/color-schemes/BreezeNGCode.colors ng/color-schemes/BreezeNGGrey.colors ng/color-schemes/BreezeNGBlack.colors
install -Dm644 kstyle/breezeng.themerc %{buildroot}%{_datadir}/kstyle/themes/breezeng.themerc
mkdir -p %{buildroot}%{_datadir}/plasma/look-and-feel
cp -a ng/look-and-feel/org.morzilla.breezeng.* %{buildroot}%{_datadir}/plasma/look-and-feel/
# links to the plugins in Qt's plugin folder (no QT_PLUGIN_PATH, no new login)
for f in styles/breezeng6.so kstyle_config/breezengstyleconfig.so org.kde.kdecoration3/org.kde.breezeng.so \
         org.kde.kdecoration3.kcm/kcm_breezengdecoration.so; do
    test -e %{buildroot}%{ngprefix}/%{_lib}/plugins/$f
    mkdir -p "$(dirname %{buildroot}%{_qt6_plugindir}/$f)"
    ln -s %{ngprefix}/%{_lib}/plugins/$f %{buildroot}%{_qt6_plugindir}/$f
done

%post -n desktop-ng
# on a first install: whoever is logged in to a graphical session is told, in that session (a notification with a
# button; see desktop-ng-notify). Nothing is opened by the package itself.
if [ "$1" = 1 ]; then
    for bus in /run/user/*/bus; do
        [ -S "$bus" ] || continue
        uid=${bus#/run/user/}; uid=${uid%/bus}
        [ "$uid" -ge 1000 ] 2>/dev/null || continue
        user=$(id -nu "$uid" 2>/dev/null) || continue
        systemd-run --quiet --machine="$user@.host" --user --collect %{_libexecdir}/desktop-ng-notify >/dev/null 2>&1 || :
    done
fi

%files -n desktop-ng
%{_bindir}/desktop-ng-setup
%{_libexecdir}/desktop-ng-notify
%{_datadir}/applications/desktop-ng-setup.desktop
%{_sysconfdir}/xdg/autostart/desktop-ng-notify.desktop
%{_datadir}/desktop-ng

%files
%license LICENSES/*
%doc NG.md README.md
%{ngprefix}
%dir /opt/ng
%{_sysconfdir}/xdg/plasma-workspace/env/breeze-ng-kirigami.sh
%{_datadir}/color-schemes/BreezeNG.colors
%{_datadir}/color-schemes/BreezeNGLight.colors
%{_datadir}/color-schemes/BreezeNGCode.colors
%{_datadir}/color-schemes/BreezeNGGrey.colors
%{_datadir}/color-schemes/BreezeNGBlack.colors
%{_datadir}/kstyle/themes/breezeng.themerc
%{_datadir}/plasma/look-and-feel/org.morzilla.breezeng.soft
%{_datadir}/plasma/look-and-feel/org.morzilla.breezeng.glass
%{_datadir}/plasma/look-and-feel/org.morzilla.breezeng.soft.light
%{_datadir}/plasma/look-and-feel/org.morzilla.breezeng.glass.light
%{_datadir}/plasma/look-and-feel/org.morzilla.breezeng.aurora
%{_datadir}/plasma/look-and-feel/org.morzilla.breezeng.aurora.light
%{_datadir}/plasma/look-and-feel/org.morzilla.breezeng.aurora.code
%{_datadir}/plasma/look-and-feel/org.morzilla.breezeng.grey
%{_datadir}/plasma/look-and-feel/org.morzilla.breezeng.aurora.airy
%{_datadir}/plasma/desktoptheme/breeze-ng-soft
%{_datadir}/plasma/desktoptheme/breeze-ng-glass
%{_datadir}/plasma/desktoptheme/breeze-ng-aurora
%{_qt6_plugindir}/styles/breezeng6.so
%{_qt6_plugindir}/kstyle_config/breezengstyleconfig.so
%{_qt6_plugindir}/org.kde.kdecoration3/org.kde.breezeng.so
%{_qt6_plugindir}/org.kde.kdecoration3.kcm/kcm_breezengdecoration.so

%changelog
* Wed Dec 30 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612301834git9ab6a88-1
- Discover, Elisa and the other programs that only look at the environment have Aurora's controls again; Flatpak applications still start

* Wed Dec 30 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612301437git65a9688-1
- Aurora no longer keeps Flatpak's Kirigami applications from starting (issue 37): its Qt Quick style is named in a file of the session, not in a variable

* Tue Dec 29 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612291812git7088636-1
- The Aurora look on Plasma's panel, popups and the pages of System Settings, also with the distribution's own Qt
- Qt Quick applications: lighter pages, and the chosen row can be read after going from light to dark
- Disabled controls and hints can be read in the dark schemes; date fields, menus and lists put right
- Glass under Qt Quick views follows a change of look; no crash when a settings page closes or moves to another window
- Setup window and installers: Settings NG, System Monitor NG, Menu NG and Notify NG

* Sun Dec 20 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612202214gita150b1b-1
- Joined menus: the button carries the menu's edge on its sides and top (Qt Quick and Plasma buttons)
- Installer: paru and yay ask for the password through the graphical prompt

* Sun Dec 20 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612201907gitef0f55f-1
- Title bar: the space above and below its contents can be set, 2 to 16 px (by HEJiNi)
- Joined menus: a Qt Quick menu joins the button it is lined up with (Plasma's Bluetooth menu)

* Sun Dec 20 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612201719git7a0953d-1
- Aurora: dialog margins and shadows, the glass thickness as a line of light, the second accent colour in controls, glass Plasma panel
- Aurora: panels in relief or tinted (setting "Panels and menus"), menus joined to their button also in Qt Quick programs and Plasma, sidebar and menu selection in the accent gradient, red destructive buttons
- Disabled controls of QML programs dimmed once, not twice
- After an update, a notification asks to log out and in
- New colour scheme: Breeze NG Black (by HEJiNi)

* Fri Dec 18 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612182142gitcab4413-1
- Location bar: the hover of a path button is a pill on the field, no dark square round it
- Plasma panel: glass at all times, also with a maximised window
- Task manager: open windows and the active one stand out

* Thu Dec 17 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612171954git031b055-1
- Settings: the corners of the NeoLine and Aurora icons, in four steps
- An icon theme is replaced only when the new one is complete

* Thu Dec 17 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612171428gitd80b163-1
- Installer and Desktop NG Setup: translations, and Russian

* Thu Dec 17 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612171325git3be5489-1
- Sliders: two more styles, Small (with switches and check boxes) and Slim
- The settings can be translated: po/<language>/breeze-ng.po; a first Russian translation

* Wed Dec 16 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612161920git6304305-1
- Settings: the chosen segment's label is read on the accent

* Wed Dec 16 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612161813gita8d6956-1
- Plasma: room round the launcher's chosen tab; the key behind the launcher's icon is wider than the icon

* Wed Dec 16 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612161440gitf4db2fd-1
- Aurora: the label of the primary button is read also when the button cannot be used yet

* Wed Dec 16 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612161319git2b25155-1
- Aurora: the current tab of a document bar is a pill; Elisa's view stays glass in the background
- The NeoLine Accent icons follow the accent picked in the settings, also in the title bar and on the primary button

* Tue Dec 15 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612151740gitec47451-1
- The pre-screen of a starting program is KWin NG's (package kwin-ng): the first NG Launch is no longer in this package
- Settings window rebuilt in nine pages, with a page for the program start
- Title bars continue the top of the window with NG Title Tone (the effect is in kwin-ng)
- Plasma style (Aurora): pill switches, sliders, progress bars, fields and buttons, as the applications have; what is chosen on the panel in the accent
- Qt Quick lists fade at their ends when there is more to scroll; a list's header that stays in place keeps its glass
- A window's change of focus is painted before its colours are laid: System Settings and Discover no longer change a tenth of a second after their title bar
- A new window not yet focused has the title bar of an active one, as its body; the active shadow from the start

* Sat Dec 05 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612050014gitc721338-1
- NG Launch: the pre-screen goes when the program's window is there and fades by itself; quick programs get none

* Fri Dec 04 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612042320gitb1226ba-1
- desktop-ng: a package that installs the whole NG desktop and offers the window where its look is chosen
- NG Launch on two screens: the pre-screen on the screen in use, the program's window unseen until it is in place

* Fri Dec 04 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612042249git2a1bb03-1
- Aurora: fields, buttons, sliders, switches, check boxes and progress bars as pills; selects joined to their lists
- Aurora's own Qt Quick Controls style (org.kde.breezeng), chosen for the session when Aurora is the look
- NG Launch: the pre-screen of a starting program, in place of the icon that bounces by the pointer (Wayland)
- Quicker start of windows with Qt Quick views; the shadow of windows that round their own corners

* Thu Dec 03 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612032043git2f644e6-1
- Aurora: corner lights without rings of hue, computed pixel by pixel and dithered
- Menus: grey or white with a share of the accent (a setting), a grain, the edge of a joined menu over its sheet; a button keeps its menu's sheet while the menu is open
- Default opacities by scheme: window 60, sidebar 50 dark; 40 and 40 light; menus 75
- Settings: the accent is a trial until Apply; a tinge of the accent on the one-colour icon themes
- Kirigami plugin: Qt Quick pages follow a change of scheme while open; lighter text in views inside windows of widgets

* Thu Dec 03 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612031234gita4a4f72-1
- A new accent reaches applications and title bars at the first click
- Settings: a strength for each of the two lights; the second colour applies at the click

* Thu Dec 03 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612031115git9c1f839-1
- Aurora, light: a new opacity of the windows reaches their bodies' lights at once

* Wed Dec 02 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612021827git973da90-1
- Aurora: windows at 40 % and menus at 80 % by default; option: sidebars against the window's edges
- Menus, panel and popups tinged by the accent; a new accent reaches the title bars; any colour as the accent

* Wed Dec 02 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612021820git8451f96-1
- Aurora: windows 25 % by default, menus, panel and popups tinged by the accent, a new accent reaches the title bars
- Settings: any colour as the accent; installer: the Aurora icon themes

* Wed Dec 02 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612021634gita1a7edb-1
- Qt Quick glass windows (Spectacle) no longer flash with a text cursor nearby

* Wed Dec 02 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612021557git47af402-1
- Aurora: KCalc's display is as wide as the keys under it

* Wed Dec 02 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612021520git94d84ce-1
- Aurora: a display (KCalc's) is one field, not a card with two fields

* Wed Dec 02 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612021228git894174e-1
- Aurora, dark: every sidebar's card is the faint veil of Dolphin NG's sidebar

* Wed Dec 02 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612021136git2bb7c4c-1
- Sidebars as Dolphin NG's: the selection a pill over the whole row, a card under Discover's drawer too, small icons, rows of 32 px

* Wed Dec 02 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612021127git7edb488-1
- Qt Quick sidebars (Discover, System Settings): the selection is a pill over the whole row, inside the sidebar; Discover's rows 32 px as the others

* Wed Dec 02 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612020018gitcb39a2c-1
- Kirigami sidebars (Discover, System Settings): the selection fills its row, the rows stand closer

* Wed Dec 02 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612020005git04f7961-1
- Aurora: every field is a plain slot, as the location bar: no hairline on dark, no shade inside the top edge

* Tue Dec 01 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612012354gitb409963-1
- Aurora: the location bar (KIO 6.32) is drawn as a field, like the search beside it

* Tue Dec 01 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612012330git4184483-1
- Joined menus: whole edge again, darker on dark schemes; the location bar is drawn as a field like the search

* Tue Dec 01 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612012310git67294e1-1
- Plasma popups: the card under a list has room inside it and is no longer black on a dark scheme

* Tue Dec 01 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612012023gitf1ce0b3-1
- Aurora, dark: the location bar is drawn as a field, like the search beside it

* Tue Dec 01 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612012022git6a7b156-1
- A menu joined to its button has no edge along the button's side

* Tue Dec 01 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612012016git81340ad-1
- The button joined to a menu has the menu's edge

* Tue Dec 01 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612011949gitdf18679-1
- A menu joined to its button is solid, and the button has the menu's grain: one shape in every application

* Tue Dec 01 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612011947git078ccd1-1
- A menu joined to its button is solid: one tone with the button in every application

* Tue Dec 01 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612011913git8d28126-1
- A menu joined to its button is never under 90 % dense: one tone with the button

* Tue Dec 01 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612011738git4ff20c7-1
- The files keep the time of the build: Plasma no longer draws an updated style with the measures of the old one

* Tue Dec 01 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612011721git926700e-1
- Plasma style (Aurora): the floating panel's shadow follows its rounded corners

* Tue Dec 01 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202612011106git197208d-1
- Settings: KDE Rounded Corners is said to get in the way of Breeze NG's own round corners
- Installer: KDE Rounded Corners is no longer installed

* Mon Nov 30 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611302034gitd341583-1
- Tool buttons: an application's own grey icons (VLC's) take the text's colour
- Installer: fixes from the review of the whole installer

* Mon Nov 30 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611301436gitb45ea69-1
- A field without a frame has a field's corners; a card that holds widgets is the whole frame (KCalc)

* Sun Nov 29 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611292150git34ce01a-1
- Aurora: the window's lights are drawn once and kept (faster repaints and scrolling)
- Aurora: the location bar's path is a card like the panels; in the light look path and tool bar fields are white sheets

* Thu Nov 26 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611261402gita4ec731-1
- Aurora: modern controls (pills, cards, segmented tabs), lighter window shadows in the accent
- Plasma in Aurora: panel and popups of the same glass, a floating panel by default (options)
- Rings for dials and System Monitor's gauges: gradient, glow or ticks (option)
- Titles in the accent or in a gradient (option); Kirigami inline messages as glass cards
- A menu joined to its button follows the menu opacity; a window stays active under its own menu

* Tue Nov 24 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611241417git0cc888b-1
- Sidebars of every application as Dolphin NG's: a card, compact rows (option), text tinged by the accent
- System Settings and other Qt Quick windows see-through again; readable list selections there
- Aurora: the title bar's lights as the window's

* Mon Nov 23 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611232009gite394658-1
- Kirigami plugin: plasmashell no longer crashes at start with it (Kubuntu 26.04)

* Mon Nov 23 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611231837git97cfb5f-1
- Text and light surfaces tinged by the accent (option)
- Aurora: coloured corner lights on light schemes too (option)
- Joined menus: the side shadow fades in from the button
- Buttons that are on: no glass shadow under their text

* Sun Nov 22 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611201755git58b0f6f-1
- Scroll bar handle on glass: a thin ring with the text shadow on

* Fri Nov 20 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611201715git71437e8-1
- Text shadow in Qt Quick applications too
- System Settings and Info Centre no longer come up empty with Aurora (OpenGL windows)
- Installer: system update instead of stopping

* Fri Nov 20 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611191344git0460bff-1
- Aurora: no lit line across the top of the title bar
- Glass: no black square between two scroll bars

* Thu Nov 19 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611191157gitde1a701-1
- Text shadow on glass (never, when the contrast may be low, always), icons too; not under dimmed text
- Location bar: the hover of a path button inside the field, no dark corners
- Installers: always build the branches' last commits

* Thu Nov 19 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611190929git1cbf7dd-1
- Glass again from the first window; a solid sheet only when KWin has no blur

* Wed Nov 18 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611181829git636105f-1
- Glass only where the compositor blurs: without KWin's blur effect a window stays solid

* Wed Nov 18 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611181157git87cd7ba-1
- Aurora: the buttons of a message bar without a dark outline
- Settings: Defaults are saved; an Apply button in System Settings' dialog; blur back to its default
- Buttons of message bars (errors, warnings) readable on their coloured band
- Aurora: a menu joined to its button is opaque, the two one colour

* Tue Nov 17 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611172030git160f83c-1
- Breeze NG Grey: an opaque light theme with its own colour scheme
- Menus: a light sheet of the accent under the pointer; Soft's primary button with readable text

* Tue Nov 17 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611171230git17fe3e7-1
- The title bar follows a new accent at once; no unblurred line under it at 125%
- Joined menus: no thin line under the button at a fractional scale

* Tue Nov 17 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611171142gitd478205-1
- Aurora: the accent's lights on the right, mirrored (on with the VS Code button)
- Glass windows: no solid header band on KDE settings pages

* Tue Nov 17 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611170937git4e786c6-1
- No crash with the platform's own dialogs (Spectacle's colour picker)

* Tue Nov 17 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611170916git9501354-1
- Aurora Light on the light scheme, Aurora Airy, Aurora Code, VS Code accents, accented checks, switches in Qt Quick

* Mon Nov 16 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611161949git06c167d-1
- Menus keep their glass with the grain

* Mon Nov 16 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611161933git974d94c-1
- Qt Quick: no crash in System Settings' Global Theme, no white sidebar, no stutter

* Mon Nov 16 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611161922git3682ce8-1
- Breeze NG Code colour scheme

* Mon Nov 16 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611161901gitab0183c-1
- Aurora: real window opacity, sidebar opacity, grey accent, menu grain, blurred combo lists, live scheme changes

* Mon Nov 16 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611161358git06e3620-1
- Aurora light (white frost, A/B selection), Kirigami plugin for Qt Quick apps, joined menus, relogin notice

* Sat Nov 14 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611141324git7deaab6-1
- Aurora: a third look, glass without rims, with lights behind the windows and in buttons

* Sat Nov 14 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611141244gitdbe1f58-1
- Aurora, a third look (first step): lights behind the windows, a light following the pointer in buttons

* Sat Nov 14 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611141235git9075f9a-1
- Light colour scheme and light global themes; previews for the global themes

* Sat Nov 14 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611141143git5d5757b-1
- Plasma styles Breeze NG Soft and Glass, chosen by the global themes

* Sat Nov 14 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611141043gitf1da5a9-1
- Radio button dot antialiased and centred

* Sat Nov 14 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611141032gitf8df1b2-1
- Joined menus on Wayland are anchored to the button's rectangle: exactly lined up

* Sat Nov 14 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^202611140926gitc65b3a9-1
- A joined menu lines up with its button on Wayland (one pixel off before)
- Snapshot versions carry the time of the commit, so builds of the same day sort right

* Sat Nov 14 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^20261114git4fd88f1-1
- A menu joined to its button follows it where the compositor slides it

* Sat Nov 14 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^20261113git399ea7a-2
- Links to the plugins in Qt's plugin folder: the style and the decoration are there
  at once, with no new login (the file in /etc/xdg/plasma-workspace/env is gone)

* Sat Nov 14 2026 Morzilla <3956663+Morzilla@users.noreply.github.com> - 6.7.5^20261113git399ea7a-1
- First package
