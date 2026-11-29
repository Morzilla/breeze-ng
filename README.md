> **Fedora 44 and 45: there are ready-made packages on COPR**, no building needed:
> 
> ```
> sudo dnf copr enable morzilla/desktop-ng
> sudo dnf install breeze-ng
> ```
> 
> Then pick a Breeze NG global theme in System Settings. The same repository has the rest of the NG desktop: `breeze-ng`, `dolphin-ng`, `dialog-ng`, `neoline-icons` ([project page](https://copr.fedorainfracloud.org/coprs/morzilla/desktop-ng/)).
>
> **Kubuntu 26.04: there are packages in a PPA too**:
>
> ```
> sudo add-apt-repository ppa:mori-daniele/desktop-ng
> sudo apt install breeze-ng
> ```
>
> The same PPA has `breeze-ng`, `dolphin-ng`, `dialog-ng` and `neoline-icons` ([project page](https://launchpad.net/~mori-daniele/+archive/ubuntu/desktop-ng)).
>
> **Breeze NG** – this fork adds three looks, Soft, Glass and Aurora Glass (dark and light), on top of Breeze.
>
> | Dark | Light |
> |---|---|
> | <img src="ng/screenshots/aurora-settings-dark.png" width="400" alt="Breeze NG in Aurora Glass, dark"> | <img src="ng/screenshots/aurora-settings-light.png" width="400" alt="Breeze NG in Aurora Glass, light"> |
>
> What it adds to Breeze:
>
> - **Three looks**: *Soft* (solid surfaces told apart by tone, no outlines at rest), *Glass* (translucent windows and
>   menus with the desktop blurred behind) and *Aurora Glass* (glass without rims, soft lights of your accent colour
>   behind each window, veils instead of lines), each with a dark and a light colour scheme; nine global themes in
>   all, among them *Grey* (opaque, a soft grey ground with white fields) and *Aurora Code* (VS Code's greys).
> - **The whole desktop in the same look**: the widget style, the window decoration, the Plasma style (panel, launcher,
>   popups) and, in Aurora, the Qt Quick applications too (System Settings, Info Centre, Discover).
> - **No separator lines**, menus as padded rounded panels that join the button they open from, tabs as one sheet with
>   their panel, pill tabs in Aurora, a soft glow inside the field or button that has the focus.
> - **Your accent colour everywhere**: one click in the settings tints selections, sliders and Aurora's lights.
> - **A settings window of its own** (System Settings › Application Style › Breeze NG › Configure): transparency,
>   Aurora's glass and lights, animations, window dragging, shadows.
>
> **Every look and setting in detail, with pictures: [NG.md](NG.md).**
>
> **Try it with the graphical installer:** [what it does and how to run it](NG.md#everything-at-once) (it sets up Breeze NG and, if you want, the rest of the NG desktop: Dolphin NG, the NeoLine icons, Dialog NG, Recent Files, all in your home folder).
>
> <img src="ng/screenshots/installer-welcome.png" width="400" alt="The graphical installer: welcome page with a gallery"> <img src="ng/screenshots/installer-parts.png" width="400" alt="The graphical installer: the parts to install, as tiles">
>
> The rest of this file is the original Breeze README.

# Breeze

Breeze is the default style for [Plasma](https://kde.org/plasma-desktop/). This repository contains some parts of Breeze such as the cursors, wallpapers, and the application style.

## Components

This repository contains many parts of Breeze, such as:

* Color schemes, located under [/colors](/colors).
* Cursors, located under [/cursors](/cursors).
* Window decorations, located under [/kdecoration](/kdecoration).
* Application style, located under [/kstyle](/kstyle).
* Wallpapers, located under [/wallpapers](/wallpapers).

### See Also

If you can't find what you're looking for, it may exist in another repository instead:

* [Breeze Icons](https://invent.kde.org/frameworks/breeze-icons) contains the icon set used in Plasma.
* [libplasma](https://invent.kde.org/plasma/libplasma/-/tree/master/src/desktoptheme) includes the [Plasma Style](https://develop.kde.org/docs/plasma/theme/) that affects the visuals for the Plasma panel and widgets.
* The [Breeze SDDM theme](https://invent.kde.org/plasma/plasma-desktop/-/tree/master/sddm-theme) lives within the Plasma Desktop repository, adjacent to the lock screen.
* [Plasma Workspace Wallpapers](https://invent.kde.org/plasma/plasma-workspace-wallpapers) contains the rest of the default wallpapers shipped with Plasma.
* [Breeze for GTK](https://invent.kde.org/plasma/breeze-gtk) is the Breeze [GTK](https://gtk.org/) theme.
* [QQC2 Desktop Style](https://invent.kde.org/frameworks/qqc2-desktop-style) is the default [Qt Quick Controls](https://doc.qt.io/qt-6/qtquickcontrols-index.html) style for desktop KDE applications. It draws controls in QtQuick-based apps using the current application style. If you're using KDE apps on Plasma or another Linux desktop, you're most likely using it.
* [Breeze Style for QQC2](https://invent.kde.org/plasma/qqc2-breeze-style) is a Qt Quick Controls style that mimics the visual styling of Breeze specifically. If you're using KDE apps on Android or Plasma Mobile, you're most likely using it.

## Building

The easiest way to make changes and test Breeze during development is to [build it with kde-builder](https://develop.kde.org/docs/getting-started/building).

When building Breeze manually, keep in mind that the Qt5 and Qt6 versions will be built by default. To control which versions are built, use the `BUILD_QT5` and `BUILD_QT6` CMake variables.

## Contributing

Like other projects in the KDE ecosystem, contributions are welcome from all. This repository is managed in [KDE Invent](https://invent.kde.org/plasma/breeze), our GitLab instance.

* Want to contribute code? See the [GitLab wiki page](https://community.kde.org/Infrastructure/GitLab) for a tutorial on how to send a merge request.
* Reporting a bug? Please submit it on the [KDE Bugtracking System](https://bugs.kde.org/enter_bug.cgi?format=guided&product=breeze). Please do not use the Issues
tab to report bugs.
* Is there a part of Breeze that's not translated? See the [Getting Involved in Translation wiki page](https://community.kde.org/Get_Involved/translation) to see how
you can help translate!

If you get stuck or need help with anything at all, head over to the [KDE New Contributors room](https://go.kde.org/matrix/#/#kde-welcome:kde.org) on Matrix. For questions about Breeze, please ask in the [KDE Development room](https://go.kde.org/matrix/#/#kde-devel:kde.org). See [Matrix](https://community.kde.org/Matrix) for more details.
